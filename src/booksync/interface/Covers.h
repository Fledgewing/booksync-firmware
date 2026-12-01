// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
namespace booksync {
constexpr uint16_t CoverWidth = 128, CoverHeight = 192;
// S3's larger Home hero needs 2-bit pixels at native cover resolution. C3
// keeps the legacy 3072-byte bitmap and never allocates graphical caches.
#if defined(FREEINK_FB_PSRAM) && FREEINK_FB_PSRAM
constexpr uint32_t CoverBytes = 6144;
constexpr uint16_t CoverTileWidth = 116, CoverTileHeight = 174;
#else
constexpr uint32_t CoverBytes = 3072;
constexpr uint16_t CoverTileWidth = 96, CoverTileHeight = 108;
#endif
static_assert(((CoverTileWidth + 3) / 4) * CoverTileHeight <= CoverBytes);
// Opaque, process-lifetime reference. No path, adapter ID or job pointer reaches UI.
struct CoverReference {
  uint64_t id = 0;
  uint16_t width = 0, height = 0;
  bool operator==(CoverReference other) const {
    return id == other.id ? (width == other.width ? height == other.height : false) : false;
  }
};
// Packed rows, MSB first: 1-bit white=1, or 2-bit black/dark/light/white=0..3.
// The optional gray API uses tile-size 2-bit pixels within the bounded capability-specific storage.
struct CoverBitmap {
  std::array<uint8_t, CoverBytes> pixels{};
  uint16_t width = 0, height = 0;
  uint8_t bitsPerPixel = 1;
};
}  // namespace booksync
