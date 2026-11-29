// SPDX-License-Identifier: GPL-3.0-or-later
#include "NativeArchive.h"

#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
namespace booksync::storage {
namespace {
constexpr size_t Header = 24;
uint64_t get(const uint8_t* p, size_t n) {
  uint64_t value = 0;
  for (size_t i = 0; i < n; ++i) value |= uint64_t(p[i]) << (8 * i);
  return value;
}
void put(uint8_t* p, uint64_t value, size_t n) {
  for (size_t i = 0; i < n; ++i) p[i] = uint8_t(value >> (8 * i));
}
uint32_t checksum(uint32_t hash, const void* data, size_t n) {
  const auto* bytes = static_cast<const uint8_t*>(data);
  for (size_t i = 0; i < n; ++i) hash = (hash ^ bytes[i]) * 16777619u;
  return hash;
}
JournalResult failure(JournalResult result) {
  LOG_ERR("BSNA", "Native archive unavailable: %u", unsigned(result));
  return result;
}
}  // namespace
bool NativeArchive::validate(FsFile& file, void*) {
  uint8_t h[Header];
  if (file.read(h, sizeof(h)) != sizeof(h) || std::memcmp(h, "BNA1\1\0\0\0", 8) || get(h + 20, 4)) return false;
  const auto count = get(h + 8, 4), highest = get(h + 12, 8);
  if (count > MaxGenerations || file.fileSize() != Header + count * 8 + 4 || bool(count) != bool(highest)) return false;
  uint32_t hash = checksum(2166136261u, h, sizeof(h));
  uint64_t previous = 0;
  uint8_t block[128];
  for (uint64_t left = count * 8; left;) {
    const auto n = std::min<uint64_t>(left, sizeof(block));
    if (file.read(block, n) != static_cast<int>(n)) return false;
    hash = checksum(hash, block, n);
    for (size_t i = 0; i < n; i += 8) {
      const auto id = get(block + i, 8);
      if (id <= previous) return false;
      previous = id;
    }
    left -= n;
  }
  return previous == highest && file.read(block, 4) == 4 && get(block, 4) == hash;
}
JournalResult NativeArchive::recover() {
  ready_ = false;
  selected_ = nullptr;
  count_ = 0;
  last_ = 0;
  if (!FilePublish::pathsValid(manifest_) || !stem_ || !*stem_ || std::strlen(stem_) > 80)
    return failure(JournalResult::Invalid);
  for (const char* path : {manifest_.current, manifest_.backup}) {
    if (!Storage.exists(path)) continue;
    auto file = Storage.open(path, O_RDONLY);
    uint8_t header[8]{};
    const int n = file ? file.read(header, sizeof(header)) : -1;
    const bool closed = file.close();
    if (n < 0 || !closed) return failure(JournalResult::IoError);
    if (n == sizeof(header) && !std::memcmp(header, "BNA1", 4) && get(header + 4, 4) != 1)
      return failure(JournalResult::RecoveryRequired);
  }
  const auto selected = FilePublish::select(manifest_, validate);
  if (selected == PublishedFile::Unreadable ||
      (Storage.exists(manifest_.current) && selected != PublishedFile::Current))
    return failure(JournalResult::RecoveryRequired);
  if (selected != PublishedFile::Missing) {
    selected_ = selected == PublishedFile::Current ? manifest_.current : manifest_.backup;
    auto file = Storage.open(selected_, O_RDONLY);
    uint8_t h[Header]{};
    const bool read = file && file.read(h, sizeof(h)) == sizeof(h);
    const bool closed = file.close();
    if (!read || !closed) return failure(JournalResult::IoError);
    count_ = uint32_t(get(h + 8, 4));
    last_ = get(h + 12, 8);
  }
  ready_ = true;
  return JournalResult::Ok;
}
bool NativeArchive::names(uint64_t high, PublishPaths& out) {
  const int n = std::snprintf(names_[0].data(), names_[0].size(), "%s%020llu.journal", stem_,
                              static_cast<unsigned long long>(high));
  if (n <= 0 || size_t(n) + 4 >= names_[0].size()) return false;
  for (size_t i = 1; i < 3; ++i)
    std::snprintf(names_[i].data(), names_[i].size(), "%s%s", names_[0].data(), i == 1 ? ".tmp" : ".bak");
  out = {names_[0].data(), names_[1].data(), names_[2].data()};
  return true;
}
JournalResult NativeArchive::paths(uint32_t ordinal, PublishPaths& out) {
  if (!ready_ || ordinal >= count_ || !selected_) return JournalResult::NotFound;
  auto file = Storage.open(selected_, O_RDONLY);
  uint8_t id[8];
  const bool read = file && file.seekSet(Header + uint64_t(ordinal) * 8) && file.read(id, 8) == 8;
  const bool closed = file.close();
  if (!read || !closed || !names(get(id, 8), out)) return failure(JournalResult::IoError);
  return JournalResult::Ok;
}
bool NativeArchive::append(uint64_t high, char* scratch) {
  if (!ready_ || count_ >= MaxGenerations || high <= last_) return false;
  ready_ = false;
  FilePublish writer(manifest_, validate);
  if (!writer.begin(Header + (uint64_t(count_) + 1) * 8 + 4)) return false;
  uint8_t h[Header]{};
  std::memcpy(h, "BNA1\1", 5);
  put(h + 8, count_ + 1, 4);
  put(h + 12, high, 8);
  uint32_t hash = checksum(2166136261u, h, sizeof(h));
  bool ok = writer.write(h, sizeof(h));
  FsFile source;
  if (count_) {
    source = Storage.open(selected_, O_RDONLY);
    ok = ok && source && source.seekSet(Header);
  }
  for (uint64_t left = uint64_t(count_) * 8; ok && left;) {
    const auto n = std::min<uint64_t>(left, 128);
    ok = source.read(scratch, n) == static_cast<int>(n) && writer.write(scratch, n);
    hash = checksum(hash, scratch, n);
    left -= n;
  }
  const bool closed = !source || source.close();
  uint8_t tail[8];
  put(tail, high, 8);
  hash = checksum(hash, tail, 8);
  ok = ok && writer.write(tail, 8);
  put(tail, hash, 4);
  if (!ok || !closed || !writer.write(tail, 4) || (!writer.finish() && !writer.confirm())) return false;
  return recover() == JournalResult::Ok;
}
JournalResult NativeArchive::preserve(LifecycleJournal& producer, char* scratch, size_t capacity) {
  const auto recovered = recover();
  if (recovered != JournalResult::Ok) return recovered;
  if (producer.verify() != JournalResult::Ok || producer.sequence() < last_)
    return failure(JournalResult::RecoveryRequired);
  if (!producer.pending()) return JournalResult::Ok;
  const auto high = producer.sequence();
  if (high > last_ && count_ == MaxGenerations) return failure(JournalResult::Capacity);
  PublishPaths snapshot{};
  if (!names(high, snapshot)) return failure(JournalResult::Invalid);
  const auto copied = producer.copyNativeSnapshot(snapshot, scratch, capacity);
  if (copied != JournalResult::Ok) return copied;
  if (high > last_ && !append(high, scratch)) return failure(JournalResult::IoError);
  // append/recover does not change names_; the exact snapshot is confirmed again
  // by retirement. A cut leaves the producer or this indexed immutable copy.
  return producer.retireNativeSnapshot(snapshot, scratch, capacity);
}
bool NativeRecords::select() {
  PublishPaths paths{"/.booksync/reader.journal", "/.booksync/reader.journal.tmp", "/.booksync/reader.journal.bak"};
  if (generation_ < archive_.count()) {
    if (archive_.paths(generation_, paths) != JournalResult::Ok ||
        (!Storage.exists(paths.current) && !Storage.exists(paths.backup)))
      return false;
  }
  journal_ = LifecycleJournal(paths);
  return journal_.recover() == JournalResult::Ok;
}
bool NativeRecords::start() {
  generation_ = 0;
  after_ = 0;
  return archive_.recover() == JournalResult::Ok && select();
}
JournalResult NativeRecords::next(JournalEntry& entry, char* scratch, size_t capacity) {
  uint64_t id = 0;
  auto result = journal_.next("native", "local-unbound", after_, id);
  while (result == JournalResult::NotFound && generation_ < archive_.count()) {
    ++generation_;
    if (!select()) return JournalResult::RecoveryRequired;
    result = journal_.next("native", "local-unbound", after_, id);
  }
  if (result != JournalResult::Ok) return result;
  after_ = id;
  return journal_.read(id, entry, scratch, capacity);
}
}  // namespace booksync::storage
