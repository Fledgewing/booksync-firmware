#include <HalStorage.h>
#include <gtest/gtest.h>

#include "booksync/server/bookorbit/ReadOnlyCache.h"
#include "booksync/services/SyncOwner.h"
using namespace booksync;
using namespace booksync::server;
namespace {
struct Wire : ProgressTransport, StateTransport {
  unsigned gets = 0, puts = 0, reads = 0, writes = 0;
  bool offline = false;
  ProgressValues progress{true, true, .45, 200, "remote", "device"};
  StateValues state{true, "finished"};
  ProgressReply request(const SyncWriterToken&, std::string_view method, std::string_view, const ProgressQuery&,
                        bool) override {
    method == "GET" ? ++gets : ++puts;
    return offline ? ProgressReply{} : ProgressReply{ProgressResult::Ok, progress};
  }
  StateReply exchange(const SyncWriterToken&, const StateQuery& q, bool) override {
    q.status.empty() ? ++reads : ++writes;
    return offline ? StateReply{} : StateReply{StateResult::Ok, state};
  }
};
struct Adapter : ServerAdapter {
  Capabilities capabilities() const override { return {}; }
  Snapshot cachedSnapshot() const override { return {}; }
  CommandStatus deliver(const SyncWriterToken&, Intent) override { return CommandStatus::Unavailable; }
};
struct ReadOnlySweepTest : testing::Test {
  storage::ScopeView scope{"source", "account"};
  storage::SourceIdentity source;
  std::array<uint8_t, 16> run{};
  ReadOnlyCache cache;
  Wire wire;
  Adapter adapter;
  storage::LifecycleJournal journal{{"/queue", "/queue.tmp", "/queue.bak"}};
  std::array<char, SyncOwner::ScratchBytes> scratch{};
  void SetUp() override {
    card = {};
    run[0] = 1;
    source.book.bytes[0] = 1;
    source.edition.bytes[0] = 2;
    source.revision.bytes[0] = 3;
    cache.begin(scope, run);
  }
  struct Work {
    ReadOnlySweepTest* self;
    void (*run)(ReadOnlySweepTest&, const SyncWriterToken&);
  };
  void token(void (*call)(ReadOnlySweepTest&, const SyncWriterToken&)) {
    SyncOwner owner(journal, adapter, scope.server, scope.account, scratch.data(), scratch.size());
    ASSERT_EQ(owner.activate(), SyncResult::Ready);
    Work work{this, call};
    ASSERT_TRUE(owner.inspect(
        [](const SyncWriterToken& t, void* raw) {
          auto& w = *static_cast<Work*>(raw);
          w.run(*w.self, t);
          return true;
        },
        &work));
  }
};
}  // namespace
TEST_F(ReadOnlySweepTest, BorrowedMemoNeedsNoInlinePayloadAndCanRetireItsWorkspace) {
  static_assert(sizeof(ReadOnlyCache) < 1024);
  cache.workspace(scratch.data(), scratch.size());
  ASSERT_TRUE(cache.save(source, true, "projection"));
  std::string_view value;
  ASSERT_TRUE(cache.load(source, true, value));
  EXPECT_EQ(value, "projection");
  cache.workspace(nullptr, 0);
  EXPECT_FALSE(cache.load(source, true, value));
  EXPECT_TRUE(value.empty());
  EXPECT_FALSE(cache.save(source, true, "changed"));
  cache.workspace(scratch.data(), scratch.size());
  ASSERT_TRUE(cache.load(source, true, value));
  EXPECT_EQ(value, "projection");
}
TEST_F(ReadOnlySweepTest, NBooksFetchOnceAndReuseProjectionInEitherTraversalWithoutAcknowledgements) {
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  uint64_t id = 0;
  ASSERT_EQ(journal.enqueue({0, scope.server, scope.account, "pending", "capture", {}}, id),
            storage::JournalResult::Ok);
  token([](ReadOnlySweepTest& f, const SyncWriterToken& token) {
    for (unsigned i = 1; i <= 25; ++i) {
      f.source.book.bytes[0] = i;
      MemoProgress progress(
          f.wire, f.cache, f.source,
          [](void* raw) { return ProgressReply{ProgressResult::Ok, static_cast<Wire*>(raw)->progress}; }, &f.wire);
      MemoState state(
          f.wire, f.cache, f.source,
          [](void* raw) { return StateReply{StateResult::Ok, static_cast<Wire*>(raw)->state}; }, &f.wire);
      EXPECT_EQ(progress.exchange(token, {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}, false).result, ProgressResult::Ok);
      EXPECT_EQ(state.exchange(token, {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}, false).result, StateResult::Ok);
      ASSERT_TRUE(f.cache.save(f.source, true, "projection"));
      ASSERT_TRUE(f.cache.save(f.source, false, "projection"));
      EXPECT_EQ(progress.exchange(token, {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}, false).result, ProgressResult::Ok);
      EXPECT_EQ(state.exchange(token, {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}, false).result, StateResult::Ok);
    }
  });
  EXPECT_EQ(wire.gets, 25u);
  EXPECT_EQ(wire.reads, 25u);
  EXPECT_EQ(wire.puts, 0u);
  EXPECT_EQ(wire.writes, 0u);
  storage::JournalEntry entry;
  ASSERT_EQ(journal.read(id, entry, scratch.data(), scratch.size()), storage::JournalResult::Ok);
  EXPECT_EQ(entry.acknowledged, 0);
  EXPECT_EQ(entry.attempting, 0);
  EXPECT_EQ(entry.payload, "capture");
}
TEST_F(ReadOnlySweepTest, OfflineAttemptIsNotRetriedAndNeverMovesAPosition) {
  wire.offline = true;
  token([](ReadOnlySweepTest& f, const SyncWriterToken& token) {
    MemoProgress progress(f.wire, f.cache, f.source);
    EXPECT_EQ(progress.exchange(token, {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}, false).result,
              ProgressResult::Unavailable);
    EXPECT_EQ(progress.exchange(token, {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}, false).result,
              ProgressResult::Unavailable);
  });
  EXPECT_EQ(wire.gets, 1u);
  EXPECT_EQ(wire.puts, 0u);
}
TEST_F(ReadOnlySweepTest, NewRunAndForeignScopeCannotBorrowAnOldMemoAndOutgoingStateStillRuns) {
  token([](ReadOnlySweepTest& f, const SyncWriterToken& token) {
    ASSERT_TRUE(f.cache.save(f.source, true, "projection"));
    ++f.run[0];
    f.cache.begin(f.scope, f.run);
    MemoProgress progress(f.wire, f.cache, f.source);
    EXPECT_EQ(progress.exchange(token, {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}, false).result, ProgressResult::Ok);
    f.cache.begin({"source", "other"}, f.run);
    EXPECT_EQ(progress.exchange(token, {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}, false).result, ProgressResult::Ok);
    ASSERT_TRUE(f.cache.save(f.source, false, "projection"));
    MemoState state(f.wire, f.cache, f.source);
    EXPECT_EQ(state.exchange(token, {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "reading"}, false).result, StateResult::Ok);
  });
  EXPECT_EQ(wire.gets, 2u);
  EXPECT_EQ(wire.writes, 1u);
}

TEST_F(ReadOnlySweepTest, MissingRemoteProgressIsAReusableAbsenceRatherThanZero) {
  wire.progress = {};  // F18e's normalized 404 response.
  token([](ReadOnlySweepTest& f, const SyncWriterToken& token) {
    MemoProgress progress(
        f.wire, f.cache, f.source,
        [](void* raw) { return ProgressReply{ProgressResult::Ok, static_cast<Wire*>(raw)->progress}; }, &f.wire);
    const auto first = progress.exchange(token, {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}, false);
    ASSERT_EQ(first.result, ProgressResult::Ok);
    EXPECT_FALSE(first.values.present);
    EXPECT_FALSE(first.values.percentagePresent);
    ASSERT_TRUE(f.cache.save(f.source, true, "projection"));
    const auto second = progress.exchange(token, {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}, false);
    EXPECT_EQ(second.result, ProgressResult::Ok);
    EXPECT_FALSE(second.values.percentagePresent);
  });
  EXPECT_EQ(wire.gets, 1u);
  EXPECT_EQ(wire.puts, 0u);
}
