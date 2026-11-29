#include <gtest/gtest.h>

#include "booksync/services/widgets/AchievementsWorker.h"
#include "booksync/ui/WidgetHost.h"
using namespace booksync;
namespace {
class SavedAdapter : public ServerAdapter {
 public:
  unsigned requests = 0;
  mutable unsigned reads = 0;
  uint64_t revision = 1;
  bool stale = false;
  AchievementSummary value{};
  Capabilities capabilities() const override { return {}; }
  Snapshot cachedSnapshot() const override { return {}; }
  CommandStatus deliver(const SyncWriterToken&, Intent) override { return CommandStatus::Unavailable; }
  bool requestAchievementSummary(uint32_t owner) override {
    ++requests;
    return owner == 7;
  }
  bool cachedAchievementSummary(uint32_t owner, AchievementSummary& out, uint64_t& rev,
                                bool& savedStale) const override {
    ++reads;
    out = value;
    rev = revision;
    savedStale = stale;
    return owner == 7;
  }
};
TEST(AwardsWorker, UsesOneRequestedSavedProjectionAndRetiresItsAccount) {
  SavedAdapter source;
  source.value.availability = AchievementAvailability::Ready;
  source.value.earned = 3;
  source.value.total = 12;
  AchievementsWorker worker;
  worker.begin();
  EXPECT_TRUE(worker.tick(&source, {7, 3}, {}));
  EXPECT_EQ(source.requests, 1);
  EXPECT_EQ(worker.value().earned, 3);
  EXPECT_FALSE(worker.tick(&source, {7, 3}, {}));
  EXPECT_EQ(source.requests, 1);
  EXPECT_TRUE(worker.tick(&source, {8, 4}, {}));
  EXPECT_EQ(worker.value().earned, 0);
  EXPECT_NE(worker.value().status.state, TimeCardState::Ready);
  worker.retire();
  const auto reads = source.reads;
  EXPECT_FALSE(worker.tick(&source, {7, 3}, {}));
  EXPECT_EQ(source.reads, reads);
}
TEST(AwardsWorker, UnknownAccountDoesNotAcquireOrReadASavedSource) {
  SavedAdapter source;
  AchievementsWorker worker;
  worker.begin();
  worker.tick(&source, {}, {});
  EXPECT_EQ(source.requests, 0);
  EXPECT_EQ(source.reads, 0);
  EXPECT_EQ(worker.value().status.state, TimeCardState::NotSaved);
}
TEST(AwardsWorker, RevisionAndStaleChangesRepublishWithoutInventingAwards) {
  SavedAdapter source;
  source.value.availability = AchievementAvailability::Ready;
  source.value.total = 12;
  AchievementsWorker worker;
  worker.begin();
  worker.tick(&source, {7, 3}, {});
  source.stale = true;
  ++source.revision;
  EXPECT_TRUE(worker.tick(&source, {7, 3}, {}));
  EXPECT_EQ(worker.value().earned, 0);
  EXPECT_TRUE(worker.value().status.stale);
}
class Fixture : public Library {
 public:
  HomePage page{};
  LibraryWindow publication{};
  AchievementWidget saved{};
  DeliveryTicket account{7, 3};
  WindowBatchRequest requested{};
  unsigned batches = 0, commands = 0;
  mutable unsigned awardReads = 0, windowReads = 0;
  Fixture() {
    page.revision = 1;
    page.cols = 2;
    page.rows = 6;
    page.pages = 1;
    page.count = 2;
    for (unsigned i = 0; i < 2; ++i)
      page.widgets[i] = {WidgetKind::Achievements, WindowSource::Unknown, 0, uint8_t(i), 2, 1};
    saved.status.state = TimeCardState::Ready;
    saved.account = account;
    saved.earned = 3;
    saved.total = 12;
    publication.publication = 1;
  }
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  HomePage homePage() const override { return page; }
  AccountView accountView() const override {
    AccountView value;
    value.ticket = account;
    return value;
  }
  bool requestHomePage(uint8_t) override { return true; }
  bool requestBatch(WindowBatchRequest batch) override {
    requested = batch;
    ++batches;
    ++publication.publication;
    publication.windowCount = batch.count;
    for (unsigned i = 0; i < batch.count; ++i) {
      publication.windows[i].request = batch.windows[i];
      publication.windows[i].bytes = sizeof(WindowSpan);
      publication.windows[i].availability = Availability::Unsupported;
    }
    return true;
  }
  Subscription subscribe() const override { return {publication.publication, 1, true}; }
  void readWindow(LibraryWindow& out) const override {
    ++windowReads;
    out = publication;
  }
  void readAchievements(AchievementWidget& out) const override {
    ++awardReads;
    out = saved;
  }
  CommandStatus submit(Intent) override {
    ++commands;
    return CommandStatus::Unavailable;
  }
};
TEST(AwardsHost, DuplicateCardsShareOneCachedPublicationAndAreReadOnly) {
  Fixture source;
  WidgetHost host(source);
  host.enter();
  ASSERT_TRUE(host.pollWidgets());
  EXPECT_TRUE(source.requested.achievements);
  EXPECT_EQ(source.batches, 1);
  EXPECT_EQ(source.awardReads, 1);
  for (unsigned i = 0; i < 2; ++i) {
    ASSERT_NE(host.achievementCard(i), nullptr);
    EXPECT_EQ(host.view(i).viewState, WidgetState::Known);
    EXPECT_EQ(host.widgetRows(i, {448, 104}), 0);
    EXPECT_EQ(host.hitWidgetRow(i, {448, 104}, 30, 50), 255);
    EXPECT_EQ(host.dispatchWidget(i, 0), CommandStatus::Unavailable);
  }
  host.pollWidgets();
  EXPECT_EQ(source.awardReads, 1);
  EXPECT_EQ(source.commands, 0);
}
TEST(AwardsHost, AccountChangeDropsThePreviousSavedSummary) {
  Fixture source;
  WidgetHost host(source);
  host.enter();
  host.pollWidgets();
  source.account = {8, 4};
  EXPECT_EQ(host.achievementCard(0), nullptr);
  host.pollWidgets();
  EXPECT_NE(host.view(0).viewState, WidgetState::Known);
  EXPECT_EQ(source.commands, 0);
}
TEST(AwardsHost, OnlyVisibleErrorGeometryExposesRetry) {
  Fixture source;
  source.saved.status.state = TimeCardState::Unavailable;
  WidgetHost host(source);
  host.enter();
  host.pollWidgets();
  EXPECT_EQ(host.hitWidgetRow(0, {448, 104}, 400, 80), 0);
  EXPECT_EQ(host.hitWidgetRow(0, {448, 90}, 400, 80), 255);
  EXPECT_EQ(host.hitWidgetRow(0, {224, 104}, 190, 80), 255);
  EXPECT_EQ(source.commands, 0);
}
TEST(AwardsHost, X3DoesNotRequestTheNewProvider) {
  Fixture source;
  source.page.textOnly = true;
  WidgetHost host(source);
  host.enter();
  host.pollWidgets();
  EXPECT_FALSE(source.requested.achievements);
  EXPECT_EQ(source.awardReads, 0);
  EXPECT_EQ(host.achievementCard(0), nullptr);
}
}  // namespace
