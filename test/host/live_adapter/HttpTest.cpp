#include <HalStorage.h>
#include <SecureHttpClient.h>
#include <gtest/gtest.h>

#include "../../../lib/hal/HalHttp.h"
#include "../../../lib/hal/HalTransferMetrics.h"
#include "../transport_trust/Fixture.h"
#include "booksync/server/bookorbit/LiveAdapter.h"
#include "booksync/server/bookorbit/PhasePayload.h"
#include "booksync/server/bookorbit/TransportTrust.h"
#include "booksync/system/NetworkPhase.h"

// Use the pinned SDK's scripted socket to fault the production HTTP parser;
// production body spooling, framing and admission checks remain linked.
unsigned insecureCalls = 0;
unsigned handshakeCalls = 0;
bool checkTrustLifetime = false, trustLifetimeValid = true;
unsigned memoryReads = 0;
bool lowAfterTrust = false;
bool cancelServerPreflight = false, serverReady = true, lowBeforeServerReady = false;
unsigned serverPreflights = 0;
bool failBulkRead = false;
bool cancelOnBulkRead = false;
const char* observedRoots = nullptr;
std::string observedRootBytes;
bool fakeHostnameMismatch = false;
namespace freeink {
SecureClient::~SecureClient() = default;
void SecureClient::setCACert(const char* roots) {
  observedRoots = roots;
  observedRootBytes = roots ? roots : "";
}
void SecureClient::setInsecure() { ++insecureCalls; }
int SecureClient::connect(IPAddress ip, uint16_t port) { return _transport.connect(ip, port); }
int SecureClient::connect(const char* host, uint16_t port) {
  ++handshakeCalls;
  _resourceFailure = false;
  _hostnameMismatch = fakeHostnameMismatch;
  return _hostnameMismatch ? 0 : _transport.connect(host, port);
}
size_t SecureClient::write(uint8_t b) { return _transport.write(b); }
size_t SecureClient::write(const uint8_t* p, size_t n) { return _transport.write(p, n); }
int SecureClient::available() { return _transport.available(); }
int SecureClient::read() { return _transport.read(); }
int SecureClient::read(uint8_t* p, size_t n) {
  if (cancelOnBulkRead) {
    cancelOnBulkRead = false;
    booksync::networkAdmission().finish();
  }
  if (failBulkRead) {
    _resourceFailure = true;
    _transport.stop();
    return -1;
  }
  return _transport.read(p, n);
}
int SecureClient::peek() { return _transport.peek(); }
void SecureClient::flush() {}
void SecureClient::stop() {
  if (checkTrustLifetime && observedRoots) trustLifetimeValid &= std::string_view(observedRoots) == observedRootBytes;
  _transport.stop();
}
uint8_t SecureClient::connected() { return _transport.connected(); }
bool SecureClient::tls13Available() { return false; }
bool hostResolves(const char*) { return true; }
}  // namespace freeink
namespace booksync {
MemorySnapshot memorySnapshot() {
  ++memoryReads;
  if (lowBeforeServerReady && !serverReady) return {0, 0, 0};
  return lowAfterTrust && memoryReads > 1 ? MemorySnapshot{0, 0, 0} : MemorySnapshot{128 * 1024, 64 * 1024, 0};
}
Admission& networkAdmission() {
  static Admission admission({nullptr, [](void*) { return MemorySnapshot{128 * 1024, 64 * 1024, 0}; },
                              [](void*) { return true; }, [](void*) { return true; }, [](void*) { return true; }},
                             false);
  return admission;
}
bool prepareNetworkServer(const char*) {
  ++serverPreflights;
  if (cancelServerPreflight) {
    networkAdmission().setReading(true);
    return false;
  }
  serverReady = true;
  return networkAdmission().permitted();
}
}  // namespace booksync
using namespace booksync;
using namespace booksync::server;
namespace {
class HttpTest : public testing::Test {
 protected:
  HttpPort& http = deviceHttpPort();
  HttpLogin login;
  void SetUp() override {
    http.release();
    handshakeCalls = 0;
    FakeNet::reuseReplies() = false;
    insecureCalls = 0;
    memoryReads = 0;
    lowAfterTrust = false;
    cancelServerPreflight = false;
    lowBeforeServerReady = false;
    serverReady = true;
    serverPreflights = 0;
    failBulkRead = false;
    cancelOnBulkRead = false;
    observedRoots = nullptr;
    observedRootBytes.clear();
    fakeHostnameMismatch = false;
    card = {};
    FakeNet::requests().clear();
    FakeNet::replies().clear();
    FakeNet::hosts().clear();
    FakeNet::readDelay() = 0;
    FakeNet::holdOpen() = false;
    fakeNow() = 0;
    strcpy(login.origin.data(), "http://synthetic");
    strcpy(login.user.data(), "synthetic-user");
    strcpy(login.secret.data(), "synthetic-key");
    auto& a = networkAdmission();
    a.setReading(false);
    ASSERT_EQ(a.begin(TAILNET_JOB_CATALOG), AdmissionResult::Admitted);
  }
  void TearDown() override {
    http.close();
    EXPECT_TRUE(networkAdmission().finish());
  }
  void response(std::string body, const char* framing = "") {
    FakeNet::replies().push_back("HTTP/1.1 200 OK\r\nContent-Length: " + std::to_string(body.size()) + "\r\n" +
                                 framing + "\r\n" + body);
  }
};
TEST_F(HttpTest, ServerPreflightDrainsTransientStartupPressureBeforeHeapAdmission) {
  serverReady = false;
  lowBeforeServerReady = true;
  response("complete");
  ASSERT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 200);
  EXPECT_EQ(serverPreflights, 1u);
  EXPECT_TRUE(serverReady);
  char bytes[8];
  EXPECT_EQ(http.read(bytes, sizeof(bytes)), 8);
  EXPECT_EQ(http.finish(), 200);
}
TEST_F(HttpTest, CanceledServerPreflightDoesNotAllocateTrustOrOpenHttp) {
  cancelServerPreflight = true;
  const auto calls = hal_transfer_metrics::snapshot().calls[unsigned(hal_transfer_metrics::Kind::Http)];
  EXPECT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 0);
  EXPECT_TRUE(http.canceled());
  EXPECT_FALSE(http.resourceFailure());
  EXPECT_EQ(serverPreflights, 1u);
  EXPECT_EQ(memoryReads, 0u);
  EXPECT_EQ(handshakeCalls, 0u);
  EXPECT_TRUE(FakeNet::requests().empty());
  EXPECT_EQ(hal_transfer_metrics::snapshot().calls[unsigned(hal_transfer_metrics::Kind::Http)], calls);
  EXPECT_EQ(observedRoots, nullptr);
}
TEST_F(HttpTest, CompleteBodySpoolsBeforeTheParserCanReadIt) {
  response("complete");
  ASSERT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 200);
  EXPECT_EQ(card.handles, 1);
  char out[16]{};
  EXPECT_EQ(http.read(out, sizeof(out)), 8);
  EXPECT_STREQ(out, "complete");
  EXPECT_EQ(http.finish(), 200);
  EXPECT_NE(FakeNet::requests().front().find("GET /api/v1/catalog HTTP/1.1"), std::string::npos);
  EXPECT_NE(FakeNet::requests().front().find("x-auth-user: synthetic-user"), std::string::npos);
}
TEST_F(HttpTest, MidBodyDisconnectNeverExposesPartialSuccess) {
  FakeNet::replies().push_back("HTTP/1.1 200 OK\r\nContent-Length: 12\r\n\r\nshort");
  EXPECT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 0);
  char out[16];
  EXPECT_EQ(http.read(out, sizeof(out)), -1);
  EXPECT_EQ(http.finish(), 0);
  EXPECT_EQ(card.handles, 0);
}
TEST_F(HttpTest, BoundAndFullCardFailClosed) {
  response("oversized");
  EXPECT_EQ(http.open(login, "GET", "/catalog", {}, 4), 0);
  response("complete");
  card.full = true;
  EXPECT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 0);
  EXPECT_EQ(http.finish(), 0);
}
TEST_F(HttpTest, ReadingRevokesTransportWithoutAnyRequest) {
  response("complete");
  networkAdmission().setReading(true);
  EXPECT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 0);
  EXPECT_TRUE(FakeNet::requests().empty());
  networkAdmission().setReading(false);
}
TEST_F(HttpTest, RedirectCannotForwardPrivateCredentials) {
  FakeNet::replies().push_back("HTTP/1.1 302 Found\r\nLocation: http://other/catalog\r\nContent-Length: 0\r\n\r\n");
  EXPECT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 302);
  EXPECT_EQ(FakeNet::requests().size(), 1u);
  EXPECT_EQ(FakeNet::hosts().front(), "synthetic");
}
TEST_F(HttpTest, ChunkTerminatorAndLengthMustBothBeComplete) {
  FakeNet::replies().push_back("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n0\r\n\r\n");
  EXPECT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 200);
  char out[8]{};
  EXPECT_EQ(http.read(out, sizeof(out)), 3);
  EXPECT_STREQ(out, "abc");
  EXPECT_EQ(http.finish(), 200);
  FakeNet::replies().push_back("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n");
  EXPECT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 0);
}
}  // namespace
TEST_F(HttpTest, ImportedApiSuffixesNormalizeWithoutDuplicatingThePrefix) {
  for (const auto* suffix : {"", "/api/v1", "/api/v1/koreader/"}) {
    const std::string origin = std::string("http://synthetic/prefix") + suffix;
    strcpy(login.origin.data(), origin.c_str());
    response("ok");
    ASSERT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 200);
    EXPECT_NE(FakeNet::requests().back().find("GET /prefix/api/v1/catalog HTTP/1.1"), std::string::npos);
  }
}
TEST_F(HttpTest, ExtraAuthorizationNeverFallsBackToPlaintextOrBasicAuth) {
  strcpy(login.authorizationUser.data(), "synthetic-access-id");
  strcpy(login.authorizationSecret.data(), "synthetic-access-secret");
  response("ok");
  EXPECT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 0);
  EXPECT_TRUE(FakeNet::requests().empty());
  strcpy(login.origin.data(), "https://synthetic");
  ASSERT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 200);
  const auto& request = FakeNet::requests().back();
  EXPECT_NE(request.find("CF-Access-Client-Id: synthetic-access-id"), std::string::npos);
  EXPECT_NE(request.find("CF-Access-Client-Secret: synthetic-access-secret"), std::string::npos);
  EXPECT_EQ(request.find("Authorization: Basic"), std::string::npos);
}
TEST_F(HttpTest, HeaderOrOriginInjectionCannotStartARequest) {
  response("ok");
  EXPECT_EQ(http.open(login, "GET", "/catalog\r\ninvalid", {}, 1024), 0);
  strcpy(login.origin.data(), "http://synthetic?other");
  EXPECT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 0);
  EXPECT_TRUE(FakeNet::requests().empty());
}
TEST_F(HttpTest, UnauthorizedBodyRetainsItsStatusAndCannotBecomeAnEmptySuccess) {
  FakeNet::replies().push_back("HTTP/1.1 401 Unauthorized\r\nContent-Length: 2\r\n\r\n{}");
  EXPECT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 401);
  char out[8];
  EXPECT_EQ(http.read(out, sizeof(out)), 2);
  EXPECT_EQ(http.finish(), 401);
}

TEST_F(HttpTest, HttpsUsesTheRetainedRootsWithoutAnInsecureFallback) {
  strcpy(login.origin.data(), "https://synthetic");
  response("ok");
  ASSERT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 200);
  EXPECT_EQ(insecureCalls, 0u);
  EXPECT_EQ(observedRoots, defaultTransportRoots());
}
TEST_F(HttpTest, HalRefusesHttpsWithoutExplicitVerificationRoots) {
  HalHttp cursor;
  response("ok");
  EXPECT_EQ(cursor.open(
                "https://synthetic", "GET", {}, nullptr, 0, "/spool", 1024,
                [] { return networkAdmission().permitted(); }, nullptr),
            0);
  EXPECT_TRUE(FakeNet::requests().empty());
}

TEST_F(HttpTest, RetainedNativeAnchorReachesTheVerifiedSdkAndClosesBeforeBodyRead) {
  strcpy(login.origin.data(), "https://synthetic");
  const auto retained = trust_fixture::record("synthetic");
  ASSERT_FALSE(retained.empty());
  card.files[NativeTrust::Path] = retained;
  card.oneReader = true;
  response("complete");
  ASSERT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 200);
  EXPECT_EQ(observedRootBytes, std::string(defaultTransportRoots()) + trust_fixture::pem());
  EXPECT_EQ(insecureCalls, 0u);
  EXPECT_EQ(card.maxReaders, 1);
  EXPECT_EQ(card.handles, 1);
  EXPECT_EQ(card.files.at(NativeTrust::Path), retained);
}
TEST_F(HttpTest, AccountHostSwitchAndRemovalCannotReuseAnEarlierAnchor) {
  strcpy(login.origin.data(), "https://synthetic");
  card.files[NativeTrust::Path] = trust_fixture::record("synthetic");
  response("first");
  ASSERT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 200);
  const auto selected = observedRootBytes;
  http.close();
  strcpy(login.user.data(), "next-user");
  strcpy(login.secret.data(), "next-key");
  response("next");
  ASSERT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 200);
  EXPECT_EQ(observedRootBytes, selected);
  EXPECT_NE(FakeNet::requests().back().find("x-auth-user: next-user"), std::string::npos);
  EXPECT_EQ(FakeNet::requests().back().find("synthetic-user"), std::string::npos);
  EXPECT_EQ(FakeNet::requests().back().find("synthetic-key"), std::string::npos);
  http.close();
  strcpy(login.origin.data(), "https://other");
  response("other");
  ASSERT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 200);
  EXPECT_EQ(observedRootBytes, defaultTransportRoots());
  http.close();
  strcpy(login.origin.data(), "https://synthetic");
  card.files.erase(NativeTrust::Path);
  response("removed");
  ASSERT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 200);
  EXPECT_EQ(observedRootBytes, defaultTransportRoots());
  EXPECT_EQ(insecureCalls, 0u);
}
TEST_F(HttpTest, DamagedNativeTrustKeepsPublicVerificationAndNativeBytes) {
  strcpy(login.origin.data(), "https://synthetic");
  card.files[NativeTrust::Path] = "damaged";
  response("complete");
  ASSERT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 200);
  EXPECT_EQ(observedRootBytes, defaultTransportRoots());
  EXPECT_EQ(insecureCalls, 0u);
  EXPECT_EQ(card.files.at(NativeTrust::Path), "damaged");
}

TEST_F(HttpTest, RetainedTrustAllocationCannotSpendTheHandshakeAdmissionFloor) {
  strcpy(login.origin.data(), "https://synthetic");
  card.files[NativeTrust::Path] = trust_fixture::record("synthetic");
  lowAfterTrust = true;
  response("unused");
  EXPECT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 0);
  EXPECT_TRUE(FakeNet::requests().empty());
  EXPECT_EQ(card.handles, 0);
}

namespace {
struct UploadFixture {
  std::string bytes;
  size_t offset = 0, failAt = SIZE_MAX, revokeAt = SIZE_MAX;
  unsigned calls = 0;
  static size_t read(void* raw, size_t at, uint8_t* out, size_t count) {
    auto& self = *static_cast<UploadFixture*>(raw);
    if (at != self.offset || at >= self.failAt) return 0;
    if (at >= self.revokeAt) networkAdmission().setReading(true);
    count = std::min(count, self.bytes.size() - at);
    memcpy(out, self.bytes.data() + at, count);
    self.offset += count;
    ++self.calls;
    return count;
  }
  HttpBody body() { return {bytes.size(), read, this}; }
};
}  // namespace
TEST_F(HttpTest, LargeStreamedRequestReachesTheSdkWithoutAContiguousTransportCopy) {
  UploadFixture source{std::string(96 * 1024, 'x')};
  source.bytes.replace(40000, 8, "retained");
  response("ok");
  ASSERT_EQ(http.openStream(login, "POST", "/exchange", source.body(), 1024), 200);
  const auto& request = FakeNet::requests().back();
  const auto split = request.find("\r\n\r\n");
  ASSERT_NE(split, request.npos);
  EXPECT_EQ(request.substr(split + 4), source.bytes);
  EXPECT_NE(request.find("Content-Length: 98304\r\n"), request.npos);
  EXPECT_NE(request.find("Content-Type: application/json\r\n"), request.npos);
  EXPECT_GT(source.calls, 1u);
  EXPECT_EQ(source.offset, source.bytes.size());
}
TEST_F(HttpTest, StreamFailureNeverPublishesAResponseOrRetriesAMutation) {
  UploadFixture source{std::string(8192, 'x')};
  source.failAt = 1024;
  response("must not publish");
  EXPECT_EQ(http.openStream(login, "POST", "/exchange", source.body(), 1024), 0);
  EXPECT_EQ(FakeNet::hosts().size(), 1u);
  EXPECT_EQ(http.finish(), 0);
  EXPECT_EQ(card.handles, 0);
}
TEST_F(HttpTest, ReadingRevocationDuringUploadStopsTheRequest) {
  UploadFixture source{std::string(8192, 'x')};
  source.revokeAt = 1024;
  response("must not publish");
  EXPECT_EQ(http.openStream(login, "POST", "/exchange", source.body(), 1024), 0);
  EXPECT_LT(source.offset, source.bytes.size());
  EXPECT_EQ(http.finish(), 0);
  networkAdmission().setReading(false);
}
TEST_F(HttpTest, OversizedOrAbsentUploadSourceCannotStartNetwork) {
  UploadFixture source{"small"};
  auto body = source.body();
  body.size = 4 * 1024 * 1024 + 1;
  EXPECT_EQ(http.openStream(login, "POST", "/exchange", body, 1024), 0);
  body = source.body();
  body.read = nullptr;
  EXPECT_EQ(http.openStream(login, "POST", "/exchange", body, 1024), 0);
  EXPECT_TRUE(FakeNet::hosts().empty());
}

TEST_F(HttpTest, StreamedNativeSpoolClosesBeforeResponseAndDoesNotOverlapTrustReader) {
  strcpy(login.origin.data(), "https://synthetic");
  card.files[NativeTrust::Path] = trust_fixture::record("synthetic");
  card.oneReader = true;
  PhasePayload source([] { return networkAdmission().permitted(); });
  ASSERT_TRUE(source.begin());
  ASSERT_TRUE(source.text(std::string(96 * 1024, 'x')));
  ASSERT_TRUE(source.seal());
  EXPECT_EQ(card.handles, 0);
  response("complete");
  ASSERT_EQ(http.openStream(login, "POST", "/exchange", source.body(), 1024), 200);
  EXPECT_EQ(card.maxReaders, 1);
  EXPECT_EQ(card.handles, 1);
  char body[16]{};
  EXPECT_EQ(http.read(body, sizeof(body)), 8);
  EXPECT_STREQ(body, "complete");
  EXPECT_EQ(http.finish(), 200);
}
TEST_F(HttpTest, BinaryPortHasSeparateBoundsAndRetiresItsDisposableSpool) {
  constexpr size_t maximum = 512ull * 1024 * 1024;
  EXPECT_EQ(http.openBinary(login, "/copy", maximum + 1), 0);
  EXPECT_EQ(http.open(login, "GET", "/catalog", {}, 4 * 1024 * 1024 + 1), 0);
  EXPECT_TRUE(FakeNet::requests().empty());
  response(std::string("zip\0bytes", 9));
  ASSERT_EQ(http.openBinary(login, "/copy", maximum), 200);
  char bytes[16]{};
  EXPECT_EQ(http.read(bytes, sizeof(bytes)), 9);
  EXPECT_EQ(http.finish(), 200);
  EXPECT_TRUE(Storage.exists("/.booksync/http.body.tmp"));
  http.release();
  EXPECT_FALSE(Storage.exists("/.booksync/http.body.tmp"));
  EXPECT_EQ(card.handles, 0);
}
TEST_F(HttpTest, BinaryIncompleteAndReadingRevocationNeverPublishASpoolCursor) {
  FakeNet::replies().push_back("HTTP/1.1 200 OK\r\nContent-Length: 12\r\n\r\nshort");
  EXPECT_EQ(http.openBinary(login, "/copy", 1024), 0);
  char out[16];
  EXPECT_EQ(http.read(out, sizeof(out)), -1);
  http.close();
  EXPECT_FALSE(Storage.exists("/.booksync/http.body.tmp"));
  const auto requests = FakeNet::requests().size();
  networkAdmission().setReading(true);
  EXPECT_EQ(http.openBinary(login, "/copy", 1024), 0);
  EXPECT_EQ(FakeNet::requests().size(), requests);
  networkAdmission().setReading(false);
}

TEST_F(HttpTest, PublicHealthOmitsAllAuthenticationAndDoesNotFollowPortalRedirect) {
  strcpy(login.authorizationUser.data(), "synthetic-authorization-id");
  strcpy(login.authorizationSecret.data(), "synthetic-authorization-secret");
  FakeNet::replies().push_back(
      "HTTP/1.1 302 Found\r\nLocation: http://portal.invalid/login\r\nContent-Length: 0\r\n\r\n");
  EXPECT_EQ(http.openHealth(login), 302);
  EXPECT_EQ(FakeNet::requests().size(), 1u);
  const auto& request = FakeNet::requests().front();
  EXPECT_NE(request.find("GET /api/v1/health "), std::string::npos);
  EXPECT_EQ(request.find("x-auth-"), std::string::npos);
  EXPECT_EQ(request.find("CF-Access-"), std::string::npos);
  http.release();
  EXPECT_FALSE(Storage.exists("/.booksync/http.body.tmp"));
}

TEST_F(HttpTest, HealthRetainsHeaderEvidenceEvenWhenAnOversizedPortalBodyIsRejected) {
  response(std::string(4097, 'x'), "Content-Type: TEXT/HTML; charset=utf-8\r\n");
  EXPECT_EQ(http.openHealth(login), 0);
  EXPECT_EQ(http.responseStatus(), 200);
  EXPECT_TRUE(http.htmlResponse());
  http.release();
}
TEST_F(HttpTest, HealthRetainsHostnameFailureWithoutTreatingGenericTlsFailureAsPortal) {
  strcpy(login.origin.data(), "https://synthetic");
  fakeHostnameMismatch = true;
  EXPECT_EQ(http.openHealth(login), 0);
  EXPECT_TRUE(http.hostnameMismatch());
  http.release();
  fakeHostnameMismatch = false;
  EXPECT_EQ(http.openHealth(login), 0);
  EXPECT_FALSE(http.hostnameMismatch());
  http.release();
}

TEST_F(HttpTest, RejectedHealthRequestCannotInheritPriorPortalEvidence) {
  response("<html>sign in</html>", "Content-Type: text/html\r\n");
  ASSERT_EQ(http.openHealth(login), 200);
  ASSERT_TRUE(http.htmlResponse());
  networkAdmission().setReading(true);
  EXPECT_EQ(http.openHealth(login), 0);
  EXPECT_EQ(http.responseStatus(), 0);
  EXPECT_FALSE(http.htmlResponse());
  EXPECT_FALSE(http.hostnameMismatch());
  networkAdmission().setReading(false);
  http.release();
}

TEST_F(HttpTest, UpdateRedirectsCannotDowngradeVerifiedTransport) {
  HalHttp cursor;
  FakeNet::replies().push_back("HTTP/1.1 302 Found\r\nLocation: http://other/image\r\nContent-Length: 0\r\n\r\n");
  response("should not be requested");
  const auto status = cursor.open("https://synthetic/image", "GET", {}, nullptr, 0, "/update-spool", 1024,
                                  [] { return networkAdmission().permitted(); }, defaultTransportRoots(), {}, {3});
  EXPECT_NE(status, 200);
  EXPECT_EQ(FakeNet::requests().size(), 1u);
  EXPECT_EQ(insecureCalls, 0u);
}
TEST_F(HttpTest, UpdateProgressIsDeliveredOnlyForFinalBodyAndCanCancel) {
  HalHttp cursor;
  FakeNet::replies().push_back("HTTP/1.1 302 Found\r\nLocation: https://other/image\r\nContent-Length: 3\r\n\r\nold");
  response("new-body");
  size_t progress = 0;
  HalHttpOptions options{3, &progress, [](void* p, size_t bytes) {
                           *static_cast<size_t*>(p) = bytes;
                           return false;
                         }};
  EXPECT_EQ(cursor.open(
                "https://synthetic/image", "GET", {}, nullptr, 0, "/update-spool", 1024,
                [] { return networkAdmission().permitted(); }, defaultTransportRoots(), {}, options),
            0);
  EXPECT_EQ(progress, 8u);
  EXPECT_EQ(FakeNet::requests().size(), 2u);
  EXPECT_EQ(insecureCalls, 0u);
  char out[16];
  EXPECT_EQ(cursor.read(out, sizeof(out)), -1);
}

TEST_F(HttpTest, BulkResourceFailureAfterTlsHandshakeIsNeverUnreachable) {
  strcpy(login.origin.data(), "https://synthetic");
  response("complete");
  failBulkRead = true;
  SyncHttp session(http);
  EXPECT_EQ(session.openBinary(login, "/catalog", 1024), 0);
  EXPECT_TRUE(http.requestStarted());
  EXPECT_TRUE(http.resourceFailure());
  EXPECT_EQ(session.stopped(), SyncHttp::LocalFailure);
  EXPECT_FALSE(session.sessionPermitted());
  EXPECT_EQ(FakeNet::requests().size(), 1u);
  EXPECT_EQ(card.handles, 0);
}

TEST_F(HttpTest, CatalogNeverReusesAKeptSocketOrReplaysFreshAndPartialFailures) {
  FakeNet::holdOpen() = true;
  response("first", "Connection: keep-alive\r\n");
  ASSERT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 200);
  http.close();
  response("second", "Connection: keep-alive\r\n");
  ASSERT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 200);
  EXPECT_EQ(FakeNet::hosts().size(), 2u);  // A new connection for each request.
  http.close();
  FakeNet::holdOpen() = false;
  for (const auto& broken : {std::string{}, std::string("HTTP/1.1 200 OK\r\nContent-Length: 12\r\n\r\nshort")}) {
    FakeNet::replies().push_back(broken);
    response("must not replay");
    const auto calls = FakeNet::requests().size();
    EXPECT_EQ(http.open(login, "GET", "/catalog", {}, 1024), 0);
    EXPECT_EQ(FakeNet::requests().size(), calls + 1);
    EXPECT_EQ(FakeNet::replies().size(), 1u);
    FakeNet::replies().clear();
    http.close();
  }
}
TEST_F(HttpTest, LiveBodyDoesNotReapplyPreflightMemoryFloors) {
  // The production HAL progress callback runs after each SDK body chunk. Drop
  // available memory only after setup: an admitted body must keep draining.
  response(std::string(64 * 1024, 'x'));
  HalHttp cursor;
  struct Dip {
    unsigned chunks = 0;
  } dip;
  const HalHttpOptions options{0, &dip, [](void* raw, size_t) {
                                 ++static_cast<Dip*>(raw)->chunks;
                                 lowAfterTrust = true;
                                 memoryReads = 2;
                                 return true;
                               }};
  ASSERT_EQ(cursor.open(
                "http://synthetic/catalog", "GET", {}, nullptr, 0, "/spool", 65536, [] { return true; }, nullptr, {},
                options),
            200);
  EXPECT_GT(dip.chunks, 1u);
  char bytes[128];
  size_t received = 0;
  for (int n; (n = cursor.read(bytes, sizeof(bytes))) > 0;) received += n;
  EXPECT_EQ(received, 65536u);
  EXPECT_EQ(cursor.finish(), 200);
  EXPECT_EQ(memoryReads, 2u);  // No hidden per-chunk memory sampling.
  cursor.reset();
}

TEST_F(HttpTest, CancellationDuringBodyIsNotAResourceFailureOrPartialPublication) {
  strcpy(login.origin.data(), "https://synthetic");
  FakeNet::replies().push_back("HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\nabc");
  cancelOnBulkRead = true;
  EXPECT_EQ(http.open(login, "GET", "/synthetic", {}, 4096), 0);
  EXPECT_TRUE(http.canceled());
  EXPECT_FALSE(http.resourceFailure());
  char byte = 0;
  EXPECT_LE(http.read(&byte, 1), 0);
}

namespace {
std::string gzipFixture() {
  static constexpr uint8_t bytes[] = {
      31,  139, 8,   0,   0,   0,   0,   0,   2,   19, 171, 86,  202, 44,  73,  205, 45,  86, 178, 138, 142,
      213, 81,  202, 72,  44,  246, 75,  173, 40,  81, 178, 74,  75,  204, 41,  78,  213, 81, 202, 3,   114,
      156, 75,  139, 138, 243, 139, 148, 172, 242, 74, 115, 114, 116, 148, 138, 82,  139, 75, 18,  139, 74,
      130, 82,  11,  75,  51,  139, 82,  83,  160, 42, 107, 1,   140, 214, 13,  255, 70,  0,  0,   0};
  return {reinterpret_cast<const char*>(bytes), sizeof(bytes)};
}
}  // namespace
TEST_F(HttpTest, CatalogGzipUsesExistingSpoolAndValidatesFooterBeforeCompletion) {
  response(gzipFixture(), "Content-Encoding: GZiP\r\n");
  ASSERT_EQ(http.open(login, "GET", "/koreader/plugin/catalog/manifest", {}, 1024), 200);
  EXPECT_NE(FakeNet::requests().back().find("Accept-Encoding: gzip"), std::string::npos);
  char out[128]{};
  ASSERT_EQ(http.read(out, sizeof(out)), 70);
  EXPECT_STREQ(out, "{\"items\":[],\"hasNext\":false,\"nextCursor\":null,\"restartRequired\":false}");
  EXPECT_EQ(http.finish(), 200);
  EXPECT_EQ(card.files.count("/.booksync/http.body.tmp"), 1u);
  auto corrupt = gzipFixture();
  corrupt[corrupt.size() - 8] ^= 1;
  response(corrupt, "Content-Encoding: gzip\r\n");
  ASSERT_EQ(http.open(login, "GET", "/koreader/plugin/catalog/manifest", {}, 1024), 200);
  EXPECT_EQ(http.read(out, sizeof(out)), -1);
  EXPECT_EQ(http.finish(), 0);
  // Subsequent identity responses cannot inherit a prior decoder or failure.
  response("next");
  ASSERT_EQ(http.open(login, "GET", "/koreader/plugin/catalog/books", {}, 1024), 200);
  EXPECT_EQ(http.read(out, sizeof(out)), 4);
  EXPECT_EQ(http.finish(), 200);
  networkAdmission().setReading(true);
  EXPECT_EQ(http.finish(), 0);
  networkAdmission().setReading(false);
  http.release();
  EXPECT_EQ(card.handles, 0);
}
TEST_F(HttpTest, CatalogRejectsStackedEncodingAndCancellationCannotCompleteAGzipCursor) {
  response(gzipFixture(), "Content-Encoding: gzip, identity\r\n");
  EXPECT_EQ(http.open(login, "GET", "/koreader/plugin/catalog/manifest", {}, 1024), 0);
  EXPECT_EQ(card.handles, 0);
  response(gzipFixture(), "Content-Encoding: gzip\r\n");
  ASSERT_EQ(http.open(login, "GET", "/koreader/plugin/catalog/manifest", {}, 1024), 200);
  networkAdmission().setReading(true);
  char out[128];
  EXPECT_EQ(http.read(out, sizeof(out)), -1);
  EXPECT_EQ(http.finish(), 0);
  networkAdmission().setReading(false);
  EXPECT_EQ(http.read(out, sizeof(out)), -1);
  http.release();
}

TEST_F(HttpTest, CatalogReconnectsAfterLocalWorkEvenWhenIdleSocketAppearsConnected) {
  FakeNet::holdOpen() = true;
  // Local catalog work can outlive the peer's keep-alive timer. The old socket
  // can still appear connected until its next read; only a fresh connection
  // receives the next reply. Never paper over a fresh failure by replaying it.
  response("first");
  response("second");
  char body[32]{};
  ASSERT_EQ(http.open(login, "GET", "/koreader/plugin/catalog/books", {}, 1024), 200);
  ASSERT_EQ(http.read(body, sizeof(body)), 5);
  ASSERT_EQ(http.finish(), 200);
  http.close();
  ASSERT_EQ(http.open(login, "GET", "/koreader/plugin/catalog/books?page=2", {}, 1024), 200);
  ASSERT_EQ(http.read(body, sizeof(body)), 6);
  EXPECT_EQ(std::string(body, 6), "second");
  EXPECT_EQ(http.finish(), 200);
  EXPECT_EQ(FakeNet::hosts().size(), 2u);
  unsigned requests = 0;
  for (const auto& wire : FakeNet::requests())
    for (size_t at = 0; (at = wire.find("GET ", at)) != std::string::npos; at += 4) ++requests;
  EXPECT_EQ(requests, 3u);  // One stale clean-socket attempt, then a fresh connection.
  http.release();
  response("third");
  ASSERT_EQ(http.open(login, "GET", "/koreader/plugin/catalog/books", {}, 1024), 200);
  EXPECT_EQ(FakeNet::hosts().size(), 3u);
}

TEST_F(HttpTest, CatalogSyncHasConstantHandshakeCountFor156CleanResponses) {
  strcpy(login.origin.data(), "https://synthetic");
  FakeNet::holdOpen() = FakeNet::reuseReplies() = true;
  const auto metricsBefore = hal_transfer_metrics::snapshot();
  for (unsigned page = 0; page < 156; ++page) {
    response("page", "Connection: keep-alive\r\n");
    ASSERT_EQ(http.open(login, "GET", "/koreader/plugin/catalog/books", {}, 1024), 200);
    char body[8]{};
    ASSERT_EQ(http.read(body, sizeof(body)), 4);
    ASSERT_EQ(http.finish(), 200);
    http.close();
  }
  EXPECT_EQ(hal_transfer_metrics::snapshot().handshakes - metricsBefore.handshakes, 1u);
  EXPECT_EQ(handshakeCalls, 1u);
  EXPECT_LE(handshakeCalls, 3u);
  http.release();
  FakeNet::reuseReplies() = false;
}
TEST_F(HttpTest, CatalogOwnershipChangeAndPartialConsumptionRetireTlsBeforeTrust) {
  strcpy(login.origin.data(), "https://synthetic");
  card.files[NativeTrust::Path] = trust_fixture::record("synthetic");
  FakeNet::holdOpen() = FakeNet::reuseReplies() = true;
  char body[8]{};
  checkTrustLifetime = true;
  trustLifetimeValid = true;
  struct Cleanup {
    ~Cleanup() {
      deviceHttpPort().release();
      checkTrustLifetime = false;
    }
  } cleanup;
  for (unsigned step = 0; step < 4; ++step) {
    response("page", "Connection: keep-alive\r\n");
    ASSERT_EQ(http.open(login, "GET", "/koreader/plugin/catalog/books", {}, 1024), 200);
    if (step != 1) {
      ASSERT_EQ(http.read(body, sizeof(body)), 4);
      ASSERT_EQ(http.finish(), 200);
    }
    http.close();
    if (!step) ++login.owner;
    if (step == 2) login.secret[0] = login.secret[0] == 'a' ? 'b' : 'a';
  }
  EXPECT_EQ(handshakeCalls, 4u);
  http.release();
  EXPECT_TRUE(trustLifetimeValid);
  EXPECT_EQ(card.handles, 0);
  FakeNet::reuseReplies() = false;
}

TEST_F(HttpTest, CatalogErrorsTimeoutAndTruncatedBodiesAlwaysNeedANewHandshake) {
  strcpy(login.origin.data(), "https://synthetic");
  FakeNet::holdOpen() = FakeNet::reuseReplies() = true;
  for (const auto& broken : {std::string("HTTP/1.1 500 Error\r\nContent-Length: 1\r\n\r\nx"),
                             std::string("HTTP/1.1 200 OK\r\nContent-Length: 12\r\n\r\nshort"), std::string{}}) {
    http.release();
    const auto before = handshakeCalls;
    FakeNet::replies().push_back(broken);
    response("fresh", "Connection: keep-alive\r\n");
    EXPECT_EQ(http.open(login, "GET", "/koreader/plugin/catalog/books", {}, 1024),
              broken.find("500") != broken.npos ? 500 : 0);
    EXPECT_EQ(FakeNet::replies().size(), 1u);  // Never replay a fresh/partial failure.
    http.close();
    ASSERT_EQ(http.open(login, "GET", "/koreader/plugin/catalog/books", {}, 1024), 200);
    char body[8]{};
    ASSERT_EQ(http.read(body, sizeof(body)), 5);
    ASSERT_EQ(http.finish(), 200);
    EXPECT_EQ(handshakeCalls - before, 2u);
  }
  http.release();
  FakeNet::reuseReplies() = false;
}
