// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Commands.h"
#include "booksync/interface/SettingsControls.h"
namespace booksync {
struct SettingsControlPorts {
  void* context = nullptr;
  bool (*save)(void*, SettingsGroup, const SettingsValues&) = nullptr;
};
// Main-loop ownership. Submission and reads never touch storage. Only work()
// writes; retirement invalidates commands from a closed screen. One fixed slot.
class SettingsControls {
 public:
  bool enter(SettingsValues);
  void retire(uint64_t epoch);
  SettingsControlView view() const { return view_; }
  CommandStatus submit(const SettingsControlRequest&);
  bool work(SettingsValues live, SettingsControlPorts);
 private:
  SettingsControlView view_{};
  SettingsControlRequest pending_{};
  uint64_t sequence_ = 0;
  bool queued_ = false;
};
static_assert(sizeof(SettingsControls) <= 112);
}  // namespace booksync
