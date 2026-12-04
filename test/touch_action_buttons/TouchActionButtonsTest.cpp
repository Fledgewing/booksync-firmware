#include <gtest/gtest.h>

#include "TouchActionButtons.h"
#include <GfxRenderer.h>

namespace {
constexpr int padding = TouchActionButtons::kDefaultGap / 2;
const auto actions = TouchActionButtons::vertical(Rect{20, 656, 440, 128}, 2);
}  // namespace

TEST(TouchActionButtons, AcceptsStickyLaterContactWithExplicitPadding) {
  // Recorded from Sticky: a valid tap just below Later's visible bottom at y=784.
  EXPECT_EQ(TouchActionButtons::indexAt(actions, 207, 789), -1);
  EXPECT_EQ(TouchActionButtons::indexAt(actions, 207, 789, padding), 1);
}

TEST(TouchActionButtons, PaddingStaysBoundedAndDoesNotMergeActions) {
  EXPECT_EQ(TouchActionButtons::indexAt(actions, 240, 719, padding), 0);
  EXPECT_EQ(TouchActionButtons::indexAt(actions, 240, 720, padding), 1);
  EXPECT_EQ(TouchActionButtons::indexAt(actions, 240, 791, padding), 1);
  EXPECT_EQ(TouchActionButtons::indexAt(actions, 240, 792, padding), -1);
  EXPECT_EQ(TouchActionButtons::indexAt(actions, 11, 756, padding), -1);
  EXPECT_EQ(TouchActionButtons::indexAt(actions, 12, 756, padding), 1);
}

TEST(TouchActionButtons, PaddingDoesNotActivateAnEmptyLayout) {
  const auto empty = TouchActionButtons::vertical(Rect{}, 2);
  EXPECT_EQ(TouchActionButtons::indexAt(empty, 0, 0, padding), -1);
}

TEST(TouchActionButtons, HorizontalPairSharesVisibleAndTouchGeometry) {
  const auto pair = TouchActionButtons::horizontal(Rect{18, 200, 444, 50}, 2, 14);
  ASSERT_EQ(pair.count, 2);
  EXPECT_EQ(pair.buttons[0].width, 215);
  EXPECT_EQ(pair.buttons[1].x, 247);
  EXPECT_EQ(TouchActionButtons::indexAt(pair, 232, 225), 0);
  EXPECT_EQ(TouchActionButtons::indexAt(pair, 233, 225), -1);
  EXPECT_EQ(TouchActionButtons::indexAt(pair, 247, 225), 1);
  EXPECT_EQ(TouchActionButtons::indexAt(pair, 462, 225), -1);
}

// Pinned mockups.html: 1.5px action border, Classic shadow spread 2/5px;
// X3 outline 2px with offset 3px. Test the actual submitted draw geometry.
TEST(TouchActionButtons, ClassicFocusHasThreePixelStrokeTwoPixelGapAndExpandedCapsule) {
  GfxRenderer renderer;
  const auto layout = TouchActionButtons::horizontal(Rect{20, 100, 200, 50}, 1);
  const char* labels[] = {""};
  TouchActionButtons::draw(renderer, layout, labels, -1, 0, 0, TouchActionButtons::Appearance::Rounded, false);
  ASSERT_EQ(renderer.roundedCount, 2u);
  const auto& border = renderer.rounded[0];
  EXPECT_EQ(border.stroke, 2);
  EXPECT_EQ(border.radius, 25);
  const auto& focus = renderer.rounded[1];
  EXPECT_EQ(focus.x, 15);
  EXPECT_EQ(focus.y, 95);
  EXPECT_EQ(focus.width, 210);
  EXPECT_EQ(focus.height, 60);
  EXPECT_EQ(focus.stroke, 3);
  EXPECT_EQ(focus.radius, 30);
}

TEST(TouchActionButtons, X3RetainsSquareTwoPixelFocusWithThreePixelGap) {
  GfxRenderer renderer;
  const auto layout = TouchActionButtons::horizontal(Rect{20, 100, 200, 44}, 1);
  const char* labels[] = {""};
  TouchActionButtons::draw(renderer, layout, labels, -1, 0, 0, TouchActionButtons::Appearance::Text, false);
  ASSERT_EQ(renderer.roundedCount, 2u);
  EXPECT_EQ(renderer.rounded[0].stroke, 2);
  EXPECT_EQ(renderer.rounded[1].x, 15);
  EXPECT_EQ(renderer.rounded[1].stroke, 2);
  EXPECT_EQ(renderer.rounded[1].radius, 0);
}

TEST(TouchActionButtons, ProHasActionBorderWithoutButtonNavigationFocus) {
  GfxRenderer renderer;
  const auto layout = TouchActionButtons::horizontal(Rect{20, 100, 200, 50}, 1);
  const char* labels[] = {""};
  TouchActionButtons::draw(renderer, layout, labels, -1, 0, 0, TouchActionButtons::Appearance::Rounded, true);
  ASSERT_EQ(renderer.roundedCount, 1u);
  EXPECT_EQ(renderer.rounded[0].stroke, 2);
  EXPECT_EQ(renderer.rounded[0].radius, 25);
}

TEST(TouchActionButtons, WidgetCardAndWhiteHeroActionUseTheirOwnCssRadiiAndOffsets) {
  GfxRenderer renderer;
  TouchActionButtons::drawFocus(renderer, Rect{20, 100, 224, 108}, BookSyncStyle::FocusKind::Card, 9);
  TouchActionButtons::drawFocus(renderer, Rect{40, 140, 108, 50}, BookSyncStyle::FocusKind::WidgetAction, 23, false, false);
  ASSERT_EQ(renderer.roundedCount, 2u);
  EXPECT_EQ(renderer.rounded[0].x, 15);
  EXPECT_EQ(renderer.rounded[0].stroke, 2);
  EXPECT_EQ(renderer.rounded[0].radius, 14);
  EXPECT_EQ(renderer.rounded[1].x, 36);
  EXPECT_EQ(renderer.rounded[1].stroke, 2);
  EXPECT_EQ(renderer.rounded[1].radius, 27);
  EXPECT_FALSE(renderer.rounded[1].black);
}

TEST(TouchActionButtons, SeriesSurfaceKeepsItsSeparateOnePixelBorderAndTwoPixelFocus) {
  GfxRenderer renderer;
  const auto layout = TouchActionButtons::horizontal(Rect{20, 100, 200, 50}, 1);
  const char* labels[] = {""};
  TouchActionButtons::draw(renderer, layout, labels, -1, 0, 0, TouchActionButtons::Appearance::Rounded, false,
                           BookSyncStyle::ActionKind::Surface);
  ASSERT_EQ(renderer.roundedCount, 2u);
  EXPECT_EQ(renderer.rounded[0].stroke, 1);
  EXPECT_EQ(renderer.rounded[0].radius, 24);
  EXPECT_EQ(renderer.rounded[1].x, 16);
  EXPECT_EQ(renderer.rounded[1].stroke, 2);
  EXPECT_EQ(renderer.rounded[1].radius, 28);
}

TEST(TouchActionButtons, X3SeriesSurfaceRetainsItsTwoPixelGap) {
  GfxRenderer renderer;
  const auto layout = TouchActionButtons::horizontal(Rect{20, 100, 200, 44}, 1);
  const char* labels[] = {""};
  TouchActionButtons::draw(renderer, layout, labels, -1, 0, 0, TouchActionButtons::Appearance::Text, false,
                           BookSyncStyle::ActionKind::Surface);
  ASSERT_EQ(renderer.roundedCount, 2u);
  EXPECT_EQ(renderer.rounded[1].x, 16);
  EXPECT_EQ(renderer.rounded[1].stroke, 2);
  EXPECT_EQ(renderer.rounded[1].radius, 0);
}
