// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>

#include "booksync/interface/Covers.h"
namespace booksync::cover {
struct Size {
  uint16_t width, height;
};
inline Size fit(uint32_t width, uint32_t height, uint16_t maxWidth, uint16_t maxHeight) {
  if (!width || !height || !maxWidth || !maxHeight) return {};
  if (width * maxHeight > height * maxWidth)
    return {maxWidth, uint16_t(std::max<uint32_t>(1, height * maxWidth / width))};
  return {uint16_t(std::max<uint32_t>(1, width * maxHeight / height)), maxHeight};
}
// Area weights use destination-pixel units: no float, temporary image or heap.
inline uint32_t overlap(uint32_t start, uint32_t end, uint32_t pixel, uint32_t scale) {
  return std::min(end, (pixel + 1) * scale) - std::max(start, pixel * scale);
}
inline bool black(uint8_t gray, unsigned x, unsigned y) {
  static constexpr uint8_t bayer[] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
  return gray < bayer[(y % 4) * 4 + x % 4] * 16 + 8;
}
// Filter the existing 1-bit cache before final-size dithering. Nearest-neighbor
// sampling of an already dithered image aliases its pattern into false bands.
inline uint8_t gray(const CoverBitmap& bitmap, unsigned x, unsigned y, Size target) {
  const uint32_t x0 = x * bitmap.width, x1 = (x + 1) * bitmap.width;
  const uint32_t y0 = y * bitmap.height, y1 = (y + 1) * bitmap.height;
  uint32_t white = 0;
  const unsigned stride = (bitmap.width + 7) / 8;
  for (unsigned sy = y0 / target.height; sy < (y1 + target.height - 1) / target.height; ++sy) {
    const auto wy = overlap(y0, y1, sy, target.height);
    for (unsigned sx = x0 / target.width; sx < (x1 + target.width - 1) / target.width; ++sx)
      if (bitmap.pixels[sy * stride + sx / 8] & (0x80 >> (sx % 8))) white += overlap(x0, x1, sx, target.width) * wy;
  }
  const auto area = uint32_t(bitmap.width) * bitmap.height;
  return uint8_t((white * 255 + area / 2) / area);
}
}  // namespace booksync::cover
