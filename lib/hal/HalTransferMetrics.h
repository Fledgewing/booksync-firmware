// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#if BOOKSYNC_REFRESH_PROFILE
#include <atomic>
#if defined(ESP_PLATFORM)
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#else
#include <chrono>
#endif
#endif

// Opt-in, aggregate API counters. No paths, response text or account fields.
namespace hal_transfer_metrics {
enum class Kind : uint8_t { Read, Write, Open, Metadata, Seek, Close, Sync, Http, Count };
struct Snapshot {
  uint64_t calls[unsigned(Kind::Count)]{};
  uint64_t readBytes = 0, writeBytes = 0, receivedBytes = 0, storageUs = 0, httpUs = 0;
  uint64_t connections = 0, handshakes = 0;
};
#if BOOKSYNC_REFRESH_PROFILE
#if defined(ESP_PLATFORM)
inline uint64_t now() { return esp_timer_get_time(); }
inline uint32_t taskCpuMicros() {
  taskYIELD();
  TaskStatus_t status{};
  vTaskGetInfo(nullptr, &status, pdFALSE, eInvalid);
  return uint32_t(status.ulRunTimeCounter);
}
#else
inline uint32_t taskCpuMicros() { return 0; }
inline uint64_t now() {
  return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
#endif
inline std::atomic<uint64_t> calls[unsigned(Kind::Count)]{};
inline std::atomic<uint64_t> readBytes{}, writeBytes{}, receivedBytes{}, storageUs{}, httpUs{};
inline std::atomic<uint64_t> connectionCount{}, handshakeCount{};
inline void connections(uint32_t count, uint32_t tls) {
  connectionCount += count;
  handshakeCount += tls;
}
inline Snapshot snapshot() {
  Snapshot out;
  for (unsigned i = 0; i < unsigned(Kind::Count); ++i) out.calls[i] = calls[i].load();
  out.readBytes = readBytes.load();
  out.writeBytes = writeBytes.load();
  out.receivedBytes = receivedBytes.load();
  out.storageUs = storageUs.load();
  out.httpUs = httpUs.load();
  out.connections = connectionCount.load();
  out.handshakes = handshakeCount.load();
  return out;
}
class Call {
  Kind kind_;
  uint64_t at_ = now();
  bool active_ = true;

 public:
  explicit Call(Kind kind) : kind_(kind) { ++calls[unsigned(kind)]; }
  void bytes(size_t bytes) {
    if (kind_ == Kind::Read) readBytes += bytes;
    if (kind_ == Kind::Write) writeBytes += bytes;
    if (kind_ == Kind::Http) receivedBytes += bytes;
  }
  void finish() {
    if (!active_) return;
    active_ = false;
    const auto elapsed = now() - at_;
    if (kind_ == Kind::Http)
      httpUs += elapsed;
    else
      storageUs += elapsed;
  }
  ~Call() { finish(); }
};
#else
inline void connections(uint32_t, uint32_t) {}
inline Snapshot snapshot() { return {}; }
class Call {
 public:
  explicit Call(Kind) {}
  void bytes(size_t) {}
  void finish() {}
};
#endif
}  // namespace hal_transfer_metrics
