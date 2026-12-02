// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Logins.h"
#include "booksync/services/Account.h"
namespace booksync {
// Serialized local authority. No transport, task, credential workspace or retry.
// Independent live validation/replacement requires a staged ServerAdapter port;
// until that exists these commands explicitly refuse, never import unchecked input.
class LoginCommands final {
 public:
  explicit LoginCommands(Account& account) : account_(account) {}
  CommandStatus command(LoginRequest, AccountEntry&);
  LoginResult result() const { return result_; }
  void project(AccountView&) const;

 private:
  Account& account_;
  LoginResult result_{};
};
}  // namespace booksync
