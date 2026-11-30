// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>

#include "Commands.h"
namespace booksync {
enum class ConnectionHealth : uint8_t { Skipped, NoPortal, Captive, Unavailable };

enum class ConnectionScene : uint8_t {
  WifiList,
  WifiEmpty,
  WifiScan,
  WifiHidden,
  WifiPassword,
  WifiJoining,
  WifiSave,
  WifiReady,
  WifiFailed,
  WifiCaptive,
  WifiForget,
  PrivateOff,
  PairLoading,
  PairScan,
  PairConnected,
  PairFailed,
  PairExpired,
  Relay,
  RelayRegions,
  RelayEmpty,
  PrivateLogout,
  PrivateRepair,
  NetworkWait,
  NetworkRefused,
  NetworkRecover,
  PairChecking,
  PairUnapproved,
  PairNoWifi
};
enum class ConnectionAction : uint8_t {
  Scan,
  Hidden,
  Name,
  EditPassword,
  Choose,
  Join,
  Save,
  SkipSave,
  ForgetPrompt,
  Forget,
  Private,
  Pair,
  Check,
  Route,
  Regions,
  Region,
  UnpairPrompt,
  Unpair,
  Next,
  Back
};
enum class ConnectionRoute : uint8_t { Automatic, MatchLibrary, Fixed };
struct ConnectionNetwork {
  std::array<char, 33> name{};
  bool saved = false, secured = false;
};
struct ConnectionRegion {
  uint16_t id = 0;
  std::array<char, 8> code{};
};
struct ConnectionView {
  uint64_t epoch = 0, revision = 0;
  ConnectionScene scene = ConnectionScene::WifiList;
  std::array<ConnectionNetwork, 4> networks{};
  std::array<ConnectionRegion, 4> regions{};
  std::array<char, 33> network{};
  // Public, validated approval URL only. No passwords or private keys.
  std::array<char, 256> link{};
  uint8_t networkCount = 0, regionCount = 0, page = 0;
  uint16_t fixedRegion = 0;
  ConnectionRoute route = ConnectionRoute::MatchLibrary;
  bool more = false, wifi = false, paired = false, saved = false;
  // Reset in place: aggregate assignment materializes a >500-byte temporary
  // on embedded GCC even though the destination is already caller-owned.
  void clear() {
    epoch = revision = 0;
    scene = ConnectionScene::WifiList;
    for (unsigned i = 0; i < networks.size(); ++i) {
      networks[i].name.fill(0);
      networks[i].saved = networks[i].secured = false;
    }
    for (unsigned i = 0; i < regions.size(); ++i) {
      regions[i].id = 0;
      regions[i].code.fill(0);
    }
    network.fill(0);
    link.fill(0);
    networkCount = regionCount = page = 0;
    fixedRegion = 0;
    route = ConnectionRoute::MatchLibrary;
    more = wifi = paired = saved = false;
  }
};
struct ConnectionCommand {
  uint64_t epoch = 0, revision = 0;
  ConnectionAction action = ConnectionAction::Back;
  uint16_t choice = 0;
};
// Write-only transient input. Consumed and erased on acceptance AND refusal.
struct ConnectionEntry {
  std::array<char, 33> name{};
  std::array<char, 65> password{};
  void clear() {
    name.fill(0);
    password.fill(0);
  }
};
static_assert(sizeof(ConnectionView) <= 576);
static_assert(sizeof(ConnectionEntry) <= 100);
}  // namespace booksync
