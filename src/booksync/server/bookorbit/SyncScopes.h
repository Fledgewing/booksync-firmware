// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/storage/FilePublish.h"
#include "booksync/storage/Identity.h"
namespace booksync::server {
struct SyncScope {
  std::array<char, 35> server{}, account{};
  storage::ScopeView scopeTokens() const { return {server.data(), account.data()}; }
};
// One immutable authority per retained connector. The 256-bit input is only a
// routing/integrity lookup, never identity. Both namespace UUIDs are independent
// entropy and survive reconnect, restart and secret rotation. No URL/user/secret
// is stored. Damaged/unknown records cannot silently issue replacement identity.
class SyncScopes final {
 public:
  using Entropy = bool (*)(uint8_t*, size_t, void*);
  explicit SyncScopes(storage::PublishPaths paths) : paths_(paths) {}
  bool select(const std::array<uint8_t, 32>& lookup, Entropy, void*, SyncScope&);

 private:
  storage::PublishPaths paths_;
  std::array<uint8_t, 32> lookup_{};
  std::array<char, 76> bytes_{};
  bool load(SyncScope&);
  static bool validate(FsFile&, void*);
};
}  // namespace booksync::server
