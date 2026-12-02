#include <KOReaderDocumentId.h>
#include <gtest/gtest.h>
#include <openssl/sha.h>

#include "BookReadingStats.h"
#include "booksync/server/bookorbit/LiveBookStatus.h"
#include "booksync/server/bookorbit/MatchBindings.h"
#include "booksync/server/bookorbit/SyncScopes.h"
#include "booksync/services/BookFileAccess.h"
#include "booksync/services/SyncOwner.h"
#include "booksync/system/NetworkPhase.h"
using namespace booksync;
using namespace booksync::server;
namespace {
Admission admission{{nullptr, [](void*) { return MemorySnapshot{128 * 1024, 64 * 1024, 0}; },
                     [](void*) { return true; }, [](void*) { return true; }, [](void*) { return true; }},
                    true};
bool available = true, permit = true;
uint8_t nonce = 0;
bool entropy(uint8_t* out, size_t n, void*) {
  for (size_t i = 0; i < n; ++i) out[i] = ++nonce;
  return true;
}
bool allowed(void*) { return available; }
bool mapping(std::string_view, std::string_view cache, const progress_record::Fields& fields, char* out, size_t n,
             double& fraction) {
  EXPECT_TRUE(cache.starts_with("/.booksync/status-map-"));
  EXPECT_EQ(fields.visibleTextOffset, 42u);
  std::snprintf(out, n, "/body/DocFragment[1]/body/p/text().42");
  fraction = 0.42;
  return true;
}
class Http final : public HttpPort {
 public:
  std::string response, status = "reading";
  std::vector<std::string> calls;
  size_t offset = 0;
  bool fail = false;
  int open(const HttpLogin&, const char* method, std::string_view path, std::string_view payload, size_t) override {
    calls.emplace_back(std::string(method) + " " + std::string(path));
    offset = 0;
    if (path == "/koreader/syncs/progress")
      response = R"({"progress":"/body/DocFragment[1]/body/p/text().42","percentage":0.42,"timestamp":1700000000})";
    else {
      if (std::string_view(method) == "PUT" && path.ends_with("/read-status")) {
        if (payload.find("want_to_read") != payload.npos)
          status = "want_to_read";
        else if (payload.find("unread") != payload.npos)
          status = "unread";
        else
          status = "read";
      }
      response = "{\"id\":7,\"readStatus\":\"" + status + "\"}";
    }
    return fail ? 401 : 200;
  }
  int openStream(const HttpLogin& login, const char* method, std::string_view path, HttpBody body, size_t n) override {
    std::string bytes(body.size, '\0');
    if (body.read(body.context, 0, reinterpret_cast<uint8_t*>(bytes.data()), bytes.size()) != bytes.size()) return 0;
    return open(login, method, path, bytes, n);
  }
  int read(char* out, size_t n) override {
    n = std::min(n, response.size() - offset);
    memcpy(out, response.data() + offset, n);
    offset += n;
    return n;
  }
  int finish() override { return fail ? 401 : 200; }
  void close() override {}
};
class DeferredStatusSource final : public BookStatusSource {
 public:
  BookStatusSource& actual;
  bool defer = true;
  explicit DeferredStatusSource(BookStatusSource& source) : actual(source) {}
  bool supports(ReadingStatus status) const override { return actual.supports(status); }
  bool prepare(storage::ScopeView scope, const CatalogRow& row, BookStatusPlan& plan) override {
    return actual.prepare(scope, row, plan);
  }
  bool apply(const BookStatusPlan& plan, ReadingStatus status, uint64_t id) override {
    return !defer && actual.apply(plan, status, id);
  }
  bool acceptsUndo(const BookStatusPlan& plan, const storage::JournalEntry& entry) override {
    return actual.acceptsUndo(plan, entry);
  }
};
class LiveBookStatusTest : public testing::Test {
 protected:
  Http http;
  LiveAdapter adapter{http};
  Account account{adapter};
  HttpLogin login;
  std::unique_ptr<BookStatusSource> source{liveBookStatus(adapter, mapping)};
  BookStatus engine{*source};
  SyncScope scope;
  CatalogRow row;
  BookStatusRequest request;
  std::array<std::array<char, 192>, 3> paths{};
  std::array<char, 6000> scratch{}, finishScratch{};
  std::array<char, 1024> output{};
  std::array<char, PhaseHttp::ScratchBytes> arena{};
  storage::SourceIdentity identity{{{1}}, {{2}}, {}};
  void SetUp() override {
    card = {};
    nonce = 0;
    available = permit = true;
    admission.setReading(false);
    bindBookFileAccess(
        {[](const char*) { return available; }, entropy, []() { return uint64_t(1700000000); }, []() { return true; }});
    char secret[] = "0123456789abcdef0123456789abcdef";
    CredentialCapture capture;
    ASSERT_TRUE(capture.capture(LoginKind::Sync, "synthetic-origin", "synthetic-user", secret, 32, true));
    ASSERT_EQ(account.restoreLogin(capture, account.snapshot().ticket), AuthError::None);
    login.owner = account.snapshot().syncOwner;
    storage::Revision digest;
    ASSERT_TRUE(storage::SourceFile::lookupDigest({"BookSync sync connector v1", "synthetic-origin", "synthetic-user"},
                                                  digest));
    char key[65]{};
    for (unsigned i = 0; i < 32; ++i) std::snprintf(key + 2 * i, 3, "%02x", digest.bytes[i]);
    std::snprintf(paths[0].data(), paths[0].size(), "/.booksync/scope-%s.authority", key);
    for (unsigned i = 1; i < 3; ++i)
      std::snprintf(paths[i].data(), paths[i].size(), "%s%s", paths[0].data(), i == 1 ? ".tmp" : ".bak");
    SyncScopes authority({paths[0].data(), paths[1].data(), paths[2].data()});
    ASSERT_TRUE(authority.select(digest.bytes, entropy, nullptr, scope));
    ASSERT_TRUE(adapter.localQueue(scope.scopeTokens(), paths));
    std::strcpy(row.alias.data(), "7");
    row.reading = CatalogReading::InProgress;
    request.owner = account.snapshot().ticket;
    request.book = {{1, 2, 3, 0}, 0};
    request.foreground = 13;
    request.operation = 1;
    request.desired = ReadingStatus::Finished;
  }
  void bindLocal(bool position) {
    card.files["/book.epub"] = "abc";
    SHA256(reinterpret_cast<const uint8_t*>("abc"), 3, identity.revision.bytes.data());
    MatchBindings bindings(scope.scopeTokens(), allowed, nullptr);
    DownloadSpec spec;
    std::strcpy(spec.server.data(), scope.server.data());
    std::strcpy(spec.account.data(), scope.account.data());
    std::strcpy(spec.book.data(), "7");
    std::strcpy(spec.file.data(), "9");
    std::strcpy(spec.path.data(), "/book.epub");
    std::strcpy(spec.proof.data(), "900150983cd24fb0d6963f7d28e17f72");
    spec.identity = identity;
    ASSERT_TRUE(bindings.acquired(spec, scratch.data(), scratch.size()));
    if (position) {
      uint8_t raw[20];
      progress_record::encode({0, 4, 20, true, 42, true}, 1, raw);
      card.files["/cache/book.epub/progress.bin"] = {reinterpret_cast<const char*>(raw), 20};
    }
  }
  BookStatusResult set() { return engine.execute(request, scope.scopeTokens(), row); }
  void drain(bool unavailable = false) {
    storage::LifecycleJournal journal({paths[0].data(), paths[1].data(), paths[2].data()});
    struct Proof final : FinishPositionProof {
      BookStatusSource& source;
      storage::ScopeView scope;
      Proof(BookStatusSource& s, storage::ScopeView v) : source(s), scope(v) {}
      bool delivered(const storage::JournalEntry& e) const override { return source.positionDelivered(scope, e); }
    } proof(*source, scope.scopeTokens());
    Finish finish(journal, proof, finishScratch.data(), finishScratch.size());
    class Transport final : public ServerAdapter {
     public:
      LiveBookStatusTest& test;
      PhaseHttp wire;
      explicit Transport(LiveBookStatusTest& t)
          : test(t), wire(t.http, t.login, {"device", {}}, t.arena.data(), t.arena.size(), []() { return permit; }) {}
      Capabilities capabilities() const override { return {}; }
      Snapshot cachedSnapshot() const override { return {}; }
      CommandStatus deliver(const SyncWriterToken&, Intent) override { return CommandStatus::Unavailable; }
      PhaseOutcome syncPhase(const SyncWriterToken& t, const PhaseRequest& r) override {
        return deliverBookPosition(t, r, wire, *test.source, test.scope.scopeTokens(), test.output.data(),
                                   test.output.size());
      }
      PhaseOutcome finishPhase(const SyncWriterToken& t, const FinishRequest& r) override {
        return deliverBookStatus(t, r, wire, test.account, *test.source, test.scope.scopeTokens(), test.output.data(),
                                 test.output.size());
      }
    } transport(*this);
    SyncOwner owner(journal, transport, scope.server.data(), scope.account.data(), scratch.data(), scratch.size(),
                    nullptr, nullptr, &finish);
    ASSERT_EQ(owner.activate(), SyncResult::Ready);
    for (unsigned i = 0; i < 50; ++i) {
      const auto result = owner.step();
      if (unavailable && result != SyncResult::Advanced && result != SyncResult::Completed) {
        EXPECT_EQ(result, SyncResult::Unavailable);
        return;
      }
      if (result == SyncResult::Idle) return;
      ASSERT_TRUE(result == SyncResult::Advanced || result == SyncResult::Completed) << int(result);
    }
    FAIL() << "Status delivery did not settle";
  }
};
TEST_F(LiveBookStatusTest, OnlyConfiguredProducersAdvertiseCapabilitiesWithoutIo) {
  EXPECT_FALSE(adapter.capabilities().delivery);
  EXPECT_FALSE(adapter.capabilities().bookStatus);
  LiveAdapter configured(
      http,
      [](LiveAdapter&, Account&, HttpPort&, const HttpLogin&, const SyncWorkRequest&, SyncPublication&) {
        return SyncWorkResult::Unavailable;
      },
      []() -> std::unique_ptr<LiveCopyCoordinator> {
        ADD_FAILURE() << "Capability lookup invoked factory";
        return {};
      },
      [](LiveAdapter&) -> std::unique_ptr<BookStatusSource> {
        ADD_FAILURE() << "Capability lookup invoked factory";
        return {};
      });
  EXPECT_TRUE(configured.capabilities().delivery);
  EXPECT_TRUE(configured.capabilities().bookStatus);
  EXPECT_TRUE(http.calls.empty());
}
TEST_F(LiveBookStatusTest, NativeApplyRetryUsesTheOriginalJournalEvent) {
  bindLocal(true);
  DeferredStatusSource deferred(*source);
  BookStatus attempted(deferred);
  auto failed = attempted.execute(request, scope.scopeTokens(), row);
  ASSERT_EQ(failed.outcome, BookStatusOutcome::Error);
  storage::LifecycleJournal journal({paths[0].data(), paths[1].data(), paths[2].data()});
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  const auto admitted = journal.sequence();
  request.token = failed.token;
  ++request.operation;
  deferred.defer = false;
  auto saved = attempted.execute(request, scope.scopeTokens(), row);
  ASSERT_EQ(saved.outcome, BookStatusOutcome::Saved);
  EXPECT_EQ(saved.token, failed.token);
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  EXPECT_EQ(journal.sequence(), admitted);
  EXPECT_TRUE(BookReadingStats::load("/cache/book.epub").isCompleted);
  drain();
  EXPECT_EQ(http.status, "read");
}
TEST_F(LiveBookStatusTest, WorkerRecoversAdmittedNativeApplyBeforePositionAndStatus) {
  bindLocal(true);
  DeferredStatusSource deferred(*source);
  BookStatus attempted(deferred);
  auto failed = attempted.execute(request, scope.scopeTokens(), row);
  ASSERT_EQ(failed.outcome, BookStatusOutcome::Error);
  EXPECT_FALSE(BookReadingStats::load("/cache/book.epub").isCompleted);
  drain();
  EXPECT_TRUE(BookReadingStats::load("/cache/book.epub").isCompleted);
  EXPECT_EQ(http.status, "read");
  auto position = std::find(http.calls.begin(), http.calls.end(), "PUT /koreader/syncs/progress");
  auto status = std::find(http.calls.begin(), http.calls.end(), "PUT /books/7/read-status");
  EXPECT_LT(position, status);
}
TEST_F(LiveBookStatusTest, PendingNativeApplyCannotOverwriteANewerReaderSave) {
  bindLocal(false);
  DeferredStatusSource deferred(*source);
  BookStatus attempted(deferred);
  auto failed = attempted.execute(request, scope.scopeTokens(), row);
  ASSERT_EQ(failed.outcome, BookStatusOutcome::Error);
  auto stats = BookReadingStats::load("/cache/book.epub");
  ++stats.sessionCount;
  ASSERT_TRUE(stats.save("/cache/book.epub"));
  storage::LifecycleJournal journal({paths[0].data(), paths[1].data(), paths[2].data()});
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  storage::JournalEntry entry;
  ASSERT_EQ(journal.read(failed.token, entry, scratch.data(), scratch.size()), storage::JournalResult::Ok);
  EXPECT_FALSE(source->admits(scope.scopeTokens(), entry));
  EXPECT_FALSE(BookReadingStats::load("/cache/book.epub").isCompleted);
  EXPECT_TRUE(http.calls.empty());
}
TEST_F(LiveBookStatusTest, DeliveredPositionFenceRejectsUndoAfterNativePositionAba) {
  bindLocal(true);
  auto saved = set();
  ASSERT_EQ(saved.outcome, BookStatusOutcome::Saved);
  drain();
  http.calls.clear();
  uint8_t raw[20];
  progress_record::encode({0, 4, 20, true, 42, true}, 2, raw);
  card.files["/cache/book.epub/progress.bin"] = {reinterpret_cast<const char*>(raw), 20};
  request.action = BookStatusAction::Undo;
  request.token = saved.token;
  ++request.operation;
  EXPECT_EQ(engine.execute(request, scope.scopeTokens(), row).outcome, BookStatusOutcome::Stale);
  EXPECT_TRUE(BookReadingStats::load("/cache/book.epub").isCompleted);
  EXPECT_TRUE(http.calls.empty());
}
TEST_F(LiveBookStatusTest, UndoCannotClaimAnUnwritablePriorStatus) {
  row.reading = CatalogReading::Rereading;
  auto saved = set();
  ASSERT_EQ(saved.outcome, BookStatusOutcome::Saved);
  EXPECT_FALSE(saved.canUndo);
  request.action = BookStatusAction::Undo;
  request.token = saved.token;
  ++request.operation;
  EXPECT_EQ(engine.execute(request, scope.scopeTokens(), row).outcome, BookStatusOutcome::Stale);
  EXPECT_TRUE(http.calls.empty());
}
TEST_F(LiveBookStatusTest, UndoOfNewerChoiceStillDeliversTheRestoredEarlierIntent) {
  bindLocal(false);
  auto first = set();
  ASSERT_EQ(first.outcome, BookStatusOutcome::Saved);
  request.desired = ReadingStatus::WantToRead;
  ++request.operation;
  auto second = set();
  ASSERT_EQ(second.outcome, BookStatusOutcome::Saved);
  request.action = BookStatusAction::Undo;
  request.token = second.token;
  ++request.operation;
  ASSERT_EQ(engine.execute(request, scope.scopeTokens(), row).outcome, BookStatusOutcome::Undone);
  EXPECT_TRUE(BookReadingStats::load("/cache/book.epub").isCompleted);
  drain();
  EXPECT_EQ(http.status, "read");
  EXPECT_TRUE(BookReadingStats::load("/cache/book.epub").isCompleted);
}
TEST_F(LiveBookStatusTest, FailedNativeUndoHoldsAndRetriesTheSameRestoration) {
  bindLocal(false);
  DeferredStatusSource deferred(*source);
  deferred.defer = false;
  BookStatus attempted(deferred);
  auto first = attempted.execute(request, scope.scopeTokens(), row);
  ASSERT_EQ(first.outcome, BookStatusOutcome::Saved);
  request.desired = ReadingStatus::WantToRead;
  ++request.operation;
  auto second = attempted.execute(request, scope.scopeTokens(), row);
  ASSERT_EQ(second.outcome, BookStatusOutcome::Saved);
  deferred.defer = true;
  request.action = BookStatusAction::Undo;
  request.token = second.token;
  ++request.operation;
  auto failed = attempted.execute(request, scope.scopeTokens(), row);
  ASSERT_EQ(failed.outcome, BookStatusOutcome::Error);
  EXPECT_TRUE(failed.held);
  EXPECT_TRUE(failed.canUndo);
  EXPECT_EQ(failed.token, second.token);
  storage::LifecycleJournal journal({paths[0].data(), paths[1].data(), paths[2].data()});
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  storage::JournalEntry original;
  ASSERT_EQ(journal.read(first.token, original, scratch.data(), scratch.size()), storage::JournalResult::Ok);
  EXPECT_FALSE(source->admits(scope.scopeTokens(), original));
  EXPECT_FALSE(BookReadingStats::load("/cache/book.epub").isCompleted);
  deferred.defer = false;
  ++request.operation;
  ASSERT_EQ(attempted.execute(request, scope.scopeTokens(), row).outcome, BookStatusOutcome::Undone);
  EXPECT_FALSE(attempted.held());
  drain();
  EXPECT_EQ(http.status, "read");
  EXPECT_TRUE(BookReadingStats::load("/cache/book.epub").isCompleted);
}
TEST_F(LiveBookStatusTest, RemoteOnlyBookUsesF20WithoutInventingANativePosition) {
  auto result = set();
  ASSERT_EQ(result.outcome, BookStatusOutcome::Saved);
  EXPECT_TRUE(result.held);
  EXPECT_TRUE(http.calls.empty());
  drain();
  ASSERT_FALSE(http.calls.empty());
  EXPECT_EQ(http.status, "read");
  for (const auto& call : http.calls) EXPECT_EQ(call.find("syncs/progress"), std::string::npos);
}
TEST_F(LiveBookStatusTest, WantToReadUsesTheSameGuardedStatusWriter) {
  request.desired = ReadingStatus::WantToRead;
  ASSERT_EQ(set().outcome, BookStatusOutcome::Saved);
  drain();
  EXPECT_EQ(http.status, "want_to_read");
}
TEST_F(LiveBookStatusTest, UnknownStatusAndUnwritableRereadingDoNotAdmitAnIntent) {
  request.desired = ReadingStatus::Rereading;
  EXPECT_EQ(set().outcome, BookStatusOutcome::Blocked);
  request.desired = ReadingStatus::Finished;
  row.reading = CatalogReading::Unknown;
  EXPECT_EQ(set().outcome, BookStatusOutcome::Error);
  EXPECT_TRUE(http.calls.empty());
}
TEST_F(LiveBookStatusTest, LocalCompletionReusesNativeStatsWriterAndPreservesSidecars) {
  bindLocal(false);
  card.files["/cache/book.epub/bookmarks.bin"] = "bookmarks";
  ASSERT_EQ(set().outcome, BookStatusOutcome::Saved);
  EXPECT_TRUE(BookReadingStats::load("/cache/book.epub").isCompleted);
  EXPECT_EQ(card.files["/cache/book.epub/bookmarks.bin"], "bookmarks");
  drain();
  EXPECT_EQ(http.status, "read");
}
TEST_F(LiveBookStatusTest, NativePositionTransportPrecedesStatusAndRetainsRawProgress) {
  bindLocal(true);
  const auto raw = card.files["/cache/book.epub/progress.bin"];
  ASSERT_EQ(set().outcome, BookStatusOutcome::Saved);
  drain();
  auto position = std::find(http.calls.begin(), http.calls.end(), "PUT /koreader/syncs/progress");
  auto status = std::find(http.calls.begin(), http.calls.end(), "PUT /koreader/plugin/catalog/books/7/read-status");
  ASSERT_NE(position, http.calls.end());
  ASSERT_NE(status, http.calls.end());
  EXPECT_LT(position, status);
  EXPECT_EQ(card.files["/cache/book.epub/progress.bin"], raw);
}
TEST_F(LiveBookStatusTest, UndoRestoresNativeCompletionAndRejectsANewerNativeSave) {
  bindLocal(false);
  auto result = set();
  ASSERT_EQ(result.outcome, BookStatusOutcome::Saved);
  request.action = BookStatusAction::Undo;
  request.token = result.token;
  ++request.operation;
  ASSERT_EQ(engine.execute(request, scope.scopeTokens(), row).outcome, BookStatusOutcome::Undone);
  EXPECT_FALSE(BookReadingStats::load("/cache/book.epub").isCompleted);
  request.action = BookStatusAction::Set;
  request.desired = ReadingStatus::Finished;
  ++request.operation;
  result = set();
  ASSERT_EQ(result.outcome, BookStatusOutcome::Saved);
  auto stats = BookReadingStats::load("/cache/book.epub");
  ++stats.sessionCount;
  ASSERT_TRUE(stats.save("/cache/book.epub"));
  request.action = BookStatusAction::Undo;
  request.token = result.token;
  ++request.operation;
  EXPECT_EQ(engine.execute(request, scope.scopeTokens(), row).outcome, BookStatusOutcome::Stale);
  EXPECT_TRUE(BookReadingStats::load("/cache/book.epub").isCompleted);
  storage::LifecycleJournal journal({paths[0].data(), paths[1].data(), paths[2].data()});
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  storage::JournalEntry entry;
  ASSERT_EQ(journal.read(result.token, entry, scratch.data(), scratch.size()), storage::JournalResult::Ok);
  EXPECT_NE(entry.checkpoint, "BSFC1");
}
TEST_F(LiveBookStatusTest, OpenFileAndChangedNativePositionCannotAuthorizeAStatus) {
  bindLocal(true);
  available = false;
  EXPECT_EQ(set().outcome, BookStatusOutcome::Error);
  EXPECT_TRUE(http.calls.empty());
}
}  // namespace
namespace booksync {
Admission& networkAdmission() { return admission; }
TEST_F(LiveBookStatusTest, AuthenticationFailureRetainsIntentWithoutSendingStatus) {
  ASSERT_EQ(set().outcome, BookStatusOutcome::Saved);
  http.fail = true;
  drain(true);
  for (const auto& call : http.calls) EXPECT_FALSE(call.starts_with("PUT "));
  storage::LifecycleJournal journal({paths[0].data(), paths[1].data(), paths[2].data()});
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  EXPECT_GT(journal.pending(), 0u);
  http.fail = false;
  drain();
  EXPECT_EQ(http.status, "read");
}
}  // namespace booksync
std::string KOReaderDocumentId::calculate(const std::string&, uint32_t*) { return {}; }
