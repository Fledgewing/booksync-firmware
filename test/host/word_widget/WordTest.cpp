// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <cstring>

#include "booksync/services/widgets/Word.h"
#include "booksync/ui/widgets/Word.h"
using namespace booksync;
namespace {
LookupPoolValue saved() {
  LookupPoolValue v;
  v.state = LookupPoolState::Ready;
  v.revision = 7;
  v.total = 3;
  std::snprintf(v.word.data(), v.word.size(), "luminous");
  return v;
}
}  // namespace
TEST(WordProjection, ExactCapturedWordAndRevisionAreTheOnlyNativeV1Claims) {
  WordWidget out;
  WordProjection o;
  o.lookupAvailable = true;
  projectWordWidget(saved(), o, out);
  EXPECT_EQ(out.state, StatsCardState::Ready);
  EXPECT_STREQ(out.word.data(), "luminous");
  EXPECT_EQ(out.revision, 7u);
  EXPECT_EQ(out.total, 3u);
  EXPECT_TRUE(out.canLookup);
}
TEST(WordProjection, UnknownClockRetiresWordInsteadOfChoosingAFalseDay) {
  auto o = WordProjection{};
  o.dateKnown = false;
  WordWidget out;
  projectWordWidget(saved(), o, out);
  EXPECT_EQ(out.state, StatsCardState::NotSaved);
  EXPECT_EQ(out.word[0], 0);
  EXPECT_FALSE(out.canLookup);
}
TEST(WordProjection, MissingAndCompleteEmptyAreDistinct) {
  auto source = saved();
  WordWidget out;
  source.state = LookupPoolState::NotSaved;
  projectWordWidget(source, {}, out);
  EXPECT_EQ(out.state, StatsCardState::NotSaved);
  source.state = LookupPoolState::Empty;
  projectWordWidget(source, {}, out);
  EXPECT_EQ(out.state, StatsCardState::Empty);
}
TEST(WordProjection, StaleKeepsTheFullWordAndOnlyProvenAge) {
  auto o = WordProjection{};
  o.stale = o.ageKnown = true;
  o.ageDays = 2;
  WordWidget out;
  projectWordWidget(saved(), o, out);
  EXPECT_STREQ(out.word.data(), "luminous");
  EXPECT_TRUE(out.stale);
  EXPECT_EQ(out.ageDays, 2u);
  o.ageKnown = false;
  projectWordWidget(saved(), o, out);
  EXPECT_FALSE(out.ageKnown);
  EXPECT_EQ(out.ageDays, 0u);
}
TEST(WordProjection, BrokenIdentityAndUtf8FailClosed) {
  WordWidget out;
  auto source = saved();
  source.revision = 0;
  projectWordWidget(source, {}, out);
  EXPECT_EQ(out.state, StatsCardState::Unavailable);
  source = saved();
  source.word[0] = char(0xc0);
  projectWordWidget(source, {}, out);
  EXPECT_EQ(out.state, StatsCardState::Unavailable);
  source = saved();
  source.word.fill('x');
  projectWordWidget(source, {}, out);
  EXPECT_EQ(out.state, StatsCardState::Unavailable);
}
TEST(WordProjection, MaximumUtf8WordIsNotTruncated) {
  auto source = saved();
  for (unsigned i = 0; i < 96; ++i) std::memcpy(source.word.data() + i * 4, "\xf0\x9f\x8c\x99", 4);
  source.word[384] = 0;
  WordWidget out;
  projectWordWidget(source, {}, out);
  EXPECT_EQ(out.state, StatsCardState::Ready);
  EXPECT_EQ(out.word, source.word);
}
class WordStates : public testing::TestWithParam<StatsCardState> {};
TEST_P(WordStates, EachApprovedStateRetiresPreviousWordAndCommands) {
  WordProjection o;
  o.availability = GetParam();
  WordWidget out;
  projectWordWidget(saved(), o, out);
  EXPECT_EQ(out.state, GetParam());
  if (GetParam() != StatsCardState::Ready) {
    EXPECT_EQ(out.word[0], 0);
    EXPECT_FALSE(out.canLookup);
  }
}
INSTANTIATE_TEST_SUITE_P(Approved, WordStates,
                         testing::Values(StatsCardState::Ready, StatsCardState::Empty, StatsCardState::NotSaved,
                                         StatsCardState::Off, StatsCardState::Unsupported, StatsCardState::Unavailable,
                                         StatsCardState::Oversize));
TEST(WordDrawing, NativeLookupHasOneFittedFiftyPixelTarget) {
  WordProjection o;
  o.lookupAvailable = true;
  WordWidget out;
  projectWordWidget(saved(), o, out);
  widgets::WordDrawing d;
  ASSERT_TRUE(widgets::Word::layoutWord(out, {220, 104, 16, false, true}, d));
  EXPECT_GE(d.lookup.width, 50);
  // Inline lookup shares the attribution row, not a separate boxed button.
  EXPECT_EQ(d.lookup.height, 26);
  EXPECT_LE(d.lookup.x, d.source.x);
  EXPECT_GE(d.lookup.x + d.lookup.width, d.source.x + d.source.width);
  EXPECT_LE(d.lookup.y, d.source.y);
  EXPECT_GE(d.lookup.y + d.lookup.height, d.source.y + d.source.height);
  EXPECT_LE(d.word.y + d.word.height, d.lookup.y);
  EXPECT_LE(d.lookup.y + d.lookup.height, 104 - 4);
}
TEST(WordDrawing, UnsupportedNativeLookupDoesNotCreateACommand) {
  WordWidget out;
  projectWordWidget(saved(), {}, out);
  widgets::WordDrawing d;
  ASSERT_TRUE(widgets::Word::layoutWord(out, {224, 108, 16, false, false}, d));
  EXPECT_EQ(d.lookup.width, 0);
}
TEST(WordDrawing, X3AndTooSmallCardsHaveNoInvisibleCommands) {
  WordWidget out;
  projectWordWidget(saved(), {}, out);
  widgets::WordDrawing d;
  EXPECT_FALSE(widgets::Word::layoutWord(out, {224, 108, 16, true, true}, d));
  EXPECT_EQ(d.retryTarget.width, 0);
  EXPECT_FALSE(widgets::Word::layoutWord(out, {224, 90, 16, false, false}, d));
  EXPECT_EQ(d.lookup.width, 0);
}

TEST(WordContext, OptionalPluginFieldsAreBoundedUtf8AndClearWithTheWord) {
  WordWidget value;
  value.state = StatsCardState::Ready;
  value.revision = 1;
  value.total = 1;
  std::snprintf(value.word.data(), value.word.size(), "luminous");
  std::snprintf(value.definition.data(), value.definition.size(), "A luminous path crossed the garden.");
  std::snprintf(value.origin.data(), value.origin.size(), "The Orchard Map");
  EXPECT_EQ(widgets::Word::wordCardState(value), StatsCardState::Ready);
  value.origin.fill('x');
  EXPECT_EQ(widgets::Word::wordCardState(value), StatsCardState::Unavailable);
  value.origin.fill(0);
  value.definition[0] = char(0xc0);
  EXPECT_EQ(widgets::Word::wordCardState(value), StatsCardState::Unavailable);
  value.clear();
  EXPECT_FALSE(value.definition[0]);
  EXPECT_FALSE(value.origin[0]);
}
