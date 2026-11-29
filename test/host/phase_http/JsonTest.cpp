#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <string>

#include "booksync/server/bookorbit/PhaseJson.h"
using booksync::server::PhaseJson;
namespace {
struct Source {
  std::string text;
  size_t at = 0, chunk = 1;
  bool fail = false;
  static int read(void* raw, char* out, size_t size) {
    auto& s = *static_cast<Source*>(raw);
    if (s.fail) return -1;
    size = std::min({size, s.chunk, s.text.size() - s.at});
    memcpy(out, s.text.data() + s.at, size);
    s.at += size;
    return int(size);
  }
};
struct JsonTest : testing::Test {
  std::array<char, 256> arena{};
};
}  // namespace
TEST_F(JsonTest, OneByteChunksPreserveEscapedAndRawUnicodeAcrossNestedUnknownFields) {
  Source s{R"({"unknown":{"nested":[null,-2.5e+3,true,"🌿"]},"text":"leaf\n\uD83C\uDF3F"})"};
  PhaseJson j(Source::read, &s, arena.data(), arena.size());
  ASSERT_TRUE(j.expect('{'));
  bool first = true;
  std::string_view key, value;
  ASSERT_TRUE(j.next(first, '}'));
  ASSERT_TRUE(j.key(key));
  EXPECT_EQ(key, "unknown");
  ASSERT_TRUE(j.skip());
  ASSERT_TRUE(j.next(first, '}'));
  ASSERT_TRUE(j.key(key));
  EXPECT_EQ(key, "text");
  ASSERT_TRUE(j.text(value, 64));
  EXPECT_EQ(value, "leaf\n🌿");
  EXPECT_FALSE(j.next(first, '}'));
  EXPECT_TRUE(j.done());
}
TEST_F(JsonTest, RejectsTruncationTrailingCommaInvalidUnicodeAndExtraTokens) {
  for (const auto& text : {"{\"a\":1", "[1,]", "{\"a\":true,}", "\"\\uD800\"", "\"\\uDC00\"", "\"\\u0000\"", "01", "1.",
                           "1e", "true false", "\"\xC0\x80\""}) {
    Source s{text};
    PhaseJson j(Source::read, &s, arena.data(), arena.size());
    EXPECT_FALSE(j.skip() && j.done()) << text;
  }
}
TEST_F(JsonTest, EnforcesArenaStringAndNestingBoundsWithoutTruncation) {
  Source s{"\"" + std::string(257, 'x') + "\""};
  PhaseJson j(Source::read, &s, arena.data(), arena.size());
  std::string_view value;
  EXPECT_FALSE(j.text(value, 1000));
  Source t{"\"12345\""};
  PhaseJson k(Source::read, &t, arena.data(), arena.size());
  EXPECT_FALSE(k.text(value, 4));
  Source u{std::string(14, '[') + "0" + std::string(14, ']')};
  PhaseJson n(Source::read, &u, arena.data(), arena.size());
  EXPECT_FALSE(n.skip());
}
TEST_F(JsonTest, UnsignedNumbersRejectOverflowFractionsAndNegativeValues) {
  for (const auto& text : {"-1", "1.0", "1e2", "18446744073709551616"}) {
    Source s{text};
    PhaseJson j(Source::read, &s, arena.data(), arena.size());
    uint64_t n = 0;
    EXPECT_FALSE(j.integer(n));
  }
  Source s{"18446744073709551615"};
  PhaseJson j(Source::read, &s, arena.data(), arena.size());
  uint64_t n = 0;
  ASSERT_TRUE(j.integer(n));
  EXPECT_EQ(n, UINT64_MAX);
  EXPECT_TRUE(j.done());
}
TEST_F(JsonTest, ReadFailureCannotMasqueradeAsCleanEof) {
  Source s{"true"};
  s.fail = true;
  PhaseJson j(Source::read, &s, arena.data(), arena.size());
  EXPECT_FALSE(j.skip() && j.done());
}
