// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "RecoveryFixtureSetup.h"
#include <Logging.h>

#include <cstdio>
#include <cstdlib>

#include "activities/Activity.h"
#include "activities/settings/SettingsActivity.h"
#include "booksync/services/Connections.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/system/ConnectionsRuntime.h"

extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace connectionsNavigationScenario {
using namespace booksync;
inline void require(bool ok, const char* message) {
  if (ok) return;
  LOG_ERR("C1NAV", "Connections navigation FAIL: %s", message);
  std::fflush(nullptr);
  std::_Exit(85);
}
// Only the private-network device response is synthetic. Navigation, Library,
// admission, worker publication and the ordinary simulator Wi-Fi HAL stay real.
inline bool hardware(const ConnectionWork& work, ConnectionView& out) {
  if (work.command.action != ConnectionAction::Private) return false;
  out.scene = ConnectionScene::PrivateOff;
  return true;
}
inline bool tick() {
  if (!std::getenv("BOOKSYNC_CONNECTIONS_NAVIGATION")) return false;
  static unsigned frame = 0, stage = 0, hubSteps = 0;
  static bool ownedHub = false, privateRoute = false;
  using Button = MappedInputManager::Button;
  mappedInputManager.simulatorClearInputFrame();
  require(frame++ < 2400, "normal-menu route timed out");
  if (frame % 6) return true;
  const auto release = [](Button button) { mappedInputManager.simulatorInjectRelease(button); };
  const auto down = [&] { release(mappedInputManager.menuButton(Button::Down)); };
  switch (stage) {
    case 0:
      require(booksync::simulator::acknowledgeRecoveryNoticesForFixture(), "acknowledge optional setup notices");
      connectionScenarioPort(hardware);
      showHome(renderer, mappedInputManager, HalDisplay::FULL_REFRESH);
      ++stage;
      break;
    case 1:
      require(activityManager.isHomeActivity(), "Home opens before navigation");
      release(mappedInputManager.menuButton(Button::Right));
      ++stage;
      break;
    case 2:
      require(activityManager.isCurrentActivityNamed("Home menu"), "Home opens its normal menu");
      down();
      ++stage;
      break;
    case 3:
      down();
      ++stage;
      break;
    case 4:
      release(Button::Confirm);  // Home menu -> Settings, never a capture entry.
      ++stage;
      break;
    case 5:
      ownedHub = activityManager.isCurrentActivityNamed("BookSync device settings");
      require(ownedHub || activityManager.isCurrentActivityNamed("Settings"), "Settings opens from Home menu");
      LOG_INF("C1NAV", "Home -> Home menu -> %s", ownedHub ? "BookSync device settings" : "Settings");
      ++stage;
      break;
    case 6:
      if (ownedHub) {
        // C4 owns the hub. Its seven existing rows must be followed by Wi-Fi
        // and Private connection, before actions. Missing routes must FAIL.
        require(activityManager.isCurrentActivityNamed("BookSync device settings"), "owned hub remains open");
        const unsigned target = privateRoute ? 8 : 7;
        if (hubSteps < target) {
          down();
          ++hubSteps;
          break;
        }
      } else {
        require(activityManager.isCurrentActivityNamed("Settings"), "native Settings remains open");
        const auto* settings = static_cast<const SettingsActivity*>(activityManager.simulatorCurrentActivity());
        if (settings->simulatorCategoryIndex() != 3) {
          release(Button::Confirm);  // Tab band cycles to System.
          break;
        }
        const int target = privateRoute ? 6 : 5;
        if (settings->simulatorSelectedIndex() < target) {
          down();
          break;
        }
        require(settings->simulatorSelectedIndex() == target, "System connection row selected by buttons");
      }
      release(Button::Confirm);
      ++stage;
      break;
    case 7: {
      require(activityManager.isCurrentActivityNamed("Connections"),
              "Settings connection row must open Connections (including C4/X3)");
      static ConnectionView view;
      homeLibrary().readConnections(view);
      if (view.scene == ConnectionScene::NetworkWait || view.scene == ConnectionScene::WifiScan) break;
      require(privateRoute ? view.scene == ConnectionScene::PrivateOff : view.scene == ConnectionScene::WifiList,
              "normal menu opens the correct Connections destination");
      LOG_INF("C1NAV", "Normal menus -> Connections/%s PASS", privateRoute ? "private-off" : "wifi-list");
      release(Button::Back);
      ++stage;
      break;
    }
    case 8:
      require(activityManager.isCurrentActivityNamed(ownedHub ? "BookSync device settings" : "Settings"),
              "Connections Back returns to its Settings parent");
      if (!privateRoute) {
        privateRoute = true;
        // Pushed Connections preserves hub focus; native Settings preserves its
        // selected row. The next route therefore needs only one Down.
        stage = 6;
      } else {
        LOG_INF("C1NAV", "Connections navigation PASS: Home/menu/Settings/Wi-Fi and Private connection/Back");
        std::fflush(nullptr);
        std::_Exit(0);
      }
      break;
  }
  return true;
}
}  // namespace connectionsNavigationScenario
