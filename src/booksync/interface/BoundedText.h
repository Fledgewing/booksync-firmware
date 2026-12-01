#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>
namespace booksync {
inline bool validLibraryText(std::string_view text) {
  size_t i = 0;
  while (i < text.size()) {
    if (!text[i]) return true;
    const auto c = static_cast<uint8_t>(text[i++]);
    if (c < 32 || c == 127) return false;
    uint32_t cp = c;
    unsigned continuation = 0, minimum = 0;
    if (c >= 0xc2) {
      if (c <= 0xdf) {
        cp = c % 32;
        continuation = 1;
        minimum = 0x80;
      } else if (c <= 0xef) {
        cp = c % 16;
        continuation = 2;
        minimum = 0x800;
      } else if (c <= 0xf4) {
        cp = c % 8;
        continuation = 3;
        minimum = 0x10000;
      } else return false;
    } else if (c >= 128) return false;
    for (unsigned n = 0; n < continuation; ++n) {
      if (i >= text.size()) return false;
      const auto b = static_cast<uint8_t>(text[i++]);
      if (b / 64 != 2) return false;
      cp = (cp << 6) + (b % 64);
    }
    if (continuation) {
      if (cp < minimum || cp > 0x10ffff) return false;
      if (cp >= 0xd800)
        if (cp <= 0xdfff) return false;
    }
  }
  return false;
}
}  // namespace booksync
