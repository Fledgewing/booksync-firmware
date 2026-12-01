// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <I18n.h>

#include <cstdio>

#include "components/BookSyncPresentation.h"

namespace booksync {
// C4 specimens mark the X3 primary action even while a row/key owns focus.
// Leave all shared #130 appearance and focus geometry with the presentation kit.
inline void drawControlActions(const GfxRenderer& renderer, const BookSyncPresentation::Frame& frame,
                               const TouchActionButtons::Layout& layout, const char* const* labels, int primary,
                               int focused) {
  if (!frame.textDevice || primary < 0 || primary >= layout.count || primary == focused) {
    BookSyncPresentation::drawActions(renderer, frame, layout, labels, primary, focused);
    return;
  }
  // One bounded label and four pointers (<=160 bytes on native), no allocation.
  char marked[128];
  const char* visible[TouchActionButtons::kMaxButtons] = {};
  for (unsigned i = 0; i < layout.count; ++i) visible[i] = labels[i];
  std::snprintf(marked, sizeof(marked), tr(STR_C4_PRIMARY_ACTION_FORMAT), labels[primary]);
  visible[primary] = marked;
  BookSyncPresentation::drawActions(renderer, frame, layout, visible, primary, focused);
}
}  // namespace booksync
