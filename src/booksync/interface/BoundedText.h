#pragma once
#include <cstddef>
#include <cstdint>
namespace booksync {
inline bool validLibraryText(const char* text, size_t capacity) {
  size_t i = 0;
  while (i < capacity && text[i]) {
    const auto c = static_cast<uint8_t>(text[i++]);
    if (c < 32 || c == 127) return false;
    uint32_t cp = c;
    unsigned continuation = 0, minimum = 0;
    if (c >= 0xc2 && c <= 0xdf) {
      cp = c & 31;
      continuation = 1;
      minimum = 0x80;
    } else if (c >= 0xe0 && c <= 0xef) {
      cp = c & 15;
      continuation = 2;
      minimum = 0x800;
    } else if (c >= 0xf0 && c <= 0xf4) {
      cp = c & 7;
      continuation = 3;
      minimum = 0x10000;
    } else if (c >= 128)
      return false;
    for (unsigned n = 0; n < continuation; ++n) {
      if (i >= capacity) return false;
      const auto b = static_cast<uint8_t>(text[i++]);
      if ((b & 0xc0) != 0x80) return false;
      cp = (cp << 6) | (b & 63);
    }
    if (continuation && (cp < minimum || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff))) return false;
  }
  return i < capacity;
}
}  // namespace booksync
