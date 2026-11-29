// SPDX-License-Identifier: GPL-3.0-or-later
#include "NextStop.h"
namespace booksync {
void projectNextStopWidget(const reader::ChapterValue& source, RouteProjection options, NextStopWidget& out) {
  out.clear();
  out.revision = source.revision;
  out.ageDays = options.ageKnown ? options.ageDays : 0;
  out.ageKnown = options.ageKnown;
  out.stale = options.stale;
  out.state = options.enabled ? options.availability : RouteCardState::Off;
  if (out.state > RouteCardState::Oversize) out.state = RouteCardState::Unavailable;
  if (out.state != RouteCardState::Ready) return;
  switch (source.state) {
    case reader::ChapterState::NotSaved:
      out.state = RouteCardState::NotSaved;
      return;
    case reader::ChapterState::NoContents:
      out.state = RouteCardState::Empty;
      return;
    case reader::ChapterState::Unsupported:
      out.state = RouteCardState::Unsupported;
      return;
    case reader::ChapterState::Unavailable:
      out.state = RouteCardState::Unavailable;
      return;
    case reader::ChapterState::Oversize:
      out.state = RouteCardState::Oversize;
      return;
    case reader::ChapterState::Ready:
      break;
    default:
      out.state = RouteCardState::Unavailable;
      return;
  }
  if (!source.open || !source.revision || source.format != 1 || !source.book[0] || source.book.back() ||
      !source.current[0] || source.current.back() || source.next.back() || (source.remaining && !source.next[0]) ||
      source.chapter >= 4096 || source.remaining >= 4096 - source.chapter ||
      (source.toNextKnown && source.toNextSeconds > 7776000) || (source.toEndKnown && source.toEndSeconds > 7776000)) {
    out.state = RouteCardState::Unavailable;
    return;
  }
  out.current = source.current;
  out.next = source.next;
  out.chapter = source.chapter + 1;
  out.remaining = source.remaining;
  out.nextKnown = source.toNextKnown;
  out.endKnown = source.toEndKnown;
  out.nextSeconds = source.toNextKnown ? source.toNextSeconds : 0;
  out.endSeconds = source.toEndKnown ? source.toEndSeconds : 0;
}
}  // namespace booksync
