// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#ifdef SIMULATOR
#include "booksync/system/Bootstrap.h"
#include "booksync/system/RecoveryRuntime.h"

namespace booksync::simulator {
// Independent Home/editor fixtures start after the optional setup/news flow.
// Acknowledge it through the real service; Recovery scenarios still test its UI.
inline bool acknowledgeRecoveryNoticesForFixture() {
  auto& library = homeLibrary();
  for (unsigned i = 0; i < 2 && library.recoveryNoticePending(); ++i) {
    const auto view = library.openRecovery(library.recoveryNotice());
    if (!view.live || library.recoveryAction({view.owner, view.revision, RecoveryAction::Back}) !=
                          CommandStatus::Accepted)
      return false;
    workRecovery();
  }
  return !library.recoveryNoticePending();
}
}  // namespace booksync::simulator
#endif
