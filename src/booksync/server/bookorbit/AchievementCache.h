// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <string_view>

#include "booksync/services/AchievementSummary.h"
#include "booksync/storage/FilePublish.h"
namespace booksync::server {
// Serialized adapter worker only. Hashes locate a bucket; the whole saved
// origin/account pair must match before a normalized snapshot can be adopted.
class AchievementCache {
 public:
  AchievementCache(std::string_view origin, std::string_view account);
  AchievementAvailability load(AchievementSummary&);
  bool publish(const AchievementSummary&);
  const char* currentPath() const { return paths_[0].data(); }

 private:
  static constexpr size_t Bytes = 1380;
  std::string_view origin_, account_;
  std::array<std::array<char, 96>, 3> paths_{};
  std::array<uint8_t, Bytes> bytes_{};
  AchievementSummary value_{};
  bool validScope_ = false;
  storage::PublishPaths paths() const { return {paths_[0].data(), paths_[1].data(), paths_[2].data()}; }
  static bool validate(FsFile&, void*);
  bool validBytes();
  bool unpack();
  void pack(const AchievementSummary&);
};
static_assert(sizeof(AchievementCache) <= 3 * 1024);
}  // namespace booksync::server
