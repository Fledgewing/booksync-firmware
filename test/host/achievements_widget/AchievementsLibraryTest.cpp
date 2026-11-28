#include <gtest/gtest.h>

#include "booksync/interface/Library.h"
#include "booksync/services/AchievementSummary.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/services/ServerAdapter.h"
using namespace booksync;
namespace {
class AccountSource : public ServerAdapter {
 public:
  unsigned requests = 0;
  mutable unsigned reads = 0;
  Capabilities capabilities() const override { return {}; }
  Snapshot cachedSnapshot() const override { return {}; }
  CommandStatus deliver(const SyncWriterToken&, Intent) override { return CommandStatus::Unavailable; }
  bool requestAchievementSummary(uint32_t owner) override {
    ++requests;
    return owner == 7;
  }
  bool cachedAchievementSummary(uint32_t owner, AchievementSummary& out, uint64_t& revision,
                                bool& stale) const override {
    ++reads;
    out.clear();
    out.availability = AchievementAvailability::Ready;
    out.earned = 3;
    out.total = 12;
    revision = 1;
    stale = false;
    return owner == 7;
  }
};
TEST(AwardsLibrary, PublicationIsRequestedOutsidePaintAndGettersStayCached) {
  card = {};
  leaveLocalLibrary();
  AccountSource source;
  enterLocalLibrary(&source);
  AccountView account;
  account.ticket = {7, 3};
  account.available = true;
  publishAccountView(account);
  WindowBatchRequest batch;
  batch.count = 1;
  batch.windows[0] = {0, 1, LibraryBytes, WindowSource::Unknown};
  batch.achievements = true;
  ASSERT_TRUE(offlineLibrary().requestBatch(batch));
  EXPECT_EQ(source.requests, 0);
  for (unsigned i = 0; i < 5; ++i) workLocalLibrary();
  AchievementWidget out;
  offlineLibrary().readAchievements(out);
  ASSERT_EQ(out.status.state, TimeCardState::Ready);
  EXPECT_EQ(out.earned, 3);
  EXPECT_EQ(source.requests, 1);
  const auto reads = source.reads;
  card.events.clear();
  for (unsigned i = 0; i < 3; ++i) offlineLibrary().readAchievements(out);
  EXPECT_EQ(source.reads, reads);
  EXPECT_TRUE(card.events.empty());
  account.ticket = {8, 4};
  publishAccountView(account);
  workLocalLibrary();
  offlineLibrary().readAchievements(out);
  EXPECT_NE(out.status.state, TimeCardState::Ready);
  EXPECT_EQ(out.earned, 0);
  leaveLocalLibrary();
  offlineLibrary().readAchievements(out);
  EXPECT_EQ(out.status.state, TimeCardState::NotSaved);
  EXPECT_EQ(out.earned, 0);
}
}  // namespace
