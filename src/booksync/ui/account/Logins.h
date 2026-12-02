// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Library.h"
namespace booksync {
enum class LoginPage : uint8_t { Overview, Editing, Entering, Submitting, ConfirmRemoval, ConfirmSignOut, Origins };
// Foreground-only controller. Bounded transient fields never enter a public snapshot.
class Logins final {
 public:
  explicit Logins(Library& library) : library_(library) {}
  ~Logins();
  auto enterLogins() -> void;
  auto retireLogins() -> void;
  auto pollLogins() -> bool;
  auto backLogins() -> void;
  auto stepLogins(int) -> void;
  auto chooseLoginControl(uint8_t) -> void;
  auto activateLoginControl() -> void;
  auto appendLoginByte(char) -> bool;
  auto eraseLoginByte() -> void;
  auto nextLoginField() -> void;
  // A child account flow must return its exact, correlated adopted ticket.
  auto signedInResult(DeliveryTicket origin, DeliveryTicket adopted) -> bool;
  bool live() const { return live_; }
  bool signInRequested() const { return signIn_; }
  void acknowledgeSignIn() { signIn_ = false; }
  LoginPage page() const { return page_; }
  LoginService service() const { return service_; }
  LoginError error() const { return error_; }
  const AccountView& view() const { return view_; }
  const AccountEntry& entry() const { return entry_; }
  uint8_t focus() const { return focus_; }
  uint8_t field() const { return field_; }
  bool derived() const { return derived_; }
  LoginOrigin origin() const { return service_ == LoginService::Sync ? view_.syncOrigin : view_.catalogOrigin; }
  bool canReplace() const { return view_.signedIn && origin() == LoginOrigin::User; }
  bool canRemove() const { return origin() != LoginOrigin::None; }
  uint8_t controls() const;
  // Form controls: Cancel, Save, fields 0..2, derived toggle (Sync), replace, remove.
  uint8_t managementStart() const { return service_ == LoginService::Sync ? 6 : 5; }

 private:
  Library& library_;
  AccountView view_{};
  AccountEntry entry_{}, command_{};
  LoginPage page_ = LoginPage::Overview, returnPage_ = LoginPage::Editing;
  LoginService service_ = LoginService::Sync;
  LoginError error_ = LoginError::None;
  uint64_t pending_ = 0;
  uint8_t focus_ = 0, summaryFocus_ = 0, field_ = 0;
  bool live_ = false, derived_ = false, signIn_ = false;
  auto clearLoginFields() -> void;
  auto returnLoginSummary() -> void;
  auto sendLoginCommand(LoginAction) -> void;
};
static_assert(sizeof(Logins) <= 3600);
}  // namespace booksync
