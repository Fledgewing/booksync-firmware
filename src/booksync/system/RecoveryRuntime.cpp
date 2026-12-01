// SPDX-License-Identifier: GPL-3.0-or-later
#include "RecoveryRuntime.h"

#include <Arduino.h>
#include <HalStorage.h>

#include <atomic>
#ifdef SIMULATOR
#include <chrono>
#include <cstdlib>
#include <cstring>
#endif
#include "NetworkPhase.h"
#include "Upgrade.h"
#include "Version.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/StorageStatus.h"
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
  RecoverySoftware software;
  const auto product = version::parseProduct(version::product());
  const char* source = version::sourceCommit();
  bool valid = product.valid && product.parts[0] <= 255 && product.parts[1] <= 255 && product.parts[2] <= 255;
  if (valid)
    for (unsigned i = 0; i < 40; ++i) {
      const char ch = source[i];
      const int digit = ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : -1;
      if (digit < 0) {
        valid = false;
        break;
      }
      if (i < 8) software.source = (software.source << 4) | unsigned(digit);
    }
  if (valid) {
    software.major = product.parts[0];
    software.minor = product.parts[1];
    software.patch = product.parts[2];
  } else
    software = {};
  software.profile = limited ? 1 : 2;
  service.boot(panic, nonce, resetCategory, limited, priorReaderInstallation(), software);
  bindRecovery(&service);
  bindStorageStatus([]() {
    // Foreground only. Do not query card geometry while a reader/USB/network
    // lease owns storage; unknown remains distinct from missing or full.
    if (activityManager.isReaderActivity() || activityManager.requiresExclusiveStorageLoop() || !networkDisplayReady())
      return StorageStatus{};
#ifdef SIMULATOR
    // Hardware-facts seam for live Storage presentation checks only. The real
    // Library, projector, screen, navigation and report store remain in use.
    if (const char* facts = std::getenv("BOOKSYNC_RECOVERY_STORAGE_FACTS")) {
      if (!std::strcmp(facts, "ready")) return projectStorageStatus(StorageCard::Ready, 59600000000ull, 24700000000ull);
      if (!std::strcmp(facts, "low")) return projectStorageStatus(StorageCard::Ready, 59600000000ull, 59000000000ull);
      if (!std::strcmp(facts, "missing")) return projectStorageStatus(StorageCard::Missing, 0, 0);
      return projectStorageStatus(StorageCard::Unknown, 59600000000ull, UINT64_MAX);
    }
#endif
    if (!Storage.ready()) {
#ifdef SIMULATOR
      // Native HAL has no startupError evidence; keep absence unknown.
      return StorageStatus{};
#else
      return projectStorageStatus(Storage.startupError() == HalStorage::StartupError::CardNotDetected
                                      ? StorageCard::Missing
                                      : StorageCard::Unknown,
                                  0, 0);
#endif
    }
    uint64_t used = 0;
#ifdef SIMULATOR
    // Native HAL returns UINT64_MAX for a failed query; the projector rejects it.
    used = Storage.usedBytes();
#else
    if (!Storage.usedBytes(used)) return projectStorageStatus(StorageCard::Unknown, Storage.totalBytes(), UINT64_MAX);
#endif
    const auto total = Storage.totalBytes();
    return projectStorageStatus(used <= total ? StorageCard::Ready : StorageCard::Unknown, total, used);
  });
}
void workRecovery() {
  if (activityManager.isReaderActivity() || activityManager.requiresExclusiveStorageLoop() || !networkDisplayReady())
    return;
  service.work();
  basic.store(service.basic(), std::memory_order_release);
}
bool basicRecoveryActive() { return basic.load(std::memory_order_acquire); }
}  // namespace booksync
