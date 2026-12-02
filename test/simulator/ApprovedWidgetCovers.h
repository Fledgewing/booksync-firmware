// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "booksync/interface/Covers.h"
#include "booksync/services/CoverRaster.h"
namespace approvedWidgetCovers {
// Simulator-only prepared fixture cache. Files are loaded before Home enters;
// readCover then copies fixed cached pixels, including forced paint probes.
inline booksync::CoverBitmap bitmaps[10];
inline bool loaded[10]{};
inline void load(uint8_t first, uint8_t count) {
  constexpr const char* names[] = {"continue",   "book-0",     "book-1",     "book-2",    "book-3",
                                   "personal-0", "personal-1", "personal-2", "personal-3", "recommended"};
  const char* directory = std::getenv("BOOKSYNC_APPROVED_COVERS");
  if (!directory) {
    LOG_ERR("BSWC", "Approved cover fixture directory missing");
    std::_Exit(131);
  }
  for (uint8_t i = first; i < first + count && i < 10; ++i) {
    if (loaded[i]) continue;
    if (booksync::CoverBytes >= 6144) {
      // Preserve the approved source's coverage; quantize with the production
      // Library helper instead of baking 1-bit dither into this fixture.
      static char grayPath[1024];
      std::snprintf(grayPath, sizeof(grayPath), "%s/%s.pgm", directory, names[i]);
      auto* gray = std::fopen(grayPath, "rb");
      if (!gray) std::_Exit(135);
      unsigned width = 0, height = 0;
      if (std::fscanf(gray, "P5\n%u %u\n255\n", &width, &height) != 2 || !width || !height ||
          width > booksync::CoverWidth || height > booksync::CoverHeight)
        std::_Exit(136);
      auto& bitmap = bitmaps[i];
      bitmap.width = width;
      bitmap.height = height;
      bitmap.bitsPerPixel = 2;
      if (!booksync::cover::valid(bitmap)) std::_Exit(137);
      bitmap.pixels.fill(255);
      for (unsigned y = 0; y < height; ++y)
        for (unsigned x = 0; x < width; ++x) {
          const int value = std::fgetc(gray);
          if (value == EOF) std::_Exit(138);
          const auto level = booksync::cover::four(booksync::cover::lift(value), x, y);
          const auto at = y * ((width + 3) / 4) + x / 4, shift = 6 - x % 4 * 2;
          bitmap.pixels[at] = (bitmap.pixels[at] & ~(3 << shift)) | (level << shift);
        }
      std::fclose(gray);
      loaded[i] = true;
      continue;
    }
    // Reused simulator startup path; no task-stack path buffer.
    static char path[1024];
    const int length = std::snprintf(path, sizeof(path), "%s/%s.1bpp", directory, names[i]);
    if (length <= 0 || static_cast<size_t>(length) >= sizeof(path)) std::_Exit(132);
    auto* file = std::fopen(path, "rb");
    if (!file) {
      LOG_ERR("BSWC", "Approved cover fixture missing");
      std::_Exit(133);
    }
    auto& bitmap = bitmaps[i];
    bitmap.width = 128;
    bitmap.height = i ? 180 : 192;
    bitmap.pixels.fill(0xff);
    const size_t bytes = bitmap.width * bitmap.height / 8;
    const auto read = std::fread(bitmap.pixels.data(), 1, bytes, file);
    std::fclose(file);
    if (read != bytes) {
      LOG_ERR("BSWC", "Approved cover fixture truncated");
      std::_Exit(134);
    }
    loaded[i] = true;
  }
}
inline booksync::CoverReference reference(uint8_t index, uint64_t identity) {
  if (index >= 10 || !loaded[index]) return {};
  const auto& bitmap = bitmaps[index];
  return {identity, bitmap.width, bitmap.height};
}
inline bool copy(uint8_t index, booksync::CoverBitmap& out) {
  if (index >= 10 || !loaded[index]) return false;
  const auto& bitmap = bitmaps[index];
  out = bitmap;
  return true;
}
}  // namespace approvedWidgetCovers
