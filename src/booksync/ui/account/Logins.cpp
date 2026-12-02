// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/account/Logins.h"
namespace booksync {
namespace {
uint64_t nextRequest = 0;  // Main-loop-only, never reused by a reopened form.
bool loginTicketsMatch(DeliveryTicket a, DeliveryTicket b) { return a.owner == b.owner && a.epoch == b.epoch; }
void wipe(void* data, uint16_t bytes) {
  auto* p = static_cast<volatile unsigned char*>(data);
  while (bytes--) *p++ = 0;
}
}  // namespace
Logins::~Logins() { clearLoginFields(); }
void Logins::clearLoginFields() {
  wipe(&entry_, sizeof(entry_));
  wipe(&command_, sizeof(command_));
  derived_ = false;
  field_ = 0;
}
void Logins::enterLogins() {
  clearLoginFields();
  view_ = library_.accountView();
  live_ = true;
  page_ = LoginPage::Overview;
  error_ = LoginError::None;
  focus_ = summaryFocus_ = 2;
  pending_ = 0;
  signIn_ = false;
}
void Logins::retireLogins() {
  if (live_ && pending_) library_.loginCommand({view_.ticket, pending_, service_, LoginAction::Retire}, entry_);
  live_ = false;
  pending_ = 0;
  signIn_ = false;
  clearLoginFields();
}
void Logins::returnLoginSummary() {
  clearLoginFields();
  page_ = LoginPage::Overview;
  focus_ = summaryFocus_;
  error_ = LoginError::None;
  pending_ = 0;
}
bool Logins::pollLogins() {
  if (!live_) return false;  // Closed forms do not even read the Library.
  const auto current = library_.accountView();
  if (pending_) {
    const auto completionValue = library_.loginResult();
    if (completionValue.id == pending_ && loginTicketsMatch(completionValue.origin, view_.ticket) &&
        !completionValue.pending && loginTicketsMatch(current.ticket, completionValue.adopted)) {
      pending_ = 0;
      wipe(entry_.password.data(), entry_.password.size());
      if (completionValue.error == LoginError::None) {
        view_ = current;
        returnLoginSummary();
      } else {
        error_ = completionValue.error;
        page_ = returnPage_;
        focus_ = 0;
      }
      return true;
    }
  }
  if (!loginTicketsMatch(current.ticket, view_.ticket)) {
    // Even A -> B -> A retires the old form. Never dispatch under a new epoch.
    retireLogins();
    return true;
  }
  return false;
}
bool Logins::signedInResult(DeliveryTicket originTicket, DeliveryTicket adopted) {
  if (!live_ || !loginTicketsMatch(originTicket, view_.ticket)) return false;
  const auto current = library_.accountView();
  if (!loginTicketsMatch(current.ticket, adopted) || adopted.epoch <= originTicket.epoch || !current.signedIn)
    return false;
  view_ = current;
  clearLoginFields();
  page_ = LoginPage::Origins;
  focus_ = 0;
  return true;
}
uint8_t Logins::controls() const {
  switch (page_) {
    case LoginPage::Overview:
      return view_.signedIn ? 5 : 4;
    case LoginPage::Editing:
      return managementStart() + canReplace() + canRemove();
    case LoginPage::Entering:
      return managementStart();
    case LoginPage::ConfirmRemoval:
    case LoginPage::ConfirmSignOut:
      return 2;
    default:
      return 1;
  }
}
void Logins::stepLogins(int direction) {
  if (!live_) return;
  const int next = focus_ + direction;
  if (next >= 0 && next < controls()) focus_ = next;
}
void Logins::chooseLoginControl(uint8_t index) {
  if (!live_ || index >= controls()) return;
  focus_ = index;
  activateLoginControl();
}
void Logins::backLogins() {
  if (!live_) return;
  if (page_ == LoginPage::Overview)
    retireLogins();
  else if (page_ == LoginPage::ConfirmRemoval) {
    page_ = returnPage_;
    focus_ = 0;
  } else {
    if (pending_) library_.loginCommand({view_.ticket, pending_, service_, LoginAction::Retire}, entry_);
    returnLoginSummary();
  }
}
void Logins::sendLoginCommand(LoginAction action) {
  if (nextRequest == UINT64_MAX) {
    wipe(entry_.password.data(), entry_.password.size());
    error_ = LoginError::Failed;
    page_ = LoginPage::Editing;
    focus_ = 0;
    return;
  }
  returnPage_ = page_ == LoginPage::Entering ? LoginPage::Editing : page_;
  pending_ = ++nextRequest;
  command_ = entry_;
  const auto commandAcceptance = library_.loginCommand({view_.ticket, pending_, service_, action, derived_}, command_);
  // The write-only copy is erased on every return, including refusing Libraries.
  wipe(&command_, sizeof(command_));
  wipe(entry_.password.data(), entry_.password.size());
  error_ = LoginError::None;
  if (commandAcceptance != CommandStatus::Accepted) {
    pending_ = 0;
    error_ = commandAcceptance == CommandStatus::Unsupported ? LoginError::Unsupported : LoginError::Unavailable;
    page_ = returnPage_;
    focus_ = 0;
  } else {
    page_ = LoginPage::Submitting;
    focus_ = 0;
    pollLogins();
  }
}
void Logins::activateLoginControl() {
  if (!live_) return;
  pollLogins();
  if (!live_) return;
  switch (page_) {
    case LoginPage::Overview:
      summaryFocus_ = focus_;
      if (focus_ < 2) {
        service_ = focus_ == 0 ? LoginService::Sync : LoginService::Opds;
        clearLoginFields();
        page_ = LoginPage::Editing;
        error_ = (service_ == LoginService::Sync ? view_.syncSupported : view_.catalogSupported)
                     ? LoginError::None
                     : LoginError::Unsupported;
        focus_ = 0;
      } else if (focus_ == 2)
        signIn_ = true;
      else if (view_.signedIn && focus_ == 3) {
        page_ = LoginPage::ConfirmSignOut;
        focus_ = 0;
      } else
        retireLogins();
      break;
    case LoginPage::Editing:
    case LoginPage::Entering:
      if (focus_ == 0)
        backLogins();
      else if (focus_ == 1)
        sendLoginCommand(LoginAction::Save);
      else if (focus_ < 5) {
        field_ = focus_ - 2;
        page_ = LoginPage::Entering;
      } else if (service_ == LoginService::Sync && focus_ == 5)
        derived_ = !derived_;
      else if (canReplace() && focus_ == managementStart())
        sendLoginCommand(LoginAction::Replace);
      else if (canRemove()) {
        page_ = LoginPage::ConfirmRemoval;
        focus_ = 0;
      }
      break;
    case LoginPage::ConfirmRemoval:
      if (focus_ == 0)
        backLogins();
      else
        sendLoginCommand(LoginAction::Remove);
      break;
    case LoginPage::ConfirmSignOut:
      if (focus_ == 0)
        returnLoginSummary();
      else
        sendLoginCommand(LoginAction::SignOut);
      break;
    case LoginPage::Origins:
      returnLoginSummary();
      break;
    case LoginPage::Submitting:
      backLogins();
      break;
  }
}
bool Logins::appendLoginByte(char byte) {
  if (!live_ || page_ != LoginPage::Entering || byte < 32 || byte > 126) return false;
  char* p = field_ == 0 ? entry_.server.data() : field_ == 1 ? entry_.user.data() : entry_.password.data();
  const uint16_t cap = field_ == 0 ? entry_.server.size() : field_ == 1 ? entry_.user.size() : entry_.password.size();
  uint16_t n = 0;
  while (n < cap && p[n]) ++n;
  if (n + 1 >= cap) return false;
  p[n] = byte;
  p[n + 1] = 0;
  return true;
}
void Logins::eraseLoginByte() {
  if (!live_ || page_ != LoginPage::Entering) return;
  char* p = field_ == 0 ? entry_.server.data() : field_ == 1 ? entry_.user.data() : entry_.password.data();
  uint16_t n = 0;
  while (p[n]) ++n;
  if (n) p[n - 1] = 0;
}
void Logins::nextLoginField() {
  if (live_ && page_ == LoginPage::Entering) {
    field_ = (field_ + 1) % 3;
    focus_ = field_ + 2;
  }
}
}  // namespace booksync
