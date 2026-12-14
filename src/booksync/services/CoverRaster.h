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
inline bool valid(const CoverBitmap& bitmap) {
  return bitmap.width && bitmap.height && bitmap.width <= CoverWidth && bitmap.height <= CoverHeight &&
         (bitmap.bitsPerPixel == 1 || bitmap.bitsPerPixel == 2) &&
         ((uint32_t(bitmap.width) * bitmap.bitsPerPixel + 7) / 8) * bitmap.height <= bitmap.pixels.size();
}
// Area weights use destination-pixel units: no float, temporary image or heap.
inline uint32_t overlap(uint32_t start, uint32_t end, uint32_t pixel, uint32_t scale) {
  return std::min(end, (pixel + 1) * scale) - std::max(start, pixel * scale);
}
inline bool ditherBlack(uint8_t gray, unsigned x, unsigned y) {
  static constexpr uint8_t bayer[] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
  return gray < bayer[(y % 4) * 4 + x % 4] * 16 + 8;
}
// Contrast 1.08 and gamma 0.85, interpolated from 16-pixel knots. Lift small
// photographic midtones while preserving ditherBlack text and paper-white endpoints.
inline uint8_t lift(uint8_t value) {
  static constexpr uint8_t curve[] = {0, 15, 36, 56, 74, 92, 109, 126, 143, 159, 175, 191, 206, 221, 235, 249, 255};
  const unsigned i = value / 16, f = value % 16;
  return uint8_t((curve[i] * (16 - f) + curve[i + 1] * f + 8) / 16);
}
// A quiet 4-level ordered dither (only +/-15/255, versus a full 85-level
// quantization step). Flat grays stay calm; fine book lettering keeps contrast.
inline uint8_t four(uint8_t value, unsigned x, unsigned y) {
  static constexpr int8_t bayer[] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
  const int adjusted = std::clamp(int(value) + bayer[(y % 4) * 4 + x % 4] * 2 - 15, 0, 255);
  return uint8_t((adjusted + 42) / 85);
}
inline uint8_t pixel(const CoverBitmap& bitmap, unsigned x, unsigned y) {
  const unsigned bits = bitmap.bitsPerPixel == 2 ? 2 : 1;
  const unsigned stride = (bitmap.width * bits + 7) / 8, bit = x * bits;
  return uint8_t(((bitmap.pixels[y * stride + bit / 8] >> (8 - bits - bit % 8)) & ((1u << bits) - 1)) *
                 (bits == 2 ? 85 : 255));
}
// Filter cached pixels before final-size quantization; no temporary image.
inline uint8_t gray(const CoverBitmap& bitmap, unsigned x, unsigned y, Size target) {
  // Tile-size caches (the common case) map 1:1; the area filter below would
  // return the same source pixel after four divisions per destination pixel.
  if (bitmap.width == target.width && bitmap.height == target.height) return pixel(bitmap, x, y);
  const uint32_t x0 = x * bitmap.width, x1 = (x + 1) * bitmap.width;
  const uint32_t y0 = y * bitmap.height, y1 = (y + 1) * bitmap.height;
  uint32_t sum = 0;
  for (unsigned sy = y0 / target.height; sy < (y1 + target.height - 1) / target.height; ++sy) {
    const auto wy = overlap(y0, y1, sy, target.height);
    for (unsigned sx = x0 / target.width; sx < (x1 + target.width - 1) / target.width; ++sx)
      sum += pixel(bitmap, sx, sy) * overlap(x0, x1, sx, target.width) * wy;
  }
  const auto area = uint32_t(bitmap.width) * bitmap.height;
  return uint8_t((sum + area / 2) / area);
}
// The same area-filter/quiet-quantizer path serves hero and tiny row covers.
// Never threshold first: that loses subpixel letter strokes before downscale.
inline uint8_t level(const CoverBitmap& bitmap, unsigned x, unsigned y, Size target) {
  const auto value = gray(bitmap, x, y, target);
  return bitmap.bitsPerPixel == 2 && bitmap.width == target.width && bitmap.height == target.height
             ? uint8_t(value / 85)
             : four(value, x, y);
}
}  // namespace booksync::cover
