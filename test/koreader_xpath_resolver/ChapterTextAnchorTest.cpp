#include <gtest/gtest.h>

#include <array>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "ChapterTextAnchor.h"
#include "XmlParserUtils.h"

namespace {
bool admitted(void* context) { return !context || *static_cast<bool*>(context); }
std::shared_ptr<Epub> book(std::string content) {
  return std::make_shared<Epub>(std::vector<std::string>{std::move(content)});
}
constexpr char Mixed[] = "<html><body><p>ab<em>é</em> cd<!--x-->EF<![CDATA[G]]>H</p></body></html>";
}  // namespace

TEST(ChapterTextAnchor, ResolvesZeroUnicodeAndExclusiveEndWithoutPageDensity) {
  auto epub =
      book("<?xml version='1.0'?>\n<html><head><title>hidden</title></head><body> \n<p>Aé😀 z</p>tail</body></html>\n");
  for (size_t chunk : {1u, 2u, 7u, 1024u}) {
    epub->streamChunkSize = chunk;
    ChapterTextAnchor mapper(admitted, nullptr);
    ChapterTextAnchor::Point point;
    ASSERT_TRUE(mapper.resolve(epub, "/body/DocFragment[1]/body/p[1]/text().0", point));
    EXPECT_EQ(point.offset, 2u);
    EXPECT_EQ(point.total, 11u);
    EXPECT_TRUE(point.hasParagraph);
    EXPECT_EQ(point.paragraph, 1u);
    ASSERT_TRUE(mapper.resolve(epub, "/body/DocFragment[1]/body/p[1]/text()[1].5", point));
    EXPECT_EQ(point.offset, 7u);
    EXPECT_EQ(point.total, 11u);
  }
}
TEST(ChapterTextAnchor, PreservesWhitespaceAndStructuralTextNodeBoundaries) {
  auto epub = book(Mixed);
  for (size_t chunk : {1u, 3u, 1024u}) {
    epub->streamChunkSize = chunk;
    ChapterTextAnchor mapper(admitted, nullptr);
    ChapterTextAnchor::Point point;
    for (const auto& value :
         std::array<std::pair<const char*, uint32_t>, 5>{{{"/body/DocFragment[1]/body/p[1]/text()[1].2", 2},
                                                          {"/body/DocFragment[1]/body/p[1]/em[1]/text().1", 3},
                                                          {"/body/DocFragment[1]/body/p[1]/text()[2].0", 3},
                                                          {"/body/DocFragment[1]/body/p[1]/text()[4].1", 9},
                                                          {"/body/DocFragment[1]/body/p[1]/text()[5].1", 10}}}) {
      ASSERT_TRUE(mapper.resolve(epub, value.first, point)) << value.first;
      EXPECT_EQ(point.offset, value.second);
      EXPECT_EQ(point.total, 10u);
    }
  }
}
TEST(ChapterTextAnchor, ChoosesNextNodeForStartsAndPreviousNodeForExclusiveEnds) {
  auto epub = book(Mixed);
  ChapterTextAnchor mapper(admitted, nullptr);
  std::array<char, 512> output;
  ASSERT_TRUE(mapper.locate(epub, 0, 2, ChapterTextAnchor::Edge::Start, output.data(), output.size()));
  EXPECT_STREQ(output.data(), "/body/DocFragment[1]/body/p[1]/em[1]/text()[1].0");
  ASSERT_TRUE(mapper.locate(epub, 0, 2, ChapterTextAnchor::Edge::End, output.data(), output.size()));
  EXPECT_STREQ(output.data(), "/body/DocFragment[1]/body/p[1]/text()[1].2");
  ASSERT_TRUE(mapper.locate(epub, 0, 3, ChapterTextAnchor::Edge::Start, output.data(), output.size()));
  EXPECT_STREQ(output.data(), "/body/DocFragment[1]/body/p[1]/text()[2].0");
  ASSERT_TRUE(mapper.locate(epub, 0, 10, ChapterTextAnchor::Edge::End, output.data(), output.size()));
  EXPECT_STREQ(output.data(), "/body/DocFragment[1]/body/p[1]/text()[5].1");
  EXPECT_FALSE(mapper.locate(epub, 0, 10, ChapterTextAnchor::Edge::Start, output.data(), output.size()));
}
TEST(ChapterTextAnchor, CountsSameNameSiblingsAndSkipsEmptyAndInvisibleText) {
  auto epub = book("<html><body><div/><p>one</p><p><a id='x'/><rp>hidden</rp>two</p></body></html>");
  ChapterTextAnchor mapper(admitted, nullptr);
  std::array<char, 512> output;
  ASSERT_TRUE(mapper.locate(epub, 0, 4, ChapterTextAnchor::Edge::Start, output.data(), output.size()));
  EXPECT_STREQ(output.data(), "/body/DocFragment[1]/body/p[2]/text()[1].1");
  ChapterTextAnchor::Point point;
  ASSERT_TRUE(mapper.resolve(epub, output.data(), point));
  EXPECT_EQ(point.offset, 4u);
  EXPECT_EQ(point.total, 6u);
  EXPECT_EQ(point.paragraph, 2u);
  EXPECT_FALSE(mapper.resolve(epub, "/body/DocFragment[1]/body/p[2]/rp[1]/text().1", point));
}
TEST(ChapterTextAnchor, RejectsMissingOutOfRangeOverflowAndMalformedLocators) {
  auto epub = book("<html><body><p>abc</p></body></html>");
  ChapterTextAnchor mapper(admitted, nullptr);
  ChapterTextAnchor::Point point;
  for (auto value : {"", "/body/DocFragment[0]/body/p[1]/text().0", "/body/DocFragment[2]/body/p[1]/text().0",
                     "/body/DocFragment[1]/body/p[2]/text().0", "/body/DocFragment[1]/body/p[1]/text().4",
                     "/body/DocFragment[1]/body/p[1]/text()[2].0", "/body/DocFragment[1]/body/p[1]/text()[0].0",
                     "/body/DocFragment[1]/body/p[1]/text().4294967296", "/body/DocFragment[1]/body/p[1]/text().-1",
                     "/body/DocFragment[1]/body/p[1]/text().0junk", "/body/DocFragment[1]/body/p[1]/text().",
                     "/body/DocFragment[1]/body/p[4294967296]/text().0"})
    EXPECT_FALSE(mapper.resolve(epub, value, point)) << value;
  EXPECT_FALSE(mapper.resolve(epub, std::string("/body/DocFragment[1]/body/p[1]/text().0\0x", 40), point));
}
TEST(ChapterTextAnchor, RefusesTruncatedOutputsReadErrorsAndRevokedAdmission) {
  auto epub = book(Mixed);
  bool allow = true;
  ChapterTextAnchor mapper(admitted, &allow);
  std::array<char, 8> output;
  EXPECT_FALSE(mapper.locate(epub, 0, 2, ChapterTextAnchor::Edge::Start, output.data(), output.size()));
  ChapterTextAnchor::Point point;
  epub->failRead = true;
  EXPECT_FALSE(mapper.resolve(epub, "/body/DocFragment[1]/body/p[1]/text().0", point));
  epub->failRead = false;
  allow = false;
  EXPECT_FALSE(mapper.resolve(epub, "/body/DocFragment[1]/body/p[1]/text().0", point));
}

TEST(ChapterTextAnchor, RoundTripsEveryBoundaryAcrossEntitiesMarkupAndUnicodeChunks) {
  auto epub = book("<html><body> \n<p>A&#233;&#x1f600;&amp;<b>z</b> tail<?x y?>fin</p> \n</body></html>");
  for (size_t chunk : {1u, 2u, 5u, 1024u}) {
    epub->streamChunkSize = chunk;
    ChapterTextAnchor mapper(admitted, nullptr);
    ChapterTextAnchor::Point first;
    ASSERT_TRUE(mapper.resolve(epub, "/body/DocFragment[1]/body/p[1]/text().0", first));
    std::array<char, 1024> output;
    for (uint32_t offset = 0; offset <= first.total; ++offset) {
      for (auto edge : {ChapterTextAnchor::Edge::Start, ChapterTextAnchor::Edge::End}) {
        const bool expected = offset < first.total || edge == ChapterTextAnchor::Edge::End;
        ASSERT_EQ(mapper.locate(epub, 0, offset, edge, output.data(), output.size()), expected) << offset;
        if (!expected) continue;
        ChapterTextAnchor::Point restored;
        ASSERT_TRUE(mapper.resolve(epub, output.data(), restored)) << output.data();
        EXPECT_EQ(restored.offset, offset);
        EXPECT_EQ(restored.total, first.total);
      }
    }
  }
}
TEST(ChapterTextAnchor, ResolvesElementStartsWithoutBorrowingAPreviousParagraph) {
  auto epub = book("<h:html xmlns:h='urn:synthetic'><h:body><h:p>abc</h:p><h:div>def</h:div></h:body></h:html>");
  ChapterTextAnchor mapper(admitted, nullptr);
  ChapterTextAnchor::Point point;
  ASSERT_TRUE(mapper.resolve(epub, "/body/DocFragment[1]/body/div[1].0", point));
  EXPECT_EQ(point.offset, 3u);
  EXPECT_FALSE(point.hasParagraph);
  ASSERT_TRUE(mapper.resolve(epub, "/body/DocFragment[1]/body.0", point));
  EXPECT_EQ(point.offset, 0u);
  EXPECT_FALSE(point.hasParagraph);
  EXPECT_FALSE(mapper.resolve(epub, "/body/DocFragment[1]/body/div[1].1", point));
}
TEST(ChapterTextAnchor, RetainsAdmissionAcrossBothPassesAndClearsPartialOutput) {
  struct Gate {
    size_t calls = 0;
    static bool allow(void* context) { return ++static_cast<Gate*>(context)->calls < 30; }
  } gate;
  auto epub = book("<html><body><p>" + std::string(4000, 'x') + "</p></body></html>");
  epub->streamChunkSize = 16;
  ChapterTextAnchor mapper(Gate::allow, &gate);
  std::array<char, 512> output;
  EXPECT_FALSE(mapper.locate(epub, 0, 1, ChapterTextAnchor::Edge::Start, output.data(), output.size()));
  EXPECT_EQ(output[0], 0);
}
TEST(ChapterTextAnchor, BoundedDepthMalformedSourceAndParserAllocationFailureStayUnavailable) {
  std::string deep = "<html><body>";
  for (size_t i = 0; i < 33; ++i) deep += "<div>";
  deep += "x";
  for (size_t i = 0; i < 33; ++i) deep += "</div>";
  deep += "</body></html>";
  ChapterTextAnchor mapper(admitted, nullptr);
  std::array<char, 2048> output;
  EXPECT_FALSE(mapper.locate(book(deep), 0, 0, ChapterTextAnchor::Edge::Start, output.data(), output.size()));
  EXPECT_FALSE(mapper.locate(book("<html><body><p>abc</body></html>"), 0, 0, ChapterTextAnchor::Edge::Start,
                             output.data(), output.size()));
  EXPECT_FALSE(mapper.locate(book("<html><body><p/></body></html>"), 0, 0, ChapterTextAnchor::Edge::End, output.data(),
                             output.size()));
  const auto before = XmlTestHeap::live;
  XmlTestHeap::limit = before;
  {
    ChapterTextAnchor denied(admitted, nullptr);
    ChapterTextAnchor::Point point;
    EXPECT_FALSE(denied.resolve(book(Mixed), "/body/DocFragment[1]/body/p[1]/text().0", point));
  }
  EXPECT_EQ(XmlTestHeap::live, before);
  XmlTestHeap::limit = SIZE_MAX;
}

namespace {
std::shared_ptr<Epub> splitBook() {
  auto epub = std::make_shared<Epub>(std::vector<std::string>{"<html><body><div><p>first</p></div></body></html>",
                                                              "<html><body><div><p>later</p></div></body></html>"});
  epub->sourceMapRequired = epub->sourceMapPresent = true;
  epub->sourceEntries = {{7, 0, 1, 1}, {7, 1, 1, 1}};
  Epub::SourceChildRange first, later;
  std::strcpy(first.name, "p");
  first.count = 1;
  std::strcpy(later.name, "p");
  later.offset = later.count = 1;
  epub->sourceRanges = {first, later};
  return epub;
}
}  // namespace
TEST(ChapterTextAnchor, TranslatesVerifiedSplitSourceCoordinatesInBothDirections) {
  auto epub = splitBook();
  ChapterTextAnchor mapper(admitted, nullptr);
  ChapterTextAnchor::Point point;
  ASSERT_TRUE(mapper.resolve(epub, "/body/DocFragment[8]/body/div[1]/p[2]/text().2", point,
                             ChapterTextAnchor::Coordinates::Source));
  EXPECT_EQ(point.spine, 1u);
  EXPECT_EQ(point.offset, 2u);
  EXPECT_EQ(point.total, 5u);
  std::array<char, 512> output;
  ASSERT_TRUE(mapper.locate(epub, 1, 2, ChapterTextAnchor::Edge::Start, output.data(), output.size(),
                            ChapterTextAnchor::Coordinates::Source));
  EXPECT_STREQ(output.data(), "/body/DocFragment[8]/body/div[1]/p[2]/text()[1].2");
}
TEST(ChapterTextAnchor, RejectsMissingRequiredMapsAndAmbiguousOrUncoveredSourceRanges) {
  auto epub = splitBook();
  ChapterTextAnchor mapper(admitted, nullptr);
  ChapterTextAnchor::Point point;
  std::array<char, 512> output;
  EXPECT_FALSE(mapper.resolve(epub, "/body/DocFragment[8]/body/div[1]/p[3]/text().2", point,
                              ChapterTextAnchor::Coordinates::Source));
  epub->sourceMapPresent = false;
  EXPECT_FALSE(mapper.resolve(epub, "/body/DocFragment[1]/body/div[1]/p[1]/text().2", point,
                              ChapterTextAnchor::Coordinates::Source));
  EXPECT_FALSE(mapper.locate(epub, 0, 2, ChapterTextAnchor::Edge::Start, output.data(), output.size(),
                             ChapterTextAnchor::Coordinates::Source));
  epub->sourceMapPresent = true;
  epub->sourceRanges[0].offset = 1;
  EXPECT_FALSE(mapper.resolve(epub, "/body/DocFragment[8]/body/div[1]/p[2]/text().2", point,
                              ChapterTextAnchor::Coordinates::Source));
  EXPECT_FALSE(mapper.locate(epub, 1, 2, ChapterTextAnchor::Edge::Start, output.data(), output.size(),
                             ChapterTextAnchor::Coordinates::Source));
}

TEST(ChapterTextAnchor, ResolvesNativeParagraphsStructurallyWithoutChangingReaderFallbacks) {
  auto epub = book("<html><body><div><p>first</p></div><section><p>second</p></section></body></html>");
  ChapterTextAnchor mapper(admitted, nullptr);
  std::array<char, 512> output;
  ASSERT_TRUE(mapper.paragraph(epub, 0, 2, output.data(), output.size()));
  EXPECT_STREQ(output.data(), "/body/DocFragment[1]/body/section[1]/p[1].0");
  ChapterTextAnchor::Point point;
  ASSERT_TRUE(mapper.resolve(epub, output.data(), point));
  EXPECT_EQ(point.offset, 5u);
  EXPECT_FALSE(mapper.paragraph(epub, 0, 3, output.data(), output.size()));
  EXPECT_FALSE(mapper.paragraph(epub, 0, 0, output.data(), output.size()));
}
TEST(ChapterTextAnchor, UnsupportedElementNamesNeverEmitAnUnresolvableLocator) {
  for (const char* tag : {"custom.tag", "élement"}) {
    auto epub = book(std::string("<html><body><") + tag + ">text</" + tag + "></body></html>");
    ChapterTextAnchor mapper(admitted, nullptr);
    std::array<char, 512> output{};
    EXPECT_FALSE(mapper.locate(epub, 0, 1, ChapterTextAnchor::Edge::Start, output.data(), output.size()));
  }
}
TEST(ChapterTextAnchor, CountsRubySourceTextAndHiddenCssLikeNativeClippingRanges) {
  auto epub =
      book("<html><body><p><ruby>A<rt>bc</rt><rp>hidden</rp></ruby><span hidden='hidden'>de</span>F</p></body></html>");
  ChapterTextAnchor mapper(admitted, nullptr);
  ChapterTextAnchor::Point point;
  ASSERT_TRUE(mapper.resolve(epub, "/body/DocFragment[1]/body/p[1]/text().0", point));
  EXPECT_EQ(point.offset, 5u);
  EXPECT_EQ(point.total, 6u);
}
