#include "booksync/ui/WidgetChrome.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Glyph.h"
namespace booksync::widgets {
bool Glyph::layoutTime(const GlyphWidget& glyphValue, WidgetBox box, TimeDrawing& out) {
  auto status = glyphValue.status;
  status.state = boundedGlyphCard(glyphValue);
  if (!timeFrame(status, sizeof(glyphValue), box, out)) return false;
  if (status.state != TimeCardState::Ready) return true;
  out.glyph = {10, 35, 50, 53};
  timeLine(out, TimeLine::GlyphCode, 82, 41, box.width - 92, 16);
  timeLine(out, TimeLine::GlyphName, 82, 61, box.width - 92, 13);
  timeLine(out, TimeLine::GlyphSource, 82, 78, box.width - 92, 13);
  if (glyphValue.status.stale) timeLine(out, TimeLine::Stale, 10, widgetAgeCell(box).y, box.width - 20, 12);
  return true;
}
}  // namespace booksync::widgets
