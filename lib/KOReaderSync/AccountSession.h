#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

// Private credential-store record. Never an app/UI snapshot. Only native
// session credentials are retained; the account password is not stored.
struct AccountSession final {
  std::array<char, 513> server{};
  std::array<char, 101> user{};
  std::array<char, 1025> access{};
  std::array<char, 257> refresh{};
  std::array<char, 25> accessExpires{}, refreshExpires{};
  uint64_t sessionId = 0, userId = 0;
  ~AccountSession() {
    auto* bytes = reinterpret_cast<volatile unsigned char*>(this);
    for (size_t i = 0; i < sizeof(*this); ++i) bytes[i] = 0;
  }
};
static_assert(sizeof(AccountSession) <= 2048);
