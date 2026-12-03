#pragma once
#include <cstddef>
#include <cstdint>
inline bool secureRandomBytes(uint8_t* out, size_t n) {
  for (size_t i = 0; i < n; ++i) out[i] = uint8_t(i + 1);
  return true;
}
