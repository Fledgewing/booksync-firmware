#include <gtest/gtest.h>
#include <Epub.h>

#include <array>

#include "booksync/server/bookorbit/AnnotationLocator.h"

using namespace booksync::server;
namespace {
bool permit(void* value) { return *static_cast<bool*>(value); }
class AnnotationLocatorTest : public testing::Test {
 protected:
  void SetUp() override {
    Epub::fileFixture = {"<html><body><div><p>first</p><p>second</p></div></body></html>",
                         "<html><body><p>other</p></body></html>"};
    Epub::failLoad = false;
    ASSERT_EQ(Epub::fileObjects, 0u);
  }
  void TearDown() override {
    EXPECT_EQ(Epub::fileObjects, 0u);
    Epub::fileFixture.clear();
    Epub::failLoad = false;
  }
};
}  // namespace
TEST_F(AnnotationLocatorTest, MapsNativeAndRemoteBoundariesAndUsesOnlyPrivateMetadataCache) {
  bool allow = true;
  EpubAnnotationLocator locator;
  ASSERT_TRUE(locator.bind("/Books/Synthetic.epub", "/.booksync/parsed/source-token", permit, &allow));
  Bookmark native{};
  native.spineIndex = 0;
  native.paragraphIndex = 2;
  std::array<char, 512> start, end;
  ASSERT_TRUE(locator.nativeBookmark(native, start.data(), start.size()));
  EXPECT_STREQ(start.data(), "/body/DocFragment[1]/body/div[1]/p[2].0");
  EXPECT_EQ(Epub::lastCache, "/.booksync/parsed/source-token");
  EXPECT_EQ(Epub::fileObjects, 1u);
  Bookmark restored{};
  ASSERT_TRUE(locator.bookmark(start.data(), restored));
  EXPECT_EQ(restored.spineIndex, 0u);
  EXPECT_EQ(restored.paragraphIndex, 2u);
  EXPECT_NEAR(restored.progress, 5.0f / 11, .00001f);
  Clipping clipping{};
  clipping.spineIndex = 0;
  clipping.sourceStart = 0;
  clipping.sourceEnd = 5;
  ASSERT_TRUE(locator.nativeHighlight(clipping, start.data(), end.data(), start.size()));
  Clipping projected{};
  ASSERT_TRUE(locator.highlight(start.data(), end.data(), projected));
  EXPECT_EQ(projected.sourceStart, 0u);
  EXPECT_EQ(projected.sourceEnd, 5u);
  EXPECT_EQ(Epub::fileObjects, 1u);
  locator.release();
  EXPECT_EQ(Epub::fileObjects, 0u);
}
TEST_F(AnnotationLocatorTest, RefusesCrossChapterHighlightsUnknownNativeAnchorsAndRevokedLeases) {
  bool allow = true;
  EpubAnnotationLocator locator;
  ASSERT_TRUE(locator.bind("/Books/Synthetic.epub", "/.booksync/parsed/source-token", permit, &allow));
  Clipping clipping{};
  EXPECT_FALSE(locator.highlight("/body/DocFragment[1]/body/div[1]/p[1]/text().0",
                                 "/body/DocFragment[2]/body/p[1]/text().1", clipping));
  std::array<char, 512> output;
  Bookmark native{};
  native.paragraphIndex = UINT16_MAX;
  EXPECT_FALSE(locator.nativeBookmark(native, output.data(), output.size()));
  allow = false;
  EXPECT_FALSE(locator.bookmark("/body/DocFragment[1]/body/div[1]/p[1].0", native));
}
TEST_F(AnnotationLocatorTest, NeverUsesTheNativeReaderCacheAndFailsClosedOnLoadErrors) {
  bool allow = true;
  EpubAnnotationLocator locator;
  EXPECT_FALSE(locator.bind("/Books/Synthetic.epub", "/.crosspoint", permit, &allow));
  EXPECT_FALSE(locator.bind("/Books/Synthetic.epub", "/.booksync/../.crosspoint", permit, &allow));
  EXPECT_EQ(Epub::fileObjects, 0u);
  ASSERT_TRUE(locator.bind("/Books/Synthetic.epub", "/.booksync/parsed/source-token", permit, &allow));
  Epub::failLoad = true;
  Bookmark value{};
  EXPECT_FALSE(locator.bookmark("/body/DocFragment[1]/body/div[1]/p[1].0", value));
  EXPECT_EQ(Epub::fileObjects, 0u);
}
