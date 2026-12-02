// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/ui/WidgetHost.h"
#include "booksync/ui/widgets/Canvas.h"
namespace booksync::widgets {
// Pure drawing values; native composition supplies the shared style policy.
struct ContinueChrome {
  int radius = 23, border = 1;
  int focusOutset = 4, focusWidth = 2, focusRadius = 27;
};
struct Continue {
  static WindowRequest request();
  static WidgetView view(WidgetView viewValue);
  static auto paint(Canvas&, WidgetView, const ContinueValues&, WidgetBox, bool focused, ContinueChrome buttonFrame = {}) -> void;
};
}  // namespace booksync::widgets
