// SPDX-License-Identifier: GPL-3.0-or-later
#include "Word.h"

#include <cstring>
namespace booksync {
namespace {
bool validWord(const std::array<char, 385>& text) {
  size_t i = 0;
  unsigned count = 0;
  while (i < text.size() && text[i]) {
    const auto c = static_cast<uint8_t>(text[i++]);
    uint32_t cp = c;
    unsigned n = 0;
    if (c < 0x20 || c == 0x7f || c == '|') return false;
    if (c >= 0xc2 && c <= 0xdf) {
      cp = c & 31;
      n = 1;
    } else if (c >= 0xe0 && c <= 0xef) {
      cp = c & 15;
      n = 2;
    } else if (c >= 0xf0 && c <= 0xf4) {
      cp = c & 7;
      n = 3;
    } else if (c >= 0x80)
      return false;
    for (unsigned j = 0; j < n; ++j) {
      if (i >= text.size()) return false;
      const auto b = static_cast<uint8_t>(text[i++]);
      if ((b & 0xc0) != 0x80) return false;
      cp = (cp << 6) | (b & 63);
    }
    if ((n == 1 && cp < 0x80) || (n == 2 && cp < 0x800) || (n == 3 && cp < 0x10000) || cp > 0x10ffff ||
        (cp >= 0xd800 && cp <= 0xdfff))
      return false;
    if (++count > 96) return false;
  }
  return count && i < text.size();
}
}  // namespace
void projectWordWidget(const LookupPoolValue& source, WordProjection options, WordWidget& out) {
  out.clear();
  out.state = options.enabled ? options.availability : StatsCardState::Off;
  if (out.state > StatsCardState::Oversize) out.state = StatsCardState::Unavailable;
  if (out.state != StatsCardState::Ready) return;
  if (!options.dateKnown) {
    out.state = StatsCardState::NotSaved;
    return;
  }
  switch (source.state) {
    case LookupPoolState::NotSaved:
    case LookupPoolState::Pending:
      out.state = StatsCardState::NotSaved;
      return;
    case LookupPoolState::Empty:
      out.state = StatsCardState::Empty;
      return;
    case LookupPoolState::Oversize:
      out.state = StatsCardState::Oversize;
      return;
    case LookupPoolState::Unavailable:
      out.state = StatsCardState::Unavailable;
      return;
    case LookupPoolState::Ready:
      break;
    default:
      out.state = StatsCardState::Unavailable;
      return;
  }
  if (!source.revision || !source.total || source.total > LookupPool::MaxWords || !validWord(source.word)) {
    out.state = StatsCardState::Unavailable;
    return;
  }
  out.word = source.word;
  out.revision = source.revision;
  out.total = source.total;
  out.stale = options.stale;
  out.ageKnown = options.stale && options.ageKnown;
  out.ageDays = out.ageKnown ? options.ageDays : 0;
  out.canLookup = options.lookupAvailable;
}
}  // namespace booksync
