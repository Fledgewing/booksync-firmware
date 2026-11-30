// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#ifdef SIMULATOR
#include <Logging.h>
#include <Memory.h>
#include <WifiCredentialStore.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <thread>

#include "activities/Activity.h"
#include "booksync/services/Connections.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/system/ConnectionsRuntime.h"
#include "booksync/system/ConnectionsScreen.h"
#include "booksync/system/NetworkPhase.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace connectionsScenario {
using namespace booksync;
using S = ConnectionScene;
using A = ConnectionAction;
inline std::atomic<unsigned> desired{0}, calls{0};
inline std::atomic<bool> releaseWorker{false}, typedPassword{false};
inline const char* names[] = {"wifi-list",      "wifi-empty",      "wifi-scan",    "wifi-hidden",     "wifi-password",
                              "wifi-joining",   "wifi-save",       "wifi-ready",   "wifi-failed",     "wifi-captive",
                              "wifi-forget",    "private-off",     "pair-loading", "pair-scan",       "pair-connected",
                              "pair-failed",    "pair-expired",    "relay",        "relay-regions",   "relay-empty",
                              "private-logout", "private-repair",  "network-wait", "network-refused", "network-recover",
                              "pair-checking",  "pair-unapproved", "pair-no-wifi"};
inline void require(bool ok, const char* message) {
  if (ok) return;
  LOG_ERR("C1", "Connections FAIL: %s", message);
  std::fflush(nullptr);
  std::_Exit(85);
}
// Synthetic hardware responses, never a Library/view fixture. Every result must
// travel through production admission, worker join, epoch validation and UI poll.
inline bool hardware(const ConnectionWork& work, ConnectionView& out) {
  ++calls;
  while (!releaseWorker.load() && networkAdmission().permitted()) std::this_thread::yield();
  const S target = S(desired.load());
  switch (work.command.action) {
    case A::Scan:
      if (target == S::NetworkRecover) {
        out.scene = S::NetworkRecover;
        return true;
      }
      return false;  // Real radio HAL scan over simulator APs.
    case A::Join:
      if (std::strcmp(work.entry.password.data(), "qwertyui") == 0) typedPassword.store(true);
      if (target == S::WifiCaptive) {
        out.scene = S::WifiCaptive;
        return true;
      }
      return false;  // Real join and existing Wi-Fi credential store.
    case A::Save:
    case A::SkipSave:
    case A::Forget:
      return false;
    case A::Private:
      out.paired = target == S::PairConnected || target == S::PrivateLogout || target == S::PrivateRepair;
      out.scene = out.paired ? S::PairConnected : S::PrivateOff;
      break;
    case A::Pair:
      out.scene = target == S::PairFailed    ? S::PairFailed
                  : target == S::PairNoWifi  ? S::PairNoWifi
                  : target == S::PairExpired ? S::PairExpired
                                             : S::PairScan;
      if (out.scene == S::PairScan) std::strcpy(out.link.data(), "https://login.tailscale.com/a/synthetic-approval");
      break;
    case A::Check:
      out.scene = target == S::PairUnapproved ? S::PairUnapproved : S::PairConnected;
      out.paired = out.scene == S::PairConnected;
      break;
    case A::Route:
      out.scene = S::Relay;
      break;
    case A::Regions:
      out.scene = target == S::RelayEmpty ? S::RelayEmpty : S::RelayRegions;
      out.regionCount = target == S::RelayEmpty ? 0 : 2;
      out.regions[0].id = 1;
      std::strcpy(out.regions[0].code.data(), "sea");
      out.regions[1].id = 2;
      std::strcpy(out.regions[1].code.data(), "lhr");
      break;
    case A::Region:
      out.scene = S::Relay;
      break;
    case A::Unpair:
      out.paired = false;
      out.scene = S::PrivateRepair;
      break;
    default:
      return false;
  }
  return true;
}
struct Parent final : Activity {
  Parent() : Activity("C1Parent", ::renderer, ::mappedInputManager) {}
  void onEnter() override {
    Activity::onEnter();
    requestUpdate();
  }
  void render(RenderLock&&) override {
    renderer.clearScreen();
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  }
};
inline void capture(const char* directory, const char* name) {
  require(networkDisplayReady(), "capture cannot borrow a parked framebuffer");
  require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "capture rendered");
  RenderLock lock;
  std::filesystem::create_directories(directory);
  const auto path = std::filesystem::path(directory) / (std::string(name) + ".pgm");
  FILE* f = std::fopen(path.c_str(), "wb");
  require(f, "capture open");
  std::fprintf(f, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
  for (int y = 0; y < renderer.getScreenHeight(); ++y)
    for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, f);
  require(std::fclose(f) == 0, "capture close");
}
inline bool tick() {
  const char* directory = std::getenv("BOOKSYNC_CONNECTIONS");
  if (!directory) return false;
  mappedInputManager.simulatorClearInputFrame();
  static unsigned frame = 0, state = 0, stage = 0, wait = 0, backCount = 0;
  static uint32_t began = millis();
  static ConnectionView view;
  static ConnectionEntry entry;
  static bool heldLease = false;
  if (++frame > 15000 || uint32_t(millis() - began) > 110000) require(false, "scenario deadline");
  if (frame == 1) {
    require(WIFI_STORE.addCredential("Reading room", ""), "seed saved AP in existing credential store");
    connectionScenarioPort(hardware);
    activityManager.replaceActivity(makeUniqueNoThrow<Parent>());
    return true;
  }
  if (wait) {
    --wait;
    return true;
  }
  auto& library = offlineLibrary();
  library.readConnections(view);
  if (state == 28) {
    static unsigned phase = 0, letter = 0, buttonFocus = 0;
    auto release = [](MappedInputManager::Button b) { mappedInputManager.simulatorInjectRelease(b); };
    auto tap = [&](unsigned control) {
#if CROSSINK_APP_CAP_TOUCH
      int x = 0, y = 0;
      require(connectionControl(control, x, y), "keyboard control has live geometry");
      mappedInputManager.simulatorInjectTouchDown(x, y);
      mappedInputManager.simulatorInjectTouchRelease(x, y);
#else
      (void)control;
      require(false, "touch input is unavailable on this profile");
#endif
    };
    if (phase == 0) {
      if (networkAdmission().busy()) return true;
      desired.store(0);
      setenv("CROSSPOINT_SIM_WIFI_CONNECT", "success", 1);
      showConnections(renderer, mappedInputManager, false);
      phase = 1;
      wait = 2;
    } else if (phase == 1 && view.scene == S::WifiList) {
      require(library.connectionCommand({view.epoch, view.revision, A::Choose, 1}, entry) == CommandStatus::Accepted,
              "keyboard flow chooses secured AP");
      phase = 2;
      wait = 2;
    } else if (phase == 2 && view.scene == S::WifiPassword) {
      if (mappedInputManager.hasTouch()) {
        if (letter < 8) {
          tap(10 + letter++);
          wait = 1;
        } else {
          capture(directory, "wifi-password-entered");
          phase = 3;
        }
      } else {
        // Two actions, then Show password, then qwerty keyboard controls.
        if (buttonFocus < 3 + letter) {
          release(mappedInputManager.menuButton(MappedInputManager::Button::Down));
          ++buttonFocus;
        } else if (letter < 8) {
          release(MappedInputManager::Button::Confirm);
          ++letter;
        } else {
          capture(directory, "wifi-password-entered");
          phase = 3;
        }
        wait = 1;
      }
    } else if (phase == 3) {
      if (mappedInputManager.hasTouch()) {
        tap(0);
        phase = 4;
      } else if (buttonFocus) {
        release(mappedInputManager.menuButton(MappedInputManager::Button::Up));
        --buttonFocus;
      } else {
        release(MappedInputManager::Button::Confirm);
        phase = 4;
      }
      wait = 1;
    } else if (phase == 4 && view.scene == S::WifiSave) {
      require(typedPassword.load(), "live keyboard supplies the exact password to the worker without logging it");
      require(library.connectionCommand({view.epoch, view.revision, A::SkipSave}, entry) == CommandStatus::Accepted,
              "Not now consumes password without saving");
      phase = 5;
      wait = 2;
    } else if (phase == 5 && view.scene == S::WifiReady) {
      release(MappedInputManager::Button::Back);
      phase = 6;
      wait = 2;
    } else if (phase == 6 && activityManager.isCurrentActivityNamed("C1Parent")) {
      LOG_INF("C1",
              "Connections PASS: 28 reachable states, Back, epoch retirement and live keyboard; Tailnet responses "
              "synthetic");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    return true;
  }
  if (stage == 0) {
    if (!activityManager.isCurrentActivityNamed("C1Parent")) return true;
    if (networkAdmission().busy()) return true;
    desired.store(state);
    releaseWorker.store(true);
    setenv("CROSSPOINT_SIM_WIFI_NETWORKS", state == 1 ? "none" : "Reading room:-40:open;Book nook:-50:secured", 1);
    setenv("CROSSPOINT_SIM_WIFI_CONNECT", state == 8 ? "fail" : "success", 1);
    const bool priv = state >= 11 && state <= 21 || state >= 25;
    showConnections(renderer, mappedInputManager, priv);
    stage = 1;
    wait = 2;
    return true;
  }
  if (stage == 10) {
    // Back through confirmations/child views until the real Activity stack
    // returns to its parent. Retirement races a worker for progress states.
    releaseWorker.store(true);
    if (heldLease) {
      releaseForegroundNetwork();
      heldLease = false;
    }
    setNetworkReading(false);
    if (activityManager.isCurrentActivityNamed("C1Parent")) {
      require(!view.epoch, "closed view must be retired");
      ++state;
      stage = 0;
      wait = 4;
      backCount = 0;
      return true;
    }
    require(++backCount < 20, "Back returns to parent");
    mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
    wait = 2;
    return true;
  }
  if (!activityManager.isCurrentActivityNamed("Connections") || !view.epoch) return true;
  const S target = S(state);
  if (view.scene == target && networkDisplayReady()) {
    capture(directory, names[state]);
    stage = 10;
    wait = 2;
    return true;
  }
  auto send = [&](A action, uint16_t choice = 0) {
    require(library.connectionCommand({view.epoch, view.revision, action, choice}, entry) == CommandStatus::Accepted,
            "live Library command accepted");
    wait = 2;
  };
  if (target == S::NetworkRefused && view.scene == S::WifiScan) {
    setNetworkReading(true);
    return true;
  }
  if (target == S::NetworkWait && view.scene == S::WifiScan && !heldLease && !networkAdmission().busy()) {
    require(acquireForegroundNetwork(TAILNET_JOB_TRANSFER), "competing admitted owner");
    heldLease = true;
    return true;
  }
  // Backend progress is held long enough to capture; C3's parked frame retains
  // the already painted loading message. Capture it before lending the buffer.
  if (view.scene == S::WifiList) {
    if (target == S::WifiForget)
      mappedInputManager.simulatorInjectPress(MappedInputManager::Button::Left);
    else if (target == S::WifiHidden)
      send(A::Hidden);
    else
      send(A::Choose, 1);
  } else if (view.scene == S::WifiPassword) {
    std::strcpy(entry.password.data(), "synthetic-not-a-secret");
    send(A::Join);
  } else if (view.scene == S::WifiSave)
    send(A::Save);
  else if (view.scene == S::WifiReady && target == S::WifiForget)
    send(A::ForgetPrompt);
  else if (view.scene == S::PrivateOff) {
    if (target == S::Relay || target == S::RelayRegions || target == S::RelayEmpty)
      send(A::Route);
    else
      send(A::Pair);
  } else if (view.scene == S::PairScan)
    send(A::Check);
  else if (view.scene == S::PairConnected && (target == S::PrivateLogout || target == S::PrivateRepair))
    send(A::UnpairPrompt);
  else if (view.scene == S::PrivateLogout && target == S::PrivateRepair)
    send(A::Unpair);
  else if (view.scene == S::Relay && (target == S::RelayRegions || target == S::RelayEmpty))
    send(A::Regions);
  return true;
}
}  // namespace connectionsScenario
#endif
