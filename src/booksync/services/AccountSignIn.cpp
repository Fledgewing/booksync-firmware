// SPDX-License-Identifier: GPL-3.0-or-later
#include "AccountSignIn.h"

#include <cstring>
#include <limits>

namespace booksync {
namespace {
bool same(DeliveryTicket a, DeliveryTicket b) { return a.owner == b.owner && a.epoch == b.epoch; }
bool publicLink(const std::array<char, 256>& link) {
  const auto* end = static_cast<const char*>(std::memchr(link.data(), 0, link.size()));
  if (!end) return false;
  const std::string_view url(link.data(), end - link.data());
  if (url.size() < 9 || url.substr(0, 8) != "https://") return false;
  const auto authority = url.substr(8, url.find_first_of("/?#", 8) - 8);
  if (authority.empty() || authority.find('@') != authority.npos) return false;
  // Only a public approval URL is allowed. The adapter must keep credentials
  // out of it; this syntax check additionally rejects controls/unsafe QR text.
  for (const unsigned char c : url)
    if (c <= 32 || c >= 127 || c == '\\' || c == '#') return false;
  return true;
}
template <size_t N>
std::string_view bounded(const std::array<char, N>& text) {
  const auto* end = static_cast<const char*>(std::memchr(text.data(), 0, text.size()));
  return end ? std::string_view(text.data(), end - text.data()) : std::string_view{};
}
}  // namespace
AccountSignIn::~AccountSignIn() {
  // Composition must drain/join before destruction, just as for Account.
  credential_.clear();
  adapter_.discard();
}
bool AccountSignIn::current(const AccountView& account) const {
  return same(account.ticket, view_.account.ticket) && account.service == view_.account.service &&
         account.selectedService == view_.account.selectedService;
}
bool AccountSignIn::requestMatches(AccountFormRequest request, const AccountView& account) const {
  return !retired_ && current(account) && same(request.ticket, view_.account.ticket) && request.form == view_.form;
}
void AccountSignIn::scene(AccountScene value) {
  if (view_.revision == UINT64_MAX) {
    retire();
    return;
  }
  view_.scene = value;
  view_.link.fill(0);
  ++view_.revision;
}
void AccountSignIn::retire() {
  retired_ = true;
  revoked_.store(true);
  view_ = {};
  approvalLifetime_ = 0;
  // Running worker owns credential/reply and adapter. Join before erasure.
  if (!running_) {
    queued_ = false;
    work_ = Work::None;
    credential_.clear();
    reply_ = {};
    adapter_.discard();
  }
}
void AccountSignIn::observe(const AccountView& account, uint32_t now) {
  if (retired_) return;
  if (!current(account)) {
    retire();
    return;
  }
  if (!busy() && approvalLifetime_ && uint32_t(now - approvalStarted_) >= approvalLifetime_) {
    adapter_.discard();
    approvalLifetime_ = 0;
    scene(AccountScene::Expired);
  }
}
CommandStatus AccountSignIn::queue(Work work) {
  if (busy()) return CommandStatus::Unavailable;
  revoked_.store(false);
  view_.origin = view_.account.ticket;
  work_ = work;
  queued_ = true;
  scene(AccountScene::Busy);
  return CommandStatus::Accepted;
}
CommandStatus AccountSignIn::action(AccountFormRequest request, const AccountView& account, uint32_t now) {
  observe(account, now);
  if (request.action == AccountAction::Begin) {
    if (busy() || nextForm_ == UINT64_MAX || !same(request.ticket, account.ticket)) return CommandStatus::Unavailable;
    retire();
    view_.account = account;
    view_.origin = account.ticket;
    view_.form = ++nextForm_;
    retired_ = false;
    const auto caps = adapter_.signInCapabilities();
    view_.phoneSupported = caps.phone;
    if (account.available && account.selectedService && adapter_.hasSession()) return queue(Work::Session);
    scene((!caps.manual && !caps.phone) || !account.available || !account.selectedService ? AccountScene::Limited
          : account.signedIn                                                              ? AccountScene::In
                                                                                          : AccountScene::Out);
    return CommandStatus::Accepted;
  }
  if (!requestMatches(request, account)) return CommandStatus::Unavailable;
  if (request.action == AccountAction::Cancel) {
    retire();
    return CommandStatus::Accepted;
  }
  if (busy()) return CommandStatus::Unavailable;
  const auto caps = adapter_.signInCapabilities();
  switch (request.action) {
    case AccountAction::Phone:
      if (view_.scene != AccountScene::Out && view_.scene != AccountScene::In && view_.scene != AccountScene::Failed &&
          view_.scene != AccountScene::Expired && view_.scene != AccountScene::TwoStep)
        return CommandStatus::Unavailable;
      adapter_.discard();
      approvalLifetime_ = 0;
      if (caps.phone) return queue(Work::Begin);
      if (caps.manual) {
        scene(AccountScene::Manual);
        return CommandStatus::Accepted;
      }
      return CommandStatus::Unsupported;
    case AccountAction::Manual:
      if (!caps.manual || (view_.scene != AccountScene::Phone && view_.scene != AccountScene::Wait))
        return CommandStatus::Unsupported;
      adapter_.discard();
      approvalLifetime_ = 0;
      scene(AccountScene::Manual);
      return CommandStatus::Accepted;
    case AccountAction::Check:
      if (!caps.phone || (view_.scene != AccountScene::Phone && view_.scene != AccountScene::Wait))
        return CommandStatus::Unavailable;
      return queue(Work::Check);
    default:
      return CommandStatus::Unsupported;
  }
}
CommandStatus AccountSignIn::submit(AccountFormRequest request, AccountEntry& entry, const AccountView& account,
                                    uint32_t now) {
  struct Wipe {
    AccountEntry& entry;
    ~Wipe() { eraseSecret(&entry, sizeof(entry)); }
  } wipe{entry};
  observe(account, now);
  if (!requestMatches(request, account) || busy() || request.action != AccountAction::Manual ||
      view_.scene != AccountScene::Manual || !adapter_.signInCapabilities().manual)
    return CommandStatus::Unavailable;
  const auto server = bounded(entry.server), user = bounded(entry.user), password = bounded(entry.password);
  if (!credential_.capture(LoginKind::Account, server, user, entry.password.data(), password.size()))
    return CommandStatus::Unavailable;
  return queue(Work::Manual);
}
bool AccountSignIn::takeWork() {
  if (!queued_ || running_ || retired_) return false;
  queued_ = false;
  running_ = true;
  return true;
}
bool AccountSignIn::signInPermitted(void* context) {
  const auto& flow = *static_cast<AccountSignIn*>(context);
  return !flow.revoked_.load() && (!flow.networkPermitted_ || flow.networkPermitted_());
}
void AccountSignIn::run(bool (*networkPermitted)()) {
  // Worker entry only; main loop must not touch reply/credentials until join.
  reply_ = {};
  networkPermitted_ = networkPermitted;
  const SignInPermit permit{signInPermitted, this};
  if (!permit.permitted()) {
    credential_.clear();
    return;
  }
  switch (work_) {
    case Work::Begin:
      adapter_.beginApproval(reply_, permit);
      break;
    case Work::Check:
      adapter_.checkApproval(reply_, permit);
      break;
    case Work::Session:
      adapter_.checkSession(reply_, permit);
      break;
    case Work::Manual:
      adapter_.manualSignIn(credential_, reply_, permit);
      break;
    default:
      break;
  }
  credential_.clear();
}
void AccountSignIn::launchFailed(const AccountView& current, uint32_t now) {
  if (!running_) return;
  reply_ = {};
  settle(current, now);
}
bool AccountSignIn::settle(const AccountView& account, uint32_t now) {
  if (!running_) return false;
  running_ = false;
  credential_.clear();
  const auto completed = work_;
  work_ = Work::None;
  if (retired_ || !current(account)) {
    retire();
    return false;
  }
  // Completion after an existing approval deadline must never install a login.
  if (completed == Work::Check && approvalLifetime_ && uint32_t(now - approvalStarted_) >= approvalLifetime_)
    reply_.outcome = SignInOutcome::Expired;
  bool adopted = false;
  switch (reply_.outcome) {
    case SignInOutcome::Ready: {
      AccountView candidate = view_.account;
      if (completed != Work::Begin && adapter_.adopt(account.ticket, candidate) && candidate.signedIn &&
          candidate.ticket.owner && candidate.ticket.epoch > account.ticket.epoch &&
          candidate.service == account.service && candidate.selectedService == account.selectedService) {
        view_.account = candidate;
        adopted = true;
        approvalLifetime_ = 0;
        scene(AccountScene::In);
      } else
        scene(AccountScene::Failed);
      adapter_.discard();
      break;
    }
    case SignInOutcome::Pending:
      if (completed == Work::Begin && publicLink(reply_.publicLink) && reply_.lifetimeMs &&
          reply_.lifetimeMs <= 30 * 60 * 1000) {
        approvalStarted_ = now;
        approvalLifetime_ = reply_.lifetimeMs;
        scene(AccountScene::Phone);
        view_.link = reply_.publicLink;
      } else if (completed == Work::Check && approvalLifetime_)
        scene(AccountScene::Wait);
      else {
        scene(AccountScene::Failed);
        adapter_.discard();
      }
      break;
    case SignInOutcome::Expired:
      if (completed == Work::Session) {
        AccountView expired = view_.account;
        if (!adapter_.expire(account.ticket, expired)) {
          scene(AccountScene::Failed);
          adapter_.discard();
          break;
        }
        view_.account = expired;
        adopted = true;
      }
      scene(AccountScene::Expired);
      adapter_.discard();
      break;
    case SignInOutcome::TwoStep:
      scene(AccountScene::TwoStep);
      adapter_.discard();
      break;
    case SignInOutcome::TooOld:
      scene(AccountScene::Old);
      adapter_.discard();
      break;
    case SignInOutcome::Unsupported:
      scene(AccountScene::Limited);
      adapter_.discard();
      break;
    default:
      scene(AccountScene::Failed);
      adapter_.discard();
      break;
  }
  if (view_.scene != AccountScene::Phone && view_.scene != AccountScene::Wait) approvalLifetime_ = 0;
  reply_ = {};
  return adopted;
}
}  // namespace booksync
