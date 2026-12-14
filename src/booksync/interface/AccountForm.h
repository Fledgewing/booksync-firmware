// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>

#include "booksync/interface/AccountView.h"
#include "booksync/interface/SignInReason.h"
namespace booksync {
enum class AccountScene : uint8_t {
  Out = 0,
  In = 1,
  Limited = 2,
  Manual = 3,
  Busy = 4,
  Expired = 7,
  Failed = 8,
  Old = 10
};
enum class AccountAction : uint8_t { Begin = 0, Manual = 3, Cancel = 4 };
struct AccountFormRequest {
  DeliveryTicket ticket{};
  uint64_t form = 0;
  AccountAction action = AccountAction::Begin;
};
struct AccountFormView {
  AccountView account{};
  DeliveryTicket origin{};
  // Form IDs never repeat; revisions increase for every visible publication.
  uint64_t form = 0, revision = 0;
  AccountScene scene = AccountScene::Out;
  SignInReason failure = SignInReason::BadReply;
  uint16_t httpStatus = 0;
};
// Transient write-only command input. Never part of a display snapshot.
// All paths, including refusal, erase every byte before returning.
struct AccountEntry {
  std::array<char, 513> server{};
  std::array<char, 101> user{};
  std::array<char, 1025> password{};
  void clear() {
    server.fill(0);
    user.fill(0);
    password.fill(0);
  }
};
static_assert(sizeof(AccountEntry) <= 1640);
static_assert(sizeof(AccountFormView) <= 368);
}  // namespace booksync
