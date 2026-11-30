// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Arduino.h>
#include <WiFi.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
// Radio-only boundary. Credentials and product policy belong to the service.
namespace HalConnections {
inline bool hasIp() {
  const auto ip = WiFi.localIP();
  return (ip[0] | ip[1] | ip[2] | ip[3]) != 0;
}
inline bool connected() { return WiFi.status() == WL_CONNECTED; }
inline bool start() { return WiFi.mode(WIFI_STA); }
inline void disconnect() { WiFi.disconnect(false); }
inline void clearScan() { WiFi.scanDelete(); }
inline bool secured(unsigned index) { return WiFi.encryptionType(static_cast<int>(index)) != WIFI_AUTH_OPEN; }
inline bool scanName(unsigned index, char* out, size_t size) {
  // Arduino exposes scan names as String; consume one bounded SDK value per
  // requested row outside paint, then retain only the caller-owned copy.
  const auto name = WiFi.SSID(static_cast<int>(index));
  if (!out || !size || !name.length() || name.length() > 32 || name.length() >= size) return false;
  std::snprintf(out, size, "%s", name.c_str());
  return true;
}
inline int scan(bool (*permit)()) {
  WiFi.scanDelete();
  const int started = WiFi.scanNetworks(true);
  if (started >= 0) return started;
  if (started != WIFI_SCAN_RUNNING) return -1;
  const uint32_t began = millis();
  while (permit() && uint32_t(millis() - began) < 15000) {
    const int count = WiFi.scanComplete();
    if (count != WIFI_SCAN_RUNNING) return count;
    delay(25);
  }
  WiFi.scanDelete();
  return -1;
}
inline bool join(const char* name, const char* password, bool (*permit)()) {
  // Unlike sync's connect-if-needed helper, a selected network always replaces
  // the old station association. Neither credentials nor approval URLs are logged.
  WiFi.disconnect(false);
  WiFi.begin(name, password);
  const uint32_t began = millis();
  while (permit() && uint32_t(millis() - began) < 15000) {
    const auto state = WiFi.status();
    if (state == WL_CONNECTED) return true;
    if (state == WL_CONNECT_FAILED || state == WL_NO_SSID_AVAIL) return false;
    delay(25);
  }
  return false;
}
}  // namespace HalConnections
