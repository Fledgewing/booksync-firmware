// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "IdentityClaim.h"
#include "booksync/storage/FilePublish.h"

namespace booksync::reader {
struct IdentityArchiveKey {
  storage::ScopeView scope;
  storage::SourceIdentity source;
  IdentityKind kind = IdentityKind::Highlight;
  std::array<uint8_t, 16> nativeId{};
};
enum class IdentityArchiveLoad : uint8_t { Missing, Ready, Conflict, Unreadable };
// Worker archive of NEW bound BUI1 producer evidence after the reader journal
// drains. No identity issuance, legacy import, native-file mutation or network.
// Caller proves the raw claim came from a validated native journal generation.
// Paths are routing only; every read compares the full scope/source/kind/UUID.
// Key views outlive the object; returned views expire at its next operation.
class IdentityArchive final {
 public:
  using Admission = bool (*)(void*);
  IdentityArchive(storage::PublishPaths paths, IdentityArchiveKey key, Admission admission, void* context)
      : paths_(paths), key_(key), admission_(admission), context_(context) {}
  IdentityArchive(const IdentityArchive&) = delete;
  IdentityArchive& operator=(const IdentityArchive&) = delete;
  IdentityArchiveLoad load(IdentityClaim&);
  // Exact duplicate is harmless. Another native-open claim cannot silently
  // reuse this UUID. Backup-only recovery needs the exact retained input.
  // Keep producer authority validation visible in optimized image evidence.
  __attribute__((noinline)) bool put(std::string_view encodedClaim);

 private:
  storage::PublishPaths paths_;
  IdentityArchiveKey key_;
  Admission admission_;
  void* context_;
  std::array<char, IdentityClaimCodec::MaxBytes> frame_{};
  IdentityClaim decoded_{};
  std::string_view expected_;
  bool conflict_ = false;
  bool storageAdmitted() const;
  bool disjoint(std::string_view) const;
  bool validKey() const;
  bool matches(const IdentityClaim&) const;
  bool validate(FsFile&);
  static bool validator(FsFile&, void*);
};
static_assert(sizeof(IdentityArchive) <= 1024);
}  // namespace booksync::reader
