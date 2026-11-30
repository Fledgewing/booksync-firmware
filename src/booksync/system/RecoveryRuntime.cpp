// SPDX-License-Identifier: GPL-3.0-or-later
#include "RecoveryRuntime.h"

#include <Arduino.h>

#include <atomic>
#ifdef SIMULATOR
#include <chrono>
#include <cstdlib>
#endif
#include "NetworkPhase.h"
#include "Upgrade.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/storage/RecoveryStore.h"
#ifndef SIMULATOR
#include <esp_random.h>
#endif
namespace booksync {
namespace {
// <=288 bytes static control/codec data; no task, second framebuffer or payload allocation.
storage::RecoveryStore store;
std::atomic<bool> basic{false};
Recovery service({nullptr, [](void*, RecoveryLedger& out) { return store.load(out); },
                  [](void*, const RecoveryLedger& value) { return store.save(value); },
                  [](void*, const RecoveryLedger& value) { return store.exportReports(value); },
                  [](void*) {
                    // Recovery changes only two volatile read policies, never the persisted settings
                    // object or security. Reader descendants and storage-exclusive screens refuse it.
                    return !activityManager.isReaderActivity() && !activityManager.requiresExclusiveStorageLoop() &&
                           networkDisplayReady();
                  }});
}  // namespace
void initializeRecovery(bool panic, uint8_t resetCategory) {
#ifdef SIMULATOR
  const uint32_t nonce = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count()) | 1u;
  // Simulator hardware-evidence seam only; store/commands/export stay production.
  if (std::getenv("BOOKSYNC_RECOVERY_TEST_PANIC")) panic = true;
#else
  const uint32_t nonce = esp_random() | 1u;
#endif
#if defined(FREEINK_FB_PSRAM) && FREEINK_FB_PSRAM
  constexpr bool limited = false;
#else
  constexpr bool limited = true;
#endif
  service.boot(panic, nonce, resetCategory, limited, priorReaderInstallation());
  bindRecovery(&service);
}
void workRecovery() {
  if (activityManager.isReaderActivity() || activityManager.requiresExclusiveStorageLoop() || !networkDisplayReady())
    return;
  service.work();
  basic.store(service.basic(), std::memory_order_release);
}
bool basicRecoveryActive() { return basic.load(std::memory_order_acquire); }
}  // namespace booksync
