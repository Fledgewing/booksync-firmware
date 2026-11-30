// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
namespace tailnet {
// Public region metadata only. Explicit byte encoding is stable across targets;
// no native struct padding, private keys or login URLs enter this cache.
class RelayRegionCache {
 public:
  static constexpr unsigned capacity = 32, bytes = 2 + capacity * 10;
  std::array<uint8_t, bytes> encoded{};
  bool valid() const {
    if (encoded[0] != 1 || encoded[1] > capacity) return false;
    for (unsigned i = 0; i < encoded[1]; ++i) {
      const auto* p = encoded.data() + 2 + i * 10;
      if (!(p[0] | p[1]) || !p[2] || p[9]) return false;
      for (unsigned k = 2; k < 9 && p[k]; ++k) {
        const auto c = p[k];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-')) return false;
      }
      for (unsigned j = 0; j < i; ++j) {
        const auto* q = encoded.data() + 2 + j * 10;
        if (p[0] == q[0] && p[1] == q[1]) return false;
      }
    }
    return true;
  }
  bool assign(const uint16_t* ids, const char (*codes)[8], unsigned count) {
    if (count > capacity) return false;
    encoded.fill(0);
    encoded[0] = 1;
    encoded[1] = count;
    for (unsigned i = 0; i < count; ++i) {
      auto* p = encoded.data() + 2 + i * 10;
      p[0] = ids[i] & 255;
      p[1] = ids[i] >> 8;
      std::memcpy(p + 2, codes[i], 8);
    }
    return valid();
  }
  unsigned copy(uint16_t* ids, char (*codes)[8], unsigned max) const {
    if (!valid()) return 0;
    const unsigned n = encoded[1] < max ? encoded[1] : max;
    for (unsigned i = 0; i < n; ++i) {
      const auto* p = encoded.data() + 2 + i * 10;
      ids[i] = uint16_t(p[0]) | uint16_t(p[1]) << 8;
      std::memcpy(codes[i], p + 2, 8);
    }
    return n;
  }
};
static_assert(sizeof(RelayRegionCache) == 322);
}  // namespace tailnet
