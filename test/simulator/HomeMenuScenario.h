// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <thread>

#include "activities/Activity.h"
#include "booksync/services/Account.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/services/ServerAdapter.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/system/LibrarySync.h"
#include "booksync/system/NetworkPhase.h"
#include "booksync/system/ReadingGate.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace homeMenuScenario {
using namespace booksync;
// Exercise the real Library -> SyncRuntime -> admitted worker; only the private
// adapter is synthetic. No client, sockets, credentials or device access.
class Adapter final : public ServerAdapter {
 public:
  std::atomic<unsigned> calls{0};
  std::atomic<bool> release{false}, fail{false};
  Capabilities capabilities() const override { return {}; }
  Snapshot cachedSnapshot() const override { return {}; }
  AuthCapabilities authCapabilities() const override { return {true, true, true}; }
  AuthResult restoreLogin(const CredentialCapture&) override { return {AuthError::None, 1}; }
  CommandStatus deliver(const SyncWriterToken&, Intent) override { return CommandStatus::Unsupported; }
  SyncWorkResult synchronize(Account&, const SyncWorkRequest& request, SyncPublication&) override {
    ++calls;
    while (!release.load() && request.permitted()) std::this_thread::yield();
    return fail.load() ? SyncWorkResult::Unavailable : SyncWorkResult::Complete;
  }
};
inline void check(bool ok, const char* message) {
  if (ok) return;
  LOG_ERR("HMM", "Home menu FAIL: %s", message);
  std::fflush(nullptr);
  std::_Exit(1);
}
inline void capture(const char* directory, const char* name) {
  if (networkDisplayReady()) check(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "render");
  RenderLock lock;
  std::filesystem::create_directories(directory);
  auto path = std::filesystem::path(directory) / (std::string(name) + ".pgm");
  FILE* file = std::fopen(path.c_str(), "wb");
  check(file, "capture open");
  std::fprintf(file, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
  for (int y = 0; y < renderer.getScreenHeight(); ++y)
    for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, file);
  check(std::fclose(file) == 0, "capture close");
}
inline bool tick() {
  const char* directory = std::getenv("BOOKSYNC_HOME_MENU");
  if (!directory) return false;
  static unsigned frame = 0;
  static Adapter adapter;
  static Account account(adapter);
  static CredentialCapture credential;
  const unsigned f = frame++;
  using Button = MappedInputManager::Button;
  mappedInputManager.simulatorClearInputFrame();
  auto release = [](Button button) { mappedInputManager.simulatorInjectRelease(button); };
  if (f == 0) {
    char secret[] = "synthetic";
    check(credential.capture(LoginKind::Sync, "synthetic", "reader", secret, sizeof(secret) - 1), "capture login");
    check(account.restoreLogin(credential, account.snapshot().ticket) == AuthError::None, "restore login");
    AccountView view;
    view.ticket = account.snapshot().ticket;
    view.service = 1;
    view.available = view.syncSupported = view.syncReady = true;
    publishAccountView(view);
    initializeLibrarySync(account, adapter);
    showHome(renderer, mappedInputManager, HalDisplay::FULL_REFRESH);
  }
  if (f == 2) {
    // Let Home finish entering before priming the automatic first-service run.
    // A later launch then proves the menu intent triggered the existing worker.
    adapter.release.store(true);
    check(offlineLibrary().selectService({account.snapshot().ticket, 1}) == CommandStatus::Accepted, "initial service");
  }
  if (f == 4) {
    if (librarySyncBusy()) {
      --frame;
      return true;
    }
    check(adapter.calls.load() == 1, "initial automatic sync");
    adapter.calls.store(0);
    adapter.release.store(false);
    check(offlineLibrary().selectService({account.snapshot().ticket, 1}) == CommandStatus::Accepted, "same service");
    // The combined recovery slice offers optional setup on fresh cards. Close
    // it through real Back before opening the Home menu.
    if (activityManager.isCurrentActivityNamed("Recovery")) release(Button::Back);
  }
  if (f == 8) release(mappedInputManager.menuButton(Button::Right));
  if (f == 10) {
    capture(directory, "menu");
    if (std::getenv("BOOKSYNC_HOME_MENU_BEFORE")) {
      capture(directory, "sync-unavailable");
      // Continue the same input sequence: current main must fail Settings.
    }
  }
  if (f == 12 || f == 14) release(mappedInputManager.menuButton(Button::Down));
  if (f == 16) release(Button::Confirm);
  if (f == 20) {
    check(activityManager.isCurrentActivityNamed("BookSync device settings"), "owned device Settings opens");
    capture(directory, "device-settings");
  }
  if (f == 22) mappedInputManager.simulatorInjectPress(Button::Back);
  if (f == 23) release(Button::Back);
  if (f == 26) {
    check(activityManager.isCurrentActivityNamed("Home menu"), "owned Settings Back returns Home menu");
    check(adapter.calls.load() == 0, "no sync before user request");
    release(Button::Back);
  }
  if (f == 28) {
    check(activityManager.isHomeActivity(), "Home menu Back returns Home");
    release(mappedInputManager.menuButton(Button::Right));
  }
  if (f == 30 || f == 32 || f == 34) release(mappedInputManager.menuButton(Button::Down));
  // A child editor retires admission on exit; the foreground action must
  // readmit its own sync instead of leaving it queued indefinitely.
  if (f == 35) setNetworkReading(true);
  if (f == 36) release(Button::Confirm);
  if (f == 37) {
    check(offlineLibrary().syncStatus() == SyncStatus::Waiting, "queued status");
    capture(directory, "sync-starting");
  }
  if (f == 50) {
    check(offlineLibrary().syncStatus() == SyncStatus::Running, "running status");
    check(adapter.calls.load() == 1 && librarySyncBusy(), "Home starts existing sync worker exactly once");
    capture(directory, "sync-running");
    // Repeated activation while running must coalesce.
    release(Button::Confirm);
  }
  if (f == 54) adapter.release.store(true);
  if (f == 64) {
    check(offlineLibrary().syncStatus() == SyncStatus::Complete, "completion status");
    check(!librarySyncBusy() && adapter.calls.load() == 1, "sync settles without duplicate work");
    capture(directory, "sync-complete");
    adapter.fail.store(true);
    release(Button::Confirm);
  }
  if (f == 80) {
    check(offlineLibrary().syncStatus() == SyncStatus::Failed, "failure status");
    check(!librarySyncBusy() && adapter.calls.load() == 2, "failed sync settles");
    capture(directory, "sync-failed");
    check(offlineLibrary().selectService({account.snapshot().ticket, 0}) == CommandStatus::Accepted, "disable service");
    release(Button::Confirm);
  }
  if (f == 86) {
    check(adapter.calls.load() == 2, "unconfigured sync does not launch");
    capture(directory, "sync-not-connected");
    release(Button::Back);
  }
  if (f == 92) {
    check(activityManager.isHomeActivity(), "menu Back returns Home");
    LOG_INF("HMM", "Home menu PASS: Settings/back, Library worker, coalescing, result, failure, setup");
    std::fflush(nullptr);
    std::_Exit(0);
  }
  return true;
}
}  // namespace homeMenuScenario
