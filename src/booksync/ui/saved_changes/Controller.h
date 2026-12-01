// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Library.h"
namespace booksync {
enum class SavedChangesScene : uint8_t {
  Status,
  Near,
  Full,
  Checking,
  Downgrade,
  Recovered,
  ResetConfirm,
  ResetDone,
  ResetFailed
};
class SavedChangesController {
 public:
  explicit SavedChangesController(Library& library) : library_(library) {}
  auto enterSaved(SavedChangesScene) -> void;
  auto pollSaved() -> bool;
  auto activateSaved(uint8_t) -> void;
  void back() { live_ = false; }
  bool live() const { return live_; }
  bool savedBooksRequested() const { return savedBooks_; }
  bool takeSavedAccount() {
    const bool requested = account_;
    account_ = false;
    return requested;
  }
  SavedChangesScene scene() const { return scene_; }
  SavedChangesView view() const { return value_; }
  uint8_t actions() const;

 private:
  Library& library_;
  SavedChangesView value_{};
  SavedChangesScene scene_ = SavedChangesScene::Status;
  bool live_ = false, savedBooks_ = false, syncRequested_ = false, account_ = false, resetRequested_ = false;
  auto adoptSaved() -> void;
};
static_assert(sizeof(SavedChangesController) <= 64);
}  // namespace booksync
