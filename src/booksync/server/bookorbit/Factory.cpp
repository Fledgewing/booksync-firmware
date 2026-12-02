// SPDX-License-Identifier: GPL-3.0-or-later
#include "LiveBookStatus.h"
#include "LiveSync.h"
namespace booksync {
ServerAdapter& defaultServerAdapter() {
  static server::LiveAdapter adapter(server::deviceHttpPort(), server::runLiveSync, server::liveCopyCoordinator,
                                     server::liveBookStatus);
  return adapter;
}
}  // namespace booksync
