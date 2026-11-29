// SPDX-License-Identifier: GPL-3.0-or-later
#include "Highlight.h"

#include <cstring>
namespace booksync {
void projectHighlightWidget(const PersonalPick& pick, HighlightProjection options, HighlightWidget& out) {
  out.clear();
  out.status.bytes = sizeof(out);
  out.status.ageDays = options.ageDays;
  out.status.stale = options.stale;
  out.status.ageKnown = options.ageKnown;
  out.status.state = options.enabled ? options.availability : PersonalCardState::Off;
  if (out.status.state != PersonalCardState::Ready) return;
  if (pick.coverage.scope.owner && pick.coverage.scope != options.current) {
    out.status.state = PersonalCardState::NotSaved;
    return;
  }
  switch (pick.state) {
    case PersonalState::NotSaved:
      out.status.state = PersonalCardState::NotSaved;
      return;
    case PersonalState::Empty:
      out.status.state = PersonalCardState::Empty;
      return;
    case PersonalState::Off:
      out.status.state = PersonalCardState::Off;
      return;
    case PersonalState::Unsupported:
      out.status.state = PersonalCardState::Unsupported;
      return;
    case PersonalState::Unavailable:
      out.status.state = PersonalCardState::Unavailable;
      return;
    case PersonalState::Oversized:
      out.status.state = PersonalCardState::Oversize;
      return;
    case PersonalState::Ready:
      break;
    default:
      out.status.state = PersonalCardState::Unavailable;
      return;
  }
  if (!pick.coverage.saved) {
    out.status.state = PersonalCardState::NotSaved;
    return;
  }
  if (pick.count > PersonalReading::MaxRows || pick.record.passage.back() || pick.record.source.back() ||
      pick.record.book.title.back() || pick.record.identity.back()) {
    out.status.state = PersonalCardState::Oversize;
    return;
  }
  if (!pick.count || !pick.record.identity[0] || !pick.record.passage[0] || !pick.record.book.title[0]) {
    out.status.state = PersonalCardState::Unavailable;
    return;
  }
  out.status.owner = pick.coverage.scope.owner;
  out.status.accountEpoch = pick.coverage.scope.epoch;
  out.status.origin = pick.coverage.origin == ReadingOrigin::ThisReader ? PersonalOrigin::ThisReader
                      : pick.coverage.origin == ReadingOrigin::Account  ? PersonalOrigin::Account
                                                                        : PersonalOrigin::Unknown;
  out.status.total = pick.count;
  out.book = pick.record.book;
  out.passage = pick.record.passage;
  out.source = pick.record.source;
  // Library's native open is admitted only with its current native index key.
  // A remote catalog reference does not prove an on-card reader destination.
  out.canOpen = out.status.origin == PersonalOrigin::ThisReader && !out.book.key.provenance.owner &&
                out.book.key.provenance.generation;
}
}  // namespace booksync
