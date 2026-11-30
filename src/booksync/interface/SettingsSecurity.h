// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
namespace booksync {
enum class SecurityScene : uint8_t {
  Settings,
  Choose,
  Repeat,
  Unlock,
  Wrong,
  Remove,
  Forgot,
  Mismatch,
  SaveFailed,
  Unavailable
};
enum class SecurityAction : uint8_t { SetCode, Unlock, Remove, Forgot, Digit, Erase, Confirm, Back, Retry };
struct SecurityRequest {
  uint64_t epoch = 0, revision = 0;
  SecurityAction action = SecurityAction::Back;
  uint8_t digit = 0;
};
struct SecurityView {
  uint64_t epoch = 0, revision = 0;
  SecurityScene scene = SecurityScene::Settings;
  uint8_t entered = 0;
  bool configured = false, authorized = false, pending = false, open = false;
};
static_assert(sizeof(SecurityView) <= 24);
}  // namespace booksync
