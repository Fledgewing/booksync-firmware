// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#ifdef SIMULATOR
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>
#include <WifiCredentialStore.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <thread>

#include "activities/Activity.h"
#include "booksync/services/Account.h"
#include "booksync/services/Connections.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/services/ServerAdapter.h"
#include "booksync/system/ConnectionsRegionNames.h"
#include "booksync/system/ConnectionsRuntime.h"
#include "booksync/system/ConnectionsScreen.h"
#include "booksync/system/LibrarySync.h"
#include "booksync/system/NetworkPhase.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace connectionsScenario {
using namespace booksync;
using S = ConnectionScene;
using A = ConnectionAction;
inline std::atomic<unsigned> desired{0}, calls{0};
inline bool credentialBorrowChecked = false;
inline std::atomic<bool> releaseWorker{false}, typedPassword{false}, limits{false};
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
      return false;  // Real join and existing Wi-Fi credential store.
    case A::Save:
    case A::SkipSave:
    case A::Forget:
      return false;
    case A::Private:
      out.route = ConnectionRoute::Automatic;
      out.paired = target == S::PairConnected || target == S::PrivateLogout || target == S::PrivateRepair;
      out.scene = out.paired ? S::PairConnected : S::PrivateOff;
      break;
    case A::Pair:
      out.scene = target == S::PairFailed    ? S::PairFailed
                  : target == S::PairNoWifi  ? S::PairNoWifi
                  : target == S::PairExpired ? S::PairExpired
                                             : S::PairScan;
      if (out.scene == S::PairScan) {
        std::strcpy(out.link.data(), "https://login.tailscale.com/a/synthetic-approval");
        if (limits.load()) {
          const auto length = std::strlen(out.link.data());
          std::memset(out.link.data() + length, 'x', out.link.size() - length - 1);
          out.link.back() = 0;
        }
      }
      break;
    case A::Check:
      out.scene = target == S::PairUnapproved ? S::PairUnapproved : S::PairConnected;
      out.paired = out.scene == S::PairConnected;
      break;
    case A::Route:
      out.route = ConnectionRoute::Automatic;
      out.scene = S::Relay;
      break;
    case A::Next:
      if (work.scene != S::RelayRegions) return false;
      [[fallthrough]];
    case A::Regions:
      out.scene = target == S::RelayEmpty ? S::RelayEmpty : S::RelayRegions;
      out.regionCount = target == S::RelayEmpty ? 0 : 2;
      out.regions[0].id = 1;
      std::strcpy(out.regions[0].code.data(), "one");
      out.regions[1].id = 2;
      std::strcpy(out.regions[1].code.data(), "two");
      if (limits.load()) {
        out.regionCount = out.regions.size();
        for (unsigned i = 2; i < out.regions.size(); ++i) {
          out.regions[i].id = i + 1;
          std::snprintf(out.regions[i].code.data(), out.regions[i].code.size(), "r%u", i + 1);
        }
        out.more = work.command.action != A::Next;
      }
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
  require(connectionControlsFit(), "rendered list/actions stay above the footer without overlap");
  if (std::strcmp(name, "pair-scan") == 0 || std::strcmp(name, "pair-unapproved") == 0) {
    int x = 0, y = 0;
    require(connectionControl(62, x, y), "pending approval retains an encoded sign-in QR on this profile");
    if (std::strcmp(name, "pair-scan") == 0) {
      int rowX = 0, rowY = 0;
      require(connectionControl(2, rowX, rowY) && rowY < y, "approval status appears above phone sign-in");
    }
  }
  if (std::strcmp(name, "wifi-hidden") == 0 || std::strcmp(name, "wifi-password") == 0) {
    int keyX = 0, keyY = 0, actionX = 0, actionY = 0;
    require(connectionControl(10, keyX, keyY) && connectionControl(0, actionX, actionY), "entry grid controls exist");
    require(mappedInputManager.hasTouch() ? keyY > actionY : keyY < actionY,
            "touch keyboard docks below actions; button keyboard stays inline above them");
  }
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
    require(std::strcmp(connectionRegionName("sea"), "Seattle") == 0 &&
                std::strcmp(connectionRegionName("lhr"), "London") == 0 &&
                std::strcmp(connectionRegionName("new"), "new") == 0,
            "Connections translates known region names and preserves unknown codes");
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
      buttonFocus = 3;  // Entry starts at the first inline key.
      wait = 2;
    } else if (phase == 2 && view.scene == S::WifiPassword) {
      if (!mappedInputManager.hasTouch()) {
        static unsigned layerStep = 0;
        if (layerStep < 5) {
          if (layerStep == 2)
            capture(directory, "wifi-password-symbols-page-two");
          else
            release(mappedInputManager.menuButton(layerStep == 0 || layerStep == 4
                                                      ? MappedInputManager::Button::Left
                                                      : MappedInputManager::Button::Right));
          ++layerStep;
          wait = 1;
          return true;
        }
      }
      if (mappedInputManager.hasTouch()) {
        if (letter < 8) {
          tap(10 + letter++);
          wait = 1;
        } else if (letter == 8) {
          tap(18);  // Add one extra character, then exercise the grid's delete.
          ++letter;
          wait = 1;
        } else if (letter == 9) {
          tap(29);
          ++letter;
          wait = 1;
        } else if (letter == 10) {
          tap(8);
          ++letter;
          wait = 1;
        } else if (letter == 11) {
          capture(directory, "wifi-password-reveal-synthetic");
          tap(8);
          ++letter;
          wait = 1;
        } else {
          capture(directory, "wifi-password-entered");
          // The gallery's password specimen shows entered, masked input.
          // Retain the real input frame after the live typing/delete checks.
          capture(directory, "wifi-password");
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
          // The gallery's password specimen shows entered, masked input.
          // Retain the real input frame after the live typing/delete checks.
          capture(directory, "wifi-password");
          phase = 3;
        }
        wait = 1;
      }
    } else if (phase == 3) {
      if (mappedInputManager.hasTouch()) {
        tap(39);  // Grid's checkmark submits the same write-only input.
        phase = 4;
      } else if (buttonFocus) {
        if (buttonFocus == 3) capture(directory, "wifi-password");  // Masked entry, first grid key focused.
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
      limits.store(true);
      desired.store(unsigned(S::PairScan));
      showConnections(renderer, mappedInputManager, true);
      phase = 7;
      wait = 2;
    } else if (phase == 7 && view.scene == S::PrivateOff) {
      release(MappedInputManager::Button::Confirm);  // Initial Turn on focus opens pairing.
      phase = 8;
      wait = 2;
    } else if (phase == 8 && view.scene == S::PairScan && networkDisplayReady()) {
      capture(directory, "pair-scan-long-link");
      desired.store(unsigned(S::PairUnapproved));
      release(MappedInputManager::Button::Confirm);
      phase = 16;
      wait = 2;
    } else if (phase == 16 && view.scene == S::PairUnapproved && networkDisplayReady()) {
      capture(directory, "pair-unapproved-long-link");
      desired.store(unsigned(S::PairConnected));
      release(MappedInputManager::Button::Confirm);  // Check approves through the worker.
      phase = 15;
      wait = 2;
    } else if (phase == 15 && view.scene == S::PairConnected) {
      release(MappedInputManager::Button::Confirm);  // Initial Done focus returns to the parent.
      phase = 9;
      wait = 2;
    } else if (phase == 9 && activityManager.isCurrentActivityNamed("C1Parent")) {
      desired.store(unsigned(S::RelayRegions));
      showConnections(renderer, mappedInputManager, true);
      phase = 10;
      wait = 2;
    } else if (phase == 10 && view.scene == S::PrivateOff) {
      require(library.connectionCommand({view.epoch, view.revision, A::Route, 0}, entry) == CommandStatus::Accepted,
              "full region page opens route");
      phase = 11;
    } else if (phase == 11 && view.scene == S::Relay) {
      require(library.connectionCommand({view.epoch, view.revision, A::Regions, 0}, entry) == CommandStatus::Accepted,
              "full region page opens through Library");
      phase = 12;
    } else if (phase == 12 && view.scene == S::RelayRegions) {
      capture(directory, "relay-regions-full-page");
      require(view.more && view.regionCount == view.regions.size(), "maximum page retains its Next action");
      require(library.connectionCommand({view.epoch, view.revision, A::Next, 0}, entry) == CommandStatus::Accepted,
              "region pagination command accepted");
      phase = 13;
    } else if (phase == 13 && view.scene == S::RelayRegions && view.page == 1) {
      capture(directory, "relay-regions-next-page");
      phase = 14;
    } else if (phase == 14 && !activityManager.isCurrentActivityNamed("C1Parent")) {
      release(MappedInputManager::Button::Back);
      wait = 2;
    } else if (phase == 14 && activityManager.isCurrentActivityNamed("C1Parent")) {
      LOG_INF("C1",
              "Connections PASS: 28 reachable states, Back, epoch retirement, live keyboard, bounded pages/links; "
              "Tailnet responses "
              "synthetic");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    return true;
  }
  if (stage == 0) {
    if (!activityManager.isCurrentActivityNamed("C1Parent")) return true;
    if (networkAdmission().busy()) return true;
    static Account probeAccount{defaultServerAdapter()};
    static bool configured = false;
    if (state == unsigned(S::WifiCaptive) && !configured) {
      const char* origin = std::getenv("BOOKSYNC_CONNECTIONS_LIBRARY_URL");
      require(origin && *origin, "local configured Library health server supplied");
      CredentialCapture credential;
      char secret[] = "synthetic-health-only";
      require(credential.capture(LoginKind::Acquisition, origin, "reader", secret, sizeof(secret) - 1),
              "capture synthetic configured Library connector");
      require(probeAccount.restoreLogin(credential, probeAccount.snapshot().ticket) == AuthError::None,
              "restore connector through production adapter");
      initializeLibrarySync(probeAccount, defaultServerAdapter());
      auto account = library.accountView();
      account.ticket = probeAccount.snapshot().ticket;
      account.service = 1;
      account.available = true;
      publishAccountView(account);
      require(library.selectService({account.ticket, 1}) == CommandStatus::Accepted,
              "persist selected Library service");
      configured = true;
    } else if (state == unsigned(S::WifiForget) && configured) {
      require(library.selectService({library.accountView().ticket, 0}) == CommandStatus::Accepted,
              "no configured Library means no subsequent portal requests");
    }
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
  if (target == S::WifiCaptive && view.scene == S::WifiJoining && connectionsBorrowingLogin()) {
    require(!drainLibrarySync(), "credential retirement waits for the health borrower to join");
    credentialBorrowChecked = true;
  }
  if (target == S::WifiCaptive && view.scene == S::WifiCaptive)
    require(credentialBorrowChecked, "live health request exercised credential retirement protection");
  if (target == S::WifiHidden && view.scene == target) {
    static unsigned letter = 0, keyFocus = 0, casePhase = 0;
    static uint32_t heldAt = 0;
    static constexpr unsigned nameKeys[] = {24, 8, 8, 17, 27, 25, 8, 8, 17};  // Book nook
    if ((letter == 0 && casePhase < 2) || (letter == 1 && casePhase < 4)) {
#if CROSSINK_APP_CAP_TOUCH
      int x = 0, y = 0;
      require(connectionControl(39, x, y), "case control is available");
      if (!(casePhase % 2)) {
        mappedInputManager.simulatorInjectTouchDown(x, y);
        heldAt = millis();
        ++casePhase;
      } else if (uint32_t(millis() - heldAt) >= 500) {
        // Allow this frame's production long-press handler to change case once.
        ++casePhase;
        wait = 0;
        return true;
      }
#else
      mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Right));
      casePhase += 2;
#endif
      return true;
    }
#if CROSSINK_APP_CAP_TOUCH
    if (heldAt) {
      int x = 0, y = 0;
      require(connectionControl(39, x, y), "case control remains available");
      mappedInputManager.suppressCurrentTouchContact();
      mappedInputManager.simulatorInjectTouchRelease(x, y);
      heldAt = 0;
      return true;
    }
#endif
    if (letter < sizeof(nameKeys) / sizeof(nameKeys[0])) {
      const unsigned key = nameKeys[letter];
#if CROSSINK_APP_CAP_TOUCH
      int x = 0, y = 0;
      require(connectionControl(10 + key, x, y), "name key is available");
      mappedInputManager.simulatorInjectTouchDown(x, y);
      mappedInputManager.simulatorInjectTouchRelease(x, y);
#else
      if (keyFocus != key) {
        mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(
            keyFocus < key ? MappedInputManager::Button::Down : MappedInputManager::Button::Up));
        keyFocus += keyFocus < key ? 1 : -1;
        return true;
      }
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
#endif
      ++letter;
      return true;
    }
    if (keyFocus) {
      mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Up));
      --keyFocus;
      return true;
    }
  }
  if (view.scene == target && networkDisplayReady()) {
    if (target == S::WifiReady || target == S::WifiSave || target == S::WifiCaptive)
      require(WiFi.status() == WL_CONNECTED && foregroundNetworkActive(),
              "published Wi-Fi result retains its actual foreground station lease");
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
