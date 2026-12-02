// SPDX-License-Identifier: GPL-3.0-or-later
#include "AccountPassword.h"

#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstring>

#include "PhaseJson.h"
namespace booksync::server {
namespace {
template <size_t N>
bool copy(std::array<char, N>& out, std::string_view value) {
  if (value.empty() || value.size() >= N || value.find_first_of(std::string_view("\r\n\0", 3)) != value.npos)
    return false;
  std::memcpy(out.data(), value.data(), value.size());
  out[value.size()] = 0;
  return true;
}
bool expiry(std::string_view value) {
  if (value.size() != 24 || value[4] != '-' || value[7] != '-' || value[10] != 'T' || value[13] != ':' ||
      value[16] != ':' || value[19] != '.' || value[23] != 'Z')
    return false;
  for (size_t i = 0; i < value.size(); ++i)
    if (i != 4 && i != 7 && i != 10 && i != 13 && i != 16 && i != 19 && i != 23 && (value[i] < '0' || value[i] > '9'))
      return false;
  return value.substr(5, 2) >= "01" && value.substr(5, 2) <= "12" && value.substr(8, 2) >= "01" &&
         value.substr(8, 2) <= "31" && value.substr(11, 2) <= "23" && value.substr(14, 2) <= "59" &&
         value.substr(17, 2) <= "59";
}
bool user(PhaseJson& json, uint64_t& id) {
  bool first = true, active = false;
  unsigned seen = 0;
  if (!json.expect('{')) return false;
  while (json.next(first, '}')) {
    std::string_view key;
    if (!json.key(key)) return false;
    if (key == "id") {
      if (seen & 1 || !json.integer(id) || !id) return false;
      seen |= 1;
    } else if (key == "active") {
      if (seen & 2 || !json.boolean(active) || !active) return false;
      seen |= 2;
    } else if (!json.skip())
      return false;
  }
  return json.good() && seen == 3;
}
}  // namespace
size_t AccountBody::read(size_t offset, uint8_t* data, size_t capacity) const {
  size_t at = 0, written = 0;
  auto emit = [&](char c) {
    if (at >= offset && written < capacity && data) data[written++] = uint8_t(c);
    ++at;
  };
  auto text = [&](std::string_view value) {
    for (char c : value) emit(c);
  };
  auto quoted = [&](std::string_view value) {
    static constexpr char hex[] = "0123456789abcdef";
    emit('"');
    for (unsigned char c : value) {
      if (c == '"' || c == '\\') {
        emit('\\');
        emit(char(c));
      } else if (c < 32) {
        text("\\u00");
        emit(hex[c >> 4]);
        emit(hex[c & 15]);
      } else
        emit(char(c));
    }
    emit('"');
  };
  if (refresh)
    text("{\"refreshToken\":");
  else {
    text("{\"clientKind\":\"native\",\"deviceLabel\":\"BookSync\",\"username\":");
    quoted(user);
    text(",\"password\":");
  }
  quoted(secret);
  emit('}');
  return data ? written : at;
}
size_t AccountBody::size() const { return read(0, nullptr, 0); }
struct AccountPassword::Work {
  std::array<char, 8192> response{};
  std::array<char, 1025> arena{};
  size_t bytes = 0, at = 0;
  static int read(void* ctx, char* out, size_t size) {
    auto& w = *static_cast<Work*>(ctx);
    size = std::min(size, w.bytes - w.at);
    std::memcpy(out, w.response.data() + w.at, size);
    w.at += size;
    return static_cast<int>(size);
  }
  PhaseJson json{read, this, arena.data(), arena.size()};
  ~Work() { eraseSecret(this, sizeof(*this)); }
  bool credentials(AccountSession& session, bool login) {
    bool first = true;
    unsigned seen = 0;
    std::string_view value;
    if (!json.expect('{')) return false;
    while (json.next(first, '}')) {
      std::string_view key;
      if (!json.key(key)) return false;
      unsigned bit = 0;
      if (key == "accessToken")
        bit = 1;
      else if (key == "refreshToken")
        bit = 2;
      else if (key == "accessTokenExpiresAt")
        bit = 4;
      else if (key == "refreshTokenExpiresAt")
        bit = 8;
      else if (key == "sessionId")
        bit = 16;
      else if (key == "user" && login)
        bit = 32;
      if (bit && (seen & bit)) return false;
      seen |= bit;
      if (bit == 16) {
        if (!json.integer(session.sessionId) || !session.sessionId) return false;
      } else if (bit == 32) {
        if (!user(json, session.userId)) return false;
      } else if (bit) {
        if (!json.text(value, bit == 1 ? 1024 : bit == 2 ? 256 : 24)) return false;
        const bool ok = bit == 1   ? copy(session.access, value)
                        : bit == 2 ? copy(session.refresh, value)
                        : bit == 4 ? (expiry(value) && copy(session.accessExpires, value))
                                   : (expiry(value) && copy(session.refreshExpires, value));
        if (!ok) return false;
        json.resetArena();
      } else if (!json.skip())
        return false;
    }
    return json.done() && seen == (login ? 63u : 31u);
  }
  void reset() {
    eraseSecret(response.data(), response.size());
    eraseSecret(arena.data(), arena.size());
    bytes = at = 0;
    json.reset();
  }
};
bool AccountPassword::request(Work& w, const char* path, const AccountBody* body, SignInPermit permit,
                              SignInReply& out) {
  w.reset();
  const int status = http_.exchange(candidate_->server.data(), path, body,
                                    body ? std::string_view{} : std::string_view(candidate_->access.data()),
                                    w.response.data(), w.response.size(), w.bytes, permit);
  if (!permit.permitted()) return false;
  if (status == 200 || status == 201) return true;
  out.outcome = status == 404 || status == 426 ? SignInOutcome::TooOld
                : status == 403                ? SignInOutcome::Unsupported
                                               : SignInOutcome::Failed;
  return false;
}
void AccountPassword::manualSignIn(const CredentialCapture& input, SignInReply& out, SignInPermit permit) {
  discard();
  out = {};
  changed_ = true;
  // One bounded cold-worker parse workspace, reused for the complete exchange.
  // Too large for the 6 KiB task stack; never retained by paint or snapshots.
  auto work = makeUniqueNoThrow<Work>();
  candidate_ = makeUniqueNoThrow<AccountSession>();
  if (!work || !candidate_) {
    LOG_ERR("BSA", "Account request allocation failed");
    return;
  }
  if (!copy(candidate_->server, input.origin()) || !copy(candidate_->user, input.user())) return;
  const AccountBody body{input.user(), input.secret(), false};
  if (request(*work, "/auth/login", &body, permit, out) && work->credentials(*candidate_, true))
    out.outcome = SignInOutcome::Ready;
}
void AccountPassword::checkSession(SignInReply& out, SignInPermit permit) {
  discard();
  out = {};
  changed_ = false;
  const auto* saved = store_.currentSession();
  if (!saved) return;
  auto work = makeUniqueNoThrow<Work>();
  candidate_ = makeUniqueNoThrow<AccountSession>();
  if (!work || !candidate_) {
    LOG_ERR("BSA", "Account check allocation failed");
    return;
  }
  *candidate_ = *saved;
  auto get = [&]() {
    work->reset();
    return http_.exchange(candidate_->server.data(), "/auth/me", nullptr, candidate_->access.data(),
                          work->response.data(), work->response.size(), work->bytes, permit);
  };
  int status = get();
  if (status == 401 && permit.permitted()) {
    const AccountBody body{{}, candidate_->refresh.data(), true};
    work->reset();
    status = http_.exchange(candidate_->server.data(), "/auth/refresh", &body, {}, work->response.data(),
                            work->response.size(), work->bytes, permit);
    if (status == 401) {
      out.outcome = SignInOutcome::Expired;
      return;
    }
    if (status != 200 || !permit.permitted() || !work->credentials(*candidate_, false)) {
      out.outcome = status == 404 || status == 426 ? SignInOutcome::TooOld
                    : status == 403                ? SignInOutcome::Unsupported
                                                   : SignInOutcome::Failed;
      return;
    }
    changed_ = true;
    status = get();
  }
  if (!permit.permitted()) return;
  if (status == 401) {
    out.outcome = SignInOutcome::Expired;
    return;
  }
  if (status == 404 || status == 426) {
    out.outcome = SignInOutcome::TooOld;
    return;
  }
  if (status == 403) {
    out.outcome = SignInOutcome::Unsupported;
    return;
  }
  uint64_t id = 0;
  if (status == 200 && user(work->json, id) && work->json.done() && id == candidate_->userId)
    out.outcome = SignInOutcome::Ready;
}
void AccountPassword::project(AccountView& out) const {
  const auto state = authority_.snapshot();
  out.ticket = state.ticket;
  out.signedIn = state.signedIn;
  out.accountSupported = state.capabilities.account;
  out.syncSupported = state.capabilities.sync;
  out.catalogSupported = state.capabilities.acquisition;
  out.syncReady = state.syncAvailable();
  out.catalogReady = state.acquisitionAvailable();
  out.syncOrigin = state.syncOrigin;
  out.catalogOrigin = state.acquisitionOrigin;
  out.syncOutcome = state.syncOrigin == LoginOrigin::User   ? LoginOutcome::Kept
                    : state.syncOrigin == LoginOrigin::None ? LoginOutcome::NotSet
                                                            : LoginOutcome::Unknown;
  out.catalogOutcome = state.acquisitionOrigin == LoginOrigin::User   ? LoginOutcome::Kept
                       : state.acquisitionOrigin == LoginOrigin::None ? LoginOutcome::NotSet
                                                                      : LoginOutcome::Unknown;
}
bool AccountPassword::adopt(DeliveryTicket expected, AccountView& out) {
  const auto state = authority_.snapshot();
  if (!candidate_ || !nextOwner_ || state.ticket.owner != expected.owner || state.ticket.epoch != expected.epoch ||
      expected.epoch == UINT64_MAX)
    return false;
  // Local durable handoff only after join/current-form fencing. The existing
  // store atomically checkpoints the session slot; password is never retained.
  if (changed_ && !store_.checkpoint(candidate_)) return false;
  if (authority_.adoptStagedAccount({AuthError::None, nextOwner_++}, expected) != AuthError::None) return false;
  project(out);
  return true;
}
bool AccountPassword::expire(DeliveryTicket expected, AccountView& out) {
  const auto state = authority_.snapshot();
  if (state.ticket.owner != expected.owner || state.ticket.epoch != expected.epoch) return false;
  std::unique_ptr<AccountSession> empty;
  if (!store_.checkpoint(empty)) return false;
  if (authority_.signOut(expected) != AuthError::None) return false;
  project(out);
  return true;
}
}  // namespace booksync::server
