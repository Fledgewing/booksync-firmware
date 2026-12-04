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
  uint64_t revision() const { return view_.revision; }
  void read(ConnectionView& out) const { out = view_; }
  CommandStatus submit(ConnectionCommand, ConnectionEntry&);
  bool take(ConnectionWork&);
  bool publish(ConnectionCommand, const ConnectionView&);
  bool current(uint64_t epoch) const { return epoch && epoch == view_.epoch; }
  bool pending() const { return pending_; }
  bool ready() const { return pending_ && ready_; }
  void painted(uint64_t epoch, uint64_t revision) {
    if (current(epoch) && revision == view_.revision) ready_ = true;
  }
  void waiting() {
    if (pending_ && view_.scene != ConnectionScene::NetworkWait) {
      ready_ = false;
      scene(ConnectionScene::NetworkWait);
    }
  }

 private:
  ConnectionView view_{};
  ConnectionCommand command_{};
  ConnectionEntry entry_{};
  uint64_t epoch_ = 0;
  ConnectionScene originScene_ = ConnectionScene::WifiList, forgetOrigin_ = ConnectionScene::WifiList;
  bool pending_ = false, running_ = false, ready_ = false;
  void scene(ConnectionScene value) {
    view_.scene = value;
    ++view_.revision;
  }
};
static_assert(sizeof(Connections) <= 768);
}  // namespace booksync
