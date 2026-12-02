#include <gtest/gtest.h>

#include "booksync/server/bookorbit/LiveAdapter.h"
#include "booksync/services/Account.h"

using namespace booksync;
using namespace booksync::server;
namespace {
class Http final : public HttpPort {
 public:
  unsigned calls = 0;
  int status = 200;
  std::string user, key, path, body = R"({"items":[],"hasMore":false,"total":0})";
  std::string dashboard = R"({"achievements":{"earned":3,"total":12}})";
  int finalStatus = 200;
  bool html = false, mismatch = false;
  size_t chunk = 4096;
  bool htmlResponse() const override { return html; }
  bool hostnameMismatch() const override { return mismatch; }
  size_t offset = 0;
  int open(const HttpLogin& login, const char*, std::string_view route, std::string_view, size_t) override {
    ++calls;
    user = login.user.data();
    key = login.secret.data();
    path = route;
    offset = 0;
    return status;
  }
  int read(char* out, size_t bytes) override {
    const auto& reply = path == "/koreader/plugin/catalog/dashboard" ? dashboard : body;
    const auto count = std::min({bytes, chunk, reply.size() - offset});
    memcpy(out, reply.data() + offset, count);
    offset += count;
    return count;
  }
  int finish() override { return status == 200 ? finalStatus : status; }
  void close() override {}
};
class LiveAdapterTest : public testing::Test {
 protected:
  Http http;
  LiveAdapter adapter{http};
  Account first{adapter}, second{adapter};
  CredentialCapture capture;
  void SetUp() override { card = {}; }
  AuthError restore(Account& account, const char* user) {
    char key[] = "0123456789abcdef0123456789abcdef";
    EXPECT_TRUE(capture.capture(LoginKind::Sync, "synthetic-origin", user, key, 32, true));
    return account.restoreLogin(capture, account.snapshot().ticket);
  }
};
TEST_F(LiveAdapterTest, RestoreNeverMakesAnAuthenticationRequestAndErasesInput) {
  EXPECT_EQ(restore(first, "first"), AuthError::None);
  EXPECT_EQ(http.calls, 0u);
  EXPECT_FALSE(capture.ready());
  EXPECT_TRUE(first.snapshot().syncReady);
  EXPECT_FALSE(first.snapshot().signedIn);
  EXPECT_TRUE(adapter.selectSyncSession(first.snapshot().syncOwner));
  EXPECT_NE(adapter.catalogSource(), nullptr);
}
TEST_F(LiveAdapterTest, SelectedSessionOwnsCatalogCredentials) {
  ASSERT_EQ(restore(first, "first"), AuthError::None);
  ASSERT_EQ(restore(second, "second"), AuthError::None);
  ASSERT_TRUE(adapter.selectSyncSession(first.snapshot().syncOwner));
  EXPECT_TRUE(adapter.startCatalog("synthetic-device"));
  EXPECT_EQ(http.user, "first");
  EXPECT_EQ(http.key, "0123456789abcdef0123456789abcdef");
  EXPECT_EQ(http.path.find("/koreader/plugin/catalog/manifest?size=200"), 0u);
  ASSERT_TRUE(adapter.selectSyncSession(second.snapshot().syncOwner));
  EXPECT_TRUE(adapter.startCatalog("synthetic-device"));
  EXPECT_EQ(http.user, "second");
}
TEST_F(LiveAdapterTest, RemovingOneConnectorCannotEraseAnother) {
  ASSERT_EQ(restore(first, "first"), AuthError::None);
  ASSERT_EQ(restore(second, "second"), AuthError::None);
  const auto previous = first.snapshot().syncOwner;
  ASSERT_EQ(first.removeLogin(LoginKind::Sync, first.snapshot().ticket), AuthError::None);
  EXPECT_FALSE(adapter.selectSyncSession(previous));
  EXPECT_TRUE(adapter.selectSyncSession(second.snapshot().syncOwner));
  EXPECT_TRUE(adapter.startCatalog("synthetic-device"));
  EXPECT_EQ(http.user, "second");
}
TEST_F(LiveAdapterTest, ExpiredCredentialsCannotBecomeAnEmptySuccessfulCatalog) {
  ASSERT_EQ(restore(first, "first"), AuthError::None);
  ASSERT_TRUE(adapter.selectSyncSession(first.snapshot().syncOwner));
  http.status = 401;
  EXPECT_FALSE(adapter.startCatalog("synthetic-device"));
  EXPECT_EQ(adapter.catalogSource()->error(), CatalogError::PermissionLost);
  EXPECT_EQ(adapter.sessionError(), AuthError::Unauthorized);
}
TEST_F(LiveAdapterTest, OfflineAndUnknownSessionNeverFallBackToAnotherLogin) {
  ASSERT_EQ(restore(first, "first"), AuthError::None);
  ASSERT_TRUE(adapter.selectSyncSession(first.snapshot().syncOwner));
  http.status = 0;
  EXPECT_FALSE(adapter.startCatalog("synthetic-device"));
  EXPECT_FALSE(adapter.selectSyncSession(999));
  EXPECT_EQ(adapter.catalogSource(), nullptr);
  EXPECT_FALSE(adapter.startCatalog("synthetic-device"));
  EXPECT_EQ(http.calls, 1u);
}
}  // namespace
TEST_F(LiveAdapterTest, ConnectorCapacityIsBoundedAndRemovedSlotsCanBeReused) {
  std::array<uint32_t, 10> owners{};
  for (auto& owner : owners) {
    char key[] = "0123456789abcdef0123456789abcdef";
    ASSERT_TRUE(capture.capture(LoginKind::Sync, "synthetic-origin", "synthetic-user", key, 32, true));
    const auto result = adapter.restoreLogin(capture);
    ASSERT_EQ(result.error, AuthError::None);
    owner = result.owner;
  }
  EXPECT_EQ(restore(first, "extra"), AuthError::Unavailable);
  EXPECT_EQ(adapter.removeLogin(LoginKind::Sync, owners[0]), AuthError::None);
  EXPECT_EQ(restore(first, "replacement"), AuthError::None);
  EXPECT_GT(first.snapshot().syncOwner, owners.back());
  EXPECT_FALSE(adapter.selectSyncSession(owners[0]));
  EXPECT_TRUE(adapter.selectSyncSession(first.snapshot().syncOwner));
}
TEST_F(LiveAdapterTest, IndependentLoginSignOutDoesNotEraseItsRetainedConnector) {
  ASSERT_EQ(restore(first, "first"), AuthError::None);
  const auto owner = first.snapshot().syncOwner;
  EXPECT_EQ(first.signOut(first.snapshot().ticket), AuthError::None);
  EXPECT_TRUE(first.snapshot().syncReady);
  EXPECT_TRUE(adapter.selectSyncSession(owner));
}
TEST_F(LiveAdapterTest, HeaderInjectionAndMalformedAdditionalAuthorizationStayUnavailable) {
  EXPECT_EQ(restore(first, "first\r\nInjected: value"), AuthError::Unavailable);
  char key[] = "0123456789abcdef0123456789abcdef";
  ASSERT_TRUE(capture.capture(LoginKind::Sync, "synthetic-origin", "synthetic-user", key, 32, true));
  EXPECT_EQ(adapter.restoreLogin(capture, {"id", {}}).error, AuthError::Unavailable);
  EXPECT_EQ(http.calls, 0u);
}
TEST_F(LiveAdapterTest, WorkerSessionRetirementDropsTheParserButPreservesItsLogin) {
  ASSERT_EQ(restore(first, "first"), AuthError::None);
  const auto owner = first.snapshot().syncOwner;
  ASSERT_TRUE(adapter.selectSyncSession(owner));
  ASSERT_NE(adapter.catalogSource(), nullptr);
  adapter.endSyncSession();
  EXPECT_EQ(adapter.catalogSource(), nullptr);
  EXPECT_FALSE(adapter.startCatalog("synthetic-device"));
  EXPECT_TRUE(adapter.selectSyncSession(owner));
  EXPECT_TRUE(adapter.startCatalog("synthetic-device"));
}

TEST_F(LiveAdapterTest, RequestedAwardsAreSavedOnlyInsideTheSelectedAdmittedSession) {
  ASSERT_EQ(restore(first, "first"), AuthError::None);
  ASSERT_EQ(restore(second, "second"), AuthError::None);
  const auto owner = first.snapshot().syncOwner;
  ASSERT_TRUE(adapter.requestAchievementSummary(owner));
  EXPECT_EQ(http.calls, 0);
  AchievementSummary out;
  uint64_t revision = 0;
  bool stale = false;
  ASSERT_TRUE(adapter.cachedAchievementSummary(owner, out, revision, stale));
  EXPECT_EQ(out.availability, AchievementAvailability::NotSaved);
  card.events.clear();
  ASSERT_TRUE(adapter.cachedAchievementSummary(owner, out, revision, stale));
  EXPECT_TRUE(card.events.empty());
  ASSERT_TRUE(adapter.selectSyncSession(owner));
  ASSERT_TRUE(adapter.startCatalog("synthetic-device"));
  EXPECT_EQ(http.calls, 2);
  adapter.endSyncSession();
  ASSERT_TRUE(adapter.cachedAchievementSummary(owner, out, revision, stale));
  EXPECT_EQ(out.availability, AchievementAvailability::Ready);
  EXPECT_EQ(out.earned, 3);
  EXPECT_FALSE(stale);
  EXPECT_FALSE(adapter.cachedAchievementSummary(second.snapshot().syncOwner, out, revision, stale));
  EXPECT_EQ(out.earned, 0);
}
TEST_F(LiveAdapterTest, OfflineRestoreUsesTheFullSavedAccountScope) {
  ASSERT_EQ(restore(first, "first"), AuthError::None);
  auto owner = first.snapshot().syncOwner;
  ASSERT_TRUE(adapter.requestAchievementSummary(owner));
  ASSERT_TRUE(adapter.selectSyncSession(owner));
  ASSERT_TRUE(adapter.startCatalog("synthetic-device"));
  adapter.endSyncSession();
  Http offline;
  LiveAdapter restored(offline);
  Account account(restored);
  CredentialCapture input;
  char key[] = "0123456789abcdef0123456789abcdef";
  ASSERT_TRUE(input.capture(LoginKind::Sync, "synthetic-origin", "first", key, 32, true));
  ASSERT_EQ(account.restoreLogin(input, account.snapshot().ticket), AuthError::None);
  owner = account.snapshot().syncOwner;
  ASSERT_TRUE(restored.requestAchievementSummary(owner));
  AchievementSummary out;
  uint64_t revision;
  bool stale;
  ASSERT_TRUE(restored.cachedAchievementSummary(owner, out, revision, stale));
  EXPECT_EQ(out.earned, 3);
  EXPECT_EQ(offline.calls, 0);
}
TEST_F(LiveAdapterTest, FailedFramingKeepsThePreviousSavedAwardsAndMarksThemStale) {
  ASSERT_EQ(restore(first, "first"), AuthError::None);
  auto owner = first.snapshot().syncOwner;
  ASSERT_TRUE(adapter.requestAchievementSummary(owner));
  ASSERT_TRUE(adapter.selectSyncSession(owner));
  ASSERT_TRUE(adapter.startCatalog("synthetic-device"));
  adapter.endSyncSession();
  http.dashboard = R"({"achievements":{"earned":4,"total":12}})";
  http.finalStatus = 0;
  ASSERT_TRUE(adapter.selectSyncSession(owner));
  adapter.startCatalog("synthetic-device");
  AchievementSummary out;
  uint64_t revision;
  bool stale;
  ASSERT_TRUE(adapter.cachedAchievementSummary(owner, out, revision, stale));
  EXPECT_EQ(out.earned, 3);
  EXPECT_TRUE(stale);
}
TEST_F(LiveAdapterTest, RemovedLoginCannotExposeItsCachedAwards) {
  ASSERT_EQ(restore(first, "first"), AuthError::None);
  auto owner = first.snapshot().syncOwner;
  ASSERT_TRUE(adapter.requestAchievementSummary(owner));
  ASSERT_EQ(adapter.removeLogin(LoginKind::Sync, owner), AuthError::None);
  AchievementSummary out;
  uint64_t revision;
  bool stale;
  EXPECT_FALSE(adapter.cachedAchievementSummary(owner, out, revision, stale));
  EXPECT_FALSE(adapter.requestAchievementSummary(owner));
}

namespace {
unsigned syncRuns = 0;
bool syncAllowed = true;
bool syncPermit() { return syncAllowed; }
bool syncEntropy(uint8_t*, size_t, void*) { return false; }
SyncWorkResult syncRunner(LiveAdapter&, Account& account, HttpPort&, const HttpLogin& login,
                          const SyncWorkRequest& request, SyncPublication& publication) {
  ++syncRuns;
  EXPECT_EQ(login.owner, account.snapshot().syncOwner);
  EXPECT_EQ(login.kind, LoginKind::Sync);
  EXPECT_EQ(request.owner.owner, account.snapshot().ticket.owner);
  publication.catalog = true;
  return SyncWorkResult::Complete;
}
}  // namespace
TEST(LiveSyncRegistration, UsesOnlyExactRetainedSessionAndReleasesItBeforeReturning) {
  Http http;
  LiveAdapter adapter(http, syncRunner);
  Account account(adapter);
  CredentialCapture capture;
  char key[] = "0123456789abcdef0123456789abcdef";
  ASSERT_TRUE(capture.capture(LoginKind::Sync, "synthetic-origin", "synthetic-user", key, 32, true));
  ASSERT_EQ(account.restoreLogin(capture, account.snapshot().ticket), AuthError::None);
  SyncWorkRequest request{account.snapshot().ticket, "synthetic-device", syncPermit, syncEntropy, nullptr};
  SyncPublication publication;
  syncRuns = 0;
  syncAllowed = true;
  EXPECT_EQ(adapter.synchronize(account, request, publication), SyncWorkResult::Complete);
  EXPECT_TRUE(publication.catalog);
  EXPECT_EQ(syncRuns, 1u);
  EXPECT_EQ(adapter.catalogSource(), nullptr);
  EXPECT_EQ(http.calls, 0u);
  request.owner.epoch++;
  EXPECT_EQ(adapter.synchronize(account, request, publication), SyncWorkResult::Unavailable);
  EXPECT_FALSE(publication.catalog);
  EXPECT_EQ(syncRuns, 1u);
  request.owner = account.snapshot().ticket;
  syncAllowed = false;
  EXPECT_EQ(adapter.synchronize(account, request, publication), SyncWorkResult::Unavailable);
  EXPECT_EQ(syncRuns, 1u);
}

TEST_F(LiveAdapterTest, HealthSkipsMissingAndStaleConfiguredConnectorWithoutHttp) {
  EXPECT_EQ(adapter.connectionHealth(0), ConnectionHealth::Skipped);
  EXPECT_EQ(adapter.connectionHealth(91), ConnectionHealth::Skipped);
  EXPECT_EQ(http.calls, 0u);
  ASSERT_EQ(restore(first, "reader"), AuthError::None);
  EXPECT_EQ(adapter.connectionHealth(first.snapshot().syncOwner + 1), ConnectionHealth::Skipped);
  EXPECT_EQ(http.calls, 0u);
}
TEST_F(LiveAdapterTest, HealthClassifiesOnlyPortalEvidenceAndUsesExistingHealthRoute) {
  ASSERT_EQ(restore(first, "reader"), AuthError::None);
  const auto owner = first.snapshot().syncOwner;
  http.body = R"({"status":"ok"})";
  EXPECT_EQ(adapter.connectionHealth(owner), ConnectionHealth::NoPortal);
  EXPECT_EQ(http.path, "/health");
  for (int code : {301, 302, 303, 307, 308}) {
    http.status = code;
    EXPECT_EQ(adapter.connectionHealth(owner), ConnectionHealth::Captive);
  }
  http.status = 200;
  http.body = std::string(95, ' ') + "<!DOCTYPE HTML><html>sign in</html>";
  http.chunk = 2;
  EXPECT_EQ(adapter.connectionHealth(owner), ConnectionHealth::Captive);
  http.body = R"({"status":"error"})";
  http.html = true;
  EXPECT_EQ(adapter.connectionHealth(owner), ConnectionHealth::Captive);
  http.html = false;
  http.status = 0;
  EXPECT_EQ(adapter.connectionHealth(owner), ConnectionHealth::Unavailable);
  http.mismatch = true;
  EXPECT_EQ(adapter.connectionHealth(owner), ConnectionHealth::Captive);
  http.mismatch = false;
  http.status = 503;
  EXPECT_EQ(adapter.connectionHealth(owner), ConnectionHealth::NoPortal);
}
