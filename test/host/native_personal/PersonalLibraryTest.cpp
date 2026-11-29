#include <gtest/gtest.h>

#include "booksync/interface/PersonalWidgets.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/storage/Index.h"
using namespace booksync;
using namespace booksync::storage;
namespace {
class PersonalLibraryTest : public testing::Test {
 protected:
  IndexRecord record{};
  void SetUp() override { card = {}; }
  void row(unsigned n) {
    record = {};
    std::snprintf(record.path.data(), record.path.size(), "/books/%05u.epub", n);
    std::snprintf(record.title.data(), record.title.size(), "Saved book");
  }
};
TEST_F(PersonalLibraryTest, PersonalLibraryGetterAndRetirementNeverReadCard) {
  leaveLocalLibrary();
  Index saved{{"/.booksync/device.index", "/.booksync/device.index.tmp", "/.booksync/device.index.bak"},
              "/.booksync/device.a",
              "/.booksync/device.b"};
  ASSERT_TRUE(saved.begin({7, 1, 0, 9}));
  row(0);
  ASSERT_TRUE(saved.append(record));
  ASSERT_TRUE(saved.commit());
  publishClockStatus({ClockEvidence::Synchronized, 1795789920, 0, {2026, 11, 27, 5, 14, 32, 0}});
  enterLocalLibrary();
  WindowBatchRequest batch;
  batch.count = 1;
  batch.windows[0] = {0, 1, LibraryBytes, WindowSource::OnDevice};
  batch.personalWidgets = 1;
  ASSERT_TRUE(offlineLibrary().requestBatch(batch));
  for (unsigned i = 0; i < 20; ++i) workLocalLibrary();
  PersonalWidgetBatch result;
  card.events.clear();
  offlineLibrary().readPersonalWidgets(result);
  EXPECT_EQ(result.requested, 1);
  EXPECT_EQ(result.highlight.status.state, PersonalCardState::NotSaved);
  const auto publication = result.publication;
  EXPECT_GT(publication, 0u);
  for (unsigned i = 0; i < 20; ++i) offlineLibrary().readPersonalWidgets(result);
  EXPECT_TRUE(card.events.empty());
  AccountView account;
  account.ticket = {7, 9};
  publishAccountView(account);
  offlineLibrary().readPersonalWidgets(result);
  EXPECT_EQ(result.publication, 0u);
  EXPECT_TRUE(card.events.empty());
  for (unsigned i = 0; i < 20; ++i) workLocalLibrary();
  offlineLibrary().readPersonalWidgets(result);
  EXPECT_GT(result.publication, publication);
  leaveLocalLibrary();
  card.events.clear();
  offlineLibrary().readPersonalWidgets(result);
  EXPECT_EQ(result.publication, 0u);
  EXPECT_TRUE(card.events.empty());
  publishClockStatus({});
  publishAccountView({});
}

}  // namespace

#include <cstdlib>
#include <ctime>

#include "booksync/services/Clock.h"
TEST_F(PersonalLibraryTest, HistoricalZoneChangeRetiresEvenWhenCurrentOffsetAndDateMatch) {
  const char* prior = getenv("TZ");
  const bool had = prior;
  const std::string old = prior ? prior : "";
  struct Reset {
    bool had;
    std::string old;
    ~Reset() {
      leaveLocalLibrary();
      if (had)
        setenv("TZ", old.c_str(), 1);
      else
        unsetenv("TZ");
      tzset();
      publishClockStatus({});
    }
  } reset{had, old};
  setenv("TZ", "EST5EDT,M3.2.0,M11.1.0", 1);
  tzset();
  tm date{};
  date.tm_year = 126;
  date.tm_mon = 2;
  date.tm_mday = 9;
  date.tm_hour = 12;
  date.tm_isdst = -1;
  const auto clock = projectClock(ClockEvidence::LiveRtc, mktime(&date), {2026, 3, 9, 1, 12, 0, 0});
  ASSERT_TRUE(clock.hasDateTime());
  Index saved{{"/.booksync/device.index", "/.booksync/device.index.tmp", "/.booksync/device.index.bak"},
              "/.booksync/device.a",
              "/.booksync/device.b"};
  ASSERT_TRUE(saved.begin({7, 1, 0, 9}));
  row(0);
  ASSERT_TRUE(saved.append(record));
  ASSERT_TRUE(saved.commit());
  publishClockStatus(clock);
  enterLocalLibrary();
  WindowBatchRequest batch;
  batch.count = 1;
  batch.windows[0] = {0, 1, LibraryBytes, WindowSource::OnDevice};
  batch.personalWidgets = personalWidgetBit(PersonalWidget::YearAgo);
  ASSERT_TRUE(offlineLibrary().requestBatch(batch));
  for (unsigned i = 0; i < 20; ++i) workLocalLibrary();
  PersonalWidgetBatch result;
  offlineLibrary().readPersonalWidgets(result);
  ASSERT_GT(result.publication, 0u);
  // Both zones have UTC-4 now. The historical day was 23 hours only in the first.
  setenv("TZ", "AST4", 1);
  tzset();
  card.events.clear();
  publishClockStatus(clock);
  offlineLibrary().readPersonalWidgets(result);
  EXPECT_EQ(result.publication, 0u);
  EXPECT_TRUE(card.events.empty());
}
