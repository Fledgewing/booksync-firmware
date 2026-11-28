// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Word.h"
namespace booksync::widgets {
StatsCardState Word::wordCardState(const WordWidget& wordValue) {
  if (wordValue.bytes > sizeof(wordValue)) return StatsCardState::Oversize;
  if (wordValue.bytes != sizeof(wordValue) || wordValue.state > StatsCardState::Oversize)
    return StatsCardState::Unavailable;
  if (wordValue.state == StatsCardState::Ready &&
      (!wordValue.revision || !wordValue.total || !wordValue.word[0] || wordValue.word.back()))
    return StatsCardState::Unavailable;
  return wordValue.state;
}
bool Word::wordBoxFits(WidgetBox box) { return !box.textOnly && box.width >= 212 && box.height >= 104; }
WidgetCell Word::wordLookupCell(WidgetBox box) {
  return wordBoxFits(box) ? WidgetCell{box.width - 80, box.height - 54, 70, 50} : WidgetCell{};
}
WidgetCell Word::wordRetryCell(WidgetBox box) {
  return wordBoxFits(box) ? WidgetCell{box.width - 70, box.height - 50, 60, 50} : WidgetCell{};
}
bool Word::layoutWord(const WordWidget& wordValue, WidgetBox box, WordDrawing& out) {
  out = {};
  if (!wordBoxFits(box)) return false;
  out.title = {10, 6, box.width - 42, 18};
  const auto state = wordValue.bytes ? wordCardState(wordValue) : StatsCardState::Unavailable;
  if (state == StatsCardState::Ready) {
    out.word = {10, 31, box.width - 20, 24};
    out.source = {10, 60, box.width - (wordValue.canLookup ? 100 : 20), 24};
    if (wordValue.canLookup) out.lookup = wordLookupCell(box);
    if (wordValue.stale) out.saved = {10, box.height - 14, box.width - 100, 12};
  } else {
    out.message = {10, 31, box.width - 20, 40};
    if (state == StatsCardState::Unavailable || state == StatsCardState::Oversize) {
      out.message.width = box.width - 90;
      out.retryTarget = wordRetryCell(box);
    }
  }
  return true;
}
}  // namespace booksync::widgets
