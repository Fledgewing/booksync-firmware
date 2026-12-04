#pragma once
#include <algorithm>
#include <cstdint>
namespace scaledGlyph {
// Box-filter minification, in 8-bit source-pixel coordinates. A destination
// pixel sees its complete source footprint instead of four point samples;
// quarter coverage retains thin stems and punctuation at compact UI sizes.
// No temporary raster or allocation; bitmap ownership stays with the caller.
inline bool ink(const uint8_t* bitmap, bool twoBit, int width, int height, int x, int y, int scale) {
  const int left = int64_t(x) * 65536 / scale, right = int64_t(x + 1) * 65536 / scale;
  const int top = int64_t(y) * 65536 / scale, bottom = int64_t(y + 1) * 65536 / scale;
  uint64_t coverage = 0;
  for (int sy = top / 256; sy < std::min(height, (bottom + 255) / 256); ++sy) {
    const int dy = std::min(bottom, (sy + 1) * 256) - std::max(top, sy * 256);
    for (int sx = left / 256; sx < std::min(width, (right + 255) / 256); ++sx) {
      const int dx = std::min(right, (sx + 1) * 256) - std::max(left, sx * 256);
      const int pos = sy * width + sx;
      const unsigned sample = twoBit                                    ? (bitmap[pos / 4] >> ((3 - pos % 4) * 2)) & 3
                              : (bitmap[pos / 8] & (0x80 >> (pos % 8))) ? 3
                                                                        : 0;
      coverage += uint64_t(sample) * dx * dy;
    }
  }
  return coverage * 4 >= uint64_t(3) * (right - left) * (bottom - top);
}
}  // namespace scaledGlyph
