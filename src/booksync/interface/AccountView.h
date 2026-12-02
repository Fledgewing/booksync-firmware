// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>

#include "booksync/interface/Commands.h"
#include "booksync/interface/Delivery.h"
namespace booksync {
enum class LoginOrigin : uint8_t { None, User, Account };
enum class LoginOutcome : uint8_t { Unknown, Kept, Created, Found, NotSet };
// Bounded public values. No address, user identity, credential or raw response.
struct AccountView {
  DeliveryTicket ticket{};
  std::array<char, 32> serviceLabel{};
  uint8_t service = 0, selectedService = 0;
  bool available = false, signedIn = false;
  bool accountSupported = false, syncSupported = false, catalogSupported = false;
  // Display availability: supported signed-in account or independent connector.
  // Workers separately check credential readiness; this grants no transport login.
  bool syncReady = false, catalogReady = false;
  LoginOrigin syncOrigin = LoginOrigin::None, catalogOrigin = LoginOrigin::None;
  LoginOutcome syncOutcome = LoginOutcome::Unknown, catalogOutcome = LoginOutcome::Unknown;
};
struct ServiceSelection {
  DeliveryTicket ticket{};
  uint8_t service = 0;  // Zero means local saved books; keys are opaque.
};
static_assert(sizeof(AccountView) <= 64);
}  // namespace booksync
