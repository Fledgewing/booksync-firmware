#include <HalStorage.h>
#include <gtest/gtest.h>
#include <openssl/sha.h>

#include "booksync/server/bookorbit/NativeDelivery.h"
#include "booksync/services/SyncOwner.h"
using namespace booksync;
using namespace booksync::server;
using namespace booksync::storage;
namespace {
constexpr ScopeView scope{"server-a", "account-a"};
constexpr PublishPaths producerPaths{"/.booksync/reader.journal", "/.booksync/reader.journal.tmp",
                                     "/.booksync/reader.journal.bak"};
constexpr PublishPaths deliveryPaths{"/delivery", "/delivery.tmp", "/delivery.bak"};
class NativeDeliveryTest : public testing::Test {
 protected:
  LifecycleJournal producer{producerPaths}, delivery{deliveryPaths};
  PageJournal pages{"/pages"};
  SourceIdentity source{{{1}}, {{2}}, {}};
  std::array<char, SyncOwner::ScratchBytes> scratch{};
  unsigned drains = 0;
  bool admitted = true;
  uint64_t native = 0;
  static bool permit(void* raw) { return static_cast<NativeDeliveryTest*>(raw)->admitted; }
  static bool drain(void* raw) {
    ++static_cast<NativeDeliveryTest*>(raw)->drains;
    return true;
  }
  void SetUp() override {
    card = {};
    card.files["/book.epub"] = "synthetic edition";
    SHA256(reinterpret_cast<const uint8_t*>("synthetic edition"), 17, source.revision.bytes.data());
    ASSERT_EQ(producer.recover(), JournalResult::Ok);
    ASSERT_EQ(delivery.recover(), JournalResult::Ok);
    ASSERT_EQ(pages.recover(), JournalResult::Ok);
    reader::Capture capture(producer);
    ASSERT_EQ(capture.open("/book.epub", 1, {source, scope, "proof"}), JournalResult::Ok);
    native = capture.id();
    reader::Sample sample;
    sample.observedAt = 200;
    ASSERT_EQ(capture.update(sample, true), JournalResult::Ok);
  }
  uint64_t child() {
    uint64_t id = 0;
    EXPECT_EQ(delivery.next(scope.server, scope.account, 0, id), JournalResult::Ok);
    return id;
  }
};
}  // namespace
TEST_F(NativeDeliveryTest, PromotionRetainsOriginalOpenAndNeverDuplicatesPendingChild) {
  NativeDelivery dispatch(scope, delivery, pages, permit, this);
  ASSERT_TRUE(dispatch.run(drain));
  EXPECT_EQ(delivery.pending(), 1);
  const auto id = child();
  JournalEntry entry;
  ASSERT_EQ(delivery.read(id, entry, scratch.data(), scratch.size()), JournalResult::Ok);
  reader::Sample sample;
  bool closed = false;
  ASSERT_TRUE(reader::Capture::decode(entry.checkpoint, sample, closed));
  EXPECT_EQ(sample.nativeOpen, native);
  ASSERT_TRUE(dispatch.run(drain));
  EXPECT_EQ(delivery.pending(), 1);
  EXPECT_EQ(child(), id);
}
TEST_F(NativeDeliveryTest, CompletionProofPrecedesRetirementAndPreventsReenqueueAfterRestart) {
  NativeDelivery dispatch(scope, delivery, pages, permit, this);
  ASSERT_TRUE(dispatch.run(drain));
  const auto id = child();
  JournalEntry entry;
  ASSERT_EQ(delivery.read(id, entry, scratch.data(), scratch.size()), JournalResult::Ok);
  const std::string checkpoint(entry.checkpoint);
  for (unsigned i = 0; i < 5; ++i)
    ASSERT_EQ(delivery.acknowledge(id, static_cast<LifecyclePhase>(i), checkpoint), JournalResult::Ok);
  ASSERT_EQ(delivery.read(id, entry, scratch.data(), scratch.size()), JournalResult::Ok);
  ASSERT_TRUE(dispatch.beforeFinish(entry));
  ASSERT_EQ(delivery.finish(id), JournalResult::Ok);
  card.restart();
  ASSERT_EQ(delivery.recover(), JournalResult::Ok);
  NativeDelivery restarted(scope, delivery, pages, permit, this);
  ASSERT_TRUE(restarted.run(drain));
  EXPECT_EQ(delivery.pending(), 0);
}
TEST_F(NativeDeliveryTest, EveryEnqueueAndMappingCutRecoversExactlyOneFrozenChild) {
  const auto seed = card.disk;
  NativeDelivery dispatch(scope, delivery, pages, permit, this);
  card.events.clear();
  ASSERT_TRUE(dispatch.run(drain));
  const auto steps = card.events.size();
  for (bool eager : {false, true})
    for (size_t cut = 0; cut < steps; ++cut) {
      SCOPED_TRACE(cut);
      card = {};
      card.disk = seed;
      card.restart();
      card.eager = eager;
      LifecycleJournal queue(deliveryPaths);
      ASSERT_EQ(queue.recover(), JournalResult::Ok);
      NativeDelivery interrupted(scope, queue, pages, permit, this);
      card.events.clear();
      card.stop = cut;
      EXPECT_THROW(interrupted.run(drain), PowerCut);
      card.restart();
      LifecycleJournal restored(deliveryPaths);
      ASSERT_EQ(restored.recover(), JournalResult::Ok);
      NativeDelivery recovered(scope, restored, pages, permit, this);
      ASSERT_TRUE(recovered.run(drain));
      EXPECT_EQ(restored.pending(), 1);
    }
}
TEST_F(NativeDeliveryTest, AnotherAccountOrChangedSourceNeverAcquiresProducerEvidence) {
  NativeDelivery other({"server-a", "account-b"}, delivery, pages, permit, this);
  ASSERT_TRUE(other.run(drain));
  EXPECT_EQ(delivery.pending(), 0);
  card.files["/book.epub"] = "changed source";
  NativeDelivery current(scope, delivery, pages, permit, this);
  ASSERT_TRUE(current.run(drain));
  EXPECT_EQ(delivery.pending(), 0);
}
