#pragma once
#include <cstdint>
constexpr int WIFI_STA = 1, WL_CONNECTED = 3;
inline uint32_t clockMs, connectedAt;
inline bool station;
inline void (*gotIp)() = nullptr;
inline uint32_t millis() { return clockMs; }
inline void delay(unsigned ms) { clockMs += ms; }
struct FakeWifi {
  bool mode(int) { station = true; return true; }
  void begin(const char*, const char*) {}
  int status() {
    if (station && clockMs >= connectedAt) {
      if (gotIp) { auto callback = gotIp; gotIp = nullptr; callback(); }
      return WL_CONNECTED;
    }
    return 0;
  }
};
inline FakeWifi WiFi;
