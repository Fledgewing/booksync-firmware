// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <memory>
#include <span>

#include "AccountPassword.h"
#include "Auth.h"
#include "Catalog.h"
#include "CopyWorkspace.h"
#include "booksync/services/AchievementSummary.h"
#include "booksync/services/BookStatus.h"
#include "booksync/services/ServerAdapter.h"

namespace booksync::storage {
class ProjectionStore;
}
namespace booksync::server {
class MatchBindings;
struct CopyBorrow {
  storage::ProjectionStore& projection;
  MatchBindings& bindings;
  CatalogRow& row;
  storage::IndexRecord& record;
  std::span<char> scratch;
};
// Private, bounded copies: restore callers erase their borrowed inputs. Secret
// slots exist only for retained live logins and are wiped on local revocation.
struct HttpLogin final {
  std::array<char, 513> origin{};
  std::array<char, 101> user{};
  std::array<char, 1025> secret{};
  std::array<char, 257> authorizationUser{};
  std::array<char, 1025> authorizationSecret{};
  LoginKind kind = LoginKind::Sync;
  uint32_t owner = 0;
  std::unique_ptr<AchievementSummary> awards;
  uint64_t awardsRevision = 0;
  bool awardsWanted = false, awardsStale = false;
  // Only an explicit plaintext origin needs no sync TLS workspace. Missing or
  // unrecognized schemes retain the existing HTTPS default; never downgrade.
  bool usesTls() const {
    constexpr std::string_view plain = "http://";
    for (size_t i = 0; i < plain.size(); ++i) {
      char c = origin[i];
      if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
      if (c != plain[i]) return true;
    }
    return false;
  }
  ~HttpLogin() {
    awards.reset();
    eraseSecret(this, sizeof(*this));
  }
};
static_assert(sizeof(HttpLogin) <= 3 * 1024);
// Borrowed immutable request stream. The worker freezes and closes its spool
// before openStream; offset is exact and a short read fails the transaction.
struct HttpBody {
  size_t size = 0;
  size_t (*read)(void*, size_t offset, uint8_t*, size_t capacity) = nullptr;
  void* context = nullptr;
};
// Worker-only HTTP body cursor. open returns only after complete framing has
// been verified. Production streams to a bounded disposable SD spool. Nothing
// reads a partial spool or buffers a catalog response in RAM.
class HttpPort {
 public:
  virtual ~HttpPort() = default;
  virtual int open(const HttpLogin&, const char* method, std::string_view path, std::string_view payload,
                   size_t maximum) = 0;
  virtual int openStream(const HttpLogin&, const char*, std::string_view, HttpBody, size_t) { return 0; }
  // Conservative default for injected transports that cannot prove preflight rejection.
  virtual int openBinary(const HttpLogin&, std::string_view, size_t) { return 0; }
  virtual bool requestStarted() const { return true; }
  virtual int openHealth(const HttpLogin& login) { return open(login, "GET", "/health", {}, 4096); }
  virtual int responseStatus() const { return 0; }
  virtual bool htmlResponse() const { return false; }
  virtual bool hostnameMismatch() const { return false; }
  virtual bool resourceFailure() const { return false; }
  virtual bool canceled() const { return false; }
  virtual bool sessionPermitted() const { return true; }
  virtual int read(char*, size_t) = 0;
  virtual int finish() = 0;
  virtual void close() = 0;
  virtual void release() { close(); }
};
// One Library run shares its existing TLS port. Failed preflight/transport,
// server errors, rejected login and throttle close admission for the whole run.
// Scalar state only; no additional client, spool, allocation or credential copy.
class SyncHttp final : public HttpPort {
 public:
  static constexpr int LocalFailure = -2;
  explicit SyncHttp(HttpPort& port) : port_(port) {}
  void reset() {
    stopped_ = 0;
    started_ = false;
  }
  void rejectAuthentication() {
    stopped_ = 401;
    started_ = false;
  }
  int stopped() const { return stopped_; }
  bool sessionPermitted() const override { return !stopped_ && port_.sessionPermitted(); }
  int open(const HttpLogin& login, const char* method, std::string_view path, std::string_view body,
           size_t maximum) override {
    return beginRequest() ? observeRequest(port_.open(login, method, path, body, maximum)) : stopped_;
  }
  int openStream(const HttpLogin& login, const char* method, std::string_view path, HttpBody body,
                 size_t maximum) override {
    return beginRequest() ? observeRequest(port_.openStream(login, method, path, body, maximum)) : stopped_;
  }
  int openBinary(const HttpLogin& login, std::string_view path, size_t maximum) override {
    return beginRequest() ? observeRequest(port_.openBinary(login, path, maximum)) : stopped_;
  }
  // Connection health is an unauthenticated probe; retain the underlying
  // transport's health route and evidence instead of normal sync headers.
  int openHealth(const HttpLogin& login) override { return port_.openHealth(login); }
  int responseStatus() const override { return port_.responseStatus(); }
  bool htmlResponse() const override { return port_.htmlResponse(); }
  bool hostnameMismatch() const override { return port_.hostnameMismatch(); }
  bool requestStarted() const override { return started_; }
  bool resourceFailure() const override { return stopped_ == LocalFailure && port_.resourceFailure(); }
  bool canceled() const override { return port_.canceled(); }
  int read(char* out, size_t bytes) override { return port_.read(out, bytes); }
  int finish() override { return observe(port_.finish()); }
  void close() override { port_.close(); }
  void release() override { port_.release(); }

 private:
  HttpPort& port_;
  int stopped_ = 0;
  bool started_ = false;
  bool beginRequest() {
    started_ = false;
    return sessionPermitted();
  }
  int observeRequest(int status) {
    // Preserve evidence for THIS operation even when its response stops the
    // session. In particular, throttling must not erase an uncertain write.
    started_ = port_.requestStarted();
    return observe(status);
  }
  int observe(int status) {
    // Distinguish preflight rejection from an attempted transport failure.
    // Both stop this run, preventing repeated work for later books/phases.
    if (status <= 0 || status == 401 || status == 403 || status == 429 || (status >= 500 && status <= 599))
      stopped_ = status <= 0 ? (started_ && !port_.resourceFailure() ? -1 : LocalFailure) : status;
    return status;
  }
};
HttpPort& deviceHttpPort();

class LiveAdapter;
class LiveCopyCoordinator {
 public:
  virtual ~LiveCopyCoordinator() = default;
  virtual bool recover(DeliveryTicket) = 0;
  virtual bool bindingsChanged() const { return false; }
  virtual void bindingsAdopted() {}
  virtual bool recovered(storage::ScopeView, const CatalogRow&, DownloadStatus&, uint8_t&) const { return false; }
  virtual bool reservesFile(const char*) const { return true; }
  virtual bool claim(storage::ScopeView, const CatalogRow&, storage::IndexRecord&) { return false; }
  virtual bool resolve(storage::ScopeView, const CatalogRow&, storage::IndexRecord&) { return false; }
  virtual DownloadStatus acquire(LiveAdapter&, HttpPort&, const HttpLogin&, const SyncWorkRequest&,
                                 const AcquisitionRequest&, AcquisitionObserver) {
    return {};
  }
  virtual bool run(LiveAdapter&, HttpPort&, const HttpLogin&, const SyncWorkRequest&, storage::ScopeView,
                   bool resumeOnly) = 0;
  virtual bool runBorrowed(LiveAdapter& adapter, HttpPort& http, const HttpLogin& login, const SyncWorkRequest& request,
                           storage::ScopeView scope, bool resumeOnly, CopyBorrow&) {
    return run(adapter, http, login, request, scope, resumeOnly);
  }
};
std::unique_ptr<LiveCopyCoordinator> liveCopyCoordinator();
class LiveAdapter final : public ServerAdapter {
 public:
  using SyncRunner = SyncWorkResult (*)(LiveAdapter&, Account&, HttpPort&, const HttpLogin&, const SyncWorkRequest&,
                                        SyncPublication&);
  using StatusFactory = std::unique_ptr<BookStatusSource> (*)(LiveAdapter&);
  using CopyFactory = std::unique_ptr<LiveCopyCoordinator> (*)();
  explicit LiveAdapter(HttpPort& http, SyncRunner runner = nullptr, CopyFactory copies = nullptr,
                       StatusFactory status = nullptr);
  ~LiveAdapter() override;
  const char* serviceLabel() const override { return "BookOrbit"; }
  AuthCapabilities authCapabilities() const override { return {true, true, true, true}; }
  AuthResult authenticate(const CredentialCapture& input) override { return auth_.authenticate(input); }
  AuthResult restoreLogin(const CredentialCapture& input) override { return auth_.restoreLogin(input); }
  AuthResult restoreLogin(const CredentialCapture& input, LoginAuthorization extra) override {
    return auth_.restoreLogin(input, extra);
  }
  AuthError removeLogin(LoginKind) override { return AuthError::Invalid; }
  AuthError removeLogin(LoginKind, uint32_t owner) override;
  // Native account sessions are independent of retained user connectors.
  void clearAuth() override { (void)revokeAccount(); }
  bool revokeAccount() override;
  AccountSignInAdapter* accountSignInAdapter(Account&) override;
  Capabilities capabilities() const override {
    Capabilities value{true, true, bool(copyFactory_ && runner_)};
    value.bookStatus = statusFactory_ && runner_;
    value.quickRefresh = true;
    return value;
  }
  Snapshot cachedSnapshot() const override { return {}; }
  ConnectionHealth connectionHealth(uint32_t owner) override;
  bool selectSyncSession(uint32_t owner) override;
  void endSyncSession() override;
  bool startCatalog(std::string_view device) override;
  bool startCatalogFeed(CatalogRequest request);
  bool readCatalogClock(uint64_t& milliseconds);
  bool resumeCatalog(std::string_view, CatalogFeed, CatalogCheckpoint&, bool (*)(void*, const CatalogCheckpoint&),
                     void*);
  bool startMetadata(std::string_view device);
  bool requestAchievementSummary(uint32_t owner) override;
  bool cachedAchievementSummary(uint32_t, AchievementSummary&, uint64_t&, bool&) const override;
  BookStatusSource* bookStatusSource() override;
  bool localQueue(storage::ScopeView, std::array<std::array<char, 192>, 3>&) const;
  CatalogSource* catalogSource() override;
  AuthError sessionError() const override;
  bool recoverSyncCopies(DeliveryTicket) override;
  bool recoveredDownload(storage::ScopeView, const CatalogRow&, DownloadStatus&, uint8_t&) const override;
  bool copyProtected(const char*) const override;
  bool localCopyClaim(storage::ScopeView, const CatalogRow&, storage::IndexRecord&) override;
  bool resolveCopy(storage::ScopeView, const CatalogRow&, storage::IndexRecord&) override;
  DownloadStatus acquire(Account&, const SyncWorkRequest&, const AcquisitionRequest&, AcquisitionObserver) override;
  SyncWorkResult synchronize(Account&, const SyncWorkRequest&, SyncPublication&) override;
  PhaseOutcome syncPhase(const SyncWriterToken& token, const PhaseRequest& request) override {
    return phaseCall_ ? phaseCall_(phaseContext_, token, request) : PhaseOutcome::Unavailable;
  }
  PhaseOutcome finishPhase(const SyncWriterToken& token, const FinishRequest& request) override {
    return finishCall_ ? finishCall_(phaseContext_, token, request) : PhaseOutcome::Unavailable;
  }
  CommandStatus deliver(const SyncWriterToken&, Intent) override { return CommandStatus::Unavailable; }

 private:
  struct Cursor;
  std::unique_ptr<AccountPassword> accountPassword_;
  class LoginTransport final : public AuthTransport {
   public:
    explicit LoginTransport(LiveAdapter& adapter) : adapter_(adapter) {}
    AuthCapabilities capabilities() const override { return adapter_.authCapabilities(); }
    AuthReply authenticate(LoginKind, std::string_view, std::string_view, std::string_view, bool) override {
      return {};
    }
    AuthReply restoreLogin(LoginKind kind, std::string_view origin, std::string_view user, std::string_view secret,
                           bool derived) override {
      return adapter_.stage(kind, origin, user, secret, derived, {}, {});
    }
    AuthReply restoreAuthorizedLogin(LoginKind kind, std::string_view origin, std::string_view user,
                                     std::string_view secret, bool derived, std::string_view identity,
                                     std::string_view authorization) override {
      return adapter_.stage(kind, origin, user, secret, derived, identity, authorization);
    }
    void finishAuth(bool accept) override { adapter_.finishAuth(accept); }
    void clearAuth() override {}

   private:
    LiveAdapter& adapter_;
  };
  friend SyncWorkResult runLiveSync(LiveAdapter&, Account&, HttpPort&, const HttpLogin&, const SyncWorkRequest&,
                                    SyncPublication&);
  friend class LiveSync;
  StatusFactory statusFactory_;
  std::unique_ptr<BookStatusSource> status_;
  std::unique_ptr<LiveCopyCoordinator> copies_;
  CopyFactory copyFactory_;
  SyncHttp http_;
  SyncRunner runner_;
  LoginTransport authTransport_{*this};
  Auth auth_{authTransport_};
  std::array<CopyWorkspace<HttpLogin>, 10> logins_{};
  CopyWorkspace<HttpLogin> candidate_;
  CopyWorkspace<Cursor> cursor_;
  HttpLogin* selected_ = nullptr;
  uint32_t nextOwner_ = 1;
  void* phaseContext_ = nullptr;
  PhaseOutcome (*phaseCall_)(void*, const SyncWriterToken&, const PhaseRequest&) = nullptr;
  PhaseOutcome (*finishCall_)(void*, const SyncWriterToken&, const FinishRequest&) = nullptr;
  AuthReply stage(LoginKind, std::string_view, std::string_view, std::string_view, bool, std::string_view,
                  std::string_view);
  void finishAuth(bool);
  void refreshAchievementSummary();
  void refreshCatalogAchievements();
};
}  // namespace booksync::server
