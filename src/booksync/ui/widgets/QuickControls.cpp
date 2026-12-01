#include "booksync/ui/WidgetChrome.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/QuickControls.h"
#include "booksync/ui/widgets/TimeDrawing.h"
namespace booksync::widgets {
TimeCardState QuickControls::controlsState(const QuickControlsWidget& value) {
  const auto state = boundedTimeCard(value.status, sizeof(value));
  if (state != TimeCardState::Ready) return state;
  if (!value.revision || value.orientation > 3 || value.enabled > 15 || value.targets[0] > 1 || value.targets[1] > 1 ||
      value.targets[2] > 3 ||
      ((value.enabled & 8) && (!value.syncReady || !value.syncScope.owner || !value.syncScope.epoch)))
    return TimeCardState::Unavailable;
  return state;
}
bool QuickControls::layoutControls(const QuickControlsWidget& value, WidgetBox box, ControlsDrawing& out) {
  out = {};
  if (box.textOnly || box.width < 350 || box.height < 104) return false;
  // Reserve heading space for age in every state so controls keep their size.
  out.title = {10, 6, box.width / 2 - 20, 18};
  const auto state = controlsState(value);
  if (state == TimeCardState::Ready) {
    const int width = (box.width - 20 - 27) / 4;
    const int height = box.height - 43 < 61 ? box.height - 43 : 61;
    for (unsigned i = 0; i < 4; ++i) out.actions[i] = {10 + static_cast<int>(i) * (width + 9), 31, width, height};
    if (value.status.stale) out.stale = {box.width / 2, 8, box.width / 2 - 42, 14};
  } else {
    out.message = widgetMessageCell(box, false);
    if (state == TimeCardState::Oversize || state == TimeCardState::Unavailable) {
      out.message = widgetMessageCell(box, true);
      out.retryTarget = widgetRetryCell(box);
    }
  }
  return true;
}
}  // namespace booksync::widgets
