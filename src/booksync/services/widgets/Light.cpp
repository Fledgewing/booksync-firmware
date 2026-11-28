// SPDX-License-Identifier: GPL-3.0-or-later
#include "Light.h"
namespace booksync {
void projectLightWidget(DeviceSnapshot device, DeviceResult result, TimeProjection options, LightWidget& out) {
  out = {};
  // A proved Classic hardware absence wins even when the source is off.
  if (device.revision && !device.light.supported) {
    out.status = {sizeof(out), options.ageDays, TimeCardState::Unsupported, options.stale};
    out.hardwareAbsent = true;
    return;
  }
  if (!startTimeCard(options, out.status, sizeof(out))) return;
  if (!device.revision) {
    out.status.state = TimeCardState::NotSaved;
    return;
  }
  if (!device.light.known) {
    out.status.state = TimeCardState::Empty;
    return;
  }
  if (device.light.level > 100) {
    out.status.state = TimeCardState::Unavailable;
    return;
  }
  out.revision = device.revision;
  out.level = device.light.on ? device.light.level : 0;
  out.targets = {uint8_t(out.level > 5 ? out.level - 5 : 0), uint8_t(out.level < 95 ? out.level + 5 : 100)};
  out.enabled = uint8_t((out.level ? 1 : 0) | (out.level < 100 ? 2 : 0));
  if (!out.level) out.status.state = TimeCardState::Off;
  if (result.outcome == DeviceOutcome::Failed && result.command.revision == device.revision &&
      (result.command.action == DeviceAction::LightLevel || result.command.action == DeviceAction::LightOn)) {
    out.status.state = TimeCardState::Unavailable;
    out.enabled = 0;
  }
}
}  // namespace booksync
