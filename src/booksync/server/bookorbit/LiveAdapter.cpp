// SPDX-License-Identifier: GPL-3.0-or-later
#include "LiveAdapter.h"

#include <Logging.h>
#include <Memory.h>

#include <cstring>

#include "AchievementCache.h"
#include "AchievementSummary.h"
#include "AuthRejection.h"
#include "booksync/services/Account.h"

namespace booksync::server {
namespace {
template <size_t N>
bool copy(std::array<char, N>& out, std::string_view value) {
  if (value.size() >= N || value.find_first_of(std::string_view("\r\n\0", 3)) != value.npos) return false;
  if (!value.empty()) memcpy(out.data(), value.data(), value.size());
  out[value.size()] = 0;
  return true;
}
}  // namespace
struct LiveAdapter::Cursor final : CatalogTransport {
  HttpPort& http;
  HttpLogin* login = nullptr;
  int status = 0;
  Catalog catalog{*this};
  explicit Cursor(HttpPort& port) : http(port) { static_assert(sizeof(Cursor) <= 5 * 1024); }
  int open(std::string_view path) override {
    status = login ? http.open(*login, "GET", path, {}, Catalog::MaxPageBytes) : 0;
    return status;
  }
  int read(char* out, size_t count) override { return http.read(out, count); }
  int finish() override { return http.finish(); }
  void close() override { http.close(); }
  bool canceled() const override { return http.canceled(); }
};
LiveAdapter::LiveAdapter(HttpPort& http, SyncRunner runner, CopyFactory copies, StatusFactory status)
    : statusFactory_(status), copyFactory_(copies), http_(http), runner_(runner) {}
LiveAdapter::~LiveAdapter() { endSyncSession(); }
AuthReply LiveAdapter::stage(LoginKind kind, std::string_view origin, std::string_view user, std::string_view secret,
                             bool derived, std::string_view identity, std::string_view authorization) {
  candidate_.reset();
  if (kind == LoginKind::Account || origin.empty() || user.empty() || secret.empty() || !nextOwner_ ||
      (kind == LoginKind::Sync && (!derived || secret.size() != 32)) || identity.empty() != authorization.empty())
    return {};
  bool room = false;
  for (const auto& login : logins_) room |= !login;
  if (!room) {
    LOG_ERR("BSA", "Private connector capacity reached");
    return {};
  }
  // <=3 KiB per present connector, at most ten. Credentials must survive boot
  // restore's erased buffers; stack cannot own them and absent slots cost only a
  // pointer. No allocation per request, catalog row or retry.
  candidate_.init();
  if (!candidate_) {
    LOG_ERR("BSA", "Cannot retain private connector (%u bytes)", unsigned(sizeof(HttpLogin)));
    return {};
  }
  auto& value = *candidate_;
  if (!copy(value.origin, origin) || !copy(value.user, user) || !copy(value.secret, secret) ||
      !copy(value.authorizationUser, identity) || !copy(value.authorizationSecret, authorization)) {
    candidate_.reset();
    return {};
  }
  value.kind = kind;
  value.owner = nextOwner_++;
  return {200, false, value.owner};
}
void LiveAdapter::finishAuth(bool accept) {
  if (candidate_ && accept) {
    for (auto& login : logins_) {
      if (!login) {
        login.swap(candidate_);
        break;
      }
    }
  }
  candidate_.reset();
}
AuthError LiveAdapter::removeLogin(LoginKind kind, uint32_t owner) {
  if (kind == LoginKind::Account) return AuthError::Invalid;
  for (auto& login : logins_) {
    if (login && login->owner == owner && login->kind == kind) {
      if (selected_ == login.get()) {
        endSyncSession();
      }
      login.reset();
      return AuthError::None;
    }
  }
  return owner ? AuthError::Stale : AuthError::None;
}
ConnectionHealth LiveAdapter::connectionHealth(uint32_t owner) {
  const HttpLogin* configured = nullptr;
  for (const auto& login : logins_)
    if (login && owner && login->owner == owner) configured = login.get();
  if (!configured) return ConnectionHealth::Skipped;
  // Public existing /api/v1/health route. DeviceHttp omits credential headers.
  const int opened = http_.openHealth(*configured);
  const int status = http_.responseStatus() ? http_.responseStatus() : opened;
  bool captive = http_.hostnameMismatch() || http_.htmlResponse() ||
                 (status == 301 || status == 302 || status == 303 || status == 307 || status == 308);
  // A portal may label HTML as text/plain. Inspect a bounded prefix, skipping
  // whitespace across chunks; never retain or log its contents or redirect URL.
  char prefix[96], head[16];
  unsigned used = 0;
  bool first = true;
  while (opened > 0 && !captive && used < sizeof(head)) {
    const int count = http_.read(prefix, sizeof(prefix));
    if (count <= 0) break;
    unsigned i = 0;
    if (first && count >= 3 && uint8_t(prefix[0]) == 0xef && uint8_t(prefix[1]) == 0xbb && uint8_t(prefix[2]) == 0xbf)
      i = 3;
    first = false;
    for (; i < unsigned(count) && used < sizeof(head); ++i) {
      char c = prefix[i];
      if (!used && (c == ' ' || c == '\r' || c == '\n' || c == '\t')) continue;
      head[used++] = c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
    }
  }
  const std::string_view start(head, used);
  captive |= start.substr(0, 5) == "<html" || start.substr(0, 5) == "<head" || start.substr(0, 5) == "<body" ||
             start.substr(0, 14) == "<!doctype html";
  http_.release();
  return captive ? ConnectionHealth::Captive : opened > 0 ? ConnectionHealth::NoPortal : ConnectionHealth::Unavailable;
}
bool LiveAdapter::selectSyncSession(uint32_t owner) {
  if (cursor_) cursor_->catalog.cancel();
  selected_ = nullptr;
  if (cursor_) cursor_->login = nullptr;
  for (auto& login : logins_) {
    if (login && login->owner == owner && login->kind == LoginKind::Sync) {
      if (!cursor_) {
        // <=5 KiB parser/cursor workspace, too large for the 6 KiB worker stack.
        // Allocate once per worker session, reuse for all pages, release before
        // returning network ownership so reading retains no parser workspace.
        cursor_.init(http_);
        if (!cursor_) {
          LOG_ERR("BSC", "Cannot allocate catalog cursor (%u bytes)", unsigned(sizeof(Cursor)));
          return false;
        }
      }
      selected_ = login.get();
      cursor_->login = selected_;
      cursor_->status = 0;
      return true;
    }
  }
  return false;
}
BookStatusSource* LiveAdapter::bookStatusSource() {
  if (!status_ && statusFactory_) status_ = statusFactory_(*this);
  return status_.get();
}
bool LiveAdapter::recoverSyncCopies(DeliveryTicket owner) {
  if (!copyFactory_) return true;
  if (!copies_) copies_ = copyFactory_();
  if (!copies_) {
    LOG_ERR("BSC", "Copy coordinator unavailable");
    return false;
  }
  return copies_->recover(owner);
}
bool LiveAdapter::recoveredDownload(storage::ScopeView scope, const CatalogRow& row, DownloadStatus& out,
                                    uint8_t& ordinal) const {
  return copies_ && copies_->recovered(scope, row, out, ordinal);
}
bool LiveAdapter::copyProtected(const char* path) const {
  return copyFactory_ && (!copies_ || copies_->reservesFile(path));
}
bool LiveAdapter::localCopyClaim(storage::ScopeView scope, const CatalogRow& row, storage::IndexRecord& out) {
  return copies_ && copies_->claim(scope, row, out);
}
bool LiveAdapter::resolveCopy(storage::ScopeView scope, const CatalogRow& row, storage::IndexRecord& out) {
  return copies_ && copies_->resolve(scope, row, out);
}
DownloadStatus LiveAdapter::acquire(Account& account, const SyncWorkRequest& request,
                                    const AcquisitionRequest& selection, AcquisitionObserver observer) {
  const auto current = account.snapshot();
  if (!copies_ || !request.permitted || !request.permitted() || !request.entropy || request.device.empty() ||
      current.ticket.owner != selection.owner.owner || current.ticket.epoch != selection.owner.epoch ||
      request.owner.owner != selection.owner.owner || request.owner.epoch != selection.owner.epoch ||
      !current.syncReady || !selectSyncSession(current.syncOwner))
    return {0, 1, 0, 0, DownloadState::Failed, DownloadError::Unavailable};
  const auto result = copies_->acquire(*this, http_, *selected_, request, selection, observer);
  endSyncSession();
  return result;
}
SyncWorkResult LiveAdapter::synchronize(Account& account, const SyncWorkRequest& request,
                                        SyncPublication& publication) {
  publication = {};
  http_.reset();
  const auto current = account.snapshot();
  if (!runner_ || !request.permitted || !request.permitted() || !request.entropy || request.device.empty() ||
      current.ticket.owner != request.owner.owner || current.ticket.epoch != request.owner.epoch ||
      !selectSyncSession(current.syncOwner))
    return SyncWorkResult::Unavailable;
  auto rejection = makeUniqueNoThrow<AuthRejection>();
  bool rejected = false;
  if (!rejection || !rejection->load(*selected_, rejected)) {
    LOG_ERR("BSA", "Authentication rejection state unavailable; transport deferred");
    endSyncSession();
    return SyncWorkResult::Unavailable;
  }
  if (rejected) http_.rejectAuthentication();
  const auto result = runner_(*this, account, http_, *selected_, request, publication);
  const auto stopped = http_.stopped();
  const bool memoryFailure = http_.resourceFailure();
  if ((stopped == 401 || stopped == 403) && !rejected && !rejection->reject())
    LOG_ERR("BSA", "Authentication rejected; durable rejection not confirmed");
  endSyncSession();
  if (stopped <= 0 && !request.permitted()) return SyncWorkResult::Unavailable;
  return stopped == 401 || stopped == 403    ? SyncWorkResult::SignInRequired
         : stopped == 429                    ? SyncWorkResult::RateLimited
         : stopped == SyncHttp::LocalFailure ? (memoryFailure ? SyncWorkResult::Memory : SyncWorkResult::Unavailable)
         : stopped < 0                       ? SyncWorkResult::Unreachable
         : stopped >= 500 && stopped <= 599  ? SyncWorkResult::ServerBusy
                                             : result;
}
void LiveAdapter::endSyncSession() {
  if (cursor_) cursor_->catalog.cancel();
  cursor_.reset();
  http_.release();
  selected_ = nullptr;
}
bool LiveAdapter::resumeCatalog(std::string_view device, CatalogFeed feed, CatalogCheckpoint& cp,
                                bool (*save)(void*, const CatalogCheckpoint&), void* context) {
  return selected_ && cursor_ && cursor_->catalog.resume({device, "original", feed}, cp, save, context);
}
void LiveAdapter::refreshCatalogAchievements() {
  if (selected_ && cursor_ && selected_->awardsWanted) refreshAchievementSummary();
}
bool LiveAdapter::readCatalogClock(uint64_t& milliseconds) {
  return selected_ && cursor_ && cursor_->catalog.readClock(milliseconds);
}
bool LiveAdapter::startCatalogFeed(CatalogRequest request) {
  return selected_ && cursor_ && cursor_->catalog.start(request);
}
bool LiveAdapter::startCatalog(std::string_view device) {
  refreshCatalogAchievements();
  return selected_ && cursor_ && cursor_->catalog.start({device, "original", CatalogFeed::Inventory});
}
bool LiveAdapter::startMetadata(std::string_view device) {
  return selected_ && cursor_ && cursor_->catalog.start({device, "original", CatalogFeed::Metadata});
}
bool LiveAdapter::requestAchievementSummary(uint32_t owner) {
  for (auto& login : logins_) {
    if (!login || login->owner != owner || login->kind != LoginKind::Sync) continue;
    login->awardsWanted = true;
    if (login->awards) return true;
    // Optional account snapshot and 3-KiB codec workspace are too large for a
    // constrained task frame; both allocations are checked and the codec retires.
    auto value = makeUniqueNoThrow<AchievementSummary>();
    auto cache = makeUniqueNoThrow<AchievementCache>(login->origin.data(), login->user.data());
    if (!value || !cache) {
      LOG_ERR("BSAW", "Cannot load saved account award workspace");
      return false;
    }
    cache->load(*value);
    login->awards = std::move(value);
    ++login->awardsRevision;
    return true;
  }
  return false;
}
bool LiveAdapter::cachedAchievementSummary(uint32_t owner, AchievementSummary& out, uint64_t& revision,
                                           bool& stale) const {
  out = {};
  revision = 0;
  stale = false;
  for (const auto& login : logins_) {
    if (!login || login->owner != owner || login->kind != LoginKind::Sync || !login->awards) continue;
    out = *login->awards;
    revision = login->awardsRevision;
    stale = login->awardsStale;
    return true;
  }
  return false;
}
void LiveAdapter::refreshAchievementSummary() {
  auto& login = *selected_;
  if (!login.awards && !requestAchievementSummary(login.owner)) return;
  auto candidate = makeUniqueNoThrow<AchievementSummary>();
  if (!candidate) {
    LOG_ERR("BSAW", "Cannot allocate account award candidate");
    return;
  }
  const int code = http_.open(login, "GET", "/koreader/plugin/catalog/dashboard", {}, 128 * 1024);
  auto read = [](void* context, char* data, size_t capacity) -> int {
    return static_cast<HttpPort*>(context)->read(data, capacity);
  };
  auto state =
      code == 200 ? decodeAchievementSummary({read, &http_}, *candidate) : AchievementAvailability::Unavailable;
  const int finished = http_.finish();
  http_.close();
  if (finished != 200) state = AchievementAvailability::Unavailable;
  bool accepted = false;
  if (state != AchievementAvailability::Unavailable && state != AchievementAvailability::Oversize) {
    auto cache = makeUniqueNoThrow<AchievementCache>(login.origin.data(), login.user.data());
    if (!cache)
      LOG_ERR("BSAW", "Cannot allocate account award publication workspace");
    else
      accepted = cache->publish(*candidate);
  }
  if (accepted) {
    *login.awards = *candidate;
    login.awardsStale = false;
  } else {
    login.awardsStale = true;
    if (login.awards->availability == AchievementAvailability::NotSaved)
      login.awards->availability =
          state == AchievementAvailability::Oversize ? state : AchievementAvailability::Unavailable;
    LOG_ERR("BSAW", "Saved account award check deferred");
  }
  ++login.awardsRevision;
}
CatalogSource* LiveAdapter::catalogSource() { return selected_ && cursor_ ? &cursor_->catalog : nullptr; }
AuthError LiveAdapter::sessionError() const {
  return selected_ && cursor_ ? normalizeAuthReply(cursor_->status, false) : AuthError::Unavailable;
}
}  // namespace booksync::server
