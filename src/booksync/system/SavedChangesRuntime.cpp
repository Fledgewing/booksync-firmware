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
void savedChangesTick() {
  static bool bound = false;
  if (!bound) {
    bindSavedChanges(&service);
    bound = true;
  }
  if (networkAdmission().isReading() || !networkAdmission().storageIdle() || librarySyncBusy()) return;
  RenderLock lock;
  service.work();
}
void savedChangesSyncSettled(uint32_t confirmedChanges) { service.settled(confirmedChanges); }
}  // namespace booksync
