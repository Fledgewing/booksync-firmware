// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/updates/Panel.h"
namespace booksync {
void UpdatesPanel::enterUpdates() {
  memo_ = library_.updateView();
  menu_ = memo_.revision && memo_.canCheck && memo_.screen == UpdateScreen::Unavailable;
}
bool UpdatesPanel::pollUpdates() {
  const auto next = library_.updateView();
  if (next.revision == memo_.revision) return false;
  memo_ = next;
  if (!memo_.canCheck) menu_ = false;
  return true;
}
bool UpdatesPanel::dispatchUpdate(UpdateAction action) { return library_.updateCommand({action, memo_.revision}); }
uint8_t UpdatesPanel::updateChoices() const {
  if (menu_) return memo_.screen == UpdateScreen::Deferred ? 4 : 3;
  switch (memo_.screen) {
    case UpdateScreen::Install:
    case UpdateScreen::Restart:
    case UpdateScreen::RollbackProgress:
      return 0;
    case UpdateScreen::Unavailable:
    case UpdateScreen::Download:
    case UpdateScreen::Check:
    case UpdateScreen::Deferred:
      return 1;
    default:
      return 2;
  }
}
UpdateRoute UpdatesPanel::backUpdate() {
  if (!memo_.canLeave) return UpdateRoute::None;
  if (menu_ || !memo_.revision || !memo_.canCheck) return UpdateRoute::Close;
  if (dispatchUpdate(UpdateAction::Back)) menu_ = true;
  return UpdateRoute::None;
}
UpdateRoute UpdatesPanel::activateUpdate(unsigned index) {
  if (index >= updateChoices()) return UpdateRoute::None;
  if (menu_) {
    if (index == 2) return UpdateRoute::News;
    const auto action = index == 0 ? UpdateAction::Check : index == 1 ? UpdateAction::Return : UpdateAction::Install;
    if (dispatchUpdate(action)) menu_ = false;
    return UpdateRoute::None;
  }
  switch (memo_.screen) {
    case UpdateScreen::Ready:
      if (!index)
        dispatchUpdate(UpdateAction::Download);
      else if (dispatchUpdate(UpdateAction::Later))
        menu_ = true;
      break;
    case UpdateScreen::Download:
      dispatchUpdate(UpdateAction::Back);
      break;
    case UpdateScreen::Check:
      return backUpdate();
    case UpdateScreen::Space:
      if (!index) return UpdateRoute::StoragePage;
      if (dispatchUpdate(UpdateAction::Later)) menu_ = true;
      break;
    case UpdateScreen::Network:
      if (!index)
        dispatchUpdate(UpdateAction::Retry);
      else if (dispatchUpdate(UpdateAction::Later))
        menu_ = true;
      break;
    case UpdateScreen::Deferred:
      if (library_.submit(Intent::ResumeSavedReading) == CommandStatus::Accepted) return UpdateRoute::Book;
      return UpdateRoute::Home;
    case UpdateScreen::Confirm:
      dispatchUpdate(index ? UpdateAction::Confirm : UpdateAction::Later);
      break;
    case UpdateScreen::Signature:
      if (index)
        dispatchUpdate(UpdateAction::Download);
      else
        return backUpdate();
      break;
    case UpdateScreen::Root:
    case UpdateScreen::Board:
    case UpdateScreen::NoRollback:
      if (index)
        dispatchUpdate(UpdateAction::Check);
      else
        return backUpdate();
      break;
    case UpdateScreen::Layout:
      if (index) return UpdateRoute::Details;
      return backUpdate();
    case UpdateScreen::Interrupted:
      if (index)
        dispatchUpdate(UpdateAction::Check);
      else
        return UpdateRoute::Home;
      break;
    case UpdateScreen::Rollback:
      if (index)
        dispatchUpdate(UpdateAction::ConfirmReturn);
      else
        return backUpdate();
      break;
    case UpdateScreen::Success:
      return index ? UpdateRoute::News : UpdateRoute::Home;
    case UpdateScreen::Unavailable:
      return UpdateRoute::Close;
    default:
      break;
  }
  return UpdateRoute::None;
}
}  // namespace booksync
