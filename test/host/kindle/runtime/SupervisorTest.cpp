// SPDX-License-Identifier: GPL-3.0-or-later
#include "Supervisor.h"
int main() {
  return booksync::posix::superviseWithNetworkProbe([] { return true; });
}
