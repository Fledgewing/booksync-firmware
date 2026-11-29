// SPDX-License-Identifier: GPL-3.0-or-later
#include "LiveSync.h"

namespace booksync {
ServerAdapter& defaultServerAdapter() {
  static server::LiveAdapter adapter(server::deviceHttpPort(), server::runLiveSync, server::liveCopyCoordinator);
  return adapter;
}
}  // namespace booksync
