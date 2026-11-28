// SPDX-License-Identifier: GPL-3.0-or-later
#include "IdentityClaim.h"

#include <cstring>

namespace booksync::reader {
namespace {
uint32_t checksum(std::string_view value, uint32_t sum = 2166136261U) {
  for (uint8_t byte : value) sum = (sum ^ byte) * 16777619U;
  return sum;
}
bool text(std::string_view s) { return !s.empty() && s.size() <= 128 && s.find('\0') == s.npos; }
bool valid(const IdentityClaim& claim) {
  bool identified = false;
  for (auto byte : claim.nativeId) identified = identified || byte;
  return claim.nativeOpen && identified && uint8_t(claim.kind) <= uint8_t(IdentityKind::Bookmark) &&
         storage::valid(claim.source) && text(claim.scope.server) && text(claim.scope.account);
}
void put(char* p, uint64_t n, size_t bytes) {
  for (size_t i = 0; i < bytes; ++i) p[i] = char(n >> (8 * i));
}
uint64_t get(const char* p, size_t bytes) {
  uint64_t n = 0;
  for (size_t i = 0; i < bytes; ++i) n |= uint64_t(uint8_t(p[i])) << (8 * i);
  return n;
}
}  // namespace
bool IdentityClaimCodec::encode(const IdentityClaim& claim, char* out, size_t capacity, std::string_view& encoded) {
  encoded = {};
  const auto size = Header + claim.scope.server.size() + claim.scope.account.size();
  if (!out || !valid(claim) || capacity < size) return false;
  const auto destination = reinterpret_cast<uintptr_t>(out);
  for (auto part : {claim.scope.server, claim.scope.account}) {
    const auto source = reinterpret_cast<uintptr_t>(part.data());
    if (destination <= source ? source - destination < size : destination - source < part.size()) return false;
  }
  std::memset(out, 0, Header);
  std::memcpy(out, "BUI1", 4);
  put(out + 4, claim.nativeOpen, 8);
  out[12] = char(claim.kind);
  std::memcpy(out + 16, claim.nativeId.data(), 16);
  std::memcpy(out + 32, claim.source.book.bytes.data(), 16);
  std::memcpy(out + 48, claim.source.edition.bytes.data(), 16);
  std::memcpy(out + 64, claim.source.revision.bytes.data(), 32);
  put(out + 96, claim.scope.server.size(), 2);
  put(out + 98, claim.scope.account.size(), 2);
  std::memcpy(out + Header, claim.scope.server.data(), claim.scope.server.size());
  std::memcpy(out + Header + claim.scope.server.size(), claim.scope.account.data(), claim.scope.account.size());
  put(out + 100, checksum({out + Header, size - Header}, checksum({out, 100})), 4);
  encoded = {out, size};
  return true;
}
bool IdentityClaimCodec::decode(std::string_view bytes, IdentityClaim& output) {
  output = {};
  if (bytes.size() < Header || bytes.size() > MaxBytes || bytes.substr(0, 4) != "BUI1" || bytes[13] || bytes[14] ||
      bytes[15])
    return false;
  const auto server = get(bytes.data() + 96, 2), account = get(bytes.data() + 98, 2);
  if (server > 128 || account > 128 || Header + server + account != bytes.size() ||
      get(bytes.data() + 100, 4) != checksum(bytes.substr(Header), checksum(bytes.substr(0, 100))))
    return false;
  IdentityClaim claim;
  claim.nativeOpen = get(bytes.data() + 4, 8);
  claim.kind = static_cast<IdentityKind>(uint8_t(bytes[12]));
  std::memcpy(claim.nativeId.data(), bytes.data() + 16, 16);
  std::memcpy(claim.source.book.bytes.data(), bytes.data() + 32, 16);
  std::memcpy(claim.source.edition.bytes.data(), bytes.data() + 48, 16);
  std::memcpy(claim.source.revision.bytes.data(), bytes.data() + 64, 32);
  claim.scope = {bytes.substr(Header, server), bytes.substr(Header + server, account)};
  if (!valid(claim)) return false;
  output = claim;
  return true;
}
}  // namespace booksync::reader
