// SPDX-License-Identifier: GPL-3.0-or-later
#include "SavedChanges.h"

#include <Logging.h>

#include <limits>
namespace booksync {
void SavedChangesSummary::add(const storage::JournalUsage& usage, bool outgoing) {
  if (!usage.entryLimit || !usage.byteLimit || usage.pending > usage.entryLimit || usage.bytes > usage.byteLimit ||
      usage.uncertain > usage.pending) {
    valid = false;
    return;
  }
  if (outgoing) {
    if (uint64_t(waiting) + review + usage.pending > UINT32_MAX) {
      valid = false;
      return;
    }
    waiting += usage.pending - usage.uncertain;
    review += usage.uncertain;
  }
  // Admission reserves a full checkpoint per record in bytes(). These bounds
  // describe occupied slots/bytes, never estimated logical reading events.
  full |= usage.pending == usage.entryLimit || usage.byteLimit - usage.bytes < 1051u;
  near |= uint32_t(usage.pending) * 5 >= uint32_t(usage.entryLimit) * 4 ||
          uint64_t(usage.bytes) * 5 >= uint64_t(usage.byteLimit) * 4;
}
CommandStatus SavedChanges::request(SavedChangesRequest request) {
  if (unsigned(request.action) > unsigned(SavedChangesAction::DismissRecovered) || request.revision != view_.revision ||
      queued_ || syncing_)
    return CommandStatus::Unavailable;
  if ((request.action == SavedChangesAction::ResetSettings && !ports_.reset) ||
      ((request.action == SavedChangesAction::Sync || request.action == SavedChangesAction::Review) && !ports_.sync))
    return CommandStatus::Unavailable;
  pending_ = request.action;
  queued_ = true;
  if (pending_ == SavedChangesAction::ResetSettings) view_.reset = SettingsResetState::Pending;
  ++view_.revision;
  return CommandStatus::Accepted;
}
void SavedChanges::inspect() {
  const uint32_t confirmed = confirmed_;
  confirmed_ = 0;  // One scan only, including failed scans; refresh cannot reuse delivery proof.
  SavedChangesSummary value;
  if (!ports_.inspect || !ports_.inspect(ports_.context, value) || !value.valid ||
      uint64_t(value.waiting) + value.review > UINT32_MAX) {
    view_.state = SavedChangesState::Unavailable;
    view_.waiting = view_.review = 0;
    LOG_ERR("BSQ", "Saved change counts unavailable; retained bytes untouched");
  } else {
    const bool wasRecovered = view_.state == SavedChangesState::Recovered;
    view_.waiting = value.waiting;
    view_.review = value.review;
    view_.state = value.full   ? SavedChangesState::Full
                  : value.near ? SavedChangesState::Near
                               : SavedChangesState::Ready;
    const uint64_t total = uint64_t(value.waiting) + value.review;
    if (!value.full && !value.near &&
        ((confirmed && pressured_ && total < before_ && before_ - total <= confirmed) ||
         (wasRecovered && total == before_)))
      view_.state = SavedChangesState::Recovered;
    pressured_ = value.full || value.near;
    before_ = value.waiting + value.review;
  }
  ++view_.revision;
}
void SavedChanges::work() {
  if (!queued_ || syncing_) return;
  queued_ = false;
  if (pending_ == SavedChangesAction::DismissRecovered) {
    if (view_.state == SavedChangesState::Recovered) view_.state = SavedChangesState::Ready;
    ++view_.revision;
  } else if (pending_ == SavedChangesAction::ResetSettings) {
    const auto result = ports_.reset ? ports_.reset(ports_.context) : SettingsResetState::Failed;
    const bool changed = view_.reset != result;
    view_.reset = result;
    if (view_.reset == SettingsResetState::Pending) queued_ = true;
    if (view_.reset == SettingsResetState::Failed) LOG_ERR("BSQ", "Settings reset not published");
    if (changed) ++view_.revision;
  } else if (pending_ == SavedChangesAction::Sync || pending_ == SavedChangesAction::Review) {
    if (ports_.sync && ports_.sync(ports_.context)) {
      syncing_ = true;
      view_.state = SavedChangesState::Checking;
      ++view_.revision;
    } else {
      LOG_ERR("BSQ", "Saved change sync unavailable");
      inspect();
    }
  } else
    inspect();
}
void SavedChanges::settled(uint32_t confirmedChanges) {
  confirmed_ = confirmedChanges;
  syncing_ = false;
  if (!(queued_ && pending_ == SavedChangesAction::ResetSettings)) pending_ = SavedChangesAction::Refresh;
  queued_ = true;
}
}  // namespace booksync
