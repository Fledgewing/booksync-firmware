// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Connections.h"
namespace booksync {
// Main-loop owner. A worker borrows a single bounded request and publishes only
// after joining. Retirement invalidates delivery before cancelling transport.
struct ConnectionWork {
  ConnectionCommand command{};
  ConnectionEntry entry{};
  std::array<char, 33> network{};
  uint8_t page = 0;
  ConnectionScene scene = ConnectionScene::WifiList;
};
class Connections {
 public:
  ~Connections() { entry_.clear(); }
  uint64_t open(bool privateConnection = false);
  void retire(uint64_t epoch);
  void read(ConnectionView& out) const { out = view_; }
  CommandStatus submit(ConnectionCommand, ConnectionEntry&);
  bool take(ConnectionWork&);
  bool publish(ConnectionCommand, const ConnectionView&);
  bool current(uint64_t epoch) const { return epoch && epoch == view_.epoch; }
  bool pending() const { return pending_; }
 private:
  ConnectionView view_{};
  ConnectionCommand command_{};
  ConnectionEntry entry_{};
  uint64_t epoch_ = 0;
  ConnectionScene originScene_ = ConnectionScene::WifiList;
  bool pending_ = false, running_ = false;
  void scene(ConnectionScene value) { view_.scene = value; ++view_.revision; }
};
static_assert(sizeof(Connections) <= 768);
}  // namespace booksync
