// SPDX-License-Identifier: GPL-3.0-or-later
#include "CardControls.h"

#include <Logging.h>
namespace booksync {
CardScene CardControls::cardAvailability(CardFacts f) {
  if (!f.checked) return CardScene::Checking;
  if (f.present && f.full) return CardScene::Full;
  return !f.present    ? CardScene::Missing
         : !f.writable ? CardScene::ReadOnly
         : f.full      ? CardScene::Full
         : f.usb       ? CardScene::Confirm
                       : CardScene::Available;
}
bool CardControls::enterCard(CardFacts f) {
  if (view_.owned || reserved_ || sequence_ == UINT64_MAX) return false;
  view_ = {};
  view_.epoch = ++sequence_;
  view_.revision = 1;
  view_.scene = cardAvailability(f);
  view_.usb = f.usb;
  view_.open = true;
  stopPending_ = false;
  return true;
}
CommandStatus CardControls::submitCard(CardRequest r) {
  if (!view_.open || !r.epoch || r.epoch != view_.epoch || r.revision != view_.revision)
    return CommandStatus::Unavailable;
  switch (r.action) {
    case CardAction::Start:
      if (!view_.usb || view_.scene != CardScene::Confirm) return CommandStatus::Unsupported;
      view_.scene = CardScene::Preparing;
      break;
    case CardAction::Disconnect:
      if (view_.scene != CardScene::Active) return CommandStatus::Unavailable;
      view_.scene = CardScene::Disconnect;
      break;
    case CardAction::KeepConnected:
      if (view_.scene != CardScene::Disconnect) return CommandStatus::Unavailable;
      view_.scene = CardScene::Active;
      break;
    case CardAction::ConfirmDisconnect:
      if (view_.scene != CardScene::Disconnect) return CommandStatus::Unavailable;
      stopPending_ = true;
      break;
    case CardAction::PowerOff:
      if (view_.owned || (view_.scene != CardScene::Missing && view_.scene != CardScene::Available))
        return CommandStatus::Unavailable;
      view_.exit = CardExit::PowerOff;
      view_.open = false;
      break;
    case CardAction::UseSavedBooks:
      if (view_.owned || view_.scene != CardScene::ReadOnly) return CommandStatus::Unavailable;
      view_.exit = CardExit::Home;
      view_.open = false;
      break;
    case CardAction::StorageHelp:
      if (view_.owned ||
          (view_.scene != CardScene::ReadOnly && view_.scene != CardScene::Full && view_.scene != CardScene::Available))
        return CommandStatus::Unavailable;
      helpReturn_ = view_.scene;
      view_.scene = CardScene::Help;
      break;
    case CardAction::Cancel:
      if (view_.scene == CardScene::Help) {
        view_.scene = helpReturn_;
        break;
      }
      if (view_.scene == CardScene::Returning) return CommandStatus::Unavailable;
      if (view_.owned) {
        if (view_.scene == CardScene::Waiting)
          stopPending_ = true;
        else if (view_.scene == CardScene::Disconnect)
          view_.scene = CardScene::Active;
        else
          view_.scene = CardScene::Disconnect;
      } else
        view_.open = false;
      break;
    case CardAction::Check:
      if (view_.owned || reserved_) return CommandStatus::Unavailable;
      view_.scene = CardScene::Available;
      break;
  }
  ++view_.revision;
  return CommandStatus::Accepted;
}
bool CardControls::workCard(CardFacts f, CardPorts p) {
  if (!view_.open) return false;
  if (stopPending_) {
    stopPending_ = false;
    if (view_.scene == CardScene::Disconnect && (!p.disconnect || !p.disconnect(p.context))) {
      LOG_ERR("BSC4", "Card host disconnect failed");
      return false;
    }
    if (!p.stop || !p.stop(p.context)) {
      LOG_ERR("BSC4", "Card flush failed; retaining host ownership");
      return false;
    }
    view_.scene = CardScene::Returning;
    ++view_.revision;
    return true;
  }
  if (view_.scene == CardScene::Preparing) {
    if (!f.usb || f.reading || !f.present || !f.writable || f.full || !p.reserve || !p.start) {
      view_.scene = CardScene::Failed;
      ++view_.revision;
      return true;
    }
    if (!reserved_) {
      p.reserve(p.context, true);
      reserved_ = true;
      return true;
    }
    if (!f.drained) return false;
    if (!p.start(p.context)) {
      LOG_ERR("BSC4", "Card handoff failed");
      p.reserve(p.context, false);
      reserved_ = false;
      view_.scene = CardScene::Failed;
    } else {
      view_.owned = true;
      view_.scene = CardScene::Waiting;
    }
    ++view_.revision;
    return true;
  }
  if (view_.owned && view_.scene != CardScene::Returning) {
    if (f.host == CardHost::Ejected || f.host == CardHost::Detached) {
      stopPending_ = true;
      return true;
    }
    if (f.host == CardHost::Error && view_.scene != CardScene::Disconnect) {
      view_.scene = CardScene::Disconnect;
      ++view_.revision;
      return true;
    }
    if (f.host == CardHost::Active && view_.scene == CardScene::Waiting) {
      view_.scene = CardScene::Active;
      ++view_.revision;
      return true;
    }
  } else if ((view_.scene == CardScene::Available || view_.scene == CardScene::Checking)) {
    const auto scene = cardAvailability(f);
    if (scene != view_.scene) {
      view_.scene = scene;
      ++view_.revision;
      return true;
    }
  }
  return false;
}
bool CardControls::retireCard(uint64_t epoch, CardPorts p) {
  if (!epoch || epoch != view_.epoch || (view_.owned && view_.scene != CardScene::Returning)) return false;
  if (reserved_ && p.reserve) p.reserve(p.context, false);
  reserved_ = false;
  view_ = {};
  stopPending_ = false;
  return true;
}
}  // namespace booksync
