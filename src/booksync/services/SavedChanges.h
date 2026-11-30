// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Commands.h"
#include "booksync/interface/SavedChanges.h"
#include "booksync/storage/LifecycleJournal.h"
namespace booksync {
// Serialized caller accumulates durable outgoing journals only. Local source
// history is not outgoing work and must not be counted again after promotion.
struct SavedChangesSummary {
  uint32_t waiting = 0, review = 0;
  bool valid = true, near = false, full = false;
  void add(const storage::JournalUsage&, bool outgoing = true);
};
struct SavedChangesPorts {
  void* context = nullptr;
  bool (*inspect)(void*, SavedChangesSummary&) = nullptr;
  bool (*sync)(void*) = nullptr;                 // Request existing sole sync owner; no new writer.
  SettingsResetState (*reset)(void*) = nullptr;  // Done only after durable settings publication; reconcile uncertain barriers.
};
// One bounded command slot; UI methods never access storage. Work runs outside
// paint, only after the composition root excludes reading/network/storage work.
class SavedChanges final {
 public:
  explicit SavedChanges(SavedChangesPorts ports = {}) : ports_(ports) {}
  SavedChangesView savedChanges() const { return view_; }
  CommandStatus request(SavedChangesRequest);
  void work();
  void settled(uint32_t confirmedChanges = 0);  // Joined owner supplies durable retirement proof.
 private:
  SavedChangesPorts ports_;
  SavedChangesView view_{};
  SavedChangesAction pending_ = SavedChangesAction::Refresh;
  bool queued_ = true, syncing_ = false, pressured_ = false;
  uint32_t before_ = 0, confirmed_ = 0;
  void inspect();
};
static_assert(sizeof(SavedChanges) <= 96);
}  // namespace booksync
