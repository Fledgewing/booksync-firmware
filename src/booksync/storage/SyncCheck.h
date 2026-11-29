// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "FilePublish.h"
#include "Identity.h"
namespace booksync::storage {
// Optional saved successful check, independent of individual phase ACKs. A
// stable full scope owns it; process delivery epochs are never persisted.
class SyncCheck final {
 public:
  SyncCheck(PublishPaths paths, ScopeView scope) : paths_(paths), scope_(scope) {}
  bool load(uint64_t& utc);
  bool save(uint64_t utc);

 private:
  PublishPaths paths_;
  ScopeView scope_;
  std::array<char, 280> bytes_{};
  uint64_t utc_ = 0;
  static bool validate(FsFile&, void*);
};
}  // namespace booksync::storage
