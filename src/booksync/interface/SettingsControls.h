// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
namespace booksync {
enum class SettingsControlEntry : uint8_t { Hub, Calibration, LightSchedule, LightStart, LightEnd };
enum class SettingsGroup : uint8_t { Display, Calibration, Lines, Shortcuts, LightSchedule };
// Retained engine values, not mockup defaults. No paths, credentials or hardware handles.
struct SettingsValues {
  std::array<uint8_t, 4> edges{};
  std::array<uint8_t, 2> corners{};
  std::array<uint8_t, 4> defaultEdges{};
  std::array<uint8_t, 2> defaultCorners{};
  uint16_t lightStart = 0xffff, lightEnd = 0xffff;
  uint8_t refresh = 0, lines = 0, backAction = 0, menuAction = 0;
  bool sunlight = false, schedule = false, restoreLight = false;
  bool sunlightSupported = false, lightSupported = false, clockKnown = false;
};
enum class SettingsWrite : uint8_t { None, Pending, Saved, Failed, Stale, Invalid, ClockRequired };
struct SettingsControlView {
  uint64_t epoch = 0, revision = 0;
  SettingsValues saved{};
  SettingsWrite write = SettingsWrite::None;
};
struct SettingsControlRequest {
  uint64_t epoch = 0, revision = 0;
  SettingsGroup group = SettingsGroup::Display;
  SettingsValues draft{};
};
static_assert(sizeof(SettingsControlView) <= 48);
}  // namespace booksync
