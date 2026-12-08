#include <KOReaderDocumentId.h>
#include <gtest/gtest.h>

#include <cstdio>
#include <cstring>

#include "booksync/server/bookorbit/LiveCopies.h"
#include "booksync/server/bookorbit/MatchBindings.h"
#include "booksync/server/bookorbit/SyncScopes.h"
#include "booksync/services/BookFileAccess.h"
#include "booksync/services/RefreshProgress.h"
#include "booksync/services/SyncOwner.h"
#include "booksync/storage/ProjectionStore.h"
#include "booksync/storage/SourceFile.h"
#include "booksync/system/NetworkPhase.h"
using namespace booksync;
using namespace booksync::server;
namespace {
Admission admission{{nullptr, [](void*) { return MemorySnapshot{128 * 1024, 64 * 1024, 0}; },
                     [](void*) { return true; }, [](void*) { return true; }, [](void*) { return true; }},
                    true};
bool allowed() { return admission.permitted(); }
uint8_t entropyByte = 0;
bool entropy(uint8_t* out, size_t count, void*) {
  for (size_t i = 0; i < count; ++i) out[i] = ++entropyByte;
  return true;
}
bool connected = true;
bool connect() { return connected; }
struct Http final : HttpPort {
  std::string manifest =
      R"({"items":[{"id":7,"title":"Synthetic","files":[{"id":9,"format":"epub","sizeBytes":3,"contentVersion":"v1","fileHash":"900150983cd24fb0d6963f7d28e17f72","downloadUrl":"/api/v1/koreader/plugin/catalog/files/9/download"}]}],"hasNext":false,"nextCursor":null,"restartRequired":false})";
  std::string body;
  size_t offset = 0;
  unsigned binaries = 0;
  int code = 200;
  bool corrupt = false;
  int open(const HttpLogin&, const char*, std::string_view, std::string_view, size_t) override {
    body = manifest;
    offset = 0;
    return code;
  }
  int openBinary(const HttpLogin&, std::string_view path, size_t) override {
    EXPECT_EQ(path, "/koreader/plugin/catalog/files/9/download");
    ++binaries;
    body = corrupt ? "xyz" : "abc";
    offset = 0;
    return code;
  }
  int read(char* out, size_t size) override {
    size = std::min(size, body.size() - offset);
    memcpy(out, body.data() + offset, size);
    offset += size;
    return int(size);
  }
  int finish() override { return code; }
  void close() override {}
};
class LiveAcquisitionTest : public testing::Test {
 protected:
  Http http;
  LiveAdapter adapter{http};
  HttpLogin login;
  LiveCopies copies;
  SyncScope scope;
  AcquisitionRequest selection;
  SyncWorkRequest request{{7, 1}, "device", allowed, entropy, nullptr, nullptr, connect};
  CatalogRow row;
  void SetUp() override {
    card = {};
    bindBookFileAccess(
        {[](const char*) { return true; }, entropy, []() { return uint64_t(1700000000); }, []() { return true; }});
    connected = true;
    entropyByte = 0;
    admission.setReading(false);
    strcpy(login.origin.data(), "synthetic-origin");
    strcpy(login.user.data(), "synthetic-user");
    storage::Revision lookup;
    ASSERT_TRUE(storage::SourceFile::lookupDigest(
        {"BookSync sync connector v1", login.origin.data(), login.user.data()}, lookup));
    char key[65]{};
    for (unsigned i = 0; i < 32; ++i) snprintf(key + 2 * i, 3, "%02x", lookup.bytes[i]);
    std::array<std::array<char, 192>, 3> paths{};
    snprintf(paths[0].data(), paths[0].size(), "/.booksync/scope-%s.authority", key);
    for (unsigned i = 1; i < 3; ++i)
      snprintf(paths[i].data(), paths[i].size(), "%s%s", paths[0].data(), i == 1 ? ".tmp" : ".bak");
    SyncScopes authority({paths[0].data(), paths[1].data(), paths[2].data()});
    ASSERT_TRUE(authority.select(lookup.bytes, entropy, nullptr, scope));
    strcpy(selection.server.data(), scope.server.data());
    strcpy(selection.account.data(), scope.account.data());
    selection.owner = request.owner;
    selection.action = AcquisitionAction::Start;
    // Parse the exact production manifest to save the same bounded selection.
    struct Transport : CatalogTransport {
      Http& http;
      HttpLogin& login;
      Transport(Http& h, HttpLogin& l) : http(h), login(l) {}
      int open(std::string_view path) override { return http.open(login, "GET", path, {}, 10000); }
      int read(char* out, size_t n) override { return http.read(out, n); }
      int finish() override { return http.finish(); }
      void close() override { http.close(); }
    } transport{http, login};
    Catalog catalog(transport);
    ASSERT_TRUE(catalog.start({}));
    ASSERT_EQ(catalog.next(row), CatalogStep::Record);
    ASSERT_EQ(catalog.next(row), CatalogStep::End);
    storage::ProjectionStore store{7, 1, scope.scopeTokens()};
    ASSERT_TRUE(store.begin());
    storage::IndexRecord record;
    record.title = row.title;
    ASSERT_TRUE(store.append(row, record));
    ASSERT_TRUE(store.commit());
    selection.book = {store.index().provenance(), 0};
    ASSERT_TRUE(copies.recover(request.owner));
    // The production coordinator borrows the adapter's authenticated cursor.
    char secret[] = "0123456789abcdef0123456789abcdef";
    CredentialCapture credentials;
    ASSERT_TRUE(credentials.capture(LoginKind::Sync, "synthetic-origin", "synthetic-user", secret, 32, true));
    const auto restored = adapter.restoreLogin(credentials);
    ASSERT_EQ(restored.error, AuthError::None);
    ASSERT_TRUE(adapter.selectSyncSession(restored.owner));
    ASSERT_EQ(admission.begin(TAILNET_JOB_CATALOG), AdmissionResult::Admitted);
  }
  void TearDown() override {
    adapter.endSyncSession();
    EXPECT_TRUE(admission.finish());
  }
  DownloadStatus run(AcquisitionObserver observer = {}) {
    return copies.acquire(adapter, http, login, request, selection, observer);
  }
};
TEST_F(LiveAcquisitionTest, ReplacementWalkBorrowsCommittedSyncStateAndRejectsWrongScopeOrShortScratch) {
  storage::ProjectionStore projection(7, 1, scope.scopeTokens());
  ASSERT_TRUE(projection.recover());
  MatchBindings bindings(scope.scopeTokens(), [](void*) { return true; }, nullptr);
  storage::IndexRecord record;
  std::array<char, SyncOwner::ScratchBytes> scratch;
  CopyBorrow borrow{projection, bindings, row, record, scratch};
  EXPECT_TRUE(copies.runBorrowed(adapter, http, login, request, scope.scopeTokens(), false, borrow));
  EXPECT_EQ(http.binaries, 0u);
  EXPECT_EQ(card.handles, 0);
  borrow.scratch = std::span<char>(scratch).first(scratch.size() - 1);
  EXPECT_FALSE(copies.runBorrowed(adapter, http, login, request, scope.scopeTokens(), false, borrow));
  borrow.scratch = scratch;
  EXPECT_FALSE(copies.runBorrowed(adapter, http, login, request, {"foreign", "account"}, false, borrow));
  EXPECT_EQ(card.handles, 0);
}
TEST_F(LiveAcquisitionTest, EmptyBindingRegistrySkipsPayloadReadsButCompletesProgress) {
  storage::ProjectionStore projection(7, 1, scope.scopeTokens());
  ASSERT_TRUE(projection.recover());
  MatchBindings bindings(scope.scopeTokens(), [](void*) { return true; }, nullptr);
  bindings.enableRegistryHints();
  ASSERT_TRUE(bindings.prepareRegistryHints());
  ASSERT_TRUE(bindings.registryKnownEmpty());
  storage::IndexRecord record;
  std::array<char, SyncOwner::ScratchBytes> scratch;
  CopyBorrow borrow{projection, bindings, row, record, scratch};
  RefreshProgress progress;
  progress.catalogSample(1, true, 1, 1, 0);
  request.progress = &progress;
  const auto bytes = card.bytesRead;
  ASSERT_TRUE(copies.runBorrowed(adapter, http, login, request, scope.scopeTokens(), false, borrow));
  EXPECT_EQ(card.bytesRead, bytes);
  EXPECT_EQ(progress.read().done, 3u);
  EXPECT_EQ(progress.read().total, 5u);
  EXPECT_EQ(http.binaries, 0u);
  request.permitted = []() { return false; };
  EXPECT_FALSE(copies.runBorrowed(adapter, http, login, request, scope.scopeTokens(), false, borrow));
}
TEST_F(LiveAcquisitionTest, LocalReplacementWalkReportsCompletedRowsWithoutDownloading) {
  RefreshProgress progress;
  progress.catalogSample(1, true, 1, 1, 0);
  request.progress = &progress;
  static uint32_t clock = 0;
  clock = 0;
  request.millis = []() { return clock += 1000; };
  ASSERT_TRUE(copies.run(adapter, http, login, request, scope.scopeTokens(), false));
  EXPECT_EQ(progress.read().step, RefreshStep::Finishing);
  EXPECT_EQ(progress.read().percent, 85);
  EXPECT_EQ(progress.read().done, 3u);
  EXPECT_EQ(progress.read().total, 5u);
  EXPECT_EQ(progress.read().etaSeconds, 0u);
  EXPECT_EQ(http.binaries, 0u);
  EXPECT_EQ(card.handles, 0);
}
TEST_F(LiveAcquisitionTest, CancelledReplacementWalkDoesNotReportUnvisitedRows) {
  RefreshProgress progress;
  progress.catalogSample(1, true, 1, 1, 0);
  request.progress = &progress;
  request.permitted = []() { return false; };
  EXPECT_FALSE(copies.run(adapter, http, login, request, scope.scopeTokens(), false));
  EXPECT_EQ(progress.read().percent, 83);
  EXPECT_EQ(progress.read().done, 2u);
  EXPECT_EQ(progress.read().total, 5u);
  EXPECT_EQ(http.binaries, 0u);
  EXPECT_EQ(card.handles, 0);
}
TEST_F(LiveAcquisitionTest, VerifiedFirstCopyLinksAndResolvesOfflineAfterRestart) {
  const auto result = run();
  ASSERT_EQ(result.state, DownloadState::Complete);
  EXPECT_EQ(result.error, DownloadError::None);
  EXPECT_EQ(http.binaries, 1u);
  EXPECT_EQ(card.handles, 0);
  ASSERT_TRUE(admission.finish());
  card.restart();
  storage::IndexRecord record;
  ASSERT_TRUE(copies.resolve(scope.scopeTokens(), row, record));
  EXPECT_EQ(card.files[record.path.data()], "abc");
  EXPECT_TRUE(storage::valid(record.source));
  EXPECT_EQ(card.handles, 0);
}
TEST_F(LiveAcquisitionTest, ConnectConsentDoesNotDownloadAndConnectFailureIsTyped) {
  selection.action = AcquisitionAction::Connect;
  EXPECT_EQ(run().state, DownloadState::Complete);
  EXPECT_EQ(http.binaries, 0u);
  connected = false;
  EXPECT_EQ(run().error, DownloadError::Connection);
  EXPECT_EQ(http.binaries, 0u);
}
TEST_F(LiveAcquisitionTest, ForeignScopeAndStaleSelectionNeverReachTransport) {
  ++selection.book.provenance.generation;
  EXPECT_EQ(run().error, DownloadError::Invalid);
  EXPECT_EQ(http.binaries, 0u);
  selection.account[0] = 'x';
  EXPECT_EQ(run().error, DownloadError::Invalid);
  EXPECT_EQ(http.binaries, 0u);
}
TEST_F(LiveAcquisitionTest, AuthFailureCannotPublishACopy) {
  http.code = 401;
  EXPECT_EQ(run().error, DownloadError::Authentication);
  EXPECT_EQ(http.binaries, 0u);
}
TEST_F(LiveAcquisitionTest, DigestMismatchKeepsTheBookRemote) {
  http.corrupt = true;
  const auto result = run();
  EXPECT_EQ(result.state, DownloadState::Failed);
  EXPECT_EQ(result.error, DownloadError::Digest);
  for (const auto& file : card.files) EXPECT_FALSE(file.first.ends_with(".epub"));
}
TEST_F(LiveAcquisitionTest, CancelBeforeAdmissionNeverStartsTransport) {
  EXPECT_EQ(run({nullptr, nullptr, [](void*) { return true; }}).state, DownloadState::Canceled);
  EXPECT_EQ(http.binaries, 0u);
}
TEST_F(LiveAcquisitionTest, SpaceFailureDoesNotPublishAnArtifact) {
  card.capacityBytes = DownloadJobs::Headroom + 1;
  const auto result = run();
  EXPECT_EQ(result.state, DownloadState::Failed);
  EXPECT_EQ(result.error, DownloadError::NoSpace);
  for (const auto& file : card.files) EXPECT_FALSE(file.first.ends_with(".epub"));
}
TEST_F(LiveAcquisitionTest, LinkFailureRetainsVerifiedBytesAndRetryDoesNotDownloadAgain) {
  const auto result = run({nullptr,
                           [](void*, DownloadStatus status) {
                             if (status.state == DownloadState::Linking) card.readOnly = true;
                           },
                           nullptr});
  ASSERT_EQ(result.state, DownloadState::Linking);
  ASSERT_EQ(result.error, DownloadError::StorageFailure);
  EXPECT_EQ(http.binaries, 1u);
  card.readOnly = false;
  selection.action = AcquisitionAction::Resume;
  selection.job = result.id;
  const auto retried = run();
  EXPECT_EQ(retried.state, DownloadState::Complete);
  EXPECT_EQ(http.binaries, 1u);
  EXPECT_EQ(card.handles, 0);
}
TEST_F(LiveAcquisitionTest, ExplicitCancelDuringTransferNeverLinksOrRestarts) {
  bool canceled = false;
  const auto result = run({&canceled,
                           [](void* raw, DownloadStatus status) {
                             if (status.received) *static_cast<bool*>(raw) = true;
                           },
                           [](void* raw) { return *static_cast<bool*>(raw); }});
  EXPECT_EQ(result.state, DownloadState::Canceled);
  EXPECT_EQ(http.binaries, 1u);
  for (const auto& file : card.files) EXPECT_FALSE(file.first.ends_with(".epub"));
  selection.action = AcquisitionAction::Resume;
  selection.job = result.id;
  EXPECT_EQ(run().state, DownloadState::Complete);
  EXPECT_EQ(http.binaries, 2u);
}
TEST_F(LiveAcquisitionTest, ChangedExactSelectionCannotAcquireAnotherEdition) {
  const auto at = http.manifest.find("v1");
  ASSERT_NE(at, std::string::npos);
  http.manifest.replace(at, 2, "v2");
  EXPECT_EQ(run().error, DownloadError::Edition);
  EXPECT_EQ(http.binaries, 0u);
}
TEST_F(LiveAcquisitionTest, UnknownSizePublishesNoInventedTotal) {
  row.files[0].sizeKnown = false;
  row.files[0].bytes = 0;
  storage::ProjectionStore store{7, 1, scope.scopeTokens()};
  ASSERT_TRUE(store.begin());
  storage::IndexRecord record;
  record.title = row.title;
  ASSERT_TRUE(store.append(row, record));
  ASSERT_TRUE(store.commit());
  selection.book = {store.index().provenance(), 0};
  bool sawUnknown = false;
  const auto result = run({&sawUnknown,
                           [](void* raw, DownloadStatus status) {
                             if (status.state == DownloadState::Transferring && !status.totalKnown && !status.total)
                               *static_cast<bool*>(raw) = true;
                           },
                           nullptr});
  EXPECT_EQ(result.state, DownloadState::Complete);
  EXPECT_TRUE(sawUnknown);
  // Once EOF and verification finish, the observed artifact length is known.
  EXPECT_TRUE(result.totalKnown);
  EXPECT_EQ(result.total, 3u);
  EXPECT_EQ(result.received, 3u);
}
TEST_F(LiveAcquisitionTest, MissingLinkedFileReacquiresTheSameCanonicalEditionAndPath) {
  ASSERT_EQ(run().state, DownloadState::Complete);
  ASSERT_TRUE(admission.finish());
  storage::IndexRecord original;
  ASSERT_TRUE(copies.resolve(scope.scopeTokens(), row, original));
  ASSERT_TRUE(Storage.remove(original.path.data()));
  ASSERT_TRUE(Storage.syncFilesystem());
  ASSERT_EQ(admission.begin(TAILNET_JOB_CATALOG), AdmissionResult::Admitted);
  ASSERT_EQ(run().state, DownloadState::Complete);
  ASSERT_TRUE(admission.finish());
  storage::IndexRecord again;
  ASSERT_TRUE(copies.resolve(scope.scopeTokens(), row, again));
  EXPECT_EQ(again.source, original.source);
  EXPECT_EQ(again.path, original.path);
  EXPECT_EQ(http.binaries, 2u);
}
TEST_F(LiveAcquisitionTest, RecoveredPausedJobIsPublishedAndExactStartResumesIt) {
  auto failed = run({nullptr,
                     [](void*, DownloadStatus status) {
                       if (status.state == DownloadState::Linking) card.readOnly = true;
                     },
                     nullptr});
  ASSERT_EQ(failed.state, DownloadState::Linking);
  card.readOnly = false;
  ASSERT_TRUE(admission.finish());
  card.restart();
  LiveCopies restored;
  ASSERT_TRUE(restored.recover(request.owner));
  DownloadStatus published;
  uint8_t ordinal = 255;
  ASSERT_TRUE(restored.recovered(scope.scopeTokens(), row, published, ordinal));
  EXPECT_EQ(ordinal, 0);
  EXPECT_EQ(published.state, DownloadState::Paused);
  auto other = row;
  std::strcpy(other.alias.data(), "8");
  EXPECT_FALSE(restored.recovered(scope.scopeTokens(), other, published, ordinal));
  ASSERT_EQ(admission.begin(TAILNET_JOB_CATALOG), AdmissionResult::Admitted);
  const auto done = restored.acquire(adapter, http, login, request, selection, {});
  EXPECT_EQ(done.state, DownloadState::Complete);
  EXPECT_EQ(http.binaries, 1u);
}
TEST_F(LiveAcquisitionTest, PausedLinkDescriptorStillProtectsItsReservedPath) {
  ASSERT_EQ(run({nullptr,
                 [](void*, DownloadStatus status) {
                   if (status.state == DownloadState::Linking) card.readOnly = true;
                 },
                 nullptr})
                .state,
            DownloadState::Linking);
  card.readOnly = false;
  std::string path;
  for (const auto& [name, bytes] : card.files)
    if (name.ends_with(".epub")) path = name;
  ASSERT_FALSE(path.empty());
  EXPECT_TRUE(copies.reservesFile(path.c_str()));
  EXPECT_FALSE(copies.reservesFile("/other.epub"));
  ASSERT_TRUE(admission.finish());
  card.restart();
  ASSERT_TRUE(copies.recover(request.owner));
  EXPECT_TRUE(copies.reservesFile(path.c_str()));
}
TEST_F(LiveAcquisitionTest, UnknownCopyRecoveryProtectsFilesUntilAuthorityIsRestored) {
  ASSERT_TRUE(admission.finish());
  card.files["/.booksync/copy.journal"] = "corrupt";
  LiveCopies unknown;
  EXPECT_FALSE(unknown.recover(request.owner));
  EXPECT_TRUE(unknown.reservesFile("/book.epub"));
}
}  // namespace
namespace booksync {
Admission& networkAdmission() { return admission; }
TEST_F(LiveAcquisitionTest, RetainedRemovalClaimDoesNotRequireOpeningTheBook) {
  ASSERT_EQ(run().state, DownloadState::Complete);
  ASSERT_TRUE(admission.finish());
  storage::IndexRecord record;
  ASSERT_TRUE(copies.claim(scope.scopeTokens(), row, record));
  EXPECT_TRUE(storage::valid(record.source));
  const auto original = record;
  card.files.erase(record.path.data());
  ASSERT_TRUE(copies.claim(scope.scopeTokens(), row, record));
  EXPECT_EQ(record.path, original.path);
  EXPECT_EQ(record.source, original.source);
  EXPECT_FALSE(copies.claim({"foreign", "account"}, row, record));
}
}  // namespace booksync
std::string KOReaderDocumentId::calculate(const std::string&, uint32_t*) {
  ADD_FAILURE() << "Replacement digest used by first acquisition";
  return {};
}
