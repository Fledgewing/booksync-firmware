// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>

namespace obfuscation {
// Credentials entered by the text editors are UTF-8, never binary payloads.
// Reject controls, embedded NUL, overlong UTF-8, surrogates and out-of-range codepoints.
inline bool isCredentialText(const char* data, size_t size) {
  for (size_t i = 0; i < size;) {
    const auto first = static_cast<uint8_t>(data[i++]);
    if (first < 0x20 || first == 0x7f) return false;
    if (first < 0x80) continue;
    unsigned continuation;
    uint32_t codepoint, minimum;
    if (first >= 0xc2 && first <= 0xdf) {
      continuation = 1;
      codepoint = first & 0x1f;
      minimum = 0x80;
    } else if (first >= 0xe0 && first <= 0xef) {
      continuation = 2;
      codepoint = first & 0x0f;
      minimum = 0x800;
    } else if (first >= 0xf0 && first <= 0xf4) {
      continuation = 3;
      codepoint = first & 0x07;
      minimum = 0x10000;
    } else
      return false;
    if (continuation > size - i) return false;
    while (continuation--) {
      const auto next = static_cast<uint8_t>(data[i++]);
      if ((next & 0xc0) != 0x80) return false;
      codepoint = (codepoint << 6) | (next & 0x3f);
    }
    if (codepoint < minimum || codepoint > 0x10ffff || (codepoint >= 0xd800 && codepoint <= 0xdfff)) return false;
  }
  return true;
}
}  // namespace obfuscation
