#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>

#include "booksync/server/bookorbit/AchievementSummary.h"
using namespace booksync;
namespace {
AchievementSummary decode(std::string_view raw) {
  AchievementSummary out;
  server::decodeAchievementSummary(raw, out);
  return out;
}
TEST(AchievementSource, MissingOptionalFieldIsUnsupported) {
  EXPECT_EQ(decode("{}").availability, AchievementAvailability::Unsupported);
}
TEST(AchievementSource, NullIsOffAndEmptyObjectIsUnavailable) {
  EXPECT_EQ(decode(R"({"achievements":null})").availability, AchievementAvailability::Off);
  EXPECT_EQ(decode(R"({"achievements":{}})").availability, AchievementAvailability::Unavailable);
}
TEST(AchievementSource, KnownZeroEarnedIsReady) {
  auto out = decode(R"({"achievements":{"earned":0,"total":12}})");
  EXPECT_EQ(out.availability, AchievementAvailability::Ready);
  EXPECT_EQ(out.earned, 0);
  EXPECT_EQ(out.total, 12);
}
TEST(AchievementSource, ZeroTotalAndNoAwardsIsEmpty) {
  EXPECT_EQ(decode(R"({"achievements":{"earned":0,"total":0}})").availability, AchievementAvailability::Empty);
}
TEST(AchievementSource, FullSavedFactsHaveNoInventedUnitOrProgress) {
  auto out = decode(
      R"({"achievements":{"earned":3,"total":12,"latest":{"name":"A steady week","awardedAt":"2026-11-24T12:00:00Z"},"next":{"name":"Ten reading days","currentProgress":7,"threshold":10}}})");
  ASSERT_EQ(out.availability, AchievementAvailability::Ready);
  EXPECT_STREQ(out.latest.data(), "A steady week");
  EXPECT_STREQ(out.next.data(), "Ten reading days");
  EXPECT_TRUE(out.progressKnown);
  EXPECT_EQ(out.progress, 7);
  EXPECT_EQ(out.threshold, 10);
  EXPECT_FALSE(out.unit[0]);
}
TEST(AchievementSource, InvalidProgressDoesNotEraseValidCountsOrNames) {
  auto out = decode(
      R"({"achievements":{"earned":3,"total":12,"next":{"name":"Next saved award","currentProgress":11,"threshold":10}}})");
  ASSERT_EQ(out.availability, AchievementAvailability::Ready);
  EXPECT_FALSE(out.progressKnown);
  EXPECT_STREQ(out.next.data(), "Next saved award");
}
TEST(AchievementSource, FractionalProgressIsRetained) {
  auto out =
      decode(R"({"achievements":{"earned":0,"total":3,"next":{"name":"Next","currentProgress":1.5,"threshold":2.5}}})");
  EXPECT_TRUE(out.progressKnown);
  EXPECT_DOUBLE_EQ(out.progress, 1.5);
  EXPECT_DOUBLE_EQ(out.threshold, 2.5);
}
class InvalidCounts : public testing::TestWithParam<const char*> {};
TEST_P(InvalidCounts, NeverFabricatesKnownCounts) {
  EXPECT_EQ(decode(GetParam()).availability, AchievementAvailability::Unavailable);
}
INSTANTIATE_TEST_SUITE_P(Independent, InvalidCounts,
                         testing::Values(R"({"achievements":{"earned":-1,"total":12}})",
                                         R"({"achievements":{"earned":13,"total":12}})",
                                         R"({"achievements":{"earned":0.5,"total":12}})",
                                         R"({"achievements":{"earned":0,"total":1000000000001}})",
                                         R"({"achievements":{"earned":"3","total":12}})",
                                         R"({"achievements":{"earned":true,"total":12}})"));
TEST(AchievementSource, MalformedAndTruncatedJsonRetiresPreviousData) {
  AchievementSummary out;
  out.earned = 99;
  out.latest[0] = 'X';
  EXPECT_EQ(server::decodeAchievementSummary(R"({"achievements":{"earned":3)", out),
            AchievementAvailability::Unavailable);
  EXPECT_EQ(out.earned, 0);
  EXPECT_EQ(out.latest[0], 0);
}
TEST(AchievementSource, OversizedInputIsExplicitAndRetiresPreviousData) {
  AchievementSummary out;
  out.total = 12;
  std::string raw(128 * 1024 + 1, ' ');
  EXPECT_EQ(server::decodeAchievementSummary(raw, out), AchievementAvailability::Oversize);
  EXPECT_EQ(out.total, 0);
}
}  // namespace

TEST(AchievementStream, TinyChunksPreserveTheExactSavedValue) {
  struct Input {
    std::string_view remaining;
    size_t largest = 0;
  } input{R"({"achievements":{"earned":0,"total":12}})"};
  auto read = [](void* p, char* data, size_t capacity) -> int {
    auto& x = *static_cast<Input*>(p);
    x.largest = std::max(x.largest, capacity);
    if (x.remaining.empty()) return 0;
    *data = x.remaining.front();
    x.remaining.remove_prefix(1);
    return 1;
  };
  AchievementSummary out;
  EXPECT_EQ(server::decodeAchievementSummary({read, &input}, out), AchievementAvailability::Ready);
  EXPECT_EQ(out.earned, 0);
  EXPECT_LE(input.largest, 128);
}
TEST(AchievementStream, TransportFailureCannotPublishAnEarlyCompleteObject) {
  std::string_view raw = R"({"achievements":{"earned":3,"total":12}})";
  auto read = [](void* p, char* data, size_t capacity) -> int {
    auto& x = *static_cast<std::string_view*>(p);
    if (x.empty()) return -1;
    auto n = std::min(capacity, x.size());
    std::memcpy(data, x.data(), n);
    x.remove_prefix(n);
    return int(n);
  };
  AchievementSummary out;
  EXPECT_EQ(server::decodeAchievementSummary({read, &raw}, out), AchievementAvailability::Unavailable);
  EXPECT_EQ(out.earned, 0);
}
TEST(AchievementStream, TrailingJsonAndGarbageAreRejected) {
  EXPECT_EQ(decode(R"({"achievements":{"earned":0,"total":12}} {})").availability,
            AchievementAvailability::Unavailable);
  EXPECT_EQ(decode(R"({"achievements":{"earned":0,"total":12}} garbage)").availability,
            AchievementAvailability::Unavailable);
}
