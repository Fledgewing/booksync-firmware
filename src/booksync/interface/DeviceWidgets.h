// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>

#include "booksync/interface/Delivery.h"
#include "booksync/interface/Device.h"
#include "booksync/interface/TimeWidgets.h"
namespace booksync {
enum class DeviceWidget : uint8_t { QuickControls, Light };
struct QuickControlsWidget {
  TimeCardStatus status{sizeof(QuickControlsWidget)};
  uint64_t revision = 0;
  DeliveryTicket syncScope{};
  std::array<uint8_t, 3> targets{};
  uint8_t enabled = 0, orientation = 0;
  bool wifi = false, night = false, syncReady = false;
};
struct LightWidget {
  TimeCardStatus status{sizeof(LightWidget)};
  uint64_t revision = 0;
  std::array<uint8_t, 2> targets{};
  uint8_t level = 0, enabled = 0;
  bool hardwareAbsent = false;
};
struct DeviceWidgetBatch {
  QuickControlsWidget controls{};
  LightWidget light{};
  uint8_t requested = 0;
};
constexpr uint8_t deviceWidgetBit(DeviceWidget widget) {
  return static_cast<unsigned>(widget) < 2 ? 1u << static_cast<unsigned>(widget) : 0;
}
static_assert(sizeof(DeviceWidgetBatch) <= 128);
}  // namespace booksync
