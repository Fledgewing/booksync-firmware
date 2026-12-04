// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>

#include "booksync/storage/FilePublish.h"
namespace booksync::server {
struct HttpLogin;
// Private credential fingerprint only; never stores/logs credential strings.
// A restored process owner/epoch cannot clear rejection of identical credentials.
class AuthRejection {
 public:
  bool load(const HttpLogin&, bool& blocked);
  bool reject();

 private:
  std::array<std::array<char, 128>, 3> paths_{};
  std::array<char, 40> bytes_{}, validation_{};
  std::array<uint8_t, 32> credential_{};
  bool loaded_ = false, blocked_ = false;
  storage::PublishPaths paths() const { return {paths_[0].data(), paths_[1].data(), paths_[2].data()}; }
  static bool validate(FsFile&, void*);
};
}  // namespace booksync::server
