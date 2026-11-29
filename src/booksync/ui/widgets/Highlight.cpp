// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Highlight.h"
namespace booksync::widgets {
PersonalCardState Highlight::highlightState(const HighlightWidget& highlightValue) {
  if (highlightValue.status.bytes > sizeof(highlightValue)) return PersonalCardState::Oversize;
  if (highlightValue.status.bytes != sizeof(highlightValue) ||
      highlightValue.status.state > PersonalCardState::Oversize)
    return PersonalCardState::Unavailable;
  if (highlightValue.status.state == PersonalCardState::Ready &&
      (!highlightValue.passage[0] || highlightValue.passage.back() || !highlightValue.book.title[0] ||
       highlightValue.book.title.back() || highlightValue.source.back() || !highlightValue.status.total ||
       (highlightValue.canOpen &&
        (!highlightValue.book.key.provenance.generation || highlightValue.book.key.provenance.owner))))
    return PersonalCardState::Unavailable;
  return highlightValue.status.state;
}
bool Highlight::layoutHighlight(const HighlightWidget& highlightValue, WidgetBox box, HighlightDrawing& out) {
  out = {};
  if (box.textOnly || box.width < 350 || box.height < 104) return false;
  out.title = {10, 6, box.width - 42, 18};
  const auto state = highlightState(highlightValue);
  if (state == PersonalCardState::Ready) {
    const int width = box.width - 20;
    out.passage = {10, 29, width, 42};
    out.attribution = {10, highlightValue.status.stale ? 72 : 78, box.width - (highlightValue.canOpen ? 120 : 20), 12};
    if (highlightValue.canOpen) out.openTarget = {box.width - 100, box.height - 54, 90, 50};
    if (highlightValue.status.stale) out.stale = {10, box.height - 14, box.width - 20, 12};
  } else {
    out.message = {10, 30, box.width - 20, 40};
    if (state == PersonalCardState::Oversize || state == PersonalCardState::Unavailable) {
      out.message.width = box.width - 90;
      out.retryTarget = {box.width - 70, box.height - 50, 60, 50};
    }
  }
  return true;
}
}  // namespace booksync::widgets
