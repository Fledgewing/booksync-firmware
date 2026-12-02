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
      for (unsigned x = 0; x < 4; ++x) white += !cover::ditherBlackPixel(gray, x, y);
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
  EXPECT_EQ(cover::valid(bitmap), CoverBytes >= 6144);
  bitmap.width = CoverTileWidth;
  bitmap.height = CoverTileHeight;
  EXPECT_TRUE(cover::valid(bitmap));
  EXPECT_EQ(bitmap.pixels.size(), CoverBytes);
  bitmap.bitsPerPixel = 4;
  EXPECT_FALSE(cover::valid(bitmap));
}

TEST(CoverRaster, TinyCoverStrokeCoverageSurvivesBeforeQuietQuantization) {
  CoverBitmap bitmap;
  bitmap.width = 12;
  bitmap.height = 12;
  bitmap.bitsPerPixel = 2;
  bitmap.pixels.fill(255);
  // One-pixel vertical letter strokes become partial coverage at 1/3 scale.
  for (unsigned y = 0; y < 12; ++y)
    for (unsigned x : {1u, 7u}) bitmap.pixels[y * 3 + x / 4] &= ~(3u << (6 - x % 4 * 2));
  for (unsigned y = 0; y < 4; ++y) {
    EXPECT_EQ(cover::gray(bitmap, 0, y, {4, 4}), 170);
    EXPECT_EQ(cover::level(bitmap, 0, y, {4, 4}), 2);
    EXPECT_EQ(cover::level(bitmap, 1, y, {4, 4}), 3);  // White gap stays quiet.
    EXPECT_EQ(cover::level(bitmap, 2, y, {4, 4}), 2);
    EXPECT_EQ(cover::level(bitmap, 3, y, {4, 4}), 3);
  }
}
