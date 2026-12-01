#include "booksync/ui/WidgetChrome.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Glyph.h"
namespace booksync::widgets {
bool Glyph::layoutTime(const GlyphWidget& glyphValue, WidgetBox box, TimeDrawing& out) {
  auto status = glyphValue.status;
  status.state = boundedGlyphCard(glyphValue);
  if (!timeFrame(status, sizeof(glyphValue), box, out)) return false;
  if (status.state != TimeCardState::Ready) return true;
  out.glyph = {10, 27, 50, 57};
  timeLine(out, TimeLine::GlyphCode, 70, 35, box.width - 80, 16);
  timeLine(out, TimeLine::GlyphName, 70, 55, box.width - 80, 13);
  timeLine(out, TimeLine::GlyphSource, 70, 72, box.width - 80, 13);
  if (glyphValue.status.stale) timeLine(out, TimeLine::Stale, 10, widgetAgeCell(box).y, box.width - 20, 12);
  return true;
}
}  // namespace booksync::widgets
