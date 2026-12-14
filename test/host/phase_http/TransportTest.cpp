#include <HalStorage.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "booksync/server/bookorbit/LifecycleFinish.h"
#include "booksync/server/bookorbit/PhaseHttp.h"
#include "booksync/services/SyncOwner.h"
using namespace booksync;
using namespace booksync::server;
using namespace booksync::storage;
namespace {
bool permitted = true;
bool permit() { return permitted; }
constexpr std::string_view Hash = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
class Http : public HttpPort {
 public:
  std::string response, payload, path, method;
  std::function<void(Http&)> onOpen;
  int status = 201;
  size_t offset = 0;
  unsigned calls = 0;
  bool complete = true;
  int open(const HttpLogin&, const char* m, std::string_view p, std::string_view body, size_t) override {
    ++calls;
    method = m;
    path = p;
    payload = body;
    offset = 0;
    if (onOpen) onOpen(*this);
    return status;
  }
  int openStream(const HttpLogin& login, const char* m, std::string_view p, HttpBody body, size_t maximum) override {
    std::string bytes;
    std::array<uint8_t, 256> chunk{};
    for (size_t at = 0; at < body.size;) {
      const auto n = std::min(chunk.size(), body.size - at);
      if (body.read(body.context, at, chunk.data(), n) != n) return 0;
      bytes.append(reinterpret_cast<char*>(chunk.data()), n);
      at += n;
    }
    return open(login, m, p, bytes, maximum);
  }
  int read(char* out, size_t size) override {
    size = std::min({size, size_t(3), response.size() - offset});
    memcpy(out, response.data() + offset, size);
    offset += size;
    return int(size);
  }
  int finish() override { return complete && offset == response.size() ? status : 0; }
  void close() override {}
};
class Probe : public ServerAdapter {
 public:
  std::function<void(const SyncWriterToken&)> call;
  AuthCapabilities authCapabilities() const override { return {false, true, false}; }
  AuthResult restoreLogin(const CredentialCapture&) override { return {AuthError::None, 7}; }
  AuthError removeLogin(LoginKind) override { return AuthError::None; }
  Capabilities capabilities() const override { return {}; }
  Snapshot cachedSnapshot() const override { return {}; }
  CommandStatus deliver(const SyncWriterToken&, Intent) override { return CommandStatus::Unavailable; }
  PhaseOutcome syncPhase(const SyncWriterToken& t, const PhaseRequest&) override {
    call(t);
    return PhaseOutcome::Confirmed;
  }
};
struct PhaseHttpTest : testing::Test {
  Http http;
  HttpLogin login;
  std::array<char, PhaseHttp::ScratchBytes> scratch{};
  PhaseHttp wire{http, login, {"synthetic-device", {}}, scratch.data(), scratch.size(), permit};
  void SetUp() override {
    card = {};
    permitted = true;
  }
  void token(std::function<void(const SyncWriterToken&)> call) {
    LifecycleJournal journal{{"/journal", "/journal.tmp", "/journal.bak"}};
    ASSERT_EQ(journal.recover(), JournalResult::Ok);
    uint64_t id = 0;
    ASSERT_EQ(journal.enqueue({0, "service", "account", "document", "capture", {}}, id), JournalResult::Ok);
    std::array<char, SyncOwner::ScratchBytes> bytes{};
    Probe probe;
    probe.call = std::move(call);
    SyncOwner owner(journal, probe, "service", "account", bytes.data(), bytes.size());
    ASSERT_EQ(owner.activate(), SyncResult::Ready);
    EXPECT_EQ(owner.step(), SyncResult::Advanced);
  }
  std::string result(std::string fields) {
    return "{\"results\":[{\"hash\":\"" + std::string(Hash) + "\"," + fields +
           "}],\"unmatched\":[],\"positionIncompatible\":[]}";
  }
};
}  // namespace
TEST_F(PhaseHttpTest, MatchUsesRealEnvelopeAndAcceptsCompleteCreatedResponse) {
  http.response = "{\"matches\":[{\"hash\":\"" + std::string(Hash) +
                  "\",\"bookId\":7,\"bookFileId\":9}],\"libraryVersion\":\"synthetic\"}";
  token([&](const SyncWriterToken& t) {
    const auto r = wire.check(t, {Hash, "leaf\"title", "Synthetic author", 1546300800}, false);
    ASSERT_EQ(r.result, MatchResult::Ok);
    ASSERT_EQ(r.count, 1u);
    EXPECT_EQ(r.rows[0].bookId, 7u);
    EXPECT_TRUE(r.rows[0].positionCompatible);
  });
  EXPECT_EQ(http.path, "/koreader/plugin/match-check");
  EXPECT_NE(http.payload.find("\"pluginVersion\":\"booksync-fw-1\""), http.payload.npos);
  EXPECT_NE(http.payload.find("leaf\\\"title"), http.payload.npos);
  EXPECT_EQ(card.handles, 0);
}
TEST_F(PhaseHttpTest, StatsReconcileReplaysOnlyTheIdenticalFrozenBatch) {
  http.response = result("\"accepted\":0,\"duplicates\":1,\"watermark\":1546300800");
  StatsEvent event{1, 1546300800, 2, 100};
  std::string first;
  token([&](const SyncWriterToken& t) {
    auto r = wire.upload(t, {Hash, 9, &event, 1}, false);
    EXPECT_EQ(r.result, StatsResult::Ok);
    EXPECT_EQ(r.duplicates, 1u);
    EXPECT_EQ(r.watermark, 1546300800u);
    first = http.payload;
  });
  token(
      [&](const SyncWriterToken& t) { EXPECT_EQ(wire.upload(t, {Hash, 9, &event, 1}, true).result, StatsResult::Ok); });
  EXPECT_EQ(first, http.payload);
}
TEST_F(PhaseHttpTest, StateDistinguishesExplicitClearFromUnknownAndDoesNotReplayUncertainWrites) {
  http.response = result(
      "\"status\":null,\"statusSet\":false,\"rating\":null,\"ratingSet\":false,\"reviewNote\":null,\"reviewNoteSet\":"
      "false");
  token([&](const SyncWriterToken& t) {
    const auto r = wire.exchange(t, StateQuery{Hash}, true);
    ASSERT_EQ(r.result, StateResult::Ok);
    EXPECT_FALSE(r.values.statusKnown);
    EXPECT_TRUE(r.values.ratingKnown);
    EXPECT_EQ(r.values.rating, 0);
    EXPECT_TRUE(r.values.reviewKnown);
    EXPECT_FALSE(r.values.reviewSet);
  });
  const auto calls = http.calls;
  token([&](const SyncWriterToken& t) {
    StateQuery q{Hash};
    q.status = "complete";
    EXPECT_EQ(wire.exchange(t, q, true).result, StateResult::Uncertain);
  });
  EXPECT_EQ(http.calls, calls);
}
TEST_F(PhaseHttpTest, MissingAmbiguousMalformedAndUnmatchedResultsNeverBecomeSuccess) {
  for (const auto& body :
       {std::string("{}"), result("\"ratingSet\":true,\"rating\":6"), result("\"ratingSet\":false") + "false",
        std::string("{\"results\":[],\"unmatched\":[\"") + std::string(Hash) + "\"]}"}) {
    http.response = body;
    token([&](const SyncWriterToken& t) {
      EXPECT_NE(wire.exchange(t, StateQuery{Hash}, false).result, StateResult::Ok);
    });
  }
  http.response = result("\"ratingSet\":false");
  http.complete = false;
  token([&](const SyncWriterToken& t) {
    EXPECT_EQ(wire.exchange(t, StateQuery{Hash}, false).result, StateResult::Uncertain);
  });
}
TEST_F(PhaseHttpTest, ProgressPreservesRawLocatorAndTreats404AsAbsentWithoutReplayingPut) {
  http.status = 200;
  http.response =
      R"({"progress":"/raw/🌿","percentage":0.5,"timestamp":1546300800,"device":"web","device_name":"Synthetic"})";
  token([&](const SyncWriterToken& t) {
    const auto r = wire.exchange(t, ProgressQuery{Hash}, false);
    ASSERT_EQ(r.result, ProgressResult::Ok);
    EXPECT_EQ(r.values.position, "/raw/🌿");
    EXPECT_TRUE(r.values.web);
    EXPECT_DOUBLE_EQ(r.values.percentage, 0.5);
  });
  http.status = 404;
  http.response = "{}";
  token([&](const SyncWriterToken& t) {
    const auto r = wire.exchange(t, ProgressQuery{Hash}, true);
    EXPECT_EQ(r.result, ProgressResult::Ok);
    EXPECT_FALSE(r.values.present);
  });
  const auto calls = http.calls;
  token([&](const SyncWriterToken& t) {
    EXPECT_EQ(wire.exchange(t, ProgressQuery{Hash, true, 0.5, "/raw", 1546300800}, true).result,
              ProgressResult::Uncertain);
  });
  EXPECT_EQ(http.calls, calls);
}
TEST_F(PhaseHttpTest, AuthExpiryAndAdmissionFailureCannotPublishAReply) {
  http.status = 401;
  http.response = "{}";
  token([&](const SyncWriterToken& t) {
    EXPECT_EQ(wire.check(t, {Hash}, false).result, MatchResult::Unavailable);
    EXPECT_EQ(wire.lastStatus(), 401);
  });
  const auto calls = http.calls;
  permitted = false;
  token([&](const SyncWriterToken& t) { EXPECT_EQ(wire.check(t, {Hash}, false).result, MatchResult::Unavailable); });
  EXPECT_EQ(http.calls, calls);
}

TEST_F(PhaseHttpTest, CompleteKeysAndSixHundredRemoteRowsStreamBeyondTheRecordArena) {
  class Keys : public AnnotationKeyReader {
    std::array<char, 33> bytes{};
    AnnotationKey value;

   public:
    const AnnotationKey* at(size_t index) override {
      snprintf(bytes.data(), bytes.size(), "%032x", unsigned(index));
      value = {bytes.data(), "2024-01-02 03:04:05"};
      return &value;
    }
  } keys;
  std::string rows;
  for (unsigned i = 1; i <= 600; ++i) {
    if (i > 1) rows += ',';
    rows += "{\"serverId\":" + std::to_string(i) +
            ",\"version\":1,\"datetime\":\"2024-01-02 "
            "03:04:05\",\"pos0\":\"/raw/start\",\"pos1\":\"/raw/end\",\"posFormat\":\"xpointer\",\"text\":\"Synthetic "
            "passage\",\"note\":\"Retained note\"}";
  }
  http.response = result("\"toApply\":{\"add\":[" + rows + "],\"edit\":[],\"delete\":[]},\"more\":false");
  token([&](const SyncWriterToken& t) {
    AnnotationBatch batch;
    batch.keyReader = &keys;
    batch.keyCount = 1024;
    const auto r = wire.exchange(t, AnnotationKind::Highlight, Hash, batch, true, false);
    ASSERT_EQ(r.result, MatchResult::Ok);
    ASSERT_EQ(r.count, 600u);
    ASSERT_NE(r.reader, nullptr);
    for (size_t i = 0; i < r.count; ++i) {
      const auto* row = r.reader->at(i);
      ASSERT_NE(row, nullptr);
      EXPECT_EQ(row->row.serverId, i + 1);
      EXPECT_EQ(row->row.note, "Retained note");
    }
    ASSERT_NE(r.reader->at(0), nullptr);
  });
  EXPECT_GT(http.payload.size(), PhaseHttp::ScratchBytes);
  EXPECT_NE(http.payload.find("\"keysComplete\":true"), http.payload.npos);
  EXPECT_EQ(card.handles, 0);
}
TEST_F(PhaseHttpTest, UntimedBookmarkRetainsPresenceAndDoesNotInventADate) {
  http.response = result(
      "\"toApply\":{\"add\":[{\"serverId\":7,\"pos\":\"/raw/place\",\"title\":\"Remote "
      "bookmark\",\"pageno\":2}],\"delete\":[]},\"more\":false");
  token([&](const SyncWriterToken& t) {
    const auto r = wire.exchange(t, AnnotationKind::Bookmark, Hash, {}, false, false);
    ASSERT_EQ(r.result, MatchResult::Ok);
    ASSERT_EQ(r.count, 1u);
    const auto* row = r.reader->at(0);
    ASSERT_NE(row, nullptr);
    EXPECT_TRUE(row->row.datetime.empty());
    EXPECT_EQ(row->row.fields & Date, 0);
    EXPECT_NE(row->row.fields & Title, 0);
    EXPECT_EQ(row->row.title, "Remote bookmark");
    EXPECT_EQ(row->row.start, "/raw/place");
  });
}
TEST_F(PhaseHttpTest, LaterChunksUseTheRequiredEmptyWireArrayAndBookmarkTitleUsesWireNote) {
  http.response = result("\"toApply\":{\"add\":[],\"delete\":[]},\"more\":false");
  AnnotationRow row;
  row.datetime = "2024-01-02 03:04:05";
  row.start = "/raw/place";
  row.title = "Native snippet";
  token([&](const SyncWriterToken& t) {
    AnnotationBatch batch;
    batch.changes = &row;
    batch.count = 1;
    batch.keysIncluded = false;
    EXPECT_EQ(wire.exchange(t, AnnotationKind::Bookmark, Hash, batch, true, true).result, MatchResult::Ok);
  });
  EXPECT_NE(http.payload.find("\"keys\":[]"), http.payload.npos);
  EXPECT_NE(http.payload.find("\"keysComplete\":false"), http.payload.npos);
  EXPECT_NE(http.payload.find("\"note\":\"Native snippet\""), http.payload.npos);
  EXPECT_EQ(http.payload.find("\"title\":"), http.payload.npos);
}
TEST_F(PhaseHttpTest, TruncatedOversizedOrDuplicateRemoteRowsDoNotExposeAPartialReply) {
  const std::array<std::string, 3> bodies = {
      result("\"toApply\":{\"add\":[{\"serverId\":1,\"serverId\":2,\"pos0\":\"/raw\"}]},\"more\":false"),
      result("\"toApply\":{\"add\":[{\"serverId\":1,\"pos0\":\"/raw\",\"note\":\"" + std::string(5001, 'x') +
             "\"}]},\"more\":false"),
      result("\"toApply\":{\"add\":[{\"serverId\":1,\"pos0\":\"/raw\"}]},\"more\":false").substr(0, 100)};
  for (const auto& body : bodies) {
    http.response = body;
    token([&](const SyncWriterToken& t) {
      const auto r = wire.exchange(t, AnnotationKind::Highlight, Hash, {}, false, false);
      EXPECT_EQ(r.result, MatchResult::Uncertain);
      EXPECT_EQ(r.count, 0u);
      EXPECT_EQ(r.reader, nullptr);
    });
    EXPECT_EQ(card.handles, 0);
  }
}
TEST_F(PhaseHttpTest, AcknowledgementKeepsFailedHighlightsUnverifiedAndGroupsDeletedRows) {
  http.response = result("\"acked\":1");
  AnnotationChange changes[2];
  changes[0].row.serverId = 7;
  changes[0].row.version = 2;
  changes[0].row.start = "/raw/place";
  changes[1].op = AnnotationOp::Delete;
  changes[1].row.serverId = 8;
  AnnotationReceipt receipts[2] = {{&changes[0], false, false}, {&changes[1], true, false}};
  token([&](const SyncWriterToken& t) {
    EXPECT_EQ(wire.acknowledge(t, AnnotationKind::Highlight, Hash, {receipts, 2}), MatchResult::Ok);
  });
  EXPECT_EQ(http.path, "/koreader/plugin/annotations/exchange-ack");
  EXPECT_NE(http.payload.find("\"status\":\"failed\",\"version\":2,\"verified\":false"), http.payload.npos);
  EXPECT_NE(http.payload.find("\"deleted\":[{\"serverId\":8,\"status\":\"applied\"}]"), http.payload.npos);
}

TEST_F(PhaseHttpTest, ZeroBasedFirstPageIsAValidStatsEvent) {
  http.response = result("\"accepted\":1,\"duplicates\":0,\"watermark\":1546300801");
  StatsEvent event{0, 1546300801, 1, 100};
  token([&](const SyncWriterToken& t) {
    EXPECT_EQ(wire.upload(t, {Hash, 9, &event, 1}, false).result, StatsResult::Ok);
  });
}
namespace {
class NativeFinish : public FinishNative {
 public:
  bool allowed = true, applied = false;
  unsigned mutations = 0;
  bool admits(const JournalEntry&, const MatchCheckpoint&) override { return allowed; }
  bool apply(const JournalEntry&, const FinishIntent&, const MatchCheckpoint&) override {
    if (!allowed) return false;
    if (!applied) ++mutations;
    applied = true;
    return true;
  }
};
class PositionProof : public FinishPositionProof {
  bool delivered(const JournalEntry&) const override { return true; }
};
struct FinishWireTest : PhaseHttpTest {
  Probe auth;
  Account account{auth};
  NativeFinish native;
  std::array<char, LifecycleJournal::MaxCheckpoint> output{};
  std::string matched, payload;
  JournalEntry entry;
  FinishIntent intent;
  void SetUp() override {
    PhaseHttpTest::SetUp();
    login.owner = 7;
    CredentialCapture capture;
    char key[] = "0123456789abcdef0123456789abcdef";
    ASSERT_TRUE(capture.capture(LoginKind::Sync, "synthetic-origin", "synthetic-user", key, 32, true));
    ASSERT_EQ(account.restoreLogin(capture, account.snapshot().ticket), AuthError::None);
    // The operation owner is created after account restore, pinning that epoch.
    matched.assign(LifecycleMatch::HeaderBytes, '\0');
    matched.replace(0, 4, "BSM1");
    for (size_t i = 4; i < 68; ++i) matched[i] = 1;
    matched[68] = 7;
    matched[76] = 9;
    matched[84] = 1;
    matched.replace(85, 32, Hash);
    LifecycleJournal journal{{"/finish", "/finish.tmp", "/finish.bak"}};
    ASSERT_EQ(journal.recover(), JournalResult::Ok);
    uint64_t position = 0, id = 0;
    ASSERT_EQ(journal.enqueue({0, "service", "account", "document", "capture", matched}, position), JournalResult::Ok);
    PositionProof proof;
    std::array<char, SyncOwner::ScratchBytes> scratch{};
    Finish coordinator(journal, proof, scratch.data(), scratch.size());
    ASSERT_EQ(coordinator.enqueue(position, "service", "account", "document", {ReadingStatus::Reading, true, 2},
                                  {ReadingStatus::Finished, true, 4}, "2024-01-03", id),
              JournalResult::Ok);
    ASSERT_EQ(journal.read(id, entry, scratch.data(), scratch.size()), JournalResult::Ok);
    payload = entry.payload;
    entry = {id, "service", "account", "document", payload, matched, 1};
    ASSERT_TRUE(Finish::decode(payload, intent));
  }
};
}  // namespace
TEST_F(FinishWireTest, KnownStateResultIsDurablyCheckpointedBeforeAnyReplayOrAcknowledgement) {
  LifecycleFinish owner(account, {"service", "account"}, native, wire, output.data(), output.size());
  http.onOpen = [&](Http& h) {
    h.response = h.method == "GET"
                     ? "{\"id\":7,\"readStatus\":\"reading\",\"rating\":2}"
                     : result("\"statusSet\":true,\"status\":\"complete\",\"statusUpdatedAt\":\"2024-01-03\"");
  };
  std::string receipt;
  token([&](const SyncWriterToken& t) {
    std::string_view checkpoint;
    EXPECT_EQ(owner.run(t, {entry, intent, LifecyclePhase::Stats, false, &checkpoint}), PhaseOutcome::Checkpointed);
    receipt = checkpoint;
  });
  const auto calls = http.calls;
  entry.checkpoint = receipt;
  token([&](const SyncWriterToken& t) {
    std::string_view checkpoint;
    EXPECT_EQ(owner.run(t, {entry, intent, LifecyclePhase::Stats, true, &checkpoint}), PhaseOutcome::Confirmed);
  });
  EXPECT_EQ(http.calls, calls);
}
TEST_F(FinishWireTest, UnknownMutationIsNeverReplayedFromEqualCurrentValues) {
  entry.acknowledged = 3;
  LifecycleFinish owner(account, {"service", "account"}, native, wire, output.data(), output.size());
  token([&](const SyncWriterToken& t) {
    std::string_view checkpoint;
    EXPECT_EQ(owner.run(t, {entry, intent, LifecyclePhase::Annotations, true, &checkpoint}), PhaseOutcome::Uncertain);
  });
  EXPECT_EQ(http.calls, 0u);
}
TEST_F(FinishWireTest, NewerRemoteChoiceAndNativeSourceChangeArePreserved) {
  entry.acknowledged = 3;
  LifecycleFinish owner(account, {"service", "account"}, native, wire, output.data(), output.size());
  http.response = "{\"id\":7,\"readStatus\":\"on_hold\",\"rating\":2}";
  token([&](const SyncWriterToken& t) {
    std::string_view checkpoint;
    EXPECT_EQ(owner.run(t, {entry, intent, LifecyclePhase::Annotations, false, &checkpoint}),
              PhaseOutcome::Unavailable);
  });
  EXPECT_EQ(http.calls, 1u);
  EXPECT_EQ(http.method, "GET");
  native.allowed = false;
  const auto calls = http.calls;
  token([&](const SyncWriterToken& t) {
    std::string_view checkpoint;
    EXPECT_EQ(owner.run(t, {entry, intent, LifecyclePhase::Annotations, false, &checkpoint}),
              PhaseOutcome::Unavailable);
  });
  EXPECT_EQ(http.calls, calls);
}
TEST_F(FinishWireTest, ApplyRepeatsIdempotentlyWithoutNetworkAndRetainsResolvedIdentity) {
  LifecycleFinish owner(account, {"service", "account"}, native, wire, output.data(), output.size());
  entry.acknowledged = 15;
  token([&](const SyncWriterToken& t) {
    std::string_view checkpoint;
    EXPECT_EQ(owner.run(t, {entry, intent, LifecyclePhase::Progress, false, &checkpoint}), PhaseOutcome::Checkpointed);
    std::string_view identity;
    uint64_t id = 0;
    LifecyclePhase phase;
    ASSERT_TRUE(LifecycleFinish::decode(checkpoint, identity, id, phase));
    EXPECT_EQ(identity, matched);
    EXPECT_EQ(id, entry.id);
  });
  token([&](const SyncWriterToken& t) {
    std::string_view checkpoint;
    EXPECT_EQ(owner.run(t, {entry, intent, LifecyclePhase::Progress, true, &checkpoint}), PhaseOutcome::Checkpointed);
  });
  EXPECT_EQ(native.mutations, 1u);
  EXPECT_EQ(http.calls, 0u);
}
TEST_F(PhaseHttpTest, SixHundredAcknowledgementsUseRepeatableTwoHundredRowRequests) {
  class Receipts : public AnnotationReceiptReader {
    AnnotationChange change;
    AnnotationReceipt receipt{&change, true, false};
    size_t next = 0;

   public:
    const AnnotationReceipt* at(size_t index) override {
      if (index == 0) next = 0;
      if (index != next++) return nullptr;
      change.op = index < 100 ? AnnotationOp::Add : AnnotationOp::Delete;
      change.row.serverId = index + 1;
      change.row.version = 1;
      change.row.start = "/raw/place";
      return &receipt;
    }
  } receipts;
  std::vector<std::string> requests;
  http.onOpen = [&](Http& h) {
    requests.push_back(h.payload);
    h.response = result("\"acked\":200");
  };
  token([&](const SyncWriterToken& t) {
    EXPECT_EQ(wire.acknowledge(t, AnnotationKind::Highlight, Hash, {nullptr, 600, &receipts}), MatchResult::Ok);
  });
  ASSERT_EQ(requests.size(), 3u);
  for (size_t i = 0; i < 3; ++i) {
    EXPECT_NE(requests[i].find("\"serverId\":" + std::to_string(i * 200 + 1) + ","), requests[i].npos);
    EXPECT_NE(requests[i].find("\"serverId\":" + std::to_string((i + 1) * 200) + ","), requests[i].npos);
  }
  http.onOpen = [&](Http& h) { h.status = 0; };
  token([&](const SyncWriterToken& t) {
    EXPECT_EQ(wire.acknowledge(t, AnnotationKind::Highlight, Hash, {nullptr, 600, &receipts}), MatchResult::Uncertain);
  });
}
TEST_F(PhaseHttpTest, FinishEndpointsPreserveExplicitRatingClearAndRejectUnsupportedRestoration) {
  http.response = "{\"readStatus\":\"read\"}";
  token(
      [&](const SyncWriterToken& t) { EXPECT_EQ(wire.finishStatus(t, 7, ReadingStatus::Finished), MatchResult::Ok); });
  EXPECT_EQ(http.method, "PUT");
  EXPECT_EQ(http.path, "/koreader/plugin/catalog/books/7/read-status");
  http.response = "{\"rating\":null}";
  token([&](const SyncWriterToken& t) { EXPECT_EQ(wire.finishRating(t, 7, 0), MatchResult::Ok); });
  EXPECT_EQ(http.payload, "{\"rating\":null}");
  const auto calls = http.calls;
  token([&](const SyncWriterToken& t) {
    EXPECT_EQ(wire.finishStatus(t, 7, ReadingStatus::Rereading), MatchResult::Unavailable);
  });
  EXPECT_EQ(http.calls, calls);
}
TEST_F(FinishWireTest, AccountRevocationInvalidatesKnownReceiptsAndPreventsLocalWriteback) {
  LifecycleFinish owner(account, {"service", "account"}, native, wire, output.data(), output.size());
  entry.acknowledged = 15;
  EXPECT_EQ(account.removeLogin(LoginKind::Sync, account.snapshot().ticket), AuthError::None);
  token([&](const SyncWriterToken& t) {
    std::string_view checkpoint;
    EXPECT_EQ(owner.run(t, {entry, intent, LifecyclePhase::Progress, false, &checkpoint}), PhaseOutcome::Unavailable);
  });
  EXPECT_EQ(native.mutations, 0u);
  EXPECT_EQ(http.calls, 0u);
}

TEST_F(PhaseHttpTest, Complete404ErrorMetadataIsAbsenceAndNeverAProgressPayload) {
  http.status = 404;
  http.response = R"({"statusCode":404,"message":"No progress","timestamp":"2026-11-29T00:00:00Z"})";
  token([&](const SyncWriterToken& t) {
    const auto result = wire.exchange(t, ProgressQuery{Hash}, false);
    EXPECT_EQ(result.result, ProgressResult::Ok);
    EXPECT_FALSE(result.values.present);
  });
}

TEST_F(FinishWireTest, AuthRejectionPermitsFreshRetryButNeverRetiresPriorUncertainty) {
  entry.acknowledged = 3;
  LifecycleFinish owner(account, {"service", "account"}, native, wire, output.data(), output.size());
  http.status = 401;
  token([&](const SyncWriterToken& t) {
    std::string_view checkpoint;
    EXPECT_EQ(owner.run(t, {entry, intent, LifecyclePhase::Annotations, false, &checkpoint}),
              PhaseOutcome::NotCommitted);
    EXPECT_EQ(owner.run(t, {entry, intent, LifecyclePhase::Annotations, true, &checkpoint}), PhaseOutcome::Uncertain);
  });
  EXPECT_EQ(http.calls, 1u);
  EXPECT_EQ(native.mutations, 0u);
}
TEST_F(PhaseHttpTest, PhaseMutationEvidenceStaysStickyAcrossLaterAuthenticationRejection) {
  token([&](const SyncWriterToken& t) {
    wire.beginPhase();
    http.response = "{}";
    http.status = 401;
    (void)wire.check(t, {Hash, {}, {}, 0}, false);
    EXPECT_FALSE(wire.mutationPossible());
    http.status = 201;
    http.response = "{\"matches\":[{\"hash\":\"" + std::string(Hash) + "\",\"bookId\":7,\"bookFileId\":9}]}";
    (void)wire.check(t, {Hash, {}, {}, 0}, false);
    EXPECT_TRUE(wire.mutationPossible());
    http.status = 401;
    (void)wire.check(t, {Hash, {}, {}, 0}, false);
    EXPECT_TRUE(wire.mutationPossible());
    wire.beginPhase();
    EXPECT_FALSE(wire.mutationPossible());
    http.status = 0;
    (void)wire.check(t, {Hash, {}, {}, 0}, false);
    EXPECT_TRUE(wire.mutationPossible());
  });
}

TEST_F(PhaseHttpTest, CompleteEmptyMatchLookupIsAbsentWithoutInventingABinding) {
  http.response = R"({"matches":[],"libraryVersion":"synthetic-version"})";
  token([&](const SyncWriterToken& t) {
    const auto reply = wire.check(t, {Hash}, false);
    EXPECT_EQ(reply.result, MatchResult::Ok);
    EXPECT_EQ(reply.count, 0u);
    EXPECT_TRUE(wire.matchAbsent());
    EXPECT_TRUE(reply.absent);
  });
  http.complete = false;
  token([&](const SyncWriterToken& t) {
    const auto reply = wire.check(t, {Hash}, true);
    EXPECT_EQ(reply.result, MatchResult::Uncertain);
    EXPECT_FALSE(wire.matchAbsent());
    EXPECT_FALSE(reply.absent);
  });
}
TEST_F(PhaseHttpTest, ExplicitUnmatchedHashIsTypedAbsenceButHttpFailureIsNot) {
  http.response = std::string("{\"matches\":[],\"unmatched\":[\"") + std::string(Hash) + "\"]}";
  token([&](const SyncWriterToken& t) {
    const auto reply = wire.check(t, {Hash}, false);
    EXPECT_EQ(reply.result, MatchResult::Unavailable);
    EXPECT_EQ(reply.count, 0u);
    EXPECT_TRUE(reply.absent);
  });
  http.status = 503;
  token([&](const SyncWriterToken& t) {
    const auto reply = wire.check(t, {Hash}, true);
    EXPECT_EQ(reply.result, MatchResult::Uncertain);
    EXPECT_FALSE(reply.absent);
  });
}
TEST_F(PhaseHttpTest, WrongUnmatchedHashAndMissingMatchArrayCannotProveAbsence) {
  for (const auto* body : {R"({"matches":[],"unmatched":["bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"]})", R"({})"}) {
    http.response = body;
    token([&](const SyncWriterToken& t) {
      EXPECT_EQ(wire.check(t, {Hash}, false).result, MatchResult::Uncertain);
      EXPECT_FALSE(wire.matchAbsent());
    });
  }
}

TEST_F(PhaseHttpTest, SessionThrottleKeepsCurrentMutationEvidenceAndStopsLaterRequests) {
  SyncHttp session(http);
  PhaseHttp guarded(session, login, {"synthetic-device", {}}, scratch.data(), scratch.size(), permit);
  token([&](const SyncWriterToken& t) {
    guarded.beginPhase();
    http.status = 429;
    (void)guarded.check(t, {Hash, {}, {}, 0}, false);
    EXPECT_TRUE(guarded.mutationPossible());
    EXPECT_TRUE(session.requestStarted());
    EXPECT_FALSE(session.sessionPermitted());
    EXPECT_EQ(http.calls, 1u);
    (void)guarded.check(t, {Hash, {}, {}, 0}, false);
    EXPECT_TRUE(guarded.mutationPossible());
    EXPECT_FALSE(session.requestStarted());
    EXPECT_EQ(http.calls, 1u);
    guarded.beginPhase();
    (void)guarded.check(t, {Hash, {}, {}, 0}, false);
    EXPECT_FALSE(guarded.mutationPossible());
    EXPECT_EQ(http.calls, 1u);
  });
}
