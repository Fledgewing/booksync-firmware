// SPDX-License-Identifier: GPL-3.0-or-later
#include "AchievementCache.h"

#include <Logging.h>

#include <cmath>
#include <cstdio>
#include <cstring>
namespace booksync::server {
namespace {
uint32_t sum(const uint8_t* bytes, size_t size) {
  uint32_t result = 2166136261u;
  while (size--) result = (result ^ *bytes++) * 16777619u;
  return result;
}
void put(uint8_t* bytes, uint64_t n, size_t count) {
  for (size_t i = 0; i < count; ++i) bytes[i] = uint8_t(n >> (i * 8));
}
uint64_t get(const uint8_t* bytes, size_t count) {
  uint64_t n = 0;
  for (size_t i = 0; i < count; ++i) n |= uint64_t(bytes[i]) << (i * 8);
  return n;
}
bool scope(std::string_view s, size_t limit) { return !s.empty() && s.size() <= limit && s.find('\0') == s.npos; }
bool same(const uint8_t* data, size_t capacity, std::string_view expected) {
  if (std::memcmp(data, expected.data(), expected.size())) return false;
  for (size_t i = expected.size(); i < capacity; ++i)
    if (data[i]) return false;
  return true;
}
bool valid(const AchievementSummary& v) {
  return v.availability <= AchievementAvailability::Oversize && v.earned <= v.total && v.total <= 1000000000000ULL &&
         (!v.snapshotAt || (v.snapshotAt >= 946684800 && v.snapshotAt <= 253402214400ULL)) && !v.latest.back() &&
         !v.next.back() && !v.unit.back() && !v.awardedAt.back() &&
         (!v.progressKnown || (std::isfinite(v.progress) && std::isfinite(v.threshold) && v.threshold > 0 &&
                               v.threshold <= 1e12 && v.progress >= 0 && v.progress <= v.threshold));
}
}  // namespace
AchievementCache::AchievementCache(std::string_view origin, std::string_view account)
    : origin_(origin), account_(account) {
  validScope_ = scope(origin, 512) && scope(account, 100);
  if (!validScope_) return;
  uint64_t hash = 14695981039346656037ULL;
  auto add = [&](std::string_view s) {
    for (uint8_t c : s) hash = (hash ^ c) * 1099511628211ULL;
    hash = (hash ^ 0) * 1099511628211ULL;
  };
  add(origin);
  add(account);
  const char* suffix[] = {"", ".tmp", ".bak"};
  for (unsigned i = 0; i < 3; ++i)
    std::snprintf(paths_[i].data(), paths_[i].size(), "/.booksync/awards-%016llx%s", (unsigned long long)hash,
                  suffix[i]);
}
void AchievementCache::pack(const AchievementSummary& value) {
  bytes_.fill(0);
  std::memcpy(bytes_.data(), "BSA1", 4);
  std::memcpy(bytes_.data() + 4, origin_.data(), origin_.size());
  std::memcpy(bytes_.data() + 517, account_.data(), account_.size());
  size_t at = 618;
  auto number = [&](uint64_t n) {
    put(bytes_.data() + at, n, 8);
    at += 8;
  };
  number(value.earned);
  number(value.total);
  number(value.snapshotAt);
  uint64_t bits = 0;
  static_assert(sizeof(bits) == sizeof(double));
  std::memcpy(&bits, &value.progress, 8);
  number(bits);
  std::memcpy(&bits, &value.threshold, 8);
  number(bits);
  auto text = [&](const auto& s) {
    std::memcpy(bytes_.data() + at, s.data(), s.size());
    at += s.size();
  };
  text(value.latest);
  text(value.next);
  text(value.unit);
  text(value.awardedAt);
  bytes_[at++] = uint8_t(value.availability);
  bytes_[at++] = value.progressKnown;
  put(bytes_.data() + Bytes - 4, sum(bytes_.data(), Bytes - 4), 4);
}
bool AchievementCache::unpack() {
  value_ = {};
  size_t at = 618;
  auto number = [&]() {
    const auto n = get(bytes_.data() + at, 8);
    at += 8;
    return n;
  };
  value_.earned = number();
  value_.total = number();
  value_.snapshotAt = number();
  auto bits = number();
  std::memcpy(&value_.progress, &bits, 8);
  bits = number();
  std::memcpy(&value_.threshold, &bits, 8);
  auto text = [&](auto& s) {
    std::memcpy(s.data(), bytes_.data() + at, s.size());
    at += s.size();
  };
  text(value_.latest);
  text(value_.next);
  text(value_.unit);
  text(value_.awardedAt);
  value_.availability = AchievementAvailability(bytes_[at++]);
  if (bytes_[at] > 1) return false;
  value_.progressKnown = bytes_[at] != 0;
  return valid(value_);
}
bool AchievementCache::validBytes() {
  return validScope_ && !std::memcmp(bytes_.data(), "BSA1", 4) &&
         get(bytes_.data() + Bytes - 4, 4) == sum(bytes_.data(), Bytes - 4) && same(bytes_.data() + 4, 513, origin_) &&
         same(bytes_.data() + 517, 101, account_) && unpack();
}
bool AchievementCache::validate(FsFile& file, void* context) {
  auto& self = *static_cast<AchievementCache*>(context);
#if SIZE_MAX < UINT64_MAX
  const auto size = file.fileSize64();
#else
  const auto size = file.fileSize();
#endif
  return size == Bytes && file.read(self.bytes_.data(), Bytes) == static_cast<int>(Bytes) && self.validBytes();
}
AchievementAvailability AchievementCache::load(AchievementSummary& out) {
  out = {};
  if (!validScope_) return out.availability = AchievementAvailability::Unavailable;
  const auto chosen = storage::FilePublish::select(paths(), validate, this);
  if (chosen == storage::PublishedFile::Missing) return out.availability;
  if (chosen == storage::PublishedFile::Unreadable) {
    LOG_ERR("BSAW", "Saved account awards rejected");
    return out.availability = AchievementAvailability::Unavailable;
  }
  // select validates multiple candidates; reopen the chosen one, not whichever
  // validator callback happened to run last. No second handle remains open.
  auto file = Storage.open(chosen == storage::PublishedFile::Current ? paths_[0].data() : paths_[2].data(), O_RDONLY);
  if (!file) {
    LOG_ERR("BSAW", "Cannot open saved account awards");
    return out.availability = AchievementAvailability::Unavailable;
  }
  const bool accepted = validate(file, this);
  file.close();
  if (!accepted) {
    LOG_ERR("BSAW", "Saved account awards changed during load");
    return out.availability = AchievementAvailability::Unavailable;
  }
  out = value_;
  return out.availability;
}
bool AchievementCache::publish(const AchievementSummary& value) {
  if (!validScope_ || !valid(value)) {
    LOG_ERR("BSAW", "Cannot publish invalid account awards");
    return false;
  }
  if (!Storage.ensureDirectoryExists("/.booksync")) {
    LOG_ERR("BSAW", "Cannot prepare saved account awards");
    return false;
  }
  // A bucket is never authority to erase a different or unreadable account.
  // Recovery can read a valid backup, but publication must not overwrite an
  // existing current file unless its complete scoped record validates.
  if (Storage.exists(paths_[0].data()) && !storage::FilePublish::validateCurrent(paths(), validate, this)) {
    LOG_ERR("BSAW", "Account award bucket is not owned");
    return false;
  }
  const auto previous = storage::FilePublish::select(paths(), validate, this);
  if (previous == storage::PublishedFile::Unreadable ||
      (previous == storage::PublishedFile::Missing &&
       (Storage.exists(paths_[1].data()) || Storage.exists(paths_[2].data())))) {
    LOG_ERR("BSAW", "Account award recovery remains uncertain");
    return false;
  }
  storage::FilePublish writer(paths(), validate, this);
  if (!writer.begin(Bytes)) return false;
  pack(value);
  return writer.write(bytes_.data(), Bytes) && writer.finish();
}
}  // namespace booksync::server
