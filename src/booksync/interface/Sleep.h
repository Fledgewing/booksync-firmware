// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
namespace booksync {
// Immutable sleep-pass identity. No artwork or network handles cross Library.
// The pass is volatile: wake, cancelled sleep and reboot retire it.
struct SleepView {
  uint64_t generation = 0;
  bool captured = false;
};
// Cached presentation values, independent of the recommendation provider. No
// control, input focus, live clock or live battery is part of a sleep scene.
// These values do not add settings: optional extras remain off until a producer
// can supply the approved persisted preferences through Library.
enum class SleepExtraStyle : uint8_t { None, Bar, Top, Bottom, Left, Right };
struct SleepExtras {
  // 60 Unicode scalar values at up to four UTF-8 bytes each plus terminator.
  std::array<char, 241> text{};
  SleepExtraStyle style = SleepExtraStyle::None;
  uint8_t batteryPercent = 0;
  bool batteryKnown = false;
};
static_assert(sizeof(SleepExtras) <= 244);
struct SleepExtraLayout {
  int bandHeight = 0;
  bool vertical = false, batteryTop = false, batteryRight = false;
};
// Pure value preparation, implemented by the isolated UI target. A by-value
// 244-byte UTF-8 payload avoids handles/references across this public seam.
auto sleepExtraLayout(SleepExtraStyle style, int height, bool twoLines) -> SleepExtraLayout;
auto boundedSleepExtras(SleepExtras extras) -> SleepExtras;
}  // namespace booksync
