#include <gtest/gtest.h>

#include "booksync/services/BookStatus.h"
#include "booksync/services/SyncOwner.h"
using namespace booksync;
namespace {
constexpr storage::ScopeView scope{"server", "account"};
class Source final : public BookStatusSource {
 public:
  unsigned applies = 0, prepares = 0;
  bool fail = false, position = false, applyOk = true;
  ReadingStatus status = ReadingStatus::Reading;
  bool supports(ReadingStatus value) const override {
    return value != ReadingStatus::Unknown && value <= ReadingStatus::WantToRead;
  }
  bool prepare(storage::ScopeView scope, const CatalogRow&, BookStatusPlan& out) override {
    ++prepares;
    if (fail) return false;
    out = {};
    out.scope = scope;
    out.before.status = status;
    std::strcpy(out.paths[0].data(), "/queue");
    std::strcpy(out.paths[1].data(), "/queue.tmp");
    std::strcpy(out.paths[2].data(), "/queue.bak");
    std::strcpy(out.document.data(), "7");
    std::memcpy(out.proof.data(), "opaque", 6);
    out.proofBytes = 6;
    if (position) {
      std::memcpy(out.position.data(), "actual-position", 15);
      out.positionBytes = 15;
    }
    return true;
  }
  bool acceptsUndo(const BookStatusPlan&, const storage::JournalEntry&) override { return true; }
  bool apply(const BookStatusPlan&, ReadingStatus value, uint64_t) override {
    ++applies;
    if (applyOk) status = value;
    return applyOk;
  }
};
struct BookStatusTest : testing::Test {
  Source source;
  BookStatus service{source};
  CatalogRow row;
  BookStatusRequest request;
  storage::LifecycleJournal journal{{"/queue", "/queue.tmp", "/queue.bak"}};
  std::array<char, 6000> scratch{};
  void SetUp() override {
    card = {};
    request.owner = {9, 6};
    request.book = {{1, 2, 3, 0}, 4};
    request.foreground = 13;
    request.operation = 1;
    request.desired = ReadingStatus::Finished;
  }
  BookStatusResult run() { return service.execute(request, scope, row); }
};
TEST_F(BookStatusTest, ArbitraryBookAdmitsLocallyAndHoldsUndoUntilRelease) {
  auto result = run();
  ASSERT_EQ(result.outcome, BookStatusOutcome::Saved);
  EXPECT_TRUE(result.held);
  EXPECT_TRUE(result.canUndo);
  EXPECT_EQ(source.applies, 1u);
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  storage::JournalEntry entry;
  FinishIntent intent;
  ASSERT_EQ(journal.read(result.token, entry, scratch.data(), scratch.size()), storage::JournalResult::Ok);
  ASSERT_TRUE(Finish::decode(entry.payload, intent));
  EXPECT_TRUE(intent.bookOnly);
  EXPECT_EQ(intent.position, 0u);
  request.action = BookStatusAction::Release;
  request.token = result.token;
  ++request.operation;
  EXPECT_EQ(run().outcome, BookStatusOutcome::Released);
  EXPECT_FALSE(service.held());
  EXPECT_EQ(source.prepares, 1u);
  EXPECT_EQ(source.applies, 1u);
}
TEST_F(BookStatusTest, NativePositionIsQueuedBeforeTheStatusIntent) {
  source.position = true;
  auto result = run();
  ASSERT_EQ(result.outcome, BookStatusOutcome::Saved);
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  storage::JournalEntry entry;
  FinishIntent intent;
  ASSERT_EQ(journal.read(result.token, entry, scratch.data(), scratch.size()), storage::JournalResult::Ok);
  ASSERT_TRUE(Finish::decode(entry.payload, intent));
  EXPECT_FALSE(intent.bookOnly);
  EXPECT_LT(intent.position, result.token);
  ASSERT_EQ(journal.read(intent.position, entry, scratch.data(), scratch.size()), storage::JournalResult::Ok);
  EXPECT_EQ(entry.payload, "actual-position");
  EXPECT_EQ(entry.acknowledged, 0);
}
TEST_F(BookStatusTest, HeldUndoCancelsTheJournalAndRestoresThePriorStatus) {
  auto result = run();
  ASSERT_EQ(result.outcome, BookStatusOutcome::Saved);
  request.action = BookStatusAction::Undo;
  request.token = result.token;
  ++request.operation;
  auto undone = run();
  EXPECT_EQ(undone.outcome, BookStatusOutcome::Undone);
  EXPECT_FALSE(undone.held);
  EXPECT_EQ(source.status, ReadingStatus::Reading);
  ++request.operation;
  EXPECT_EQ(run().outcome, BookStatusOutcome::Stale);
  EXPECT_EQ(source.applies, 2u);
}
TEST_F(BookStatusTest, NewerLocalChoiceRejectsStaleUndoAndKeepsWantToRead) {
  auto first = run();
  request.desired = ReadingStatus::WantToRead;
  ++request.operation;
  auto latest = run();
  ASSERT_EQ(latest.outcome, BookStatusOutcome::Saved);
  request.action = BookStatusAction::Undo;
  request.token = first.token;
  ++request.operation;
  EXPECT_EQ(run().outcome, BookStatusOutcome::Stale);
  EXPECT_EQ(source.status, ReadingStatus::WantToRead);
  request.token = latest.token;
  EXPECT_EQ(run().outcome, BookStatusOutcome::Undone);
  EXPECT_EQ(source.status, ReadingStatus::Finished);
}
TEST_F(BookStatusTest, FailureCannotReportSuccessOrApplyBeforeAdmission) {
  source.fail = true;
  EXPECT_EQ(run().outcome, BookStatusOutcome::Error);
  EXPECT_EQ(source.applies, 0u);
  source.fail = false;
  card.readOnly = true;
  ++request.operation;
  EXPECT_EQ(run().outcome, BookStatusOutcome::Error);
  EXPECT_EQ(source.applies, 0u);
  card.readOnly = false;
  source.applyOk = false;
  ++request.operation;
  EXPECT_EQ(run().outcome, BookStatusOutcome::Error);
  EXPECT_FALSE(service.held());
}
TEST_F(BookStatusTest, ForeignForegroundAndOwnerCannotReleaseAnotherUndo) {
  auto result = run();
  request.action = BookStatusAction::Release;
  request.token = result.token;
  ++request.operation;
  ++request.foreground;
  EXPECT_EQ(run().outcome, BookStatusOutcome::Stale);
  EXPECT_TRUE(service.held());
  --request.foreground;
  ++request.owner.epoch;
  EXPECT_EQ(run().outcome, BookStatusOutcome::Stale);
  EXPECT_TRUE(service.held());
}
TEST_F(BookStatusTest, NativeApplyRetryReusesTheAdmittedIntentAndOriginalProof) {
  source.applyOk = false;
  auto failed = run();
  ASSERT_EQ(failed.outcome, BookStatusOutcome::Error);
  ASSERT_NE(failed.token, 0);
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  auto admitted = journal.sequence();
  request.token = failed.token;
  ++request.operation;
  source.applyOk = true;
  auto saved = run();
  ASSERT_EQ(saved.outcome, BookStatusOutcome::Saved);
  EXPECT_EQ(saved.token, failed.token);
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  EXPECT_EQ(journal.sequence(), admitted);
  EXPECT_EQ(source.prepares, 1u);
}
}  // namespace
