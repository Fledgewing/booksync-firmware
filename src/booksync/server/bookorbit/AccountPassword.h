// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>

#include "../../../../lib/KOReaderSync/AccountSession.h"
#include "booksync/services/Account.h"
#include "booksync/services/AccountSignIn.h"
namespace booksync::server {
struct AccountBody {
  std::string_view user{}, secret{};
  bool refresh = false;
  size_t size() const;
  size_t read(size_t offset, uint8_t*, size_t capacity) const;
};
// Worker-only, private transport. The complete framed response stays in the
// caller's bounded RAM; auth replies never use the catalog's disposable SD spool.
class AccountHttp {
 public:
  virtual ~AccountHttp() = default;
  virtual bool resourceFailure() const { return false; }
  virtual int exchange(std::string_view origin, const char* path, const AccountBody*, std::string_view bearer,
                       char* response, size_t capacity, size_t& bytes, SignInPermit) = 0;
};
AccountHttp& deviceAccountHttp();
class AccountSessionStore {
 public:
  virtual ~AccountSessionStore() = default;
  virtual const AccountSession* currentSession() const = 0;
  virtual bool checkpoint(std::unique_ptr<AccountSession>&) = 0;
};
AccountSessionStore& deviceAccountSessionStore();
class AccountPassword final : public AccountSignInAdapter {
 public:
  AccountPassword(Account& authority, AccountHttp& http, AccountSessionStore& store, uint32_t& nextOwner)
      : authority_(authority), http_(http), store_(store), nextOwner_(nextOwner) {}
  SignInCapabilities signInCapabilities() const override { return {true, false}; }
  bool hasSession() const override { return store_.currentSession() != nullptr; }
  void beginApproval(SignInReply& out, SignInPermit) override { out.outcome = SignInOutcome::Unsupported; }
  void checkApproval(SignInReply& out, SignInPermit) override { out.outcome = SignInOutcome::Unsupported; }
  void checkSession(SignInReply&, SignInPermit) override;
  void manualSignIn(const CredentialCapture&, SignInReply&, SignInPermit) override;
  bool adopt(DeliveryTicket, AccountView&) override;
  bool expire(DeliveryTicket, AccountView&) override;
  void discard() override { candidate_.reset(); }

 private:
  Account& authority_;
  AccountHttp& http_;
  AccountSessionStore& store_;
  uint32_t& nextOwner_;
  std::unique_ptr<AccountSession> candidate_;
  bool changed_ = false;
  struct Work;
  bool request(Work&, const char*, const AccountBody*, SignInPermit, SignInReply&);
  void project(AccountView&) const;
};
}  // namespace booksync::server
