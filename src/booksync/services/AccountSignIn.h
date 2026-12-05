// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>

#include "booksync/interface/AccountForm.h"
#include "booksync/services/AuthAdapter.h"

namespace booksync {
// Adapter-private candidates and approval credentials never enter this result.
enum class SignInOutcome : uint8_t { Ready, Pending, Expired, Failed, TwoStep, TooOld, Unsupported };
struct SignInReply {
  SignInOutcome outcome = SignInOutcome::Failed;
  std::array<char, 256> publicLink{};
  uint32_t lifetimeMs = 0;
  SignInReason failure = SignInReason::BadReply;
  uint16_t httpStatus = 0;
};
struct SignInCapabilities {
  bool manual = false, phone = false;
};
// Serialized plugin/server boundary. Network operations stage candidates only.
// Transports must use bounded timeouts and check SignInPermit between I/O.
// adopt/expire checkpoint only the existing local credential store after join;
// no network is allowed in adoption, expiry or discard.
// adopt must check the expected account ticket, advance its epoch, preserve
// independent connectors and update the real account authority atomically.
// A false return leaves the previous account untouched. discard erases both
// candidate tokens and private approval sessions, never the current login.
struct SignInPermit {
  bool (*allowed)(void*) = nullptr;
  void* context = nullptr;
  bool permitted() const { return !allowed || allowed(context); }
};
class AccountSignInAdapter {
 public:
  virtual ~AccountSignInAdapter() = default;
  virtual SignInCapabilities signInCapabilities() const = 0;
  virtual bool hasSession() const { return false; }
  virtual void checkSession(SignInReply& out, SignInPermit) { out.outcome = SignInOutcome::Unsupported; }
  virtual bool expire(DeliveryTicket, AccountView&) { return false; }
  virtual void beginApproval(SignInReply&, SignInPermit) = 0;
  virtual void checkApproval(SignInReply&, SignInPermit) = 0;
  virtual void manualSignIn(const CredentialCapture&, SignInReply&, SignInPermit) = 0;
  virtual bool adopt(DeliveryTicket expected, AccountView& adopted) = 0;
  virtual void discard() = 0;
};
// Main-loop controller plus one immutable worker mailbox. The owner calls
// takeWork(), starts its existing admitted serial worker, then run() there.
// settle() is called only after join. Never destroy/unbind while busy().
// No allocation, task, storage, transport, timer polling or UI in this service.
class AccountSignIn final {
 public:
  explicit AccountSignIn(AccountSignInAdapter& adapter) : adapter_(adapter) {}
  ~AccountSignIn();
  AccountSignIn(const AccountSignIn&) = delete;
  AccountSignIn& operator=(const AccountSignIn&) = delete;
  CommandStatus action(AccountFormRequest, const AccountView&, uint32_t now);
  CommandStatus submit(AccountFormRequest, AccountEntry&, const AccountView&, uint32_t now);
  void read(AccountFormView& out) const { out = view_; }
  bool takeWork();
  void run(bool (*networkPermitted)() = nullptr);
  // True when the real account authority was adopted or expired; caller publishes
  // signInView().account to Library under its normal main-loop RenderLock contract.
  bool settle(const AccountView& current, uint32_t now);
  void launchFailed(const AccountView& current, uint32_t now);
  void observe(const AccountView&, uint32_t now);
  bool busy() const { return queued_ || running_; }
  const AccountFormView& signInView() const { return view_; }

 private:
  enum class Work : uint8_t { None, Manual, Session };
  AccountSignInAdapter& adapter_;
  AccountFormView view_{};
  CredentialCapture credential_;
  SignInReply reply_{};
  uint64_t nextForm_ = 0;
  Work work_ = Work::None;
  bool queued_ = false, running_ = false, retired_ = true;
  std::atomic<bool> revoked_{true};
  bool (*networkPermitted_)() = nullptr;
  static bool signInPermitted(void*);
  bool current(const AccountView&) const;
  bool requestMatches(AccountFormRequest, const AccountView&) const;
  void scene(AccountScene);
  void retire();
  CommandStatus queue(Work);
};
static_assert(sizeof(AccountSignIn) <= 2560);
}  // namespace booksync
