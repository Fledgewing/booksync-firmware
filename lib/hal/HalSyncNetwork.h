// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#ifdef SIMULATOR
#include <openssl/rand.h>
#else
#include <Network.h>
#include <WiFi.h>
#include <esp_random.h>
#endif
// Generic worker radio boundary; no service, credentials store or UI policy.
namespace HalSyncNetwork {
// Initialize long-lived TCP/IP/event control before a caller releases a large
// buffer for transient network work. This does not enable or join the radio.
inline bool prepareControl() {
#ifdef SIMULATOR
  return true;
#else
  return Network.begin();
#endif
}
inline bool connected() {
#ifdef SIMULATOR
  return true;
#else
  return WiFi.status() == WL_CONNECTED;
#endif
}
inline bool entropy(uint8_t* out, size_t size, void*) {
  if (!out || !size || size > 256) return false;
#ifdef SIMULATOR
  return RAND_bytes(out, int(size)) == 1;
#else
  esp_fill_random(out, size);
  return true;
#endif
}
inline bool join(const char* name, const char* password, bool (*permitted)()) {
  if (!permitted || !permitted()) return false;
#ifdef SIMULATOR
  (void)name;
  (void)password;
  return true;
#else
  if (connected()) return true;
  if (!name || !*name || !WiFi.mode(WIFI_STA)) return false;
  WiFi.begin(name, password);
  const uint32_t started = millis();
  while (permitted() && uint32_t(millis() - started) < 15000) {
    if (connected()) return true;
    delay(50);
  }
  return false;
#endif
}
}  // namespace HalSyncNetwork
