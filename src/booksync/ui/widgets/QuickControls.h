// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/DeviceWidgets.h"
#include "booksync/ui/WidgetHost.h"
namespace booksync::widgets {
struct ControlsDrawing {
  WidgetCell title{}, message{}, retryTarget{}, stale{};
  std::array<WidgetCell, 4> actions{};
};
struct QuickControls {
  static constexpr uint8_t symbolIndex(uint8_t controlIndex) { return controlIndex == 0 ? 2 : controlIndex; }
  static TimeCardState controlsState(const QuickControlsWidget&);
  static auto layoutControls(const QuickControlsWidget&, WidgetBox, ControlsDrawing&) -> bool;
};
static_assert(sizeof(ControlsDrawing) <= 256);
}  // namespace booksync::widgets
