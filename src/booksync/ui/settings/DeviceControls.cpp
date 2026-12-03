// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/settings/DeviceControls.h"
namespace booksync {
void ControlPanel::enterControlsPanel(SettingsControlEntry entry) {
  memo_ = library_.settingsControlView();
  draft_ = memo_.saved;
  entry_ = entry;
  live_ = true;
  scene_ = ControlScene::Hub;
  calibrationReturn_ = ControlScene::Display;
  if (entry == SettingsControlEntry::Calibration)
    scene_ = ControlScene::Calibration;
  else if (entry != SettingsControlEntry::Hub) {
    scene_ = ControlScene::LightSchedule;
    if (draft_.lightSupported && (entry == SettingsControlEntry::LightStart || entry == SettingsControlEntry::LightEnd))
      activateControlPanel(entry == SettingsControlEntry::LightStart ? 1 : 2);
  }
}
void ControlPanel::openCalibration() {
  draft_ = memo_.saved;
  calibrationReturn_ = ControlScene::Hub;
  scene_ = ControlScene::Calibration;
}

bool ControlPanel::pollControlsPanel() {
  if (!live_) return false;
  const auto v = library_.settingsControlView();
  if (v.epoch != memo_.epoch) {
    retireControlsPanel();
    return true;
  }
  if (v.write == memo_.write && v.revision == memo_.revision) return false;
  memo_ = v;
  draft_.clockKnown = v.saved.clockKnown;
  draft_.lightSupported = v.saved.lightSupported;
  draft_.sunlightSupported = v.saved.sunlightSupported;
  if (v.write == SettingsWrite::Saved) {
    draft_ = v.saved;
    scene_ = pendingReturn_;
    if (entry_ != SettingsControlEntry::Hub && (scene_ == ControlScene::Hub || scene_ == ControlScene::Display))
      retireControlsPanel();
  } else if (v.write == SettingsWrite::ClockRequired)
    scene_ = ControlScene::LightClock;
  else if (v.write == SettingsWrite::Failed || v.write == SettingsWrite::Stale || v.write == SettingsWrite::Invalid)
    scene_ = scene_ == ControlScene::Calibration ? ControlScene::CalibrationFailed : ControlScene::SaveFailed;
  return true;
}
void ControlPanel::saveControlDraft(SettingsGroup group, ControlScene destination) {
  if (memo_.write == SettingsWrite::Pending) return;
  pendingReturn_ = destination;
  library_.saveSettingsControl({memo_.epoch, memo_.revision, group, draft_});
  pollControlsPanel();
}
void ControlPanel::open(ControlScene scene) { scene_ = scene; }
void ControlPanel::back() {
  if ((entry_ == SettingsControlEntry::Calibration && scene_ == ControlScene::Calibration) ||
      (entry_ != SettingsControlEntry::Hub && scene_ == ControlScene::LightSchedule) ||
      ((entry_ == SettingsControlEntry::LightStart || entry_ == SettingsControlEntry::LightEnd) &&
       scene_ == ControlScene::LightTime)) {
    draft_ = memo_.saved;
    retireControlsPanel();
    return;
  }
  switch (scene_) {
    case ControlScene::Hub:
      retireControlsPanel();
      break;
    case ControlScene::CalibrationEdit:
    case ControlScene::CalibrationCorners:
      draft_ = childBefore_;
      scene_ = ControlScene::Calibration;
      break;
    case ControlScene::CalibrationReset:
    case ControlScene::CalibrationFailed:
      scene_ = ControlScene::Calibration;
      break;
    case ControlScene::Calibration:
      draft_ = memo_.saved;
      scene_ = calibrationReturn_;
      break;
    case ControlScene::ShortcutChoice:
      draft_ = memo_.saved;
      scene_ = ControlScene::Shortcuts;
      break;
    case ControlScene::LightTime:
      draft_ = childBefore_;
      scene_ = ControlScene::LightSchedule;
      break;
    default:
      draft_ = memo_.saved;
      scene_ = ControlScene::Hub;
      break;
  }
  if (entry_ != SettingsControlEntry::Hub && scene_ == ControlScene::Hub) retireControlsPanel();
}
void ControlPanel::activateControlPanel(uint8_t index) {
  if (!live_ || memo_.write == SettingsWrite::Pending) return;
  switch (scene_) {
    case ControlScene::Hub:
      draft_ = memo_.saved;
      if (index == 0)
        scene_ = ControlScene::Display;
      else if (index == 1)
        scene_ = ControlScene::Lines;
      else if (index == 2)
        scene_ = ControlScene::Shortcuts;
      else if (index == 3)
        scene_ = ControlScene::LightSchedule;
      break;
    case ControlScene::Display:
      if (index == 0) {
        calibrationReturn_ = ControlScene::Display;
        scene_ = ControlScene::Calibration;
      } else if (index == 1 && draft_.sunlightSupported) {
        draft_.sunlight = !draft_.sunlight;
        saveControlDraft(SettingsGroup::Display, scene_);
      } else if (index == (draft_.sunlightSupported ? 2 : 1)) {
        draft_.refresh = (draft_.refresh + 1) % 6;
        saveControlDraft(SettingsGroup::Display, scene_);
      } else
        back();
      break;
    case ControlScene::Calibration:
      if (index < 4) {
        childBefore_ = draft_;
        field_ = index;
        scene_ = ControlScene::CalibrationEdit;
      } else if (index == 4) {
        childBefore_ = draft_;
        field_ = 0;
        scene_ = ControlScene::CalibrationCorners;
      } else if (index == 5)
        scene_ = ControlScene::CalibrationReset;
      else if (index == 6)
        saveControlDraft(SettingsGroup::Calibration, calibrationReturn_);
      else
        back();
      break;
    case ControlScene::CalibrationEdit:
      if (index == 1 || index == 2)
        adjust(index == 2 ? 1 : -1);
      else if (index == 3)
        scene_ = ControlScene::Calibration;
      else if (index == 4)
        back();
      break;
    case ControlScene::CalibrationCorners:
      if (index < 2)
        field_ = index;
      else if (index < 4)
        adjust(index == 3 ? 1 : -1);
      else if (index == 4)
        scene_ = ControlScene::Calibration;
      else
        back();
      break;
    case ControlScene::CalibrationReset:
      if (index == 1) {
        draft_.edges = draft_.defaultEdges;
        draft_.corners = draft_.defaultCorners;
      }
      back();
      break;
    case ControlScene::CalibrationFailed:
      if (index == 0) {
        scene_ = ControlScene::Calibration;
        saveControlDraft(SettingsGroup::Calibration, calibrationReturn_);
      } else {
        draft_ = memo_.saved;
        if (entry_ == SettingsControlEntry::Calibration)
          retireControlsPanel();
        else
          scene_ = calibrationReturn_;
      }
      break;
    case ControlScene::Lines:
      if (index < 4)
        draft_.lines = index;
      else if (index == 4)
        saveControlDraft(SettingsGroup::Lines, ControlScene::Hub);
      else
        back();
      break;
    case ControlScene::Shortcuts:
      if (index == 0 || index == 3)
        scene_ = ControlScene::ShortcutChoice;
      else if (index == 4)
        back();
      break;
    case ControlScene::ShortcutChoice:
      if (index < 3) {
        static constexpr uint8_t ids[] = {26, 30, 0};
        draft_.backAction = ids[index];
      } else if (index == 3)
        saveControlDraft(SettingsGroup::Shortcuts, ControlScene::Shortcuts);
      else
        back();
      break;
    case ControlScene::LightSchedule:
      if (!draft_.lightSupported) {
        back();
        break;
      }
      if (index == 0) {
        if (!draft_.schedule && !draft_.clockKnown)
          scene_ = ControlScene::LightClock;
        else
          draft_.schedule = !draft_.schedule;
      } else if (index < 3) {
        childBefore_ = draft_;
        field_ = index - 1;
        scene_ = ControlScene::LightTime;
      } else if (index == 3)
        draft_.restoreLight = !draft_.restoreLight;
      else if (index == 4)
        saveControlDraft(SettingsGroup::LightSchedule, ControlScene::Hub);
      else
        back();
      break;
    case ControlScene::LightClock:
      if (index == 1) {
        draft_.schedule = false;
        saveControlDraft(SettingsGroup::LightSchedule, ControlScene::Hub);
      }
      break;
    case ControlScene::LightTime:
      if (index < 2)
        adjust(index == 0 ? 60 : 1);
      else if (index == 2) {
        if (entry_ == SettingsControlEntry::LightStart || entry_ == SettingsControlEntry::LightEnd)
          saveControlDraft(SettingsGroup::LightSchedule, ControlScene::Hub);
        else
          scene_ = ControlScene::LightSchedule;
      } else
        back();
      break;
    case ControlScene::SaveFailed:
      back();
      break;
  }
}
void ControlPanel::adjust(int delta) {
  if (scene_ == ControlScene::CalibrationEdit || scene_ == ControlScene::CalibrationCorners) {
    auto& v = scene_ == ControlScene::CalibrationEdit ? draft_.edges[field_] : draft_.corners[field_];
    const int next = int(v) + delta, limit = scene_ == ControlScene::CalibrationEdit ? 32 : 96;
    v = uint8_t(next < 0 ? 0 : next > limit ? limit : next);
  } else if (scene_ == ControlScene::LightTime) {
    auto& minute = field_ ? draft_.lightEnd : draft_.lightStart;
    const int before = minute == 0xffff ? 0 : minute;
    minute = uint16_t((before + delta + 1440) % 1440);
  }
}
}  // namespace booksync
