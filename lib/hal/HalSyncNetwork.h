// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#ifdef SIMULATOR
#include <openssl/rand.h>
#else
#include <Network.h>
#include <WiFi.h>
#include <esp_random.h>
#if defined(ARDUINO_ARCH_ESP32) && !FREEINK_FB_PSRAM
#include <lwip/sockets.h>
#include <lwip/tcpip.h>
#include <lwip/timeouts.h>
#include <mbedtls/sha256.h>
#endif
#endif
// Generic worker radio boundary; no service, credentials store or UI policy.
namespace HalSyncNetwork {
// Initialize long-lived TCP/IP/event control before a caller releases a large
// buffer for transient network work. This does not enable or join the radio.
inline bool prepareControl() {
#ifdef SIMULATOR
  return true;
#else
  if (!Network.begin()) return false;
#if defined(ARDUINO_ARCH_ESP32) && !FREEINK_FB_PSRAM
  // First-use socket and hardware-SHA locks outlive a radio session. Establish
  // their small control allocations before lending the contiguous framebuffer.
  // The unconnected socket sends nothing and closes without TCP TIME_WAIT.
  const int socket = lwip_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (socket < 0) return false;
  const bool closed = lwip_close(socket) == 0;
  mbedtls_sha256_context state;
  mbedtls_sha256_init(&state);
  // Flash input takes the SDK block-mode fallback. This bounded internal
  // stack block exceeds C3's 128-byte threshold and is DMA-accessible.
  alignas(4) uint8_t block[192]{};
  uint8_t digest[32];
  bool hashed = mbedtls_sha256_starts(&state, 0) == 0;
  // A single update above the SDK DMA threshold warms shared GDMA channels.
  hashed = hashed && mbedtls_sha256_update(&state, block, sizeof(block)) == 0;
  hashed = hashed && mbedtls_sha256_finish(&state, digest) == 0;
  mbedtls_sha256_free(&state);
  // Without native atomics, libstdc++ guards every shared_ptr count with one
  // process-wide mutex that it allocates on first use and never frees. Take
  // that first use here, not on a session's first shared_ptr copy.
  {
    const auto shared = std::make_shared<int>(0);
    const auto copy = shared;
    (void)copy;
  }
  return closed && hashed;
#else
  return true;
#endif
#endif
}
// C3 only: create the radio driver's once-per-boot control objects (newlib,
// supplicant, event and PHY-calibration handles) by starting and stopping the
// station without joining. They outlive Wi-Fi OFF, so the caller runs this
// before lending a large buffer and holds a path that permits driver init.
// Later calls do nothing. True only when the station is off again.
inline bool warmRadioControls() {
#if defined(SIMULATOR) || !defined(ARDUINO_ARCH_ESP32) || FREEINK_FB_PSRAM
  return true;
#else
  static bool warmed = false;
  if (warmed) return true;
  const bool started = WiFi.mode(WIFI_STA);
  // Stop even after a refused start: never leave a partial driver behind.
  const bool stopped = WiFi.mode(WIFI_OFF);
  warmed = started && stopped;
  return stopped;
#endif
}
// lwIP re-allocates each always-on cyclic timer (ARP, DHCP coarse, ND6, ...)
// every period: sys_check_timeouts frees the expired sys_timeo and
// lwip_cyclic_timer then mallocs a new one (timeouts.c:236-263,
// MEMP_MEM_MALLOC=1). While a buffer is lent to network work, those 1 Hz
// re-allocations can move into its freed extent and stay, splitting it. Run
// the caller's reclaim with the cyclic timers released, then re-arm them so
// they are placed after the reclaimed buffer. The core lock keeps the TCP/IP
// task from re-arming any of them in between. Only call after prepareControl.
template <typename Reclaim>
inline bool reclaimOutsideTimers(Reclaim&& reclaim) {
#if !defined(SIMULATOR) && defined(ARDUINO_ARCH_ESP32) && !FREEINK_FB_PSRAM
  LOCK_TCPIP_CORE();
  sys_timeouts_deinit();
  const bool reclaimed = reclaim();
  sys_timeouts_init();
  UNLOCK_TCPIP_CORE();
  return reclaimed;
#else
  return reclaim();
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
