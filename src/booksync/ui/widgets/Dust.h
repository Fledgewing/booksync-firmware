// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Dust.h"
#include "booksync/ui/WidgetHost.h"
namespace booksync::widgets {
struct DustDrawing {
  WidgetCell cover{}, title{}, age{}, poolCaption{}, open{}, next{}, retryTarget{}, saved{};
};
static_assert(sizeof(DustDrawing) <= 224);
struct Dust {
  static TimeCardState dustState(const DustWidget&);
  static auto layoutDust(const DustWidget&, WidgetBox, DustDrawing&) -> bool;
};
}  // namespace booksync::widgets
