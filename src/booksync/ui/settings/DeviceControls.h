// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Library.h"
namespace booksync {
enum class ControlScene : uint8_t {
  Hub,
  Display,
  Calibration,
  CalibrationEdit,
  CalibrationCorners,
  CalibrationReset,
  CalibrationFailed,
  Lines,
  Shortcuts,
  ShortcutChoice,
  LightSchedule,
  LightClock,
  LightTime,
  SaveFailed
};
// UI owns the draft; all device work goes through Library. No storage or HAL.
class ControlPanel {
 public:
  explicit ControlPanel(Library& library) : library_(library) {}
  auto enterControlsPanel(SettingsControlEntry entry = SettingsControlEntry::Hub) -> void;
  auto openCalibration() -> void;
  auto pollControlsPanel() -> bool;
  void retireControlsPanel() {
    library_.retireSettingsControl(memo_.epoch);
    live_ = false;
  }
  auto open(ControlScene) -> void;
  auto activateControlPanel(uint8_t) -> void;
  auto back() -> void;
  auto adjust(int delta) -> void;
  const SettingsValues& draft() const { return draft_; }
  const SettingsControlView& memo() const { return memo_; }
  ControlScene scene() const { return scene_; }
  uint8_t field() const { return field_; }
  bool live() const { return live_; }

 private:
  Library& library_;
  SettingsControlView memo_{};
  SettingsValues draft_{}, childBefore_{};
  ControlScene scene_ = ControlScene::Hub, pendingReturn_ = ControlScene::Hub;
  SettingsControlEntry entry_ = SettingsControlEntry::Hub;
  ControlScene calibrationReturn_ = ControlScene::Display;
  uint8_t field_ = 0;
  bool live_ = true;
  auto saveControlDraft(SettingsGroup, ControlScene) -> void;
};
static_assert(sizeof(ControlPanel) <= 160);
}  // namespace booksync
