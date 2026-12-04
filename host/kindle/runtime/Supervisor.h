// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace booksync::posix {
// stdin is The reader's lifetime pipe. It never carries credentials/configuration.
int supervise();
int superviseWithNetworkProbe(bool (*ready)());
int idleCheck();
}  // namespace booksync::posix
