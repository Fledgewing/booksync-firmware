// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
namespace booksync {
enum class RecoveryScene : uint8_t {
  Summary,
  Empty,
  Options,
  ExportConfirm,
  ExportProgress,
  ExportDone,
  ExportFailed,
  BasicConfirm,
  ClearConfirm,
  FirstRun,
  News,
  BasicActive
};
enum class RecoveryAction : uint8_t { Primary, Secondary, Back };
struct RecoveryView {
  uint32_t owner = 0;
  uint32_t revision = 0;
  RecoveryScene scene = RecoveryScene::Empty;
  uint8_t reports = 0;
  bool limited = true;
  bool basic = false;
  bool live = false;
  bool writable = false;
};
struct RecoveryRequest {
  uint32_t owner = 0;
  uint32_t revision = 0;
  RecoveryAction action = RecoveryAction::Back;
};
static_assert(sizeof(RecoveryView) <= 20);
}  // namespace booksync
