// SPDX-License-Identifier: GPL-3.0-or-later
#include "SettingsControlRuntime.h"

#include <CrossInkHalFrontlight.h>
#include <GfxRenderer.h>
#include <HalScreenCalibration.h>
#include <Logging.h>

#include "Bootstrap.h"
#include "CrossPointSettings.h"
#include "activities/Activity.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/SettingsControls.h"
namespace booksync {
namespace {
SettingsControls controls;
#ifdef SIMULATOR
bool failSave = false;
#endif
SettingsValues sample(GfxRenderer& renderer) {
  SettingsValues v;
  const auto insets = renderer.getViewableInsets();
  const auto defaults = HalScreenCalibration::defaults();
  v.defaultEdges = defaults.edges;
  v.defaultCorners = defaults.cornerInsets;
  v.edges = insets.edges;
  v.corners = insets.cornerInsets;
  v.refresh = SETTINGS.refreshFrequency;
  v.sunlight = SETTINGS.fadingFix;
  v.sunlightSupported = CrossPointSettings::fadingFixSupported();
  v.lines = SETTINGS.ruledLines;
  v.backAction = SETTINGS.longPressBackAction;
  v.menuAction = SETTINGS.longPressMenuAction;
  v.lightSupported = Frontlight.present();
  v.clockKnown = homeLibrary().clockStatus().known();
  v.lightStart = SETTINGS.frontlightScheduleStart;
  v.lightEnd = SETTINGS.frontlightScheduleEnd;
  v.schedule = SETTINGS.frontlightScheduleEnabled;
  v.restoreLight = SETTINGS.frontlightRestoreOnWake;
  return v;
}
void applyFields(SettingsGroup g, const SettingsValues& v) {
  switch (g) {
    case SettingsGroup::Display:
      SETTINGS.refreshFrequency = v.refresh;
      SETTINGS.fadingFix = v.sunlight;
      break;
    case SettingsGroup::Lines:
      SETTINGS.ruledLines = v.lines;
      break;
    case SettingsGroup::Shortcuts:
      SETTINGS.longPressBackAction = v.backAction;
      break;
    case SettingsGroup::LightSchedule:
      SETTINGS.frontlightScheduleEnabled = v.schedule;
      SETTINGS.frontlightScheduleStart = v.lightStart;
      SETTINGS.frontlightScheduleEnd = v.lightEnd;
      SETTINGS.frontlightRestoreOnWake = v.restoreLight;
      break;
    case SettingsGroup::Calibration:
      break;
  }
}
bool persistSettingsControl(void* context, SettingsGroup group, const SettingsValues& v) {
#ifdef SIMULATOR
  if (failSave) {
    failSave = false;
    return false;
  }
#endif
  auto& renderer = *static_cast<GfxRenderer*>(context);
  if (group == SettingsGroup::Calibration) {
    ScreenInsets insets;
    insets.edges = v.edges;
    insets.cornerInsets = v.corners;
    if (!HalScreenCalibration::save(insets)) return false;
    renderer.setViewableInsets(insets);
    return true;
  }
  const auto before = sample(renderer);
  applyFields(group, v);
  if (SETTINGS.saveToFile()) return true;
  // Persistence must succeed before readers see the new global values.
  applyFields(group, before);
  return false;
}
}  // namespace
bool enterSettingsControls(GfxRenderer& renderer) {
  if (!controls.enterControls(sample(renderer))) {
    LOG_ERR("BSC4", "Settings view epoch exhausted");
    return false;
  }
  bindSettingsControlAccess(
      {&controls, [](void* c) { return static_cast<SettingsControls*>(c)->controlView(); },
       [](void* c, const SettingsControlRequest& r) { return static_cast<SettingsControls*>(c)->submitControls(r); },
       [](void* c, uint64_t e) { static_cast<SettingsControls*>(c)->retireControls(e); }});
  return true;
}
bool workSettingsControls(GfxRenderer& renderer) {
  return controls.workControls(sample(renderer), {&renderer, persistSettingsControl});
}
void leaveSettingsControls() {
  controls.retireControls(controls.controlView().epoch);
  bindSettingsControlAccess({});
}
#ifdef SIMULATOR
void failNextSettingsControlSave() { failSave = true; }
#endif
}  // namespace booksync
