// SPDX-License-Identifier: GPL-3.0-or-later
#include "QuickControls.h"
namespace booksync {
void projectQuickControls(DeviceSnapshot device, DeviceResult result, AccountView account, TimeProjection options,
                          QuickControlsWidget& out) {
  out = {};
  if (!startTimeCard(options, out.status, sizeof(out))) return;
  if (!device.revision) {
    out.status.state = TimeCardState::NotSaved;
    return;
  }
  if (!device.controls.known) {
    out.status.state = TimeCardState::Empty;
    return;
  }
  if (device.controls.orientation > 3) {
    out.status.state = TimeCardState::Unavailable;
    return;
  }
  out.revision = device.revision;
  out.wifi = device.controls.wifi;
  out.night = device.controls.night;
  out.orientation = device.controls.orientation;
  out.targets = {uint8_t(!out.wifi), uint8_t(!out.night), uint8_t((out.orientation + 1) % 4)};
  out.syncScope = account.ticket;
  out.syncReady = account.available && account.signedIn && account.syncSupported && account.syncReady &&
                  account.ticket.owner && account.ticket.epoch;
  out.enabled = uint8_t((device.controls.networkBusy ? 0 : 1) | 6 | (out.syncReady ? 8 : 0));
  if (result.outcome == DeviceOutcome::Failed && result.command.revision == device.revision &&
      (result.command.action == DeviceAction::Wifi || result.command.action == DeviceAction::Night ||
       result.command.action == DeviceAction::Orientation)) {
    out.status.state = TimeCardState::Unavailable;
    out.enabled = 0;
  }
}
}  // namespace booksync
