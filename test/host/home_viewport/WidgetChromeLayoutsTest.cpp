#include <gtest/gtest.h>

#include "booksync/ui/WidgetChrome.h"
#include "booksync/ui/widgets/Achievements.h"
#include "booksync/ui/widgets/Battery.h"
#include "booksync/ui/widgets/Buddy.h"
#include "booksync/ui/widgets/Clock.h"
#include "booksync/ui/widgets/Dust.h"
#include "booksync/ui/widgets/Highlight.h"
#include "booksync/ui/widgets/Light.h"
#include "booksync/ui/widgets/Sync.h"
#include "booksync/ui/widgets/Word.h"
#include "booksync/ui/widgets/YearAgo.h"
using namespace booksync;
TEST(WidgetChrome, ActualMalformedWidgetLayoutsKeepRetryInsideCard) {
  for (int h : {108, 224}) {
    WidgetBox box{456, h};
    auto inside = [&](WidgetCell c) {
      ASSERT_GT(c.width, 0);
      EXPECT_GE(c.y, 30);
      EXPECT_LE(c.y + c.height, h - 8);
    };
    BatteryWidgetValue battery;
    ++battery.bytes;
    widgets::BatteryDrawing bd;
    ASSERT_TRUE(widgets::Battery::layoutBattery(battery, box, bd));
    inside(bd.retryTarget);
    WordWidget word;
    ++word.bytes;
    widgets::WordDrawing wd;
    ASSERT_TRUE(widgets::Word::layoutWord(word, box, wd));
    inside(wd.retryTarget);
    BuddyWidget buddy;
    ++buddy.bytes;
    widgets::BuddyDrawing bud;
    ASSERT_TRUE(widgets::Buddy::layoutBuddy(buddy, box, bud));
    inside(bud.retryTarget);
    AchievementWidget award;
    ++award.status.bytes;
    widgets::AchievementDrawing ad;
    ASSERT_TRUE(widgets::Achievements::layoutAwards(award, box, ad));
    inside(ad.retryTarget);
    DustWidget dust;
    ++dust.status.bytes;
    widgets::DustDrawing dd;
    ASSERT_TRUE(widgets::Dust::layoutDust(dust, box, dd));
    inside(dd.retryTarget);
    YearAgoWidget dated;
    ++dated.status.bytes;
    widgets::YearAgoDrawing yd;
    ASSERT_TRUE(widgets::YearAgo::layoutDated(dated, box, yd));
    inside(yd.retryTarget);
    HighlightWidget highlight;
    ++highlight.status.bytes;
    widgets::HighlightDrawing hd;
    ASSERT_TRUE(widgets::Highlight::layoutHighlight(highlight, box, hd));
    inside(hd.retryTarget);
    LightWidget light;
    ++light.status.bytes;
    widgets::LightDrawing ld;
    ASSERT_TRUE(widgets::Light::layoutLight(light, box, ld));
    inside(ld.retryTarget);
    SyncWidget sync;
    ++sync.status.bytes;
    widgets::SyncDrawing sd;
    ASSERT_TRUE(widgets::Sync::layoutSync(sync, box, sd));
    inside(sd.action);
    ClockWidget clock;
    ++clock.status.bytes;
    widgets::TimeDrawing td;
    ASSERT_TRUE(widgets::Clock::layoutTime(clock, box, td));
    bool retry = false;
    for (unsigned n = 0; n < td.count; ++n)
      if (td.marks[n].line == widgets::TimeLine::Retry) {
        inside(td.marks[n].cell);
        retry = true;
      }
    EXPECT_TRUE(retry);
  }
}
