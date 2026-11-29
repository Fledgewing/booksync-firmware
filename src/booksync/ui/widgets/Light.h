// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/DeviceWidgets.h"
#include "booksync/ui/WidgetHost.h"
namespace booksync::widgets {
struct LightDrawing {
  WidgetCell title{}, value{}, meter{}, message{}, retryTarget{}, stale{};
  std::array<WidgetCell, 2> actions{};
};
struct Light {
  static TimeCardState lightState(const LightWidget&);
  static auto layoutLight(const LightWidget&, WidgetBox, LightDrawing&) -> bool;
};
static_assert(sizeof(LightDrawing) <= 256);
}  // namespace booksync::widgets
