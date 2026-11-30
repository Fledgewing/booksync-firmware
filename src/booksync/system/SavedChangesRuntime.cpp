// SPDX-License-Identifier: GPL-3.0-or-later
#include "SavedChangesRuntime.h"

#include "LibrarySync.h"
#include "NetworkPhase.h"
#include "RemindersRuntime.h"
#include "activities/RenderLock.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/services/SavedChanges.h"
#include "booksync/storage/SavedChangesScan.h"
#include "booksync/storage/SettingsGeneration.h"
namespace booksync {
namespace {
storage::SavedChangesScan scanner;
bool inspect(void*, SavedChangesSummary& out) { return scanner.inspect(out); }
bool requestSavedSync(void*) { return offlineLibrary().submit(Intent::Sync) == CommandStatus::Accepted; }
SettingsResetState resetSettings(void*) {
  const auto result = storage::ownedSettings().reset();
  if (result == SettingsResetState::Done) {
    reloadOwnedSettings();
    reminderRuntime().reloadSettings();
  }
  return result;
}
SavedChanges service{{nullptr, inspect, requestSavedSync, resetSettings}};
}  // namespace
void savedChangesTick(uint32_t now) {
  static uint32_t retryAt = 0;
  static bool retrying = false;
  static bool bound = false;
  if (!bound) {
    bindSavedChanges(&service);
    bound = true;
  }
  if (networkAdmission().isReading() || !networkAdmission().storageIdle() || librarySyncBusy()) return;
  // A pending commit may need another selector write or directory barrier.
  // Reconcile slowly while retaining the same command and old cached values.
  if (retrying && static_cast<int32_t>(now - retryAt) < 0) return;
  RenderLock lock;
  service.work();
  retrying = service.savedChanges().reset == SettingsResetState::Pending && storage::ownedSettings().publishing();
  retryAt = now + 1000;
}
void savedChangesSyncSettled(uint32_t confirmedChanges) { service.settled(confirmedChanges); }
}  // namespace booksync
