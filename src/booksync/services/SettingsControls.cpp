// SPDX-License-Identifier: GPL-3.0-or-later
#include "SettingsControls.h"

#include <Logging.h>
namespace booksync {
namespace {
SettingsWrite validate(SettingsGroup group, const SettingsValues& v, const SettingsValues& live) {
  switch (group) {
    case SettingsGroup::Display:
      return v.refresh <= 5 && (live.sunlightSupported || v.sunlight == live.sunlight) ? SettingsWrite::None
                                                                                       : SettingsWrite::Invalid;
    case SettingsGroup::Calibration:
      for (auto e : v.edges)
        if (e > 32) return SettingsWrite::Invalid;
      for (auto c : v.corners)
        if (c > 96) return SettingsWrite::Invalid;
      return SettingsWrite::None;
    case SettingsGroup::Lines:
      return v.lines <= 3 ? SettingsWrite::None : SettingsWrite::Invalid;
    case SettingsGroup::Shortcuts:
      // Retained long-press action identifiers; preserve every other mapping.
      return v.backAction == live.backAction || v.backAction == 0 || v.backAction == 22 || v.backAction == 26 ||
                     v.backAction == 30
                 ? SettingsWrite::None
                 : SettingsWrite::Invalid;
    case SettingsGroup::LightSchedule:
      if (!live.lightSupported) return SettingsWrite::Invalid;
      if ((v.lightStart != 0xffff && v.lightStart >= 1440) || (v.lightEnd != 0xffff && v.lightEnd >= 1440))
        return SettingsWrite::Invalid;
      if (v.schedule && !live.clockKnown) return SettingsWrite::ClockRequired;
      if (v.schedule && (v.lightStart == 0xffff || v.lightEnd == 0xffff || v.lightStart == v.lightEnd))
        return SettingsWrite::Invalid;
      return SettingsWrite::None;
  }
  return SettingsWrite::Invalid;
}
void merge(SettingsValues& dst, SettingsGroup g, const SettingsValues& v) {
  switch (g) {
    case SettingsGroup::Display:
      dst.refresh = v.refresh;
      dst.sunlight = v.sunlight;
      break;
    case SettingsGroup::Calibration:
      dst.edges = v.edges;
      dst.corners = v.corners;
      break;
    case SettingsGroup::Lines:
      dst.lines = v.lines;
      break;
    case SettingsGroup::Shortcuts:
      dst.backAction = v.backAction;
      break;
    case SettingsGroup::LightSchedule:
      dst.lightStart = v.lightStart;
      dst.lightEnd = v.lightEnd;
      dst.schedule = v.schedule;
      dst.restoreLight = v.restoreLight;
      break;
  }
}
bool sameGroup(SettingsValues a, SettingsGroup g, const SettingsValues& b) {
  // Compare named fields, never padding. Other groups can change independently.
  switch (g) {
    case SettingsGroup::Display:
      return a.refresh == b.refresh && a.sunlight == b.sunlight;
    case SettingsGroup::Calibration:
      return a.edges == b.edges && a.corners == b.corners;
    case SettingsGroup::Lines:
      return a.lines == b.lines;
    case SettingsGroup::Shortcuts:
      return a.backAction == b.backAction;
    case SettingsGroup::LightSchedule:
      return a.lightStart == b.lightStart && a.lightEnd == b.lightEnd && a.schedule == b.schedule &&
             a.restoreLight == b.restoreLight;
  }
  return false;
}
}  // namespace
bool SettingsControls::enterControls(SettingsValues value) {
  queued_ = false;
  pending_ = {};
  view_ = {};
  if (sequence_ == UINT64_MAX) return false;
  view_.epoch = ++sequence_;
  view_.revision = 1;
  view_.saved = value;
  return true;
}
void SettingsControls::retireControls(uint64_t epoch) {
  if (!epoch || epoch != view_.epoch) return;
  queued_ = false;
  pending_ = {};
  view_ = {};
}
CommandStatus SettingsControls::submitControls(const SettingsControlRequest& request) {
  if (!request.epoch || request.epoch != view_.epoch || request.revision != view_.revision || queued_)
    return CommandStatus::Unavailable;
  const auto error = validate(request.group, request.draft, view_.saved);
  if (error != SettingsWrite::None) {
    view_.write = error;
    return CommandStatus::Unavailable;
  }
  pending_ = request;
  queued_ = true;
  view_.write = SettingsWrite::Pending;
  return CommandStatus::Accepted;
}
bool SettingsControls::workControls(SettingsValues live, SettingsControlPorts ports) {
  if (!queued_) {
    if (view_.saved.clockKnown == live.clockKnown && view_.saved.lightSupported == live.lightSupported &&
        view_.saved.sunlightSupported == live.sunlightSupported)
      return false;
    view_.saved.clockKnown = live.clockKnown;
    view_.saved.lightSupported = live.lightSupported;
    view_.saved.sunlightSupported = live.sunlightSupported;
    ++view_.revision;
    return true;
  }
  queued_ = false;
  const auto group = pending_.group;
  view_.write = SettingsWrite::Stale;
  if (!sameGroup(view_.saved, group, live)) {
    view_.saved = live;
    ++view_.revision;
    return true;
  }
  const auto error = validate(group, pending_.draft, live);
  if (error != SettingsWrite::None) {
    view_.write = error;
    return true;
  }
  if (!ports.save || !ports.save(ports.context, group, pending_.draft)) {
    LOG_ERR("BSC4", "Settings control save failed (%u)", unsigned(group));
    view_.write = SettingsWrite::Failed;
    return true;
  }
  merge(live, group, pending_.draft);
  view_.saved = live;
  ++view_.revision;
  view_.write = SettingsWrite::Saved;
  pending_ = {};
  return true;
}
}  // namespace booksync
