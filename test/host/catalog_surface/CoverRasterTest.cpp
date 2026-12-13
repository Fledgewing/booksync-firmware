#include <gtest/gtest.h>

#include "booksync/services/CoverRaster.h"
using namespace booksync;
TEST(CoverRaster, ContainsPortraitLandscapeAndOddSizesWithoutStretching) {
  auto portrait = cover::fit(600, 900, 96, 108);
  EXPECT_EQ(portrait.width, 72);
  EXPECT_EQ(portrait.height, 108);
  auto landscape = cover::fit(900, 600, 96, 108);
  EXPECT_EQ(landscape.width, 96);
  EXPECT_EQ(landscape.height, 64);
  EXPECT_EQ(cover::fit(0, 600, 96, 108).width, 0);
  auto narrow = cover::fit(1, 2048, 128, 192);
  EXPECT_EQ(narrow.width, 1);
  EXPECT_EQ(narrow.height, 192);
}
TEST(CoverRaster, EndpointsAndSixteenGrayLevelsStayMonotonic) {
  unsigned previous = 0;
  for (unsigned step = 0; step <= 16; ++step) {
    unsigned white = 0;
    const auto gray = uint8_t(std::min(255u, step * 16));
    for (unsigned y = 0; y < 4; ++y)
      for (unsigned x = 0; x < 4; ++x) white += !cover::ditherBlack(gray, x, y);
    EXPECT_EQ(white, step);
    EXPECT_GE(white, previous);
    previous = white;
  }
}
TEST(CoverRaster, AreaSamplingRetainsMidtonesInsteadOfAliasingDitherIntoBands) {
  CoverBitmap bitmap;
  bitmap.width = 128;
  bitmap.height = 192;
  // A 50% gray native dither: point sampling it at half size gives solid black.
  for (unsigned y = 0; y < bitmap.height; ++y)
    for (unsigned x = 0; x < bitmap.width; ++x)
      if ((x + y) % 2) bitmap.pixels[y * 16 + x / 8] |= 0x80 >> (x % 8);
  for (unsigned y = 0; y < 96; ++y)
    for (unsigned x = 0; x < 64; ++x) EXPECT_EQ(cover::gray(bitmap, x, y, {64, 96}), 128);
}
TEST(CoverRaster, IdentityAndNonIntegerScalePreserveBlackWhiteAndTone) {
  CoverBitmap bitmap;
  bitmap.width = 3;
  bitmap.height = 2;
  bitmap.pixels[0] = 0xa0;
  bitmap.pixels[1] = 0x40;
  EXPECT_EQ(cover::gray(bitmap, 0, 0, {3, 2}), 255);
  EXPECT_EQ(cover::gray(bitmap, 1, 0, {3, 2}), 0);
  EXPECT_EQ(cover::gray(bitmap, 0, 0, {1, 1}), 128);
  EXPECT_EQ(cover::gray(bitmap, 0, 0, {2, 1}), 128);
  EXPECT_EQ(cover::gray(bitmap, 1, 0, {2, 1}), 128);
}

TEST(CoverRaster, FourLevelTileRetainsGraysAndToneCurveProtectsEndpoints) {
  CoverBitmap bitmap;
  bitmap.width = 4;
  bitmap.height = 1;
  bitmap.bitsPerPixel = 2;
  bitmap.pixels[0] = 0x1b;
  for (unsigned x = 0; x < 4; ++x) EXPECT_EQ(cover::gray(bitmap, x, 0, {4, 1}), x * 85);
  EXPECT_EQ(cover::lift(0), 0);
  EXPECT_EQ(cover::lift(255), 255);
  EXPECT_GT(cover::lift(100), 100);
  for (unsigned value = 0; value < 255; ++value) EXPECT_LE(cover::lift(value), cover::lift(value + 1));
  for (unsigned x = 0; x < 4; ++x)
    for (unsigned y = 0; y < 4; ++y) {
      EXPECT_EQ(cover::four(85, x, y), 1);
      EXPECT_EQ(cover::four(170, x, y), 2);
      EXPECT_EQ(cover::four(0, x, y), 0);
      EXPECT_EQ(cover::four(255, x, y), 3);
    }
}

TEST(CoverRaster, RejectsOversizedTwoBitPayloadWithoutGrowingStorage) {
  CoverBitmap bitmap;
  bitmap.width = CoverWidth;
  bitmap.height = CoverHeight;
  EXPECT_TRUE(cover::valid(bitmap));
  bitmap.bitsPerPixel = 2;
  EXPECT_FALSE(cover::valid(bitmap));
  bitmap.width = CoverTileWidth;
  bitmap.height = CoverTileHeight;
  EXPECT_TRUE(cover::valid(bitmap));
  EXPECT_EQ(bitmap.pixels.size(), 3072u);
  bitmap.bitsPerPixel = 4;
  EXPECT_FALSE(cover::valid(bitmap));
}

// The identity fast path must equal the general area filter at 1:1 scale.
TEST(CoverRaster, IdentityFastPathMatchesAreaFilter) {
  const auto areaFilter = [](const CoverBitmap& b, unsigned x, unsigned y, cover::Size t) {
    uint64_t sum = 0;
    for (unsigned sy = 0; sy < b.height; ++sy)
      for (unsigned sx = 0; sx < b.width; ++sx) {
        const uint64_t wx = cover::overlap(x * b.width, (x + 1) * b.width, sx, t.width);
        const uint64_t wy = cover::overlap(y * b.height, (y + 1) * b.height, sy, t.height);
        if (sx * t.width < (x + 1) * b.width && (sx + 1) * t.width > x * b.width &&
            sy * t.height < (y + 1) * b.height && (sy + 1) * t.height > y * b.height)
          sum += cover::pixel(b, sx, sy) * wx * wy;
      }
    const uint64_t area = uint64_t(b.width) * b.height;
    return uint8_t((sum + area / 2) / area);
  };
  for (const uint8_t bits : {uint8_t(1), uint8_t(2)}) {
    CoverBitmap bitmap;
    bitmap.width = 13;
    bitmap.height = 7;
    bitmap.bitsPerPixel = bits;
    for (size_t i = 0; i < 64; ++i) bitmap.pixels[i] = uint8_t(i * 37 + 11);
    for (unsigned y = 0; y < bitmap.height; ++y)
      for (unsigned x = 0; x < bitmap.width; ++x) {
        const cover::Size same{bitmap.width, bitmap.height};
        EXPECT_EQ(cover::gray(bitmap, x, y, same), areaFilter(bitmap, x, y, same));
        EXPECT_EQ(cover::gray(bitmap, x, y, same), cover::pixel(bitmap, x, y));
      }
  }
}
