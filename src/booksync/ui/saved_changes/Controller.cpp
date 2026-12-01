// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/saved_changes/Controller.h"
namespace booksync {
void SavedChangesController::adoptSaved() {
  switch (value_.state) {
    case SavedChangesState::Near:
      scene_ = SavedChangesScene::Near;
      break;
    case SavedChangesState::Full:
      scene_ = SavedChangesScene::Full;
      break;
    case SavedChangesState::Checking:
      scene_ = SavedChangesScene::Checking;
      break;
    case SavedChangesState::Recovered:
      scene_ = SavedChangesScene::Recovered;
      break;
    default:
      scene_ = SavedChangesScene::Status;
      break;
  }
}
void SavedChangesController::enterSaved(SavedChangesScene scene) {
  live_ = true;
  savedBooks_ = syncRequested_ = account_ = resetRequested_ = false;
  value_ = library_.savedChanges();
  scene_ = scene;
  if (scene == SavedChangesScene::Status) {
    library_.savedChangesAction({value_.revision, SavedChangesAction::Refresh});
    adoptSaved();
  }
}
bool SavedChangesController::pollSaved() {
  if (!live_) return false;
  const auto next = library_.savedChanges();
  if (next.revision == value_.revision) return false;
  value_ = next;
  if (syncRequested_) {
    account_ = value_.state != SavedChangesState::Checking;
    syncRequested_ = false;
  }
  if (scene_ == SavedChangesScene::ResetConfirm || scene_ == SavedChangesScene::ResetFailed ||
      scene_ == SavedChangesScene::ResetDone) {
    if (resetRequested_ && value_.reset == SettingsResetState::Done)
      scene_ = SavedChangesScene::ResetDone;
    else if (resetRequested_ && value_.reset == SettingsResetState::Failed)
      scene_ = SavedChangesScene::ResetFailed;
  } else if (scene_ != SavedChangesScene::Downgrade)
    adoptSaved();
  return true;
}
uint8_t SavedChangesController::actions() const {
  return scene_ == SavedChangesScene::Checking || scene_ == SavedChangesScene::Recovered ||
                 scene_ == SavedChangesScene::ResetDone
             ? 1
             : 2;
}
void SavedChangesController::activateSaved(uint8_t choice) {
  if (!live_ || choice >= actions()) return;
  if (scene_ == SavedChangesScene::ResetDone) {
    back();
    return;
  }
  if (scene_ == SavedChangesScene::ResetConfirm || scene_ == SavedChangesScene::ResetFailed) {
    if (resetRequested_ && value_.reset == SettingsResetState::Pending) return;
    const bool reset = scene_ == SavedChangesScene::ResetConfirm ? choice == 1 : choice == 0;
    if (!reset) {
      back();
      return;
    }
    resetRequested_ =
        library_.savedChangesAction({value_.revision, SavedChangesAction::ResetSettings}) == CommandStatus::Accepted;
    return;
  }
  if (scene_ == SavedChangesScene::Downgrade) {
    if (choice == 0) {
      back();
      return;
    }
    adoptSaved();
    // Review is a request to the existing owner, never an unguarded replay.
  } else if (scene_ == SavedChangesScene::Full) {
    if (choice == 1) {
      savedBooks_ = true;
      back();
      return;
    }
  } else if (scene_ == SavedChangesScene::Near) {
    if (choice == 1) {
      back();
      return;
    }
  } else if (scene_ == SavedChangesScene::Checking || scene_ == SavedChangesScene::Recovered) {
    if (scene_ == SavedChangesScene::Recovered)
      library_.savedChangesAction({value_.revision, SavedChangesAction::DismissRecovered});
    back();
    return;
  }
  const auto action =
      scene_ == SavedChangesScene::Status && choice == 0 ? SavedChangesAction::Sync : SavedChangesAction::Review;
  syncRequested_ = library_.savedChangesAction({value_.revision, action}) == CommandStatus::Accepted;
}
}  // namespace booksync
