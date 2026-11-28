// SPDX-License-Identifier: GPL-3.0-or-later
#include <HalStorage.h>
#include <gtest/gtest.h>

#include <array>
#include <cstring>

#include "booksync/server/bookorbit/AnnotationApplication.h"
using namespace booksync;
namespace {
struct NativeAnnotationApplicationTest : testing::Test {
  std::array<char, server::AnnotationRecordCodec::MaxBytes> scratch{};
  std::string payload;
  server::AnnotationSpoolBinding binding;
  void SetUp() override {
    card = {};
    binding.scope = {"server-token", "account-token"};
    binding.source.book.bytes[0] = 1;
    binding.source.edition.bytes[0] = 2;
    binding.source.revision.bytes[0] = 3;
    binding.entry = 4;
    binding.nativeOpen = 5;
    binding.document = "document-token";
    payload.assign(80, 0);
    std::memcpy(payload.data(), "BSO2", 4);
    auto put = [&](size_t at, size_t n) {
      payload[at] = char(n);
      payload[at + 1] = char(n >> 8);
    };
    put(4, 1);
    put(6, 2);
    put(8, binding.scope.server.size());
    put(10, binding.scope.account.size());
    put(12, 1);
    std::memcpy(payload.data() + 16, binding.source.book.bytes.data(), 16);
    std::memcpy(payload.data() + 32, binding.source.edition.bytes.data(), 16);
    std::memcpy(payload.data() + 48, binding.source.revision.bytes.data(), 32);
    payload += "/b";
    payload += binding.scope.server;
    payload += binding.scope.account;
    payload += "p";
    binding.payload = payload;
  }
  std::array<char, server::AnnotationRecordCodec::MaxBytes> resultScratch{};
  bool admitted = true;
  server::AnnotationRecord incoming;
  server::AnnotationSpoolState state;
  size_t issued = 0, projected = 0;
  bool available = true, supported = true, canonical = false, invalidReceipt = false;
  std::array<uint8_t, 16> projectedId{};
  struct Projection final : server::AnnotationProjection {
    NativeAnnotationApplicationTest& owner;
    explicit Projection(NativeAnnotationApplicationTest& test) : owner(test) {}
    bool projectionReceipt(const server::AnnotationRecord& intent, server::AnnotationRow& row) override {
      row = intent.change.row;
      if (owner.canonical) {
        row.datetime = "2026-11-28 10:00:00";
        row.start = "/retained/native/locator";
        row.fields |= server::Date | server::Start;
      }
      if (owner.invalidReceipt) ++row.serverId;
      return true;
    }
    bool project(const server::AnnotationRecord& record, uint64_t generation, bool& applied) override {
      ++owner.projected;
      EXPECT_EQ(generation, 9U);
      EXPECT_TRUE(card.files.contains("/intent"));
      EXPECT_FALSE(card.files.contains("/result"));
      if (!owner.available) return false;
      if (owner.projectedId[0]) EXPECT_EQ(owner.projectedId, record.nativeId);
      owner.projectedId = record.nativeId;
      applied = owner.supported;
      return true;
    }
  } projection{*this};
  static bool admission(void* context) { return static_cast<NativeAnnotationApplicationTest*>(context)->admitted; }
  static bool issue(void* context, std::array<uint8_t, 16>& id) {
    auto& owner = *static_cast<NativeAnnotationApplicationTest*>(context);
    id[0] = uint8_t(++owner.issued);
    return true;
  }
  bool run(server::AnnotationReceipt& receipt) {
    server::AnnotationSpool intent({"/intent", "/intent.tmp", "/intent.bak"}, binding, server::AnnotationKind::Bookmark,
                                   true, scratch.data(), scratch.size(), admission, this);
    server::AnnotationSpool result({"/result", "/result.tmp", "/result.bak"}, binding, server::AnnotationKind::Bookmark,
                                   true, resultScratch.data(), resultScratch.size(), admission, this);
    server::AnnotationApplication application(intent, result, projection, issue, this);
    return application.run(incoming, state, receipt);
  }
  void initialize() {
    incoming.change.row.serverId = 17;
    incoming.change.row.version = 2;
    incoming.change.row.start = "/raw/future-locator";
    incoming.change.row.note = "preserved note";
    state.rows = 1;
    state.round = 3;
    state.nativeGeneration = 9;
    state.nextCursor = 1;
  }
};
TEST_F(NativeAnnotationApplicationTest, DurableIdentityPrecedesNativePublicationAndReceipt) {
  initialize();
  server::AnnotationReceipt receipt;
  ASSERT_TRUE(run(receipt));
  EXPECT_TRUE(receipt.applied);
  EXPECT_FALSE(receipt.verified);
  EXPECT_EQ(receipt.change->row.serverId, 17U);
  EXPECT_EQ(projected, 1U);
  EXPECT_EQ(issued, 1U);
  ASSERT_TRUE(run(receipt));
  EXPECT_EQ(projected, 1U);
  EXPECT_EQ(issued, 1U);
  EXPECT_EQ(card.maxHandles, 1);
}
TEST_F(NativeAnnotationApplicationTest, NativeFailureCannotBecomeFailedApplicationAcknowledgement) {
  initialize();
  available = false;
  server::AnnotationReceipt receipt;
  EXPECT_FALSE(run(receipt));
  EXPECT_EQ(receipt.change, nullptr);
  EXPECT_FALSE(card.files.contains("/result"));
  available = true;
  ASSERT_TRUE(run(receipt));
  EXPECT_EQ(issued, 1U);
  EXPECT_TRUE(receipt.applied);
}
TEST_F(NativeAnnotationApplicationTest, UnsupportedAdditionHasDurableExplicitFailedReceipt) {
  initialize();
  supported = false;
  server::AnnotationReceipt receipt;
  ASSERT_TRUE(run(receipt));
  EXPECT_FALSE(receipt.applied);
  ASSERT_TRUE(run(receipt));
  EXPECT_EQ(projected, 1U);
}
TEST_F(NativeAnnotationApplicationTest, FailedDeletionNeverAcknowledges) {
  initialize();
  incoming.change.op = server::AnnotationOp::Delete;
  supported = false;
  server::AnnotationReceipt receipt;
  EXPECT_FALSE(run(receipt));
  EXPECT_EQ(receipt.change, nullptr);
  EXPECT_FALSE(card.files.contains("/result"));
  supported = true;
  ASSERT_TRUE(run(receipt));
  EXPECT_TRUE(receipt.applied);
}
TEST_F(NativeAnnotationApplicationTest, EveryFieldAndIndependentRoundAndNativeIdentityMustMatch) {
  initialize();
  server::AnnotationReceipt receipt;
  ASSERT_TRUE(run(receipt));
  incoming.change.row.note = "new reply";
  EXPECT_FALSE(run(receipt));
  incoming.change.row.note = "preserved note";
  ++state.round;
  EXPECT_FALSE(run(receipt));
  --state.round;
  incoming.nativeId[0] = 99;
  EXPECT_FALSE(run(receipt));
  EXPECT_EQ(projected, 1U);
}
TEST_F(NativeAnnotationApplicationTest, AccountSourceAndReaderRevocationNeverExposeReceipt) {
  initialize();
  server::AnnotationReceipt receipt;
  ASSERT_TRUE(run(receipt));
  binding.scope.account = "other-account";
  EXPECT_FALSE(run(receipt));
  binding.scope.account = "account-token";
  binding.source.revision.bytes[1] = 1;
  EXPECT_FALSE(run(receipt));
  binding.source.revision.bytes[1] = 0;
  admitted = false;
  EXPECT_FALSE(run(receipt));
  EXPECT_EQ(receipt.change, nullptr);
}
TEST_F(NativeAnnotationApplicationTest, CorruptResultCannotBecomeAcknowledgement) {
  initialize();
  server::AnnotationReceipt receipt;
  ASSERT_TRUE(run(receipt));
  card.files.at("/result").back() ^= 1;
  EXPECT_FALSE(run(receipt));
  EXPECT_EQ(receipt.change, nullptr);
}
TEST_F(NativeAnnotationApplicationTest, CanonicalReceiptRetainsMergedNativeFieldsWithoutRewritingRawIntent) {
  initialize();
  incoming.change.op = server::AnnotationOp::Edit;
  incoming.change.row.start = {};
  incoming.change.row.fields &= ~(server::Date | server::Start);
  incoming.nativeId[0] = 7;
  canonical = true;
  server::AnnotationReceipt receipt;
  ASSERT_TRUE(run(receipt));
  EXPECT_EQ(receipt.change->row.datetime, "2026-11-28 10:00:00");
  EXPECT_EQ(receipt.change->row.start, "/retained/native/locator");
  ASSERT_TRUE(run(receipt));
  EXPECT_EQ(projected, 1U);
  EXPECT_EQ(receipt.change->row.datetime, "2026-11-28 10:00:00");
  server::AnnotationSpool intent({"/intent", "/intent.tmp", "/intent.bak"}, binding, server::AnnotationKind::Bookmark,
                                 true, scratch.data(), scratch.size());
  server::AnnotationSpoolState loaded;
  ASSERT_TRUE(intent.load(loaded));
  ASSERT_NE(intent.at(0), nullptr);
  EXPECT_TRUE(intent.at(0)->change.row.datetime.empty());
  EXPECT_EQ(intent.at(0)->change.row.start, incoming.change.row.start);
}
TEST_F(NativeAnnotationApplicationTest, CanonicalReceiptCannotSubstituteTheRemoteIdentity) {
  initialize();
  invalidReceipt = true;
  server::AnnotationReceipt receipt;
  EXPECT_FALSE(run(receipt));
  EXPECT_EQ(receipt.change, nullptr);
  EXPECT_FALSE(card.files.contains("/result"));
}
TEST_F(NativeAnnotationApplicationTest, ResultBufferCanReuseTheIncomingReplyWithoutComparingOverwrittenViews) {
  initialize();
  std::string_view encoded;
  ASSERT_TRUE(server::AnnotationRecordCodec::encode(incoming, resultScratch.data(), resultScratch.size(), encoded));
  ASSERT_TRUE(server::AnnotationRecordCodec::decode(encoded, incoming));
  server::AnnotationReceipt receipt;
  ASSERT_TRUE(run(receipt));
  EXPECT_TRUE(receipt.applied);
  EXPECT_EQ(receipt.change->row.note, "preserved note");
}
TEST_F(NativeAnnotationApplicationTest, IntentBufferCannotAliasBorrowedIncomingData) {
  initialize();
  std::string_view encoded;
  ASSERT_TRUE(server::AnnotationRecordCodec::encode(incoming, scratch.data(), scratch.size(), encoded));
  ASSERT_TRUE(server::AnnotationRecordCodec::decode(encoded, incoming));
  server::AnnotationReceipt receipt;
  EXPECT_FALSE(run(receipt));
  EXPECT_EQ(issued, 0U);
  EXPECT_EQ(projected, 0U);
  EXPECT_TRUE(card.files.empty());
}
TEST_F(NativeAnnotationApplicationTest, PairedSpoolsRejectSharedPathsBuffersAndKindsBeforeIssuance) {
  initialize();
  server::AnnotationSpool intent({"/intent", "/intent.tmp", "/intent.bak"}, binding, server::AnnotationKind::Bookmark,
                                 true, scratch.data(), scratch.size());
  server::AnnotationSpool samePath({"/intent", "/other.tmp", "/other.bak"}, binding, server::AnnotationKind::Bookmark,
                                   true, resultScratch.data(), resultScratch.size());
  server::AnnotationSpool sameBuffer({"/result", "/result.tmp", "/result.bak"}, binding,
                                     server::AnnotationKind::Bookmark, true, scratch.data(), scratch.size());
  server::AnnotationSpool otherKind({"/result", "/result.tmp", "/result.bak"}, binding,
                                    server::AnnotationKind::Highlight, true, resultScratch.data(),
                                    resultScratch.size());
  EXPECT_FALSE(intent.pairsWith(samePath));
  EXPECT_FALSE(intent.pairsWith(sameBuffer));
  EXPECT_FALSE(intent.pairsWith(otherKind));
}
TEST_F(NativeAnnotationApplicationTest, EveryPublicationCutReusesDurableIdentityAndNeverInventsReceipt) {
  initialize();
  server::AnnotationReceipt receipt;
  ASSERT_TRUE(run(receipt));
  const auto events = card.events.size();
  for (const bool eager : {false, true}) {
    for (size_t cut = 0; cut < events; ++cut) {
      SCOPED_TRACE(cut);
      card = {};
      card.eager = eager;
      card.stop = int(cut);
      issued = projected = 0;
      projectedId = {};
      try {
        run(receipt);
      } catch (const PowerCut&) {
      }
      card.restart();
      const auto before = projectedId;
      const bool restored = run(receipt);
      if (restored) {
        EXPECT_TRUE(receipt.applied);
        EXPECT_EQ(receipt.change->row.serverId, 17U);
        if (before[0]) EXPECT_EQ(before, projectedId);
      } else {
        EXPECT_EQ(receipt.change, nullptr);
      }
      EXPECT_EQ(card.handles, 0);
    }
  }
}
}  // namespace
