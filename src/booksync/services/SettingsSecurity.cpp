// SPDX-License-Identifier: GPL-3.0-or-later
#include "SettingsSecurity.h"

#include <Logging.h>
namespace booksync {
void SettingsSecurity::wipeSecurityCode() {
  // Volatile writes keep erasure observable even after the last use of a code.
  for (auto* code : {&entered_, &first_}) {
    volatile uint8_t* p = code->data();
    for (unsigned i = 0; i < code->size(); ++i) p[i] = 0;
  }
  view_.entered = 0;
}
bool SettingsSecurity::enterSecurity(bool configured, bool readable, bool gate, bool authorized) {
  wipeSecurityCode();
  view_ = {};
  pending_ = SecurityAction::Back;
  gate_ = gate;
  readable_ = readable;
  if (sequence_ == UINT64_MAX) return false;
  view_.epoch = ++sequence_;
  view_.revision = 1;
  view_.configured = configured;
  view_.authorized = readable && (!configured || authorized);
  view_.open = true;
  view_.scene = !readable                           ? SecurityScene::Unavailable
                : gate && configured && !authorized ? SecurityScene::Unlock
                                                    : SecurityScene::Settings;
  return true;
}
void SettingsSecurity::retireSecurity(uint64_t epoch) {
  if (epoch != view_.epoch) return;
  wipeSecurityCode();
  view_ = {};
  pending_ = SecurityAction::Back;
}
CommandStatus SettingsSecurity::submitSecurity(SecurityRequest r) {
  if (!view_.open || !r.epoch || r.epoch != view_.epoch || r.revision != view_.revision || view_.pending)
    return CommandStatus::Unavailable;
  const auto scene = view_.scene;
  const bool entry = scene == SecurityScene::Choose || scene == SecurityScene::Repeat || scene == SecurityScene::Unlock;
  switch (r.action) {
    case SecurityAction::Digit:
      if (!entry || r.digit > 9 || view_.entered >= 4) return CommandStatus::Unavailable;
      entered_[view_.entered++] = r.digit;
      break;
    case SecurityAction::Erase:
      if (!entry || !view_.entered) return CommandStatus::Unavailable;
      entered_[--view_.entered] = 0;
      break;
    case SecurityAction::SetCode:
      if (scene != SecurityScene::Settings || !view_.authorized) return CommandStatus::Unavailable;
      wipeSecurityCode();
      view_.scene = SecurityScene::Choose;
      break;
    case SecurityAction::Unlock:
      if (!view_.configured || scene != SecurityScene::Settings) return CommandStatus::Unavailable;
      wipeSecurityCode();
      view_.scene = SecurityScene::Unlock;
      break;
    case SecurityAction::Remove:
      if (scene != SecurityScene::Settings || !view_.configured || !view_.authorized) return CommandStatus::Unavailable;
      view_.scene = SecurityScene::Remove;
      break;
    case SecurityAction::Forgot:
      if (scene != SecurityScene::Unlock && scene != SecurityScene::Wrong && scene != SecurityScene::Unavailable)
        return CommandStatus::Unavailable;
      wipeSecurityCode();
      view_.scene = SecurityScene::Forgot;
      break;
    case SecurityAction::Confirm:
      if (scene == SecurityScene::Remove && view_.authorized) {
        pending_ = SecurityAction::Remove;
        view_.pending = true;
        break;
      }
      if (!entry || view_.entered != 4) return CommandStatus::Unavailable;
      if (scene == SecurityScene::Choose) {
        first_ = entered_;
        entered_.fill(0);
        view_.entered = 0;
        view_.scene = SecurityScene::Repeat;
      } else if (scene == SecurityScene::Repeat) {
        uint8_t diff = 0;
        for (unsigned i = 0; i < 4; ++i) diff |= entered_[i] ^ first_[i];
        if (diff) {
          wipeSecurityCode();
          view_.scene = SecurityScene::Mismatch;
        } else {
          pending_ = SecurityAction::SetCode;
          view_.pending = true;
        }
      } else {
        pending_ = SecurityAction::Unlock;
        view_.pending = true;
      }
      break;
    case SecurityAction::Retry:
      if (scene == SecurityScene::Wrong) {
        wipeSecurityCode();
        view_.scene = SecurityScene::Unlock;
      } else if (scene == SecurityScene::Mismatch || scene == SecurityScene::SaveFailed) {
        wipeSecurityCode();
        view_.scene = view_.authorized ? SecurityScene::Choose : SecurityScene::Unlock;
      } else
        return CommandStatus::Unavailable;
      break;
    case SecurityAction::Back:
      wipeSecurityCode();
      if (scene == SecurityScene::Settings || (gate_ && scene == SecurityScene::Unlock))
        view_.open = false;
      else if (scene == SecurityScene::Forgot || scene == SecurityScene::Wrong)
        view_.scene = readable_ ? SecurityScene::Unlock : SecurityScene::Unavailable;
      else
        view_.scene = SecurityScene::Settings;
      break;
  }
  ++view_.revision;
  return CommandStatus::Accepted;
}
bool SettingsSecurity::workSecurity(SettingsSecurityPorts ports) {
  if (!view_.open || !view_.pending) return false;
  view_.pending = false;
  bool ok = false;
  if (pending_ == SecurityAction::Unlock) {
    ok = ports.verify && ports.verify(ports.context, entered_);
    view_.scene = ok ? SecurityScene::Settings : SecurityScene::Wrong;
    view_.authorized = ok;
    if (ok && gate_) view_.open = false;
  } else if (pending_ == SecurityAction::SetCode) {
    ok = ports.store && ports.store(ports.context, entered_);
    if (ok) {
      view_.configured = true;
      view_.authorized = true;
      view_.scene = SecurityScene::Settings;
    } else
      view_.scene = SecurityScene::SaveFailed;
  } else if (pending_ == SecurityAction::Remove) {
    ok = ports.remove && ports.remove(ports.context);
    if (ok) {
      view_.configured = false;
      view_.scene = SecurityScene::Settings;
    } else
      view_.scene = SecurityScene::SaveFailed;
  }
  if (!ok) LOG_ERR("BSC4", "Settings code operation was not completed");
  wipeSecurityCode();
  pending_ = SecurityAction::Back;
  ++view_.revision;
  return true;
}
}  // namespace booksync
