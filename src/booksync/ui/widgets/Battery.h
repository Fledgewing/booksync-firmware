// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/BatteryWidget.h"
#include "booksync/ui/WidgetHost.h"
namespace booksync::widgets {
struct BatteryDrawing {
  WidgetCell title{}, gauge{}, percentageCell{}, estimate{}, source{}, saved{}, details{}, lastCharge{}, message{},
      retryTarget{};
  bool expanded = false;
};
struct Battery {
  static StatsCardState batteryCardState(const BatteryWidgetValue&);
  static auto batteryBoxFits(WidgetBox) -> bool;
  static WidgetCell batteryRetryCell(WidgetBox);
  static auto layoutBattery(const BatteryWidgetValue&, WidgetBox, BatteryDrawing&) -> bool;
};
}  // namespace booksync::widgets
