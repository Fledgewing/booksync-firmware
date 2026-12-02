#include "booksync/ui/WidgetChrome.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Dust.h"
namespace booksync::widgets {
TimeCardState Dust::dustState(const DustWidget& value) {
  if (value.status.bytes > sizeof(value) || value.book.title.back()) return TimeCardState::Oversize;
  if (value.status.bytes != sizeof(value) || value.status.state > TimeCardState::Oversize)
    return TimeCardState::Unavailable;
  if (value.status.state != TimeCardState::Ready) return value.status.state;
  if (!value.files || !value.nextToken || !value.book.key.provenance.generation ||
      !value.book.key.provenance.accountEpoch || value.totalBytes < value.files)
    return TimeCardState::Unavailable;
  if (value.files > 9999 || value.totalBytes > 9999ull * 1024 * 1024 * 1024 ||
      (value.fileAgeKnown && value.fileAgeDays > 4000000))
    return TimeCardState::Oversize;
  return TimeCardState::Ready;
}
bool Dust::layoutDust(const DustWidget& value, WidgetBox box, DustDrawing& out) {
  out = {};
  if (box.textOnly || box.width < 420 || box.height < 104) return false;
  if (dustState(value) == TimeCardState::Ready) {
    const int openX = box.width - 142, nextX = box.width - 74;
    out.cover = {10, 33, 38, 60, true};
    out.title = {58, 33, openX - 68, 17};
    out.age = {58, 51, openX - 68, 27};
    out.poolCaption = {58, 80, openX - 68, 11};
    out.open = {openX, 39, 58, 50};
    out.next = {nextX, 39, 64, 50};
    if (value.status.stale) {
      out.poolCaption.y = box.height < 108 ? box.height - 30 : 78;
      out.saved = widgetAgeCell(box, 58, 10, 11);
    }
  } else {
    out.title = {10, 33, box.width - 20, 42};
    const auto state = dustState(value);
    if (state == TimeCardState::Unavailable || state == TimeCardState::Oversize) {
      out.title.width = box.width - 90;
      out.retryTarget = widgetRetryCell(box);
    }
  }
  return true;
}
}  // namespace booksync::widgets
