#include <gtest/gtest.h>

#include <cstring>

#include "booksync/ui/widgets/Dust.h"
#include "booksync/ui/WidgetChrome.h"
using namespace booksync;
namespace {
DustWidget known() {
  DustWidget value;
  value.status.state = TimeCardState::Ready;
  value.book.key.provenance = {1, 1, 0, 0};
  std::strcpy(value.book.title.data(), "The Slow Road");
  value.files = 12;
  value.totalBytes = 48ull * 1024 * 1024;
  value.nextToken = 7;
  value.fileAgeKnown = true;
  value.fileAgeDays = 184;
  return value;
}
}  // namespace
class DustStateTest : public testing::TestWithParam<TimeCardState> {};
TEST_P(DustStateTest, ExplicitSourceStateIsIndependent) {
  auto value = known();
  value.status.state = GetParam();
  EXPECT_EQ(widgets::Dust::dustState(value), GetParam());
}
INSTANTIATE_TEST_SUITE_P(EveryState, DustStateTest,
                         testing::Values(TimeCardState::Ready, TimeCardState::Empty, TimeCardState::NotSaved,
                                         TimeCardState::Off, TimeCardState::Unsupported, TimeCardState::Unavailable,
                                         TimeCardState::Oversize));
TEST(DustWidget, StaleAndUnknownOrZeroFileAgeDoNotEraseAProvenPool) {
  auto value = known();
  value.status.stale = true;
  EXPECT_EQ(widgets::Dust::dustState(value), TimeCardState::Ready);
  value.fileAgeKnown = false;
  EXPECT_EQ(widgets::Dust::dustState(value), TimeCardState::Ready);
  value.fileAgeKnown = true;
  value.fileAgeDays = 0;
  EXPECT_EQ(widgets::Dust::dustState(value), TimeCardState::Ready);
}
TEST(DustWidget, InvalidOrOversizedFactsCannotCreateActions) {
  auto value = known();
  value.status.bytes = sizeof(value) + 1;
  EXPECT_EQ(widgets::Dust::dustState(value), TimeCardState::Oversize);
  value = known();
  value.nextToken = 0;
  EXPECT_EQ(widgets::Dust::dustState(value), TimeCardState::Unavailable);
  value = known();
  value.files = 0;
  EXPECT_EQ(widgets::Dust::dustState(value), TimeCardState::Unavailable);
  value = known();
  value.book.title.back() = 'x';
  EXPECT_EQ(widgets::Dust::dustState(value), TimeCardState::Oversize);
  value = known();
  value.fileAgeDays = 4000001;
  EXPECT_EQ(widgets::Dust::dustState(value), TimeCardState::Oversize);
}
TEST(DustWidget, MainSizeUsesApprovedColumnsAndVisibleFiftyPixelActions) {
  widgets::DustDrawing drawing;
  auto value = known();
  ASSERT_TRUE(widgets::Dust::layoutDust(value, {448, 104, 20, false, true}, drawing));
  EXPECT_EQ(drawing.cover.width, 38);
  EXPECT_EQ(drawing.cover.height, 60);
  EXPECT_EQ(drawing.title.x, 58);
  EXPECT_EQ(drawing.open.width, 58);
  EXPECT_EQ(drawing.next.width, 64);
  EXPECT_EQ(drawing.open.height, 50);
  EXPECT_EQ(drawing.next.height, 50);
  EXPECT_LE(drawing.next.x + drawing.next.width, 438);
}
TEST(DustWidget, SmallAndTextProfilesNeverExposeInvisibleTargets) {
  widgets::DustDrawing drawing;
  auto value = known();
  EXPECT_FALSE(widgets::Dust::layoutDust(value, {300, 104, 20, false, true}, drawing));
  EXPECT_EQ(drawing.open.width, 0);
  EXPECT_FALSE(widgets::Dust::layoutDust(value, {448, 88, 20, false, true}, drawing));
  EXPECT_EQ(drawing.next.width, 0);
  EXPECT_FALSE(widgets::Dust::layoutDust(value, {448, 104, 20, true, false}, drawing));
}
TEST(DustWidget, OnlyUnavailableAndOversizeExposeRetryWhenItFits) {
  widgets::DustDrawing drawing;
  auto value = known();
  for (auto state : {TimeCardState::Empty, TimeCardState::NotSaved, TimeCardState::Off, TimeCardState::Unsupported,
                     TimeCardState::Unavailable, TimeCardState::Oversize}) {
    value.status.state = state;
    ASSERT_TRUE(widgets::Dust::layoutDust(value, {448, 104, 20, false, true}, drawing));
    EXPECT_EQ(drawing.open.width, 0);
    EXPECT_EQ(drawing.next.width, 0);
    EXPECT_EQ(drawing.retryTarget.width,
              state == TimeCardState::Unavailable || state == TimeCardState::Oversize ? 60 : 0);
  }
}
TEST(DustWidget, StaleCaptionHasItsOwnLineBelowMetadata) {
  auto value = known();
  value.status.stale = true;
  widgets::DustDrawing drawing;
  ASSERT_TRUE(widgets::Dust::layoutDust(value, {448, 104, 20, false, true}, drawing));
  EXPECT_GE(drawing.saved.y, drawing.poolCaption.y + drawing.poolCaption.height);
  EXPECT_EQ(drawing.saved.height, 11);
  EXPECT_LE(drawing.saved.y + drawing.saved.height + WidgetInset, 104);
  EXPECT_LE(drawing.saved.y + drawing.saved.height, 104);
}
