// SPDX-License-Identifier: GPL-3.0-or-later
#include "Index.h"

#include <Logging.h>
#include <Memory.h>

#include <cstring>
#include <new>
namespace booksync::storage {
namespace {
constexpr size_t HeaderBytes = 48;
void put(uint8_t* p, uint64_t n, size_t bytes) {
  for (size_t i = 0; i < bytes; ++i) p[i] = static_cast<uint8_t>(n >> (8 * i));
}
uint64_t get(const uint8_t* p, size_t bytes) {
  uint64_t n = 0;
  for (size_t i = 0; i < bytes; ++i) n |= uint64_t(p[i]) << (8 * i);
  return n;
}
uint32_t checksum(const uint8_t* p, size_t n) {
  uint32_t c = 2166136261u;
  for (size_t i = 0; i < n; ++i) c = (c ^ p[i]) * 16777619u;
  return c;
}
void encode(uint8_t* p, Provenance v) {
  put(p, v.generation, 4);
  put(p + 4, v.accountEpoch, 4);
  put(p + 8, v.owner, 8);
  put(p + 16, v.capture, 8);
}
Provenance decode(const uint8_t* p) {
  return {static_cast<uint32_t>(get(p, 4)), static_cast<uint32_t>(get(p + 4, 4)), get(p + 8, 8), get(p + 16, 8)};
}
bool text(const char* p, size_t n) { return p[0] && memchr(p, 0, n); }
bool path(const char* p, size_t n, bool catalog) { return memchr(p, 0, n) && (p[0] == '/' || (catalog && !p[0])); }
}  // namespace
Index::~Index() { cancel(); }
bool Index::fail(const char* step) {
  LOG_ERR("BSI", "Index failed: %s", step);
  failed_ = true;
  return false;
}
bool Index::validate(FsFile& f, void* context) {
  uint8_t h[HeaderBytes];
  const bool catalog = context && static_cast<Index*>(context)->catalogRecords_;
  const bool valid = f.fileSize() == HeaderBytes && f.read(h, sizeof(h)) == sizeof(h) &&
                     (!memcmp(h, catalog ? "BSI2" : "BSI1", 4) ||
                      (catalog && (!memcmp(h, "BSI3", 4) || (!memcmp(h, "BSI4", 4) || !memcmp(h, "BSI5", 4))))) &&
                     h[4] < 2 && !h[5] && !h[6] && !h[7] && get(h + 8, 4) > 0 && get(h + 12, 4) > 0 &&
                     get(h + 32, 4) <= MaxBooks &&
                     get(h + 36, 4) == (h[3] == '5'   ? ReferenceBytes
                                        : h[3] == '4' ? LegacyReferenceBytes
                                                      : RecordBytes) &&
                     get(h + 40, 4) == 0 && get(h + 44, 4) == checksum(h, 44);
  if (!valid || !context) return valid;
  auto& index = *static_cast<Index*>(context);
  auto data = Storage.open(index.slots_[h[4]], O_RDONLY);
  uint8_t dataHeader[DataHeaderBytes]{};
  const bool complete = data &&
                        (h[3] >= '3' ? data.fileSize() >= DataHeaderBytes + get(h + 32, 4) * get(h + 36, 4)
                                     : data.fileSize() == DataHeaderBytes + get(h + 32, 4) * RecordBytes) &&
                        data.read(dataHeader, sizeof(dataHeader)) == sizeof(dataHeader) &&
                        (!memcmp(dataHeader, catalog ? "BSD2" : "BSD1", 4) ||
                         (catalog && ((h[3] == '3' && !memcmp(dataHeader, "BSD3", 4)) ||
                                      (h[3] == '4' && !memcmp(dataHeader, "BSD4", 4)) ||
                                      (h[3] == '5' && !memcmp(dataHeader, "BSD5", 4))))) &&
                        !memcmp(dataHeader + 4, h + 8, 24) && get(dataHeader + 28, 4) == get(h + 36, 4) &&
                        get(dataHeader + 32, 4) == 0 && get(dataHeader + 36, 4) == checksum(dataHeader, 36);
  const bool closed = data.close();
  return complete && closed;
}
bool Index::recover() {
  if (!closeReads()) return fail("reader close before recovery");
  referenceHint_ = 0;
  referenceRangeKnown_ = false;
  if (active_) return fail("recover during scan");
  ready_ = false;
  provenance_ = {};
  count_ = 0;
  const auto selected = FilePublish::select(paths_, validate, this);
  if (selected == PublishedFile::Missing) {
    return true;
  }
  if (selected == PublishedFile::Unreadable) return fail("unreadable manifest retained");
  auto f = Storage.open(selected == PublishedFile::Current ? paths_.current : paths_.backup, O_RDONLY);
  uint8_t h[HeaderBytes]{};
  const bool read = f && f.read(h, sizeof(h)) == sizeof(h);
  const bool closed = f.close();
  if (!read || !closed) return fail("manifest read/close");
  // select() already validated header integrity and exact data-slot length.
  // The serialized worker excludes any mutation between selection and this read.
  provenance_ = decode(h + 8);
  count_ = get(h + 32, 4);
  slot_ = h[4];
  compact_ = h[3] == '4' || h[3] == '5';
  fingerprints_ = h[3] == '5';
  ready_ = true;
  failed_ = false;
  return true;
}

bool Index::begin(Provenance p) {
  if (active_) return fail("scan already active");
  // Re-select before reusing a data slot, preserving a valid fallback even if
  // the previously selected file was damaged since the last read.
  if (!recover()) return false;
  if (active_ || !p.generation || !p.accountEpoch ||
      (ready_ && (p.generation <= provenance_.generation || p.accountEpoch != provenance_.accountEpoch ||
                  p.owner != provenance_.owner)))
    return fail("generation/scope");
  pending_ = p;
  pendingCompact_ = catalogRecords_ && compactReader_;
  pendingFingerprints_ = pendingCompact_;
  bufferedReferences_ = 0;
  if (pendingCompact_ && !writingBlock_) writingBlock_ = makeUniqueNoThrow<ReferenceBlock>();
  if (pendingCompact_ && !writingBlock_) return fail("512-byte reference buffer unavailable");
  pendingCount_ = 0;
  pendingSlot_ = 1 - slot_;
  failed_ = false;
  writing_ = Storage.open(slots_[pendingSlot_], O_WRONLY | O_CREAT | O_TRUNC);
  if (!writing_) return fail("data open");
  active_ = true;
  uint8_t dataHeader[DataHeaderBytes]{};
  memcpy(dataHeader, pendingCompact_ ? "BSD5" : catalogRecords_ ? "BSD3" : "BSD1", 4);
  encode(dataHeader + 4, pending_);
  put(dataHeader + 28, pendingCompact_ ? ReferenceBytes : RecordBytes, 4);
  put(dataHeader + 36, checksum(dataHeader, 36), 4);
  if (writing_.write(dataHeader, sizeof(dataHeader)) != sizeof(dataHeader)) {
    fail("data header write");
    cancel();
    return false;
  }
  return true;
}
uint8_t* Index::recordScratch() {
  if (!recordScratch_) recordScratch_ = makeUniqueNoThrow<RecordScratch>();
  if (!recordScratch_) {
    fail("1224-byte record workspace allocation");
    return nullptr;
  }
  return recordScratch_->bytes.data();
}
bool Index::flush() {
  if (!active_ || failed_ || !flushReferences() || !writing_.sync()) return fail("checkpoint data sync");
  return true;
}
bool Index::resume(Provenance p, uint32_t count) {
  if (active_ || count > MaxBooks || !recover() || !p.generation || !p.accountEpoch ||
      (ready_ && (p.generation != provenance_.generation + 1 || p.owner != provenance_.owner ||
                  p.accountEpoch != provenance_.accountEpoch)))
    return fail("resume provenance");
  pending_ = p;
  pendingCount_ = count;
  pendingSlot_ = 1 - slot_;
  failed_ = false;
  auto f = Storage.open(slots_[pendingSlot_], O_RDONLY);
  uint8_t h[DataHeaderBytes]{};
  bool ok = f && f.read(h, sizeof(h)) == sizeof(h) &&
            (!memcmp(h, catalogRecords_ ? "BSD3" : "BSD1", 4) ||
             (catalogRecords_ && (!memcmp(h, "BSD4", 4) || !memcmp(h, "BSD5", 4)))) &&
            decode(h + 4) == p && get(h + 36, 4) == checksum(h, 36);
  pendingCompact_ = ok && (h[3] == '4' || h[3] == '5');
  pendingFingerprints_ = ok && h[3] == '5';
  const size_t width = pendingCompact_ ? (pendingFingerprints_ ? ReferenceBytes : LegacyReferenceBytes) : RecordBytes;
  ok = ok && get(h + 28, 4) == width && f.fileSize() >= DataHeaderBytes + size_t(count) * width;
  auto* bytes = pendingCompact_ ? scratch_.data() : recordScratch();
  ok = ok && bytes;
  for (uint32_t i = 0; ok && i < count; ++i) {
    ok = f.read(bytes, width) == int(width);
    if (pendingCompact_) {
      IndexReference ref;
      ok = ok && decodeReference(bytes, ref, pendingFingerprints_);
    } else
      ok = ok && get(bytes + 188, 4) == checksum(bytes, 188) &&
           get(bytes + RecordBytes - 4, 4) == checksum(bytes + 192, RecordBytes - 196);
  }
  const bool closed = f.close();
  if (!ok || !closed) return fail("resume prefix");
  writing_ = Storage.open(slots_[pendingSlot_], O_WRONLY);
  if (!writing_ || !writing_.seekSet(DataHeaderBytes + size_t(count) * width)) return fail("resume writer");
  bufferedReferences_ = 0;
  if (pendingCompact_ && !writingBlock_) writingBlock_ = makeUniqueNoThrow<ReferenceBlock>();
  if (pendingCompact_ && !writingBlock_) return fail("512-byte reference buffer unavailable");
  active_ = true;
  return true;
}
bool Index::append(const IndexRecord& r) {
  if (!active_ || failed_ || pendingCompact_ || pendingCount_ >= MaxBooks ||
      !path(r.path.data(), r.path.size(), catalogRecords_) || !text(r.title.data(), r.title.size()))
    return fail("record bounds");
  auto* p = recordScratch();
  if (!p) return false;
  memset(p, 0, RecordBytes);
  memcpy(p, r.source.book.bytes.data(), 16);
  memcpy(p + 16, r.source.edition.bytes.data(), 16);
  memcpy(p + 32, r.source.revision.bytes.data(), 32);
  memcpy(p + 192, r.path.data(), r.path.size());
  memcpy(p + 64, r.title.data(), r.title.size());
  put(p + 160, r.page, 4);
  put(p + 164, r.pages, 4);
  put(p + 168, r.seconds, 4);
  p[172] = r.readingKnown;
  p[173] = r.titleTruncated;
  p[174] = r.statsKnown;
  put(p + 188, checksum(p, 188), 4);
  put(p + RecordBytes - 4, checksum(p + 192, RecordBytes - 196), 4);
  if (writing_.write(p, RecordBytes) != RecordBytes) return fail("data write");
  ++pendingCount_;
  return true;
}
void Index::cancel() {
  bufferedReferences_ = 0;
  writingBlock_.reset();
  if (!closeReads()) LOG_ERR("BSI", "Index reader close failed");
  referenceHint_ = 0;
  referenceRangeKnown_ = false;
  if (writing_ && !writing_.close()) LOG_ERR("BSI", "Index close failed");
  active_ = false;
}
void Index::retire() {
  cancel();
  ready_ = false;
  provenance_ = {};
  count_ = 0;
}
bool Index::commit() {
  if (!closeReads()) {
    cancel();
    return fail("reader close before commit");
  }
  if (!active_ || failed_) {
    cancel();
    return false;
  }
  const bool synced = flushReferences() && writing_.sync();
  const bool closed = writing_.close();
  writingBlock_.reset();
  active_ = false;
  if (!synced || !closed) return fail("data sync/close");
  uint8_t h[HeaderBytes]{};
  memcpy(h, pendingCompact_ ? (pendingFingerprints_ ? "BSI5" : "BSI4") : catalogRecords_ ? "BSI3" : "BSI1", 4);
  h[4] = pendingSlot_;
  encode(h + 8, pending_);
  put(h + 32, pendingCount_, 4);
  put(h + 36, pendingCompact_ ? (pendingFingerprints_ ? ReferenceBytes : LegacyReferenceBytes) : RecordBytes, 4);
  put(h + 44, checksum(h, 44), 4);
  FilePublish publication(paths_, validate, this);
  if (!publication.begin(sizeof(h)) || !publication.write(h, sizeof(h)) || !publication.finish()) {
    // F06 can report a failed directory barrier after a complete new manifest
    // is already visible. Adopt the selected complete generation before retry.
    if (!recover()) LOG_ERR("BSI", "Cannot reconcile index after publication failure");
    return fail("manifest publish");
  }
  referenceHint_ = 0;
  referenceRangeKnown_ = false;
  slot_ = pendingSlot_;
  compact_ = pendingCompact_;
  fingerprints_ = pendingFingerprints_;
  provenance_ = pending_;
  count_ = pendingCount_;
  ready_ = true;
  return true;
}
bool Index::decodeReference(const uint8_t* p, IndexReference& r, bool fingerprints) {
  const auto checksumAt = fingerprints ? 92u : 28u;
  if (get(p + checksumAt, 4) != checksum(p, checksumAt) || !get(p + 24, 4)) return false;
  r = {get(p, 8), get(p + 8, 8), uint32_t(get(p + 16, 4)), uint32_t(get(p + 20, 4)), uint32_t(get(p + 24, 4))};
  if (fingerprints) {
    memcpy(r.fingerprints.inventory.data(), p + 28, 32);
    memcpy(r.fingerprints.metadata.data(), p + 60, 32);
  }
  return true;
}
bool Index::appendReference(const IndexReference& r) {
  if (!active_ || failed_ || !pendingCompact_ || pendingCount_ >= MaxBooks || !r.bytes) return fail("reference bounds");
  auto* p = scratch_.data();
  put(p, r.offset, 8);
  put(p + 8, r.alias, 8);
  put(p + 16, r.rowHash, 4);
  put(p + 20, r.indexHash, 4);
  put(p + 24, r.bytes, 4);
  const size_t width = pendingFingerprints_ ? ReferenceBytes : LegacyReferenceBytes;
  if (pendingFingerprints_) {
    memcpy(p + 28, r.fingerprints.inventory.data(), 32);
    memcpy(p + 60, r.fingerprints.metadata.data(), 32);
  }
  put(p + width - 4, checksum(p, width - 4), 4);
  if (!writingBlock_) return fail("reference buffer missing");
  size_t at = 0;
  while (at < width) {
    const auto n = std::min(width - at, writingBlock_->size() - bufferedReferences_);
    memcpy(writingBlock_->data() + bufferedReferences_, p + at, n);
    at += n;
    bufferedReferences_ += n;
    if (bufferedReferences_ == writingBlock_->size() && !flushReferences()) return false;
  }
  ++pendingCount_;
  return true;
}
bool Index::validatePending(bool (*check)(void*, const IndexReference&), void* context) {
  if (!active_ || !pendingCompact_ || !check || !flushReferences() || !writing_.sync()) return false;
  auto file = Storage.open(slots_[pendingSlot_], O_RDONLY);
  bool ok = file && file.seekSet(DataHeaderBytes);
  for (uint32_t n = 0; ok && n < pendingCount_; ++n) {
    IndexReference ref;
    ok = file.read(scratch_.data(), pendingFingerprints_ ? ReferenceBytes : LegacyReferenceBytes) ==
             int(pendingFingerprints_ ? ReferenceBytes : LegacyReferenceBytes) &&
         decodeReference(scratch_.data(), ref, pendingFingerprints_) && check(context, ref);
  }
  const bool closed = file.close();
  return ok && closed;
}
bool Index::flushReferences() {
  if (!bufferedReferences_) return true;
  if (!writingBlock_ || writing_.write(writingBlock_->data(), bufferedReferences_) != bufferedReferences_)
    return fail("reference block write");
  bufferedReferences_ = 0;
  return true;
}
bool Index::closeReads() {
  if (auto* cache = referenceCache()) memset(cache, 0, ReferenceBytes);
  referenceCursorAtHint_ = false;
  cachedFirst_ = UINT32_MAX;
  cachedCount_ = 0;
  return !reading_ || reading_.close();
}
bool Index::retainReads(bool enabled) {
  const bool closed = enabled || closeReads();
  if (!closed) LOG_ERR("BSI", "Index reader retirement failed");
  retainReads_ = enabled;
  // One 512-byte cache per query owner, reused across batches rather than
  // placed on the constrained worker stack. Unbuffered reads remain valid on OOM.
  if (enabled && !readingBlock_) {
    readingBlock_ = makeUniqueNoThrow<ReferenceBlock>();
    if (!readingBlock_) LOG_ERR("BSI", "Reference read buffer unavailable (512 bytes)");
  }
  return closed;
}
FsFile& Index::referenceFile(FsFile& local) {
  auto& file = retainReads_ ? reading_ : local;
  if (!file) file = Storage.open(slots_[slot_], O_RDONLY);
  return file;
}
bool Index::finishReference(FsFile& file, bool valid) {
  const bool retained = retainReads_ && valid;
  if (!retained) {
    if (auto* cache = referenceCache()) memset(cache, 0, ReferenceBytes);
    referenceCursorAtHint_ = false;
    cachedFirst_ = UINT32_MAX;
    cachedCount_ = 0;
  }
  const bool closed = retained || file.close();
  return valid && closed;
}
bool Index::readReference(FsFile& file, uint32_t ordinal, IndexReference& out) {
  if (!file || ordinal >= count_) return false;
  const size_t width = fingerprints_ ? ReferenceBytes : LegacyReferenceBytes;
  if (!retainReads_ || !readingBlock_)
    return file.seekSet(DataHeaderBytes + size_t(ordinal) * width) && file.read(scratch_.data(), width) == int(width) &&
           decodeReference(scratch_.data(), out, fingerprints_);
  if (cachedFirst_ == UINT32_MAX || ordinal < cachedFirst_ || ordinal - cachedFirst_ >= cachedCount_) {
    const auto perBlock = uint32_t((readingBlock_->size() - ReferenceBytes) / width);
    const auto first = ordinal / perBlock * perBlock;
    const auto count = std::min(perBlock, count_ - first);
    const auto bytes = size_t(count) * width;
    cachedFirst_ = UINT32_MAX;
    cachedCount_ = 0;
    if (!file.seekSet(DataHeaderBytes + size_t(first) * width) || file.read(readingBlock_->data(), bytes) != int(bytes))
      return false;
    cachedFirst_ = first;
    cachedCount_ = uint16_t(count);
  }
  return decodeReference(readingBlock_->data() + size_t(ordinal - cachedFirst_) * width, out, fingerprints_);
}
bool Index::copyReferenceBytes(void* buffer, size_t capacity) {
  return copyReferenceRange(0, count_, buffer, capacity);
}
bool Index::copyReferenceRange(uint32_t first, uint32_t count, void* buffer, size_t capacity) {
  referenceCursorAtHint_ = false;
  cachedFirst_ = UINT32_MAX;
  cachedCount_ = 0;
  const auto bytes = size_t(count) * ReferenceBytes;
  if (!ready_ || !fingerprints_ || first > count_ || count > count_ - first || !buffer || capacity < bytes) {
    LOG_ERR("BSI", "Bulk reference buffer unavailable");
    return false;
  }
  FsFile local;
  auto& file = referenceFile(local);
  const bool ok = file && file.seekSet(DataHeaderBytes + uint64_t(first) * ReferenceBytes) &&
                  file.read(buffer, bytes) == int(bytes);
  const bool done = finishReference(file, ok);
  if (!done) LOG_ERR("BSI", "Bulk reference read failed");
  return done;
}
bool Index::decodeReferenceBytes(const uint8_t* bytes, IndexReference& out) const {
  return bytes && fingerprints_ && decodeReference(bytes, out, true);
}
bool Index::reference(BookKey key, IndexReference& r) {
  if (!ready_ || !compact_ || key.provenance != provenance_ || key.ordinal >= count_) return false;
  auto* cache = referenceCache();
  if (retainReads_ && reading_ && cache && referenceHint_ && key.ordinal == referenceHint_ - 1 && get(cache + 8, 8))
    return decodeReference(cache, r, fingerprints_);
  FsFile local;
  auto& f = referenceFile(local);
  referenceCursorAtHint_ = false;
  return finishReference(f, readReference(f, key.ordinal, r));
}
bool Index::findReference(uint64_t alias, IndexReference& r, uint32_t* ordinal) {
  if (!ready_ || !compact_ || !alias || !count_) return false;
  auto* cache = referenceCache();
  const auto cachedAlias = retainReads_ && reading_ && cache && referenceHint_ ? get(cache + 8, 8) : 0;
  if (cachedAlias == alias && referenceHint_ <= count_) {
    if (!decodeReference(cache, r, fingerprints_)) return false;
    if (ordinal) *ordinal = referenceHint_ - 1;
    return true;
  }
  FsFile local;
  auto& f = referenceFile(local);
  auto read = [&](uint32_t n) {
    const bool contiguous = retainReads_ && referenceCursorAtHint_ && n == referenceHint_;
    referenceCursorAtHint_ = false;  // Any probe consumes the proof, including failed or fallback reads.
    return f &&
           (contiguous ||
            f.seekSet(DataHeaderBytes + size_t(n) * (fingerprints_ ? ReferenceBytes : LegacyReferenceBytes))) &&
           f.read(scratch_.data(), fingerprints_ ? ReferenceBytes : LegacyReferenceBytes) ==
               int(fingerprints_ ? ReferenceBytes : LegacyReferenceBytes) &&
           decodeReference(scratch_.data(), r, fingerprints_);
  };
  uint32_t selected = referenceHint_;
  bool ok = true;
  // Feeds may walk either direction, or revisit a restored row during append.
  // The candidate is still checksum/key validated; it is never an identity.
  if (cachedAlias && referenceRangeKnown_) {
    const bool forward = referenceRange_[0] <= referenceRange_[1] ? alias > cachedAlias : alias < cachedAlias;
    if (!forward) selected = referenceHint_ >= 2 ? referenceHint_ - 2 : count_;
  }
  if (selected < count_) ok = read(selected);
  bool found = ok && selected < count_ && r.alias == alias;
  if (ok && !found) {
    if (!referenceRangeKnown_) {
      ok = read(0);
      referenceRange_[0] = r.alias;
      ok = ok && read(count_ - 1);
      referenceRange_[1] = r.alias;
      referenceRangeKnown_ = ok;
    }
    uint64_t first = referenceRange_[0], last = referenceRange_[1];
    const bool ascending = first <= last;
    uint32_t firstOrdinal = 0, lastOrdinal = count_ - 1;
    uint32_t low = 0, high = count_;
    // Gapped numeric IDs seldom hit the first interpolated ordinal exactly.
    // Retain each checksummed probe as a narrower bracket instead of throwing
    // it away and restarting a full binary search. Bound interpolation work so
    // skewed distributions still finish with the exact binary-search fallback.
    for (unsigned attempt = 0; ok && !found && low < high && attempt < 4; ++attempt) {
      const uint64_t span = ascending ? last - first : first - last;
      const bool within = ascending ? alias >= first && alias <= last : alias <= first && alias >= last;
      const uint64_t distance = within ? (ascending ? alias - first : first - alias) : 0;
      const uint32_t width = lastOrdinal - firstOrdinal;
      if (!within || !span || !width || distance > UINT64_MAX / width) break;
      selected = firstOrdinal + uint32_t(distance * width / span);
      selected = std::max(low, std::min(selected, high - 1));
      ok = read(selected);
      if (!ok) break;
      found = r.alias == alias;
      if (ascending ? r.alias < alias : r.alias > alias) {
        low = selected + 1;
        first = r.alias;
        firstOrdinal = selected;
      } else if (!found) {
        high = selected;
        last = r.alias;
        lastOrdinal = selected;
      }
    }
    while (ok && !found && low < high) {
      const auto mid = low + (high - low) / 2;
      ok = read(mid);
      if (!ok) break;
      if (r.alias == alias) {
        found = true;
        selected = mid;
        break;
      }
      if (ascending ? r.alias < alias : r.alias > alias)
        low = mid + 1;
      else
        high = mid;
    }
  }
  if (!finishReference(f, ok) || !found) return false;
  referenceHint_ = selected + 1;
  if (retainReads_) {
    if (cache) memcpy(cache, scratch_.data(), ReferenceBytes);
    referenceCursorAtHint_ = true;
  }
  if (ordinal) *ordinal = selected;
  return true;
}
bool Index::read(BookKey key, IndexRecord& r) {
  if (!ready_ || key.provenance != provenance_ || key.ordinal >= count_) return false;
  if (compact_) {
    IndexReference ref;
    return compactReader_ && reference(key, ref) && compactReader_(compactContext_, ref, r);
  }
  auto* p = recordScratch();
  if (!p) return false;
  auto f = Storage.open(slots_[slot_], O_RDONLY);
  const bool read =
      f && f.seekSet(DataHeaderBytes + size_t(key.ordinal) * RecordBytes) && f.read(p, RecordBytes) == RecordBytes;
  const bool closed = f.close();
  if (!read || !closed || get(p + RecordBytes - 4, 4) != checksum(p + 192, RecordBytes - 196) ||
      !path(reinterpret_cast<char*>(p + 192), 1025, catalogRecords_) || !text(reinterpret_cast<char*>(p + 64), 96) ||
      (p[172] > 1 || p[173] > 1 || p[174] > 1) || get(p + 188, 4) != checksum(p, 188))
    return fail("record read/integrity");
  memcpy(r.source.book.bytes.data(), p, 16);
  memcpy(r.source.edition.bytes.data(), p + 16, 16);
  memcpy(r.source.revision.bytes.data(), p + 32, 32);
  memcpy(r.path.data(), p + 192, 1025);
  memcpy(r.title.data(), p + 64, 96);
  r.page = get(p + 160, 4);
  r.pages = get(p + 164, 4);
  r.seconds = get(p + 168, 4);
  r.readingKnown = p[172];
  r.titleTruncated = p[173];
  r.statsKnown = p[174];
  return true;
}
bool Index::summary(BookKey key, BookRow& row) {
  if (!ready_ || key.provenance != provenance_ || key.ordinal >= count_) return false;
  if (compact_) {
    IndexReference ref;
    if (!compactReader_ || !reference(key, ref)) return false;
    static_assert(sizeof(IndexRecord) <= RecordBytes);
    // Reuse the aligned owned codec scratch, avoiding a 1.2 KiB task-stack copy.
    auto* bytes = recordScratch();
    if (!bytes) return false;
    auto* record = ::new (static_cast<void*>(bytes)) IndexRecord{};
    const bool ok = compactReader_(compactContext_, ref, *record);
    if (ok) {
      row = {};
      row.key = key;
      row.book = record->source.book.bytes;
      row.edition = record->source.edition.bytes;
      row.revision = record->source.revision.bytes;
      row.title = record->title;
      row.identityKnown = valid(record->source);
      row.page = record->page;
      row.pages = record->pages;
      row.seconds = record->seconds;
      row.readingKnown = record->readingKnown;
      row.statsKnown = record->statsKnown;
      row.titleTruncated = record->titleTruncated;
    }
    record->~IndexRecord();
    return ok;
  }
  auto* p = recordScratch();
  if (!p) return false;
  constexpr size_t SummaryBytes = 192;
  auto f = Storage.open(slots_[slot_], O_RDONLY);
  const bool read =
      f && f.seekSet(DataHeaderBytes + size_t(key.ordinal) * RecordBytes) && f.read(p, SummaryBytes) == SummaryBytes;
  const bool closed = f.close();
  if (!read || !closed || get(p + 188, 4) != checksum(p, 188) || !text(reinterpret_cast<char*>(p + 64), 96) ||
      (p[172] > 1 || p[173] > 1 || p[174] > 1))
    return fail("summary read/integrity");
  row = {};
  row.key = key;
  memcpy(row.book.data(), p, 16);
  memcpy(row.edition.data(), p + 16, 16);
  memcpy(row.revision.data(), p + 32, 32);
  memcpy(row.title.data(), p + 64, 96);
  // Use the F08 contract rather than deriving identity from paths or titles.
  const SourceIdentity evidence{{row.book}, {row.edition}, {row.revision}};
  row.identityKnown = valid(evidence);
  row.page = get(p + 160, 4);
  row.pages = get(p + 164, 4);
  row.seconds = get(p + 168, 4);
  row.readingKnown = p[172];
  row.statsKnown = p[174];
  row.titleTruncated = p[173];
  return true;
}
}  // namespace booksync::storage
