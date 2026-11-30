// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Library.h"
namespace booksync {
enum class UpdateRoute : uint8_t { None, Close, Home, Book, StoragePage, Details, News };
// Presentation state only. Every install/result comes from Library; local state
// selects the settings menu or requests a real navigation destination.
class UpdatesPanel final {
 public:
  explicit UpdatesPanel(Library& library) : library_(library) {}
  auto enterUpdates() -> void;
  auto pollUpdates() -> bool;
  UpdateRoute activateUpdate(unsigned index);
  UpdateRoute backUpdate();
  const UpdateView& memo() const { return memo_; }
  bool updateMenu() const { return menu_; }
  uint8_t updateChoices() const;

 private:
  auto dispatchUpdate(UpdateAction) -> bool;
  Library& library_;
  UpdateView memo_{};
  bool menu_ = true;
};
}  // namespace booksync
