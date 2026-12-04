// SPDX-License-Identifier: GPL-3.0-or-later
#include "Connections.h"

#include <cstring>
namespace booksync {
uint64_t Connections::open(bool privateConnection) {
  // Never alias a retired origin, even across repeated opens.
  if (epoch_ == UINT64_MAX) return 0;
  entry_.clear();
  view_.clear();
  view_.epoch = ++epoch_;
  view_.revision = 1;
  view_.scene = privateConnection ? ConnectionScene::PrivateOff : ConnectionScene::WifiList;
  pending_ = running_ = ready_ = false;
  return view_.epoch;
}
void Connections::retire(uint64_t epoch) {
  if (!current(epoch)) return;
  entry_.clear();
  view_.clear();
  command_ = {};
  pending_ = running_ = ready_ = false;
}
CommandStatus Connections::submit(ConnectionCommand command, ConnectionEntry& input) {
  using A = ConnectionAction;
  using S = ConnectionScene;
  const auto reject = [&]() {
    input.clear();
    return CommandStatus::Unavailable;
  };
  if (!current(command.epoch) || command.revision != view_.revision || pending_ || running_) return reject();
  bool work = false;
  S target = view_.scene;
  switch (command.action) {
    case A::Scan:
      if (target != S::WifiList && target != S::WifiEmpty && target != S::WifiFailed && target != S::WifiReady &&
          target != S::WifiCaptive && target != S::NetworkRecover && target != S::NetworkRefused)
        return reject();
      view_.page = 0;
      target = S::WifiScan;
      work = true;
      break;
    case A::Hidden:
      if (target != S::WifiList) return reject();
      target = S::WifiHidden;
      break;
    case A::EditPassword:
      if (target != S::WifiFailed || !view_.network[0]) return reject();
      target = S::WifiPassword;
      break;
    case A::Name:
      if (target != S::WifiHidden || !input.name[0] || input.name.back()) return reject();
      view_.network = input.name;
      view_.saved = false;
      target = S::WifiPassword;
      break;
    case A::Choose:
      if (target != S::WifiList || command.choice >= view_.networkCount) return reject();
      view_.network = view_.networks[command.choice].name;
      view_.saved = view_.networks[command.choice].saved;
      target = S::WifiPassword;
      break;
    case A::Join:
      if (target != S::WifiPassword && target != S::WifiHidden) return reject();
      if (target == S::WifiHidden) {
        if (!input.name[0] || input.name.back()) return reject();
        view_.network = input.name;
        view_.saved = false;
      }
      if (!view_.network[0] || input.password.back()) return reject();
      target = S::WifiJoining;
      work = true;
      break;
    case A::Save:
    case A::SkipSave:
      if (target != S::WifiSave) return reject();
      target = S::WifiJoining;
      work = true;
      break;
    case A::ForgetPrompt:
      if (target == S::WifiList) {
        if (command.choice >= view_.networkCount || !view_.networks[command.choice].saved) return reject();
        view_.network = view_.networks[command.choice].name;
        view_.saved = true;
      } else if (target != S::WifiReady || !view_.saved)
        return reject();
      forgetOrigin_ = target;
      target = S::WifiForget;
      break;
    case A::Forget:
      if (target != S::WifiForget) return reject();
      target = S::NetworkWait;
      work = true;
      break;
    case A::Private:
      target = S::NetworkWait;
      work = true;
      break;
    case A::Pair:
      if (target != S::PrivateOff && target != S::PrivateRepair && target != S::PairExpired &&
          target != S::PairFailed && target != S::PairNoWifi && target != S::NetworkRecover &&
          target != S::NetworkRefused)
        return reject();
      target = S::PairLoading;
      work = true;
      break;
    case A::Check:
      if (target != S::PairScan && target != S::PairUnapproved) return reject();
      target = S::PairChecking;
      work = true;
      break;
    case A::Route:
      if (target != S::PairConnected && target != S::PrivateOff && target != S::RelayRegions && target != S::RelayEmpty)
        return reject();
      target = S::NetworkWait;
      work = true;
      break;
    case A::Regions:
      if (target != S::Relay && target != S::RelayEmpty) return reject();
      view_.page = 0;
      target = S::NetworkWait;
      work = true;
      break;
    case A::Region:
      if (target != S::Relay && target != S::RelayRegions && target != S::RelayEmpty) return reject();
      if (target == S::Relay || target == S::RelayEmpty) {
        if (command.choice > 1) return reject();
      } else {
        bool found = false;
        for (unsigned i = 0; i < view_.regionCount; ++i) found |= view_.regions[i].id == command.choice;
        if (command.choice && !found) return reject();
      }
      target = S::NetworkWait;
      work = true;
      break;
    case A::UnpairPrompt:
      if (!view_.paired) return reject();
      target = S::PrivateLogout;
      break;
    case A::Unpair:
      if (target != S::PrivateLogout) return reject();
      target = S::NetworkWait;
      work = true;
      break;
    case A::Next:
      if (!view_.more || (target != S::WifiList && target != S::RelayRegions) || view_.page == 255) return reject();
      ++view_.page;
      target = target == S::WifiList ? S::WifiScan : S::NetworkWait;
      work = true;
      break;
    case A::Back:
      if (target == S::WifiForget)
        target = forgetOrigin_;
      else if (target == S::PrivateLogout)
        target = S::PairConnected;
      else if (target == S::RelayRegions || target == S::RelayEmpty)
        target = S::Relay;
      else if (target == S::Relay)
        target = view_.paired ? S::PairConnected : S::PrivateOff;
      else if (target == S::WifiHidden || target == S::WifiPassword)
        target = S::WifiList;
      else
        return reject();
      break;
    default:
      return reject();
  }
  if (work) {
    // Keep a newly entered password only until the backend has consumed Join.
    entry_.clear();
    entry_ = input;
    originScene_ = view_.scene;
    command_ = command;
    ready_ = false;
    pending_ = true;
  }
  input.clear();
  scene(target);
  return CommandStatus::Accepted;
}
bool Connections::take(ConnectionWork& out) {
  if (!pending_ || running_ || !view_.epoch) return false;
  out.command = command_;
  out.entry = entry_;
  out.network = view_.network;
  out.page = view_.page;
  out.scene = originScene_;
  entry_.clear();
  pending_ = false;
  running_ = true;
  return true;
}
bool Connections::publish(ConnectionCommand origin, const ConnectionView& value) {
  if (!running_ || !current(origin.epoch) || origin.revision != command_.revision || origin.action != command_.action ||
      origin.choice != command_.choice)
    return false;
  if (unsigned(value.scene) > unsigned(ConnectionScene::PairNoWifi) || unsigned(value.route) > 2) return false;
  if (value.link[0]) {
    for (char c : value.link) {
      if (!c) break;
      if (static_cast<unsigned char>(c) <= 32 || c == '\\') return false;
    }
  }
  if (value.networkCount > value.networks.size() || value.regionCount > value.regions.size() || value.network.back() ||
      value.link.back())
    return false;
  for (unsigned i = 0; i < value.networkCount; ++i)
    if (value.networks[i].name.back()) return false;
  for (unsigned i = 0; i < value.regionCount; ++i)
    if (value.regions[i].code.back()) return false;
  if (value.link[0] && std::strncmp(value.link.data(), "https://login.tailscale.com/", 28) != 0) return false;
  const auto epoch = view_.epoch, revision = view_.revision;
  view_ = value;
  view_.epoch = epoch;
  view_.revision = revision + 1;
  running_ = false;
  return true;
}
}  // namespace booksync
