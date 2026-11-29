// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/storage/Identity.h"

namespace booksync::reader {
enum class IdentityKind : uint8_t { Highlight, Bookmark };
struct IdentityClaim {
  uint64_t nativeOpen = 0;
  storage::ScopeView scope;
  storage::SourceIdentity source;
  std::array<uint8_t, 16> nativeId{};
  IdentityKind kind = IdentityKind::Highlight;
};
// New-row provenance only, authored under a bound native open before the native
// row is published. Its checksum also survives standalone archival outside the
// F07 envelope. This framing neither
// issues identity nor grants authority to historical native files or paths.
class IdentityClaimCodec final {
 public:
  static constexpr size_t Header = 104, MaxBytes = Header + 2 * 128;
  static bool encode(const IdentityClaim&, char*, size_t capacity, std::string_view&);
  static bool decode(std::string_view, IdentityClaim&);
};
static_assert(sizeof(IdentityClaim) <= 128);
}  // namespace booksync::reader
