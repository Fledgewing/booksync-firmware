// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
namespace booksync {
enum class CardScene : uint8_t {
  Confirm,
  Preparing,
  Waiting,
  Active,
  Disconnect,
  Failed,
  Returning,
  Missing,
  ReadOnly,
  Full,
  Available,
  Checking,
  Help
};
enum class CardHost : uint8_t { Waiting, Active, Ejected, Detached, Error };
enum class CardAction : uint8_t {
  Start,
  Cancel,
  Disconnect,
  KeepConnected,
  ConfirmDisconnect,
  Check,
  PowerOff,
  UseSavedBooks,
  StorageHelp
};
enum class CardExit : uint8_t { None, Home, PowerOff };
struct CardView {
  uint64_t epoch = 0, revision = 0;
  CardScene scene = CardScene::Available;
  bool usb = false, open = false, owned = false;
  CardExit exit = CardExit::None;
};
struct CardRequest {
  uint64_t epoch = 0, revision = 0;
  CardAction action = CardAction::Cancel;
};
static_assert(sizeof(CardView) <= 24);
}  // namespace booksync
