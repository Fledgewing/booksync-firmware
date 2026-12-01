#include "booksync/ui/WidgetChrome.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Light.h"
#include "booksync/ui/widgets/TimeDrawing.h"
namespace booksync::widgets {
TimeCardState Light::lightState(const LightWidget& value) {
  const auto state = boundedTimeCard(value.status, sizeof(value));
  if (state != TimeCardState::Ready && state != TimeCardState::Off) return state;
  if (value.level > 100 || value.enabled > 3 || value.targets[0] > 100 || value.targets[1] > 100 ||
      (value.enabled && !value.revision) || (state == TimeCardState::Off && value.level))
    return TimeCardState::Unavailable;
  return state;
}
bool Light::layoutLight(const LightWidget& value, WidgetBox box, LightDrawing& out) {
  out = {};
  if (box.textOnly || box.width < 212 || box.height < 104) return false;
  out.title = {10, 6, box.width - 42, 18};
  const auto state = lightState(value);
  if (value.status.stale) out.stale = widgetAgeCell(box, 10, 10, 12);
  if (state == TimeCardState::Ready || state == TimeCardState::Off) {
    // Keep full-size actions and a clear four-pixel gap before saved age.
    const int meterY = value.status.stale ? out.stale.y - 9 : 84;
    const int actionY = value.status.stale ? meterY - 53 : 30;
    if (actionY < 24) out.title.height = 14;
    out.actions[0] = {10, actionY, 50, 50};
    out.actions[1] = {box.width - 60, actionY, 50, 50};
    out.value = {66, actionY, box.width - 132, 50};
    out.meter = {10, meterY, box.width - 20, 5};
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
