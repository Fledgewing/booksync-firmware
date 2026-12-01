// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Word.h"
#include "booksync/ui/WidgetHost.h"
namespace booksync::widgets {
struct WordDrawing {
  WidgetCell title{}, word{}, definition{}, source{}, saved{}, lookup{}, message{}, retryTarget{};
};
struct Word {
  static StatsCardState wordCardState(const WordWidget&);
  static auto wordBoxFits(WidgetBox) -> bool;
  static WidgetCell wordLookupCell(WidgetBox, const WordWidget&);
  static WidgetCell wordRetryCell(WidgetBox);
  static auto layoutWord(const WordWidget&, WidgetBox, WordDrawing&) -> bool;
};
}  // namespace booksync::widgets
