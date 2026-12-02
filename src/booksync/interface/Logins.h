// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/AccountForm.h"
namespace booksync {
enum class LoginService : uint8_t { Sync, Opds };
enum class LoginAction : uint8_t { Save, Remove, Replace, SignOut, Retire };
enum class LoginError : uint8_t { None, Unauthorized, Unavailable, Forbidden, Expired, Failed, Unsupported };
struct LoginRequest {
  DeliveryTicket ticket{};
  uint64_t id = 0;
  LoginService service = LoginService::Sync;
  LoginAction action = LoginAction::Save;
  bool derived = false;
};
struct LoginResult {
  DeliveryTicket origin{}, adopted{};
  uint64_t id = 0;
  LoginError error = LoginError::None;
  bool pending = false;
};
// Commands own/erase transient input; snapshots never contain stored credentials.
}  // namespace booksync
