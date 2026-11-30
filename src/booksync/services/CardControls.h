// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/CardControls.h"
#include "booksync/interface/Commands.h"
namespace booksync {
struct CardFacts {
  bool usb = false, present = false, writable = false, full = false, reading = false, drained = false;
  CardHost host = CardHost::Waiting;
  bool checked = true;
};
struct CardPorts {
  void* context = nullptr;
  void (*reserve)(void*, bool) = nullptr;
  bool (*start)(void*) = nullptr;
  bool (*disconnect)(void*) = nullptr;
  bool (*stop)(void*) = nullptr;
};
// Foreground owns a single transition at a time. Reserving storage revokes
// background work; only a proven drain can hand the volume to the host.
class CardControls {
 public:
  bool enterCard(CardFacts);
  CardView cardView() const { return view_; }
  CommandStatus submitCard(CardRequest);
  bool workCard(CardFacts, CardPorts);
  // Refuse retirement while the host can write, including USB suspend.
  bool retireCard(uint64_t, CardPorts);

 private:
  CardView view_{};
  CardScene helpReturn_ = CardScene::Available;
  uint64_t sequence_ = 0;
  bool reserved_ = false, stopPending_ = false;
  static CardScene cardAvailability(CardFacts);
};
static_assert(sizeof(CardControls) <= 48);
}  // namespace booksync
