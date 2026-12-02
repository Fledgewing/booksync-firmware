// SPDX-License-Identifier: GPL-3.0-or-later
#include "SavedWifi.h"

#include <WifiCredentialStore.h>

#include "../../../lib/hal/HalSyncNetwork.h"
namespace booksync {
bool connectSavedWifi(bool (*permit)()) {
  if (!permit || !permit()) return false;
  if (HalSyncNetwork::connected()) return true;
  const auto last = WIFI_STORE.getLastConnectedSsid();
  const auto preferred = WIFI_STORE.findCredential(last);
  if (preferred && HalSyncNetwork::join(preferred->ssid.c_str(), preferred->password.c_str(), permit)) return true;
  for (size_t i = 0; permit() && i < WIFI_STORE.getCredentialCount(); ++i) {
    const auto saved = WIFI_STORE.getCredentialAt(i);
    if (saved && saved->ssid != last && HalSyncNetwork::join(saved->ssid.c_str(), saved->password.c_str(), permit))
      return true;
  }
  return false;
}
}  // namespace booksync
