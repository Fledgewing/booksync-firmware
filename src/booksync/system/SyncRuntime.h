// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Delivery.h"
namespace booksync {
struct SyncContext {
  DeliveryTicket owner{};
  uint32_t now = 0;
  bool selected = false, credentials = false, activated = false, reading = true, wifi = false;
};
enum class SyncCompletion : uint8_t {
  Pending,
  Complete,
  More,
  Unavailable,
  SignInRequired,
  RateLimited,
  Unreachable,
  ServerBusy,
  Memory,
  Quarantined
};
struct SyncRuntimePorts {
  void* context = nullptr;
  // Main-loop admission and worker launch only; never performs network work.
  bool (*start)(void*, const SyncContext&) = nullptr;
  // Revoke admission; poll must wait for worker/client/storage quiescence.
  void (*cancel)(void*) = nullptr;
  SyncCompletion (*poll)(void*) = nullptr;
};
// Main-loop scheduling policy. observe/request are memory-only, including while
// a reader defers work. The ports own the one admitted worker and publication.
class SyncRuntime final {
 public:
  static constexpr uint32_t PeriodMs = 15 * 60 * 1000, RetryMs = 1000, BackoffMs = 60 * 1000;
  explicit SyncRuntime(SyncRuntimePorts ports) : ports_(ports) {}
  void observe(SyncContext);
  bool request(DeliveryTicket);
  void cancelRequest();
  void tick(SyncContext);
  bool running() const { return running_; }

 private:
  SyncRuntimePorts ports_;
  SyncContext current_{};
  DeliveryTicket active_{};
  uint32_t started_ = 0, retry_ = 0;
  bool signInRequired_ = false, backedOff_ = false;
  bool pending_ = false, running_ = false, canceled_ = false, scheduled_ = false, retrying_ = false, failed_ = false;
  static bool eligible(const SyncContext&);
  static bool same(DeliveryTicket, DeliveryTicket);
};
static_assert(sizeof(SyncRuntime) <= 128);
}  // namespace booksync
