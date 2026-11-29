// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/SyncWidget.h"
#include "booksync/ui/WidgetHost.h"
namespace booksync::widgets {
enum class SyncLine : uint8_t { Title, Age, Check, Action, State, Stale, Retry };
struct SyncMark {
  WidgetCell cell{};
  SyncLine line = SyncLine::Title;
};
struct SyncDrawing {
  std::array<SyncMark, 6> marks{};
  WidgetCell action{};
  uint8_t count = 0;
};
struct Sync {
  static TimeCardState syncState(const SyncWidget&);
  static auto layoutSync(const SyncWidget&, WidgetBox, SyncDrawing&) -> bool;
};
static_assert(sizeof(SyncDrawing) <= 256);
}  // namespace booksync::widgets
