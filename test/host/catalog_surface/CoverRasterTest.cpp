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
      for (unsigned x = 0; x < 4; ++x) white += !cover::black(gray, x, y);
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
