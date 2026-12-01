#include "booksync/ui/WidgetChrome.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Word.h"

#include "booksync/interface/BoundedText.h"
namespace booksync::widgets {
StatsCardState Word::wordCardState(const WordWidget& wordValue) {
#if BOOKSYNC_WIDGET_WORD
  if (!validLibraryText(wordValue.definition.data(), wordValue.definition.size()) ||
      !validLibraryText(wordValue.origin.data(), wordValue.origin.size()))
    return StatsCardState::Unavailable;
#endif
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
  return wordBoxFits(box) ? widgetRetryCell(box) : WidgetCell{};
}
bool Word::layoutWord(const WordWidget& wordValue, WidgetBox box, WordDrawing& out) {
  out = {};
  if (!wordBoxFits(box)) return false;
  out.title = {10, 6, box.width - 42, 18};
  const auto state = wordValue.bytes ? wordCardState(wordValue) : StatsCardState::Unavailable;
  if (state == StatsCardState::Ready) {
    out.word = {10, 29, box.width - 20, 28};
#if BOOKSYNC_WIDGET_WORD
    const bool context = wordValue.definition[0] || wordValue.origin[0];
#else
    constexpr bool context = false;
#endif
    out.definition = {10, 59, box.width - 20, 15};
    out.source = {10, context ? 78 : 62, box.width - (wordValue.canLookup ? 100 : 20), 14};
    if (wordValue.canLookup) out.lookup = wordLookupCell(box);
    if (wordValue.stale) out.saved = widgetAgeCell(box, 10, 90);
  } else {
    out.message = widgetMessageCell(box, false);
    if (state == StatsCardState::Unavailable || state == StatsCardState::Oversize) {
      out.message = widgetMessageCell(box, true);
      out.retryTarget = wordRetryCell(box);
    }
  }
  return true;
}
}  // namespace booksync::widgets
