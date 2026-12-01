// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "HalStorage.h"
#include "booksync/services/CoverRaster.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/storage/Index.h"

namespace {
using namespace booksync;
unsigned rootRequests = 0;
std::string resolveFixtureRoot(std::string_view path) {
  ++rootRequests;
  return path == "/books/cover.epub" ? "/native-cache/cover" : "";
}
class NativeCoverWorkerTest : public ::testing::Test {
 protected:
  storage::Index index{{"/.booksync/device.index", "/.booksync/device.index.tmp", "/.booksync/device.index.bak"},
                       "/.booksync/device.a", "/.booksync/device.b"};
  void SetUp() override {
    leaveLocalLibrary();
    card = {};
    rootRequests = 0;
    ASSERT_TRUE(index.begin({1, 1, 0, 0}));
    storage::IndexRecord row{};
    std::snprintf(row.path.data(), row.path.size(), "/books/cover.epub");
    std::snprintf(row.title.data(), row.title.size(), "Cover fixture");
    ASSERT_TRUE(index.append(row));
    ASSERT_TRUE(index.commit());
    // Real, bottom-up 2-bit BMP: left half black, right half white.
    std::string bmp(54 + 16 + 3 * 4, '\0');
    auto put = [&bmp](unsigned at, uint32_t value, unsigned bytes) {
      for (unsigned i = 0; i < bytes; ++i) bmp[at + i] = static_cast<char>(value >> (8 * i));
    };
    bmp[0] = 'B'; bmp[1] = 'M';
    put(2, bmp.size(), 4); put(10, 70, 4); put(14, 40, 4);
    put(18, 2, 4); put(22, 3, 4); put(26, 1, 2); put(28, 2, 2);
    for (unsigned i = 0; i < 4; ++i)
      for (unsigned c = 0; c < 3; ++c) bmp[54 + 4 * i + c] = static_cast<char>(85 * i);
    for (unsigned y = 0; y < 3; ++y) bmp[70 + 4 * y] = 0x30;
    card.files["/native-cache/cover/cover_absolute_v2.bmp"] = bmp;
    bindNativeCoverRoot(resolveFixtureRoot);
    enterLocalLibrary();
    workLocalLibrary();
  }
  void TearDown() override {
    leaveLocalLibrary();
    bindNativeCoverRoot(nullptr);
  }
};
TEST_F(NativeCoverWorkerTest, BoundRootFeedsRealDecodeAndPaintRemainsIoFree) {
  auto& library = offlineLibrary();
  const BookKey key{index.provenance(), 0};
  ASSERT_EQ(library.requestCover(key), CommandStatus::Accepted);
  EXPECT_EQ(rootRequests, 0u);  // Intent queues work; no native cache lookup in UI.
  for (unsigned tick = 0; tick < 100 && !library.coverReference(key).id; ++tick) workLocalLibrary();
  const auto ref = library.coverReference(key);
  ASSERT_NE(ref.id, 0u);
  EXPECT_EQ(rootRequests, 1u);
  card.events.clear();
  CoverBitmap pixels;
  ASSERT_TRUE(library.readGrayscaleCover(ref, pixels));
  EXPECT_EQ(pixels.bitsPerPixel, 2);
  EXPECT_EQ(pixels.width, CoverTileWidth);
  EXPECT_EQ(pixels.height, CoverTileHeight);
  EXPECT_EQ(cover::pixel(pixels, 0, 0), 0);
  EXPECT_EQ(cover::pixel(pixels, pixels.width - 1, 0), 255);
  ASSERT_TRUE(library.readCover(ref, pixels));
  EXPECT_EQ(pixels.bitsPerPixel, 1);
  EXPECT_TRUE(card.events.empty());
  EXPECT_EQ(card.handles, 0);
}
TEST_F(NativeCoverWorkerTest, MissingNativeBindingDoesNotInventCacheIdentityOrReadStorage) {
  auto& library = offlineLibrary();
  bindNativeCoverRoot(nullptr);
  const BookKey key{index.provenance(), 0};
  ASSERT_EQ(library.requestCover(key), CommandStatus::Accepted);
  card.events.clear();
  for (unsigned tick = 0; tick < 8; ++tick) workLocalLibrary();
  EXPECT_EQ(rootRequests, 0u);
  EXPECT_EQ(library.coverReference(key).id, 0u);
  EXPECT_TRUE(card.events.empty());
}
}  // namespace
