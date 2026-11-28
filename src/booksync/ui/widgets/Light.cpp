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
  if (state == TimeCardState::Ready || state == TimeCardState::Off) {
    out.actions[0] = {10, 30, 50, 50};
    out.actions[1] = {box.width - 60, 30, 50, 50};
    out.value = {66, 30, box.width - 132, 50};
    out.meter = {10, 84, box.width - 20, 5};
    if (value.status.stale) out.stale = {10, box.height - 17, box.width - 20, 14};
  } else {
    out.message = {10, 30, box.width - 20, 40};
    if (state == TimeCardState::Oversize || state == TimeCardState::Unavailable) {
      out.message.width = box.width - 90;
      out.retryTarget = {box.width - 70, box.height - 50, 60, 50};
    }
  }
  return true;
}
}  // namespace booksync::widgets
