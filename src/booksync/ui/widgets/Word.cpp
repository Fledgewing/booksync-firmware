#include "booksync/ui/WidgetChrome.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/interface/BoundedText.h"
#include "booksync/ui/widgets/Word.h"
namespace booksync::widgets {
StatsCardState Word::wordCardState(const WordWidget& wordValue) {
#if BOOKSYNC_WIDGET_WORD
  if (!validLibraryText({wordValue.definition.data(), wordValue.definition.size()}) ||
      !validLibraryText({wordValue.origin.data(), wordValue.origin.size()}))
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
WidgetCell Word::wordLookupCell(WidgetBox box, const WordWidget& value) {
#if BOOKSYNC_WIDGET_WORD
  const bool hasContext = value.definition[0] || value.origin[0];
#else
  (void)value;
  constexpr bool hasContext = false;
#endif
  // Lookup is part of the visible attribution row, including without context.
  return wordBoxFits(box) ? WidgetCell{10, hasContext ? 74 : 58, box.width - 20, 26} : WidgetCell{};
}
WidgetCell Word::wordRetryCell(WidgetBox box) { return wordBoxFits(box) ? widgetRetryCell(box) : WidgetCell{}; }
bool Word::layoutWord(const WordWidget& wordValue, WidgetBox box, WordDrawing& out) {
  out = {};
  if (!wordBoxFits(box)) return false;
  out.title = {10, 6, box.width - 42, 18};
  const auto state = wordValue.bytes ? wordCardState(wordValue) : StatsCardState::Unavailable;
  if (state == StatsCardState::Ready) {
    out.word = {10, 29, box.width - 20, 28};
#if BOOKSYNC_WIDGET_WORD
    const bool hasContext = wordValue.definition[0] || wordValue.origin[0];
#else
    constexpr bool hasContext = false;
#endif
    out.definition = {10, 59, box.width - 20, 15};
    out.source = {10, hasContext ? 78 : 62, box.width - 20, 14};
    if (wordValue.canLookup) out.lookup = wordLookupCell(box, wordValue);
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
