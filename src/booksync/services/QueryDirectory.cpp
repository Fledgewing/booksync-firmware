// SPDX-License-Identifier: GPL-3.0-or-later
#include "QueryDirectory.h"

#include <Logging.h>

#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstring>
#if defined(ARDUINO) && !defined(SIMULATOR)
#include <Arduino.h>
#endif
#if BOOKSYNC_WIDGET_C3 || (defined(ARDUINO) && !FREEINK_FB_PSRAM && !defined(SIMULATOR))
namespace booksync {
struct QueryDirectory::Scratch {};
QueryDirectory::QueryDirectory(storage::ProjectionStore& store) : store_(store) {}
QueryDirectory::~QueryDirectory() = default;
bool QueryDirectory::tick() { return false; }
bool QueryDirectory::busy() const { return false; }
QueryResult* QueryDirectory::plan(const QueryRequest&, QueryRecord&, void*, Test) { return nullptr; }
}  // namespace booksync
#else
namespace booksync {
namespace {
#if defined(ARDUINO_ARCH_ESP32) && FREEINK_FB_PSRAM && !defined(SIMULATOR)
constexpr auto Pool = MemoryPool::Psram;
#else
constexpr auto Pool = MemoryPool::Internal;
#endif
uint32_t queryClock() {
#if defined(ARDUINO) && !defined(SIMULATOR)
  return millis();
#else
  return 0;
#endif
}
int compareText(const char* a, const char* b) {
  for (;; ++a, ++b) {
    const auto fold = [](unsigned char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; };
    const auto x = fold(*a), y = fold(*b);
    if (x != y) return x < y ? -1 : 1;
    if (!x) return 0;
  }
}
// compareText's case fold of the first four bytes, big-endian: unequal
// prefixes order exactly as compareText orders the whole strings.
uint32_t groupPrefix(const char* text) {
  uint32_t value = 0;
  bool ended = false;
  for (unsigned i = 0; i < 4; ++i) {
    unsigned char c = ended ? 0 : static_cast<unsigned char>(text[i]);
    ended = ended || !c;
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    value = (value << 8) | c;
  }
  return value;
}
template <size_t N>
void copyText(std::array<char, N>& out, const char* in) {
  const size_t n = std::min(N - 1, std::strlen(in));
  std::memcpy(out.data(), in, n);
  out[n] = 0;
}
bool sameFilter(const QueryFilter& a, const QueryFilter& b) {
  const auto selection = [](const QuerySelection& x, const QuerySelection& y) {
    return x.count == y.count && x.values == y.values;
  };
  const auto range = [](const QueryRange& x, const QueryRange& y) {
    return x.min == y.min && x.max == y.max && x.hasMin == y.hasMin && x.hasMax == y.hasMax;
  };
  return selection(a.authors, b.authors) && selection(a.series, b.series) && selection(a.tags, b.tags) &&
         range(a.pages, b.pages) && range(a.rating, b.rating) && a.added.min == b.added.min &&
         a.added.max == b.added.max && a.text == b.text && a.show == b.show && a.where == b.where &&
         a.group == b.group && a.sort == b.sort && a.wantToRead == b.wantToRead && a.withoutSeries == b.withoutSeries &&
         a.withoutAuthor == b.withoutAuthor && a.descending == b.descending;
}
QueryShow status(CatalogReading reading) {
  switch (reading) {
    case CatalogReading::Unstarted:
      return QueryShow::Unread;
    case CatalogReading::InProgress:
      return QueryShow::Reading;
    case CatalogReading::Finished:
      return QueryShow::Finished;
    case CatalogReading::WantToRead:
      return QueryShow::WantToRead;
    case CatalogReading::Rereading:
      return QueryShow::Rereading;
    case CatalogReading::OnHold:
      return QueryShow::OnHold;
    case CatalogReading::Abandoned:
      return QueryShow::Abandoned;
    default:
      return QueryShow::Unknown;
  }
}
}  // namespace
namespace {
uint64_t proof(uint64_t state, const uint8_t* p, size_t n) {
  while (n--) state = (state ^ *p++) * 1099511628211ull;
  return state;
}
uint64_t number(const uint8_t* p, unsigned n) {
  uint64_t v = 0;
  for (unsigned i = 0; i < n; ++i) v |= uint64_t(p[i]) << (8 * i);
  return v;
}
void number(uint8_t* p, uint64_t v, unsigned n) {
  for (unsigned i = 0; i < n; ++i) p[i] = uint8_t(v >> (8 * i));
}
}  // namespace
struct QueryDirectory::Scratch {
  CatalogMetadata metadata{};
  storage::IndexRecord record{};
  std::array<uint8_t, 32 * storage::Index::ReferenceBytes> references{};
  std::array<uint8_t, 32 * 1024> stream{};
  QueryResult result{};
  QueryRequest selectionRequest{};
  QueryResultInfo selectionInfo{};
  uint32_t selectionLength = 0;
  bool selectionReady = false;
  // 0=reference proof, 1=read header, 2=restore, 3=build, 4=persist, 5=done.
  uint8_t phase = 0;
  uint32_t fingerprinted = 0, io = 0, restoreUsed = 0;
  uint64_t sourceHash = 14695981039346656037ull, dataHash = 14695981039346656037ull, expectedHash = 0;
  std::array<uint8_t, 80> header{};
  std::array<char, 96> path{}, temporary{};
};
QueryDirectory::QueryDirectory(storage::ProjectionStore& store) : store_(store) {}
QueryDirectory::~QueryDirectory() = default;
uint32_t QueryDirectory::save(const char* p, size_t capacity) {
  const auto n = strnlen(p, capacity);
  if (n == capacity || n + 1 > stringCapacity_ - used_) {
    failed_ = true;
    return 0;
  }
  if (!n) return 0;
  const auto at = used_;
  std::memcpy(strings_.get() + at, p, n + 1);
  used_ += n + 1;
  return at;
}
bool QueryDirectory::collectRow(void* p, uint32_t n, const CatalogMetadata& m, const storage::IndexRecord& r) {
  return static_cast<QueryDirectory*>(p)->collect(n, m, r);
}
bool QueryDirectory::collect(uint32_t n, const CatalogMetadata& m, const storage::IndexRecord& r) {
  auto& out = row(n);
  out = {};
  out.title = save(r.title.data(), r.title.size());
  out.truncated = r.titleTruncated;
  out.authorCount = m.authorCount;
  if (out.authorCount > out.authors.size()) return false;
  authorEntries_ += out.authorCount;
  for (unsigned i = 0; i < m.authorCount; ++i) out.authors[i] = save(m.authors[i].data(), m.authors[i].size());
  out.series = save(m.series.data(), m.series.size());
  out.seriesKey = save(m.seriesAlias.data(), m.seriesAlias.size());
  out.added = save(m.added.data(), m.added.size());
  out.last = save(m.lastOpened.data(), m.lastOpened.size());
  out.reading = m.reading;
  out.hasLocalPath = storage::valid(r.source) && r.path[0];
  nativeRows_ = nativeRows_ || out.hasLocalPath;
  if (out.hasLocalPath && Storage.exists(r.path.data())) ++nativeBooks_;
  return !failed_;
}
bool QueryDirectory::tick() {
#if defined(ARDUINO) && !defined(SIMULATOR)
  const auto began = millis();
#endif
  const bool worked = workTick();
  if (worked) {
    ++sliceCount_;
#if defined(ARDUINO) && !defined(SIMULATOR)
    const uint32_t elapsed = millis() - began;
#else
    const uint32_t elapsed = 0;  // Native parity tests do not model guest time.
#endif
    lastSliceMs_ = elapsed;
    maxSliceMs_ = std::max(maxSliceMs_, elapsed);
    if (done_ && (!reportedDone_ || done_ / 2048 != reportedDone_ / 2048)) {
      reportedDone_ = done_;
      LOG_INF("BSQI", "Progress done=%u total=%u phase=%u", unsigned(done_), unsigned(total()),
              unsigned(scratch_->phase));
    }
    if (published_ && (!reportedReady_ || (scratch_->phase == 5 && !reportedPersistence_))) {
      reportedReady_ = true;
      reportedPersistence_ = scratch_->phase == 5;
      LOG_INF("BSQI", "Stats slices=%u maxSliceMs=%u restored=%u", unsigned(sliceCount_), unsigned(maxSliceMs_),
              unsigned(restored_));
    }
  }
  return worked;
}
bool QueryDirectory::workTick() {
  if ((done_ || complete_) && provenance_ != store_.index().provenance()) {
    failed_ = true;
    LOG_ERR("BSQI", "Directory generation retired");
    return false;
  }
  if (failed_) return false;
  if (complete_) return scratch_ && scratch_->phase == 4 ? transferCache(true) : false;
  const auto count = store_.index().count();
  if (!scratch_) {
    if (!store_.index().ready() || !store_.index().hasFingerprints() || count > MaximumBooks) {
      LOG_ERR("BSQI", "Directory source unavailable or beyond bounded capacity");
      failed_ = true;
      return false;
    }
    LOG_INF("BSQI", "Start books=%u", unsigned(count));
    provenance_ = store_.index().provenance();
    stringCapacity_ = std::max<uint32_t>(1, count * 256);
    // One projection per Library lifetime, never per query/frame. Up to 3.58 MiB
    // at 12k books; variable text is capped rather than growing/fragmenting heaps.
    rows_ = makeAlignedByteBufferNoThrow(std::max<size_t>(1, count * sizeof(Row)), Pool);
    strings_ = makeAlignedByteBufferNoThrow(stringCapacity_, Pool);
#if defined(ARDUINO_ARCH_ESP32) && FREEINK_FB_PSRAM && !defined(SIMULATOR)
    scratch_.init(MemoryPool::Psram);
#else
    scratch_ = makeUniqueNoThrow<Scratch>();
#endif
    if (!rows_ || !strings_ || !scratch_) {
      LOG_ERR("BSQI", "Directory allocation failed");
      failed_ = true;
      return false;
    }
    strings_[0] = 0;
    static_assert(std::endian::native == std::endian::little && sizeof(Row) == 56 && sizeof(bool) == 1);
    std::snprintf(scratch_->path.data(), scratch_->path.size(), "/.booksync/query-%016llx.dir",
                  static_cast<unsigned long long>(store_.cacheNamespace()));
    std::snprintf(scratch_->temporary.data(), scratch_->temporary.size(), "/.booksync/query-%016llx.tmp",
                  static_cast<unsigned long long>(store_.cacheNamespace()));
    std::array<uint8_t, 32> signature{};
    if (store_.metadataSignature(signature)) {
      // A checked published generation plus canonical metadata identity already
      // binds this disposable projection. Avoid rereading every reference on a
      // warm Home entry; visible rows retain their original checked hydration.
      auto& h = scratch_->header;
      h.fill(0);
      number(h.data(), store_.cacheNamespace(), 8);
      number(h.data() + 8, provenance_.generation, 4);
      number(h.data() + 12, provenance_.accountEpoch, 4);
      number(h.data() + 16, provenance_.capture, 8);
      number(h.data() + 24, count, 4);
      std::memcpy(h.data() + 28, signature.data(), signature.size());
      scratch_->sourceHash = proof(14695981039346656037ull, h.data(), 60);
      scratch_->phase = 1;
    }
  }
  if (provenance_ != store_.index().provenance()) {
    failed_ = true;
    return false;
  }
  if (scratch_->phase == 6) return validateCache();
  if (scratch_->phase < 3) return prepareCache();
  const auto amount = std::min<uint32_t>(32, count - done_);
  auto& w = *scratch_;
  if (amount && !store_.scanMetadataRange(done_, amount, w.metadata, w.record, w.references.data(), w.references.size(),
                                          w.stream.data(), w.stream.size(), this, collectRow)) {
    LOG_ERR("BSQI", "Directory preparation failed at %u", unsigned(done_));
    failed_ = true;
    return false;
  }
  done_ += amount;
  if (done_ == count) finishBuild();
  return true;
}
bool QueryDirectory::busy() const {
  return !failed_ && (!complete_ || provenance_ != store_.index().provenance() || (scratch_ && scratch_->phase == 4));
}
void QueryDirectory::finishBuild() {
  complete_ = true;
  auto& w = *scratch_;
  w.phase = 4;
  w.io = 0;
  w.dataHash = 14695981039346656037ull;
  w.header.fill(0);
  std::memcpy(w.header.data(), "BQD1", 4);
  number(w.header.data() + 4, 2, 4);
  number(w.header.data() + 8, total(), 4);
  number(w.header.data() + 12, sizeof(Row), 4);
  number(w.header.data() + 16, used_, 4);
  number(w.header.data() + 20, store_.cacheNamespace(), 8);
  number(w.header.data() + 28, w.sourceHash, 8);
  nativeCountKnown_ = true;
}
bool QueryDirectory::prepareCache() {
  auto& w = *scratch_;
  if (w.phase == 0) {
    const auto count = std::min<uint32_t>(256, total() - w.fingerprinted);
    if (count && !store_.index().copyReferenceRange(w.fingerprinted, count, w.stream.data(), w.stream.size())) {
      failed_ = true;
      return false;
    }
    w.sourceHash = proof(w.sourceHash, w.stream.data(), size_t(count) * storage::Index::ReferenceBytes);
    w.fingerprinted += count;
    if (w.fingerprinted == total()) w.phase = 1;
    return true;
  }
  if (w.phase == 1) {
    auto f = Storage.open(w.path.data(), O_RDONLY);
    const bool read = f && f.read(w.header.data(), w.header.size()) == int(w.header.size());
    const auto fileBytes = f ? f.fileSize() : 0;
    const bool closed = f.close();
    const auto* h = w.header.data();
    w.restoreUsed = number(h + 16, 4);
    const auto savedBooks = number(h + 8, 4), version = number(h + 4, 4);
    const bool shape = read && closed && !std::memcmp(h, "BQD1", 4) && (version == 1 || version == 2) &&
                       savedBooks <= MaximumBooks && number(h + 12, 4) == sizeof(Row) && w.restoreUsed &&
                       w.restoreUsed <= std::max<uint64_t>(1, savedBooks * 256) &&
                       number(h + 72, 8) == proof(14695981039346656037ull, h, 72) &&
                       fileBytes == 80 + savedBooks * sizeof(Row) + w.restoreUsed;
    const bool current = shape && version == 2 && savedBooks == total() &&
                         number(h + 20, 8) == store_.cacheNamespace() && number(h + 28, 8) == w.sourceHash;
    if (current) {
      w.phase = 2;
      w.io = 0;
      w.expectedHash = number(h + 36, 8);
      w.dataHash = 14695981039346656037ull;
    } else {
      if (Storage.exists(w.path.data())) {
        if (shape)
          LOG_INF("BSQI", "Disposable directory source changed; rebuilding");
        else
          LOG_ERR("BSQI", "Disposable directory header rejected; rebuilding");
      }
      w.phase = 3;
      w.header.fill(0);
    }
    return true;
  }
  return transferCache(false);
}
bool QueryDirectory::transferCache(bool writing) {
  auto& w = *scratch_;
  const auto rowBytes = total() * sizeof(Row);
  const auto bytes = rowBytes + (writing ? used_ : w.restoreUsed);
  const auto size = std::min<size_t>(16 * 1024, bytes - w.io);
  const auto beforeRows = w.io < rowBytes;
  const auto amount = std::min<size_t>(size, beforeRows ? rowBytes - w.io : bytes - w.io);
  auto* data = beforeRows ? rows_.get() + w.io : strings_.get() + w.io - rowBytes;
  auto f = Storage.open(writing ? w.temporary.data() : w.path.data(),
                        writing ? (O_WRONLY | O_CREAT | (w.io ? 0 : O_TRUNC)) : O_RDONLY);
  bool ok = bool(f);
  if (writing && !w.io) ok = ok && int64_t(f.write(w.header.data(), w.header.size())) == int64_t(w.header.size());
  ok = ok && f.seekSet(80 + w.io) &&
       (writing ? int64_t(f.write(data, amount)) == int64_t(amount) : f.read(data, amount) == int(amount));
  ok = f.close() && ok;
  if (ok) {
    w.dataHash = proof(w.dataHash, data, amount);
    w.io += amount;
  }
  if (!ok || w.io == bytes) {
    if (writing) {
      if (ok) {
        number(w.header.data() + 36, w.dataHash, 8);
        number(w.header.data() + 72, proof(14695981039346656037ull, w.header.data(), 72), 8);
        auto final = Storage.open(w.temporary.data(), O_WRONLY);
        ok = final && final.seekSet(0) &&
             int64_t(final.write(w.header.data(), w.header.size())) == int64_t(w.header.size()) && final.sync();
        ok = final.close() && ok;
        ok = ok && (!Storage.exists(w.path.data()) || Storage.remove(w.path.data())) &&
             Storage.rename(w.temporary.data(), w.path.data());
      }
      if (!ok) LOG_ERR("BSQI", "Disposable directory cache was not saved");
      w.phase = 5;
      published_ = true;
      LOG_INF("BSQI", "Ready books=%u textBytes=%u", unsigned(total()), unsigned(used_));
      return true;  // Prepared RAM remains usable after a failed optional cache write.
    }
    if (ok && w.dataHash == w.expectedHash && strings_[0] == 0) {
      used_ = w.restoreUsed;
      w.phase = 6;
      w.io = 0;
    } else {
      w.phase = 3;
      done_ = 0;
      used_ = 1;
      strings_[0] = 0;
      nativeRows_ = false;
      authorEntries_ = nativeBooks_ = 0;
      LOG_ERR("BSQI", "Disposable directory cache rejected; rebuilding");
    }
  }
  return true;
}
bool QueryDirectory::validateCache() {
  auto& w = *scratch_;
  bool ok = true;
  const auto end = std::min<uint32_t>(total(), w.io + 128);
  // Raw flags must be checked before typed bool access. Bound validation as
  // well as file reads so a warm restore cannot monopolize the UI loop.
  for (; ok && w.io < end; ++w.io) {
    const auto* flags = rows_.get() + size_t(w.io) * sizeof(Row) + 52;
    ok = flags[0] <= 8 && flags[1] <= unsigned(CatalogReading::Abandoned) && flags[2] <= 1 && flags[3] <= 1;
    if (!ok) break;
    const auto& v = row(w.io);
    const auto valid = [&](uint32_t at, size_t maximum) {
      return at < used_ && std::memchr(text(at), 0, std::min<size_t>(maximum, used_ - at));
    };
    ok = valid(v.title, 96) && valid(v.series, 96) && valid(v.seriesKey, 64) && valid(v.added, 40) && valid(v.last, 40);
    for (unsigned n = 0; ok && n < v.authorCount; ++n) ok = valid(v.authors[n], 96);
    nativeRows_ = nativeRows_ || v.hasLocalPath;
    authorEntries_ += v.authorCount;
  }
  if (!ok) {
    w.phase = 3;
    done_ = 0;
    used_ = 1;
    strings_[0] = 0;
    nativeRows_ = false;
    authorEntries_ = nativeBooks_ = 0;
    LOG_ERR("BSQI", "Disposable directory cache rejected; rebuilding");
  } else if (w.io == total()) {
    done_ = total();
    complete_ = true;
    restored_ = true;
    published_ = true;
    w.phase = 5;
    LOG_INF("BSQI", "Ready books=%u textBytes=%u", unsigned(total()), unsigned(used_));
  }
  return true;
}

void QueryDirectory::decode(uint32_t n, QueryRecord& out) const {
  const auto& v = row(n);
  // Counts bound all variable arrays. Avoid clearing 4 KiB of unused slots for
  // every predicate; only visible rows are later hydrated through checked I/O.
  out.book.clear();
  out.book.key = {provenance_, n};
  copyText(out.book.title, text(v.title));
  out.book.titleTruncated = v.truncated;
  out.authorCount = v.authorCount;
  out.seriesCount = v.series ? 1 : 0;
  out.tagCount = out.scopeCount = 0;
  for (unsigned i = 0; i < v.authorCount; ++i) copyText(out.authors[i], text(v.authors[i]));
  if (v.series) {
    copyText(out.series[0], text(v.series));
    copyText(out.seriesKeys[0], text(v.seriesKey));
    out.seriesPositionsKnown[0] = false;
    out.seriesPositions[0] = 0;
    out.seriesRanks[0] = 0;
  }
  copyText(out.added, text(v.added));
  copyText(out.last, text(v.last));
  out.status = status(v.reading);
  out.wantToRead = v.reading == CatalogReading::WantToRead;
  out.onDevice = v.hasLocalPath ? QueryTruth::Yes : QueryTruth::No;
  out.pagesKnown = out.ratingKnown = out.seriesPositionKnown = out.matchKnown = false;
  out.lengthPages = 0;
  out.rating = out.seriesPosition = out.match = 0;
}
QueryResult* QueryDirectory::plan(const QueryRequest& request, QueryRecord& decoded, void* context, Test test) {
  if (!test || failed_ || planDisabled_) return nullptr;
  if (!ready()) {
    if (!scratch_) return nullptr;
    scratch_->result.pending = true;
    return &scratch_->result;
  }
  auto& out = scratch_->result;
  out.clear();
  out.provenance = provenance_;
  out.requestId = request.requestId;
  const auto& previous = scratch_->selectionRequest;
  if (!nativeRows_ && scratch_->selectionReady && sameFilter(request.filter, previous.filter) &&
      request.kind == previous.kind && request.field == previous.field && request.utcDay == previous.utcDay &&
      request.scope == previous.scope && request.seriesKey == previous.seriesKey) {
    static_cast<QueryResultInfo&>(out) = scratch_->selectionInfo;
    out.requestId = request.requestId;
    return page(request, decoded, context, test, scratch_->selectionLength);
  }
  out.membershipComplete = !(request.seriesKey[0] || request.filter.group == QueryGroup::Series);
  const uint32_t count = total();
  auto* memo = groupMemo(request);
  if (!entries_) {
    // A book/group needs one entry; author facets can need each checked author
    // mention plus eight selected-but-absent values. Allocate this maximum once,
    // rather than reserving eight entries for every single-author book.
    entries_ = makeAlignedByteBufferNoThrow((size_t(std::max(count, authorEntries_)) + 8) * sizeof(Entry), Pool);
    if (!entries_) {
      LOG_ERR("BSQI", "Selection allocation failed; retaining bounded scanner");
      planDisabled_ = true;
      return nullptr;
    }
  }
  uint32_t length = 0;
  const bool facets = request.kind == QueryKind::Facets, groups = request.kind == QueryKind::Groups;
  scratch_->selectionRequest = request;
  if (memo && memo->ready) {
    std::memcpy(entries_.get(), memo->entries.get(), size_t(memo->length) * sizeof(Entry));
    static_cast<QueryResultInfo&>(out) = memo->info;
    out.requestId = request.requestId;
    scratch_->selectionInfo = memo->info;
    scratch_->selectionLength = memo->length;
    scratch_->selectionReady = true;
    LOG_INF("BSQI", "Plan reused groups=%u", unsigned(memo->length));
    return page(request, decoded, context, test, memo->length);
  }
  [[maybe_unused]] const auto began = queryClock();
  ++fullPlans_;
  length = gather(request, decoded, context, test);
  [[maybe_unused]] const auto gathered = queryClock();
  if (!test(context, QueryPlanValidity)) {
    scratch_->selectionReady = false;
    out.clear();
    out.requestId = request.requestId;
    out.provenance = provenance_;
    out.availability = Availability::Unsupported;
    return &out;
  }
  sortSelection(request, length);
  [[maybe_unused]] const auto sorted = queryClock();
  out.optionTotal = groups || facets ? length : 0;
  scratch_->selectionRequest = request;
  scratch_->selectionInfo = out;
  scratch_->selectionLength = length;
  scratch_->selectionReady = true;
  if (memo && length) {
    memo->entries = makeAlignedByteBufferNoThrow(size_t(length) * sizeof(Entry), Pool);
    if (memo->entries) {
      std::memcpy(memo->entries.get(), entries_.get(), size_t(length) * sizeof(Entry));
      memo->info = out;
      memo->length = length;
      memo->ready = true;
    }
  }
  auto* result = page(request, decoded, context, test, length);
  LOG_INF("BSQI", "Plan gatherMs=%u sortMs=%u pageMs=%u", unsigned(gathered - began), unsigned(sorted - gathered),
          unsigned(queryClock() - sorted));
  return result;
}
QueryDirectory::GroupMemo* QueryDirectory::groupMemo(const QueryRequest& request) {
  const auto group = request.filter.group;
  if (request.kind != QueryKind::Groups || (group != QueryGroup::Author && group != QueryGroup::Series) ||
      request.scope[0] || request.seriesKey[0])
    return nullptr;
  // Field checks, not a default QueryFilter: that is kilobytes of stack.
  const auto& f = request.filter;
  if (f.authors.count || f.series.count || f.tags.count || f.text[0] || f.pages.hasMin || f.pages.hasMax ||
      f.rating.hasMin || f.rating.hasMax || f.added.min[0] || f.added.max[0] || f.show != QueryShow::All ||
      f.where != QueryWhere::Anywhere || f.wantToRead || f.withoutSeries || f.withoutAuthor)
    return nullptr;
  auto& memo = groupMemos_[group == QueryGroup::Series];
  if (memo.ready && (memo.sort != f.sort || memo.descending != f.descending)) {
    memo.entries = {};
    memo.ready = false;
  }
  memo.sort = f.sort;
  memo.descending = f.descending;
  return &memo;
}
uint32_t QueryDirectory::gather(const QueryRequest& request, QueryRecord& decoded, void* context, Test test) {
  auto& out = scratch_->result;
  auto* entries = reinterpret_cast<Entry*>(entries_.get());
  const auto count = total();
  uint32_t length = 0;
  const bool facets = request.kind == QueryKind::Facets, groups = request.kind == QueryKind::Groups;
  const bool series = request.filter.group == QueryGroup::Series;
  for (uint32_t n = 0; n < count; ++n) {
    decode(n, decoded);
    const bool matched = test(context, 0);
    if (matched) {
      ++out.matchedBooks;
      ++out.statuses[unsigned(decoded.status)];
      ++out.deviceCounts[unsigned(decoded.onDevice)];
    }
    if (facets) {
      if (request.field == QueryFacet::Author || request.field == QueryFacet::Series ||
          request.field == QueryFacet::Tags) {
        const bool included = test(context, 1);
        const auto& v = row(n);
        const unsigned labels = request.field == QueryFacet::Author   ? v.authorCount
                                : request.field == QueryFacet::Series ? unsigned(bool(v.series))
                                                                      : 0;
        for (unsigned i = 0; i < labels; ++i) {
          const auto offset = request.field == QueryFacet::Author ? v.authors[i] : v.series;
          bool duplicate = false;
          for (unsigned j = 0; j < i; ++j)
            if (!compareText(text(offset), text(v.authors[j]))) duplicate = true;
          if (!duplicate) entries[length++] = {n, offset, 0, unsigned(included)};
        }
      } else if (test(context, 1)) {
        const unsigned options = request.field == QueryFacet::Show ? 5 : request.field == QueryFacet::Where ? 3 : 4;
        for (unsigned option = 0; option < options; ++option)
          if (test(context, uint8_t(2 + option))) ++out.entries[option].books;
      }
      continue;
    }
    if (!matched || request.kind == QueryKind::Counts) continue;
    const auto& v = row(n);
    if (groups && series && !v.series) continue;
    entries[length++] = {n,
                         groups ? (series          ? v.series
                                   : v.authorCount ? v.authors[0]
                                                   : 0)
                                : 0,
                         groups && series ? v.seriesKey : 0,
                         1,
                         0,
                         groups && (series ? !v.series : !v.authorCount)};
  }
  return length;
}
const char* QueryDirectory::sortText(const Row& v) const {
  switch (sortMode_) {
    case QuerySort::Title:
      return text(v.title);
    case QuerySort::Author:
      return text(v.authorCount ? v.authors[0] : 0);
    case QuerySort::Added:
      return text(v.added);
    case QuerySort::Last:
      return text(v.last);
    default:
      return "";
  }
}
void QueryDirectory::prepareSortPrefixes(uint32_t length) {
  auto* entries = reinterpret_cast<Entry*>(entries_.get());
  const auto fold = [](unsigned char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; };
  // Timestamps share their leading year/month. Remove only a prefix proven
  // identical across all present values, so the cached bytes
  // distinguish dates instead of repeatedly rereading PSRAM during sorting.
  const char* first = nullptr;
  uint8_t common = 0;
  for (uint32_t n = 0; n < length; ++n) {
    const auto* value = sortText(row(entries[n].ordinal));
    if (!*value) continue;
    if (!first) {
      first = value;
      common = uint8_t(std::min<size_t>(255, std::strlen(value)));
    } else {
      uint8_t i = 0;
      while (i < common && value[i] && fold(first[i]) == fold(value[i])) ++i;
      common = i;
    }
    if (!common) break;
  }
  sortPrefixSkip_ = unsigned(common) + 12;
  for (uint32_t n = 0; n < length; ++n) {
    auto& entry = entries[n];
    const auto* value = sortText(row(entry.ordinal));
    entry.option = bool(*value);  // Presence is independent of the omitted prefix.
    if (entry.option) value += common;
    // Book selections do not use group counts. Reuse that word rather than
    // growing every entry or allocating another PSRAM key array.
    entry.label = entry.key = entry.books = 0;
    bool ended = false;
    for (unsigned i = 0; i < 12; ++i) {
      unsigned char c = ended ? 0 : static_cast<unsigned char>(value[i]);
      ended = ended || !c;
      c = fold(c);
      auto& word = i < 4 ? entry.label : i < 8 ? entry.key : entry.books;
      word = (word << 8) | c;
    }
  }
}
struct QueryDirectory::Order {
  const QueryDirectory& directory;
  bool operator()(const Entry& a, const Entry& b) const { return directory.before(a, b); }
};
const char* QueryDirectory::selectionLabel(const Entry& e) const {
  const auto& request = scratch_->selectionRequest;
  const auto& selections = sortField_ == QueryFacet::Author   ? request.filter.authors
                           : sortField_ == QueryFacet::Series ? request.filter.series
                                                              : request.filter.tags;
  if (sortKind_ == QueryKind::Facets && e.ordinal == UINT32_MAX) return selections.values[e.label].data();
  return e.missing ? (sortGroup_ == QueryGroup::Series ? "No series" : "Unknown author") : text(e.label);
}
bool QueryDirectory::before(const Entry& a, const Entry& b) const {
  const bool facets = sortKind_ == QueryKind::Facets, groups = sortKind_ == QueryKind::Groups;
  const bool series = sortGroup_ == QueryGroup::Series;
  if (sortPresence_) {
    if (bool(a.books) != bool(b.books)) return bool(a.books);
    return sortField_ <= QueryFacet::Tags ? compareText(selectionLabel(a), selectionLabel(b)) < 0 : a.option < b.option;
  }
  if (groups || facets) {
    if (sortGroupPrefix_ && a.books != b.books) return a.books < b.books;
    const int c = compareText(selectionLabel(a), selectionLabel(b));
    if (c) return c < 0;
    if (groups) {
      const int raw = std::strcmp(series ? text(a.key) : selectionLabel(a), series ? text(b.key) : selectionLabel(b));
      if (raw) return raw < 0;
    }
    if (facets && (a.ordinal == UINT32_MAX || b.ordinal == UINT32_MAX)) {
      if (a.ordinal != b.ordinal) return a.ordinal == UINT32_MAX;
      return a.label < b.label;
    }
    return a.ordinal < b.ordinal;
  }
  const bool optional = sortMode_ == QuerySort::Author || sortMode_ == QuerySort::Added || sortMode_ == QuerySort::Last;
  const auto prefixOrder = [&]() {
    if (optional && bool(a.option) != bool(b.option)) return a.option ? -2 : 2;
    if (a.label != b.label) return a.label < b.label ? -1 : 1;
    if (a.key != b.key) return a.key < b.key ? -1 : 1;
    if (a.books != b.books) return a.books < b.books ? -1 : 1;
    return 0;
  };
  if (sortGroup_ == QueryGroup::None) {
    const int prefix = prefixOrder();
    if (prefix == 2 || prefix == -2) return prefix < 0;
    if (prefix) return sortDescending_ ? prefix > 0 : prefix < 0;
  }
  const auto& av = row(a.ordinal);
  const auto& bv = row(b.ordinal);
  const auto groupLabel = [&](const Row& v) {
    return sortGroup_ == QueryGroup::Author ? (v.authorCount ? text(v.authors[0]) : "Unknown author")
                                            : (v.series ? text(v.series) : "No series");
  };
  if (sortGroup_ != QueryGroup::None) {
    const int c = compareText(groupLabel(av), groupLabel(bv));
    if (c) return c < 0;
  }
  if (sortGroup_ != QueryGroup::None) {
    const int prefix = prefixOrder();
    if (prefix == 2 || prefix == -2) return prefix < 0;
    if (prefix) return sortDescending_ ? prefix > 0 : prefix < 0;
  }
  const auto* x = sortText(av);
  const auto* y = sortText(bv);
  if (optional && bool(*x) != bool(*y)) return bool(*x);
  // Equal cached prefixes already prove these bytes equal. If the last cached
  // byte is NUL, both strings ended there; otherwise compare only their tails.
  const int c = !(a.books & 0xff) ? 0 : compareText(x + sortPrefixSkip_, y + sortPrefixSkip_);
  if (c) return sortDescending_ ? c > 0 : c < 0;
  return sortMode_ == QuerySort::Order && sortDescending_ ? a.ordinal > b.ordinal : a.ordinal < b.ordinal;
}
void QueryDirectory::sortSelection(const QueryRequest& request, uint32_t& length) {
  sortKind_ = request.kind;
  sortField_ = request.field;
  sortMode_ = request.filter.sort;
  sortGroup_ = request.filter.group;
  sortDescending_ = request.filter.descending;
  auto& out = scratch_->result;
  auto* entries = reinterpret_cast<Entry*>(entries_.get());
  const bool facets = sortKind_ == QueryKind::Facets, groups = sortKind_ == QueryKind::Groups;
  const bool series = sortGroup_ == QueryGroup::Series;
  const auto& selections = sortField_ == QueryFacet::Author   ? request.filter.authors
                           : sortField_ == QueryFacet::Series ? request.filter.series
                                                              : request.filter.tags;
  sortPresence_ = false;
  if (!groups && !facets) prepareSortPrefixes(length);
  if (facets && sortField_ > QueryFacet::Tags) {
    length = sortField_ == QueryFacet::Show ? 5 : sortField_ == QueryFacet::Where ? 3 : 4;
    for (unsigned i = 0; i < length; ++i) entries[i] = {0, 0, 0, out.entries[i].books, uint8_t(i)};
  } else {
    if (facets)
      for (unsigned i = 0; i < selections.count; ++i) entries[length++] = {UINT32_MAX, i, 0, 0};
    // The comparator is one pointer, not a chain of captured sort closures.
    // std::sort may copy it onto recursive frames on constrained workers.
    // Catalog timestamps often tie or already follow the requested order.
    // Keep their stable ordinal ties without repeating an O(N log N) sort.
    if (!groups && !facets && sortMode_ == QuerySort::Order && sortGroup_ == QueryGroup::None) {
      if (sortDescending_) std::reverse(entries, entries + length);
    } else {
      // A first group list sorts every book by its label in PSRAM. Order most
      // pairs by a folded four-byte prefix held in the not-yet-counted books
      // word (each gathered group entry counts one book), so a cold Authors
      // open does not wait on 10k full-text comparisons.
      sortGroupPrefix_ = groups;
      for (uint32_t i = 0; sortGroupPrefix_ && i < length; ++i)
        entries[i].books = groupPrefix(selectionLabel(entries[i]));
      if (!std::is_sorted(entries, entries + length, Order{*this})) std::sort(entries, entries + length, Order{*this});
      for (uint32_t i = 0; sortGroupPrefix_ && i < length; ++i) entries[i].books = 1;
      sortGroupPrefix_ = false;
    }
    if (groups || facets) {
      uint32_t unique = 0;
      for (uint32_t i = 0; i < length; ++i) {
        const bool same =
            unique && !compareText(selectionLabel(entries[unique - 1]), selectionLabel(entries[i])) &&
            (!groups || !std::strcmp(series ? text(entries[unique - 1].key) : selectionLabel(entries[unique - 1]),
                                     series ? text(entries[i].key) : selectionLabel(entries[i])));
        if (same)
          entries[unique - 1].books += entries[i].books;
        else
          entries[unique++] = entries[i];
      }
      length = unique;
    }
  }
  if (facets) {
    sortPresence_ = true;
    std::sort(entries, entries + length, Order{*this});
  }
}

QueryResult* QueryDirectory::page(const QueryRequest& request, QueryRecord& decoded, void* context, Test test,
                                  uint32_t length) {
  auto& out = scratch_->result;
  auto* entries = reinterpret_cast<Entry*>(entries_.get());
  const bool facets = request.kind == QueryKind::Facets, groups = request.kind == QueryKind::Groups;
  const bool series = request.filter.group == QueryGroup::Series;
  const auto& selections = request.field == QueryFacet::Author   ? request.filter.authors
                           : request.field == QueryFacet::Series ? request.filter.series
                                                                 : request.filter.tags;
  const auto label = [&](const Entry& e) {
    if (facets && e.ordinal == UINT32_MAX) return selections.values[e.label].data();
    return e.missing ? (series ? "No series" : "Unknown author") : text(e.label);
  };
  for (uint32_t i = request.offset; i < length && out.count < request.limit; ++i) {
    const auto& e = entries[i];
    auto& target = out.entries[out.count++];
    if (!facets) {
      decode(e.ordinal, decoded);
      target.book = decoded.book;
      target.onDevice = decoded.onDevice;
      target.status = decoded.status;
      target.wantToRead = decoded.wantToRead;
    }
    if (groups || facets) {
      copyText(target.label, label(e));
      copyText(target.groupKey, text(e.key));
      target.books = e.books;
      target.missing = e.missing;
      target.option = e.option;
      if (facets) {
        target.selected = request.field > QueryFacet::Tags ? test(context, uint8_t(64 + e.option)) : false;
        if (request.field <= QueryFacet::Tags)
          for (unsigned n = 0; n < selections.count; ++n)
            if (!compareText(target.label.data(), selections.values[n].data())) target.selected = true;
      }
    } else {
      const auto& value = row(e.ordinal);
      if (request.filter.group == QueryGroup::Author)
        copyText(target.label, value.authorCount ? text(value.authors[0]) : "Unknown author");
      else if (request.filter.group == QueryGroup::Series)
        copyText(target.label, value.series ? text(value.series) : "No series");
      else if (value.authorCount)
        copyText(target.label, text(value.authors[0]));
      if (request.filter.sort == QuerySort::Series) target.groupKey = request.seriesKey;
    }
  }
  out.hasMore = request.offset < length && out.count < length - request.offset;
  out.availability = Availability::Ready;
  out.bytes = sizeof(QueryResult);
  return &out;
}
}  // namespace booksync

#endif
