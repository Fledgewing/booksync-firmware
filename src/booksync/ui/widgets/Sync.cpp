#include "booksync/ui/WidgetChrome.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Sync.h"
namespace booksync::widgets {
TimeCardState Sync::syncState(const SyncWidget& cardValue) {
  if (cardValue.status.bytes > sizeof(cardValue)) return TimeCardState::Oversize;
  if (cardValue.status.bytes != sizeof(cardValue) || cardValue.status.state > TimeCardState::Oversize ||
      cardValue.issue > SyncIssue::ConnectingTunnel)
    return TimeCardState::Unavailable;
  if (cardValue.canSync && (!cardValue.scope.owner || !cardValue.scope.epoch)) return TimeCardState::Unavailable;
  if (cardValue.ageKnown && cardValue.ageSeconds > UINT32_MAX) return TimeCardState::Unavailable;
  if (cardValue.ageKnown && cardValue.issue != SyncIssue::NoIssue) return TimeCardState::Unavailable;
  return cardValue.status.state;
}
bool Sync::layoutSync(const SyncWidget& cardValue, WidgetBox box, SyncDrawing& out) {
  out = {};
  if (box.textOnly || box.width < 180 || box.height < 104) return false;
  out.marks[out.count++] = {{10, 6, box.width - 42, 18}, SyncLine::Title};
  const auto state = syncState(cardValue);
  if (state == TimeCardState::Ready) {
    out.marks[out.count++] = {{10, 30, box.width - 20, 36}, SyncLine::Age};
    out.marks[out.count++] = {{10, 67, cardValue.status.stale ? 94 : box.width - 20, 13}, SyncLine::Check};
    if (cardValue.status.stale) out.marks[out.count++] = {{110, 67, box.width - 120, 13}, SyncLine::Stale};
  } else
    out.marks[out.count++] = {{10, 28, box.width - 20, 40}, SyncLine::State};
  if ((state == TimeCardState::Ready || state == TimeCardState::Empty || state == TimeCardState::NotSaved) &&
      cardValue.canSync) {
    out.action = {10, box.height - 50, box.width - 20, 50};
    out.marks[out.count++] = {{10, box.height - 20, box.width - 20, 16}, SyncLine::Action};
  } else if (state == TimeCardState::Unavailable || state == TimeCardState::Oversize) {
    out.marks[1].cell = widgetMessageCell(box, true);
    out.action = widgetRetryCell(box);
    out.marks[out.count++] = {out.action, SyncLine::Retry};
  }
  return true;
}
}  // namespace booksync::widgets
