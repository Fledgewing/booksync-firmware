// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace booksync {
enum class UpdateScreen : uint8_t {
  Unavailable,
  Ready,
  Download,
  Check,
  Space,
  Network,
  Deferred,
  Confirm,
  Install,
  Restart,
  Signature,
  Root,
  Board,
  Layout,
  Interrupted,
  Rollback,
  NoRollback,
  Success,
  RollbackProgress
};
enum class UpdateAction : uint8_t {
  Check,
  Download,
  Retry,
  Later,
  Install,
  Confirm,
  Return,
  ConfirmReturn,
  Restart,
  Back
};
struct UpdateView {
  UpdateScreen screen = UpdateScreen::Unavailable;
  uint64_t revision = 0;
  uint8_t percent = 0;
  bool canLeave = true;
  bool canCheck = true;
  char installed[48]{};
  char available[48]{};
};
struct UpdateRequest {
  UpdateAction action;
  uint64_t revision;  // Reject actions from a retired view or stale confirmation.
};
}  // namespace booksync
