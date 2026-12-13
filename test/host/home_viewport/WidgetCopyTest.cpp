#include <gtest/gtest.h>

#include "booksync/system/WidgetCopy.h"
TEST(WidgetCopy, EveryWidgetUsesCompleteSharedOffAndUnsupportedReasons) {
  using namespace booksync;
  EXPECT_EQ(widgetStateCopy(WidgetState::Off), StrId::STR_HOME_SOURCE_OFF);
  EXPECT_EQ(widgetStateCopy(WidgetState::Unsupported), StrId::STR_HOME_SOURCE_UNSUPPORTED);
  EXPECT_NE(widgetStateCopy(WidgetState::NotSaved), widgetStateCopy(WidgetState::Empty));
  EXPECT_EQ(widgetStateCopy(WidgetState::Oversize), widgetStateCopy(WidgetState::Error));
}

TEST(WidgetCopy, HomeFooterCentresThePageLabelOnly) {
  const auto slot = booksync::homeFooterSlot(0, 480, 40);
  EXPECT_EQ(slot.x, 220);
  EXPECT_EQ(slot.width, 40);
  EXPECT_EQ(slot.x - 0, 480 - (slot.x + slot.width));
  // A label wider than the band is clamped to it, never off-centre.
  const auto wide = booksync::homeFooterSlot(10, 100, 300);
  EXPECT_EQ(wide.x, 10);
  EXPECT_EQ(wide.width, 100);
}

TEST(WidgetCopy, UnsetClockIsAShortPlaceholderNotAMessage) {
  EXPECT_EQ(booksync::homeClockUnknownCopy(), StrId::STR_HOME_CLOCK_UNKNOWN);
  EXPECT_NE(booksync::homeClockUnknownCopy(), StrId::STR_HOME_CLOCK_EMPTY);
}

TEST(WidgetCopy, LightHasItsApprovedLiteralUnsupportedReason) {
  EXPECT_EQ(booksync::lightUnsupportedCopy(), StrId::STR_HOME_LIGHT_UNSUPPORTED);
}

TEST(WidgetCopy, CardHomeSaysWhatToDoNotAStorageTerm) {
  using namespace booksync;
  // Never the generic "Not saved yet" on a card: every kind says what fills it.
  for (auto kind : {WidgetKind::Continue, WidgetKind::Streak, WidgetKind::Week, WidgetKind::Goal, WidgetKind::Sync,
                    WidgetKind::Shelf, WidgetKind::Discover, WidgetKind::Lists, WidgetKind::Library}) {
    EXPECT_NE(homeCardCopy(kind, WidgetState::NotSaved), StrId::STR_HOME_NOT_SAVED);
    EXPECT_NE(homeCardCopy(kind, WidgetState::Empty), StrId::STR_HOME_NOT_SAVED);
  }
  EXPECT_EQ(homeCardCopy(WidgetKind::Streak, WidgetState::NotSaved), StrId::STR_HOME_CARD_READ_TO_START);
  EXPECT_EQ(homeCardCopy(WidgetKind::Shelf, WidgetState::NotSaved), StrId::STR_HOME_CARD_SYNC_TO_LOAD);
  EXPECT_EQ(homeCardCopy(WidgetKind::Shelf, WidgetState::Empty), StrId::STR_HOME_CARD_NOTHING_YET);
  EXPECT_EQ(homeCardCopy(WidgetKind::Goal, WidgetState::NotSaved), StrId::STR_HOME_CARD_GOAL_SYNC);
  EXPECT_EQ(homeCardCopy(WidgetKind::Continue, WidgetState::Empty), StrId::STR_HOME_CARD_NO_BOOK_OPEN);
  // Loading and failures keep the shared copy.
  EXPECT_EQ(homeCardCopy(WidgetKind::Shelf, WidgetState::Loading), StrId::STR_HOME_LOADING);
  EXPECT_EQ(homeCardCopy(WidgetKind::Shelf, WidgetState::Error), StrId::STR_HOME_WIDGET_ERROR);
}

TEST(WidgetCopy, FinishedSyncWithUnsetClockSaysSyncedNotAnError) {
  using namespace booksync;
  // After a successful sync on a reader whose clock is not set yet, the card
  // must report the sync, not "Not connected yet" or a widget data error.
  EXPECT_EQ(homeSyncCardCopy(SyncIssue::ClockUnknown, TimeCardState::Ready), StrId::STR_HOME_SYNC_COMPLETE);
  EXPECT_NE(homeSyncCardCopy(SyncIssue::ClockUnknown, TimeCardState::Ready), StrId::STR_HOME_WIDGET_DATA_ERROR);
  EXPECT_EQ(homeSyncCardCopy(SyncIssue::NotConnected, TimeCardState::NotSaved), StrId::STR_HOME_SYNC_NOT_CONNECTED);
  EXPECT_EQ(homeSyncCardCopy(SyncIssue::NoSavedResult, TimeCardState::Empty), StrId::STR_HOME_CARD_NOT_SYNCED);
  EXPECT_EQ(homeSyncCardCopy(SyncIssue::WifiFailed, TimeCardState::Empty), StrId::STR_SYNC_WIFI_FAILED);
  EXPECT_EQ(homeSyncCardCopy(SyncIssue::SignInRequired, TimeCardState::NotSaved), StrId::STR_ACCOUNT_SIGN_IN_AGAIN);
}
