#include <gtest/gtest.h>

#include <cstring>

#include "booksync/server/bookorbit/AccountPassword.h"
using namespace booksync;
using namespace booksync::server;
namespace {
struct Authority : AuthAdapter {
  AuthCapabilities caps{true, true, true};
  AuthCapabilities authCapabilities() const override { return caps; }
};
struct Store : AccountSessionStore {
  std::unique_ptr<AccountSession> saved;
  bool fail = false;
  unsigned writes = 0;
  const AccountSession* currentSession() const override { return saved.get(); }
  bool checkpoint(std::unique_ptr<AccountSession>& next) override {
    ++writes;
    if (fail) return false;
    saved = std::move(next);
    return true;
  }
};
struct Http : AccountHttp {
  int status = 200;
  std::string response;
  std::string path, body, authorization;
  unsigned calls = 0;
  int exchange(std::string_view, const char* route, const AccountBody* input, std::string_view bearer, char* out,
               size_t capacity, size_t& bytes, SignInPermit permit) override {
    ++calls;
    path = route;
    authorization = bearer;
    body.clear();
    if (input) {
      body.resize(input->size());
      EXPECT_EQ(input->read(0, reinterpret_cast<uint8_t*>(body.data()), body.size()), body.size());
    }
    if (!permit.permitted()) return 0;
    bytes = response.size();
    if (bytes > capacity) return 0;
    std::memcpy(out, response.data(), bytes);
    return status;
  }
};
constexpr const char* credentials =
    R"({"accessToken":"test-access","refreshToken":"test-refresh","accessTokenExpiresAt":"2026-11-29T12:15:00.000Z","refreshTokenExpiresAt":"2026-12-06T12:00:00.000Z","sessionId":12,"user":{"id":42,"active":true,"settings":{"unknown":[null,true,12]}}})";
struct PasswordTest : testing::Test {
  Authority auth;
  Account authority{auth};
  Http http;
  Store store;
  uint32_t owner = 1;
  AccountPassword adapter{authority, http, store, owner};
  CredentialCapture input;
  SignInReply reply;
  void login() {
    char password[] = "transient";
    ASSERT_TRUE(input.capture(LoginKind::Account, "https://library.example", "reader", password, sizeof(password) - 1));
    http.response = credentials;
    adapter.manualSignIn(input, reply, {});
  }
};
TEST_F(PasswordTest, NativePasswordRouteStagesOnlyAndUsesExistingStoreOnAdoption) {
  login();
  EXPECT_EQ(reply.outcome, SignInOutcome::Ready);
  EXPECT_EQ(http.path, "/auth/login");
  EXPECT_NE(http.body.find("\"clientKind\":\"native\""), http.body.npos);
  EXPECT_TRUE(http.authorization.empty());
  EXPECT_FALSE(store.saved);
  EXPECT_FALSE(authority.snapshot().signedIn);
  AccountView view;
  EXPECT_TRUE(adapter.adopt(authority.snapshot().ticket, view));
  EXPECT_TRUE(store.saved);
  EXPECT_STREQ(store.saved->access.data(), "test-access");
  EXPECT_TRUE(authority.snapshot().signedIn);
  EXPECT_TRUE(view.signedIn);
  EXPECT_TRUE(view.syncReady);
  EXPECT_TRUE(view.catalogReady);
  EXPECT_FALSE(authority.snapshot().syncReady);
  EXPECT_FALSE(authority.snapshot().acquisitionReady);
  EXPECT_EQ(view.ticket.epoch, 1u);
}
TEST_F(PasswordTest, FailedCheckpointOrStaleOwnerDoesNotAdopt) {
  login();
  store.fail = true;
  AccountView view;
  EXPECT_FALSE(adapter.adopt(authority.snapshot().ticket, view));
  EXPECT_FALSE(authority.snapshot().signedIn);
  store.fail = false;
  EXPECT_FALSE(adapter.adopt({0, 55}, view));
  EXPECT_EQ(store.writes, 1u);
}
TEST_F(PasswordTest, RejectedAndMalformedResponsesNeverBecomeReady) {
  for (const int status : {401, 403, 404, 426, 429, 500, 302}) {
    login();
    http.status = status;
    adapter.manualSignIn(input, reply, {});
    EXPECT_NE(reply.outcome, SignInOutcome::Ready);
    adapter.discard();
  }
  http.status = 200;
  for (const auto* bad :
       {"{}", "{\"accessToken\":\"bad\\r\\nheader\"}", "{\"user\":{\"id\":42,\"active\":false}}", "[]"}) {
    http.response = bad;
    adapter.manualSignIn(input, reply, {});
    EXPECT_NE(reply.outcome, SignInOutcome::Ready);
  }
  EXPECT_EQ(store.writes, 0u);
}
TEST_F(PasswordTest, ExpiredNativeSessionIsRemovedOnlyAtJoinedFencedHandoff) {
  login();
  AccountView view;
  ASSERT_TRUE(adapter.adopt(authority.snapshot().ticket, view));
  http.status = 401;
  http.response = "{}";
  adapter.checkSession(reply, {});
  EXPECT_EQ(reply.outcome, SignInOutcome::Expired);
  EXPECT_TRUE(store.saved);
  EXPECT_TRUE(authority.snapshot().signedIn);
  EXPECT_TRUE(adapter.expire(authority.snapshot().ticket, view));
  EXPECT_FALSE(store.saved);
  EXPECT_FALSE(view.signedIn);
}
TEST_F(PasswordTest, ChecksStoredTokenAgainstNativeMeWithoutPublishingSecrets) {
  login();
  AccountView view;
  ASSERT_TRUE(adapter.adopt(authority.snapshot().ticket, view));
  http.response = R"({"id":42,"active":true})";
  adapter.checkSession(reply, {});
  EXPECT_EQ(reply.outcome, SignInOutcome::Ready);
  EXPECT_EQ(http.path, "/auth/me");
  EXPECT_EQ(http.authorization, "test-access");
  EXPECT_TRUE(http.body.empty());
  EXPECT_TRUE(adapter.adopt(authority.snapshot().ticket, view));
  EXPECT_EQ(store.writes, 1u);
}
TEST_F(PasswordTest, DisplayAvailabilityFollowsAdapterCapabilitiesWithoutMintingConnectorCredentials) {
  for (const auto caps : {AuthCapabilities{true, false, false}, AuthCapabilities{true, true, false},
                          AuthCapabilities{true, false, true}}) {
    auth.caps = caps;
    login();
    AccountView view;
    ASSERT_TRUE(adapter.adopt(authority.snapshot().ticket, view));
    EXPECT_EQ(view.syncSupported, caps.sync);
    EXPECT_EQ(view.catalogSupported, caps.acquisition);
    EXPECT_EQ(view.syncReady, caps.sync);
    EXPECT_EQ(view.catalogReady, caps.acquisition);
    EXPECT_EQ(authority.snapshot().syncOwner, 0u);
    EXPECT_EQ(authority.snapshot().acquisitionOwner, 0u);
    ASSERT_TRUE(adapter.expire(authority.snapshot().ticket, view));
    EXPECT_FALSE(view.syncReady);
    EXPECT_FALSE(view.catalogReady);
  }
}
TEST(AccountBody, EscapesAndReplaysChunkedInputWithoutAllocatingPayload) {
  AccountBody body{"quoted\"user", "slash\\and\ncontrol", false};
  std::string all(body.size(), '\0');
  for (size_t i = 0; i < all.size(); i += 3)
    EXPECT_EQ(body.read(i, reinterpret_cast<uint8_t*>(all.data() + i), std::min<size_t>(3, all.size() - i)),
              std::min<size_t>(3, all.size() - i));
  EXPECT_NE(all.find("quoted\\\"user"), all.npos);
  EXPECT_NE(all.find("slash\\\\and\\u000acontrol"), all.npos);
}
}  // namespace
