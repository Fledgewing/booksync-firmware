// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "activities/Activity.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/services/SavedChanges.h"
#include "booksync/services/SyncOwner.h"
#include "booksync/storage/SavedChangesScan.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/system/NetworkPhase.h"
#include "booksync/system/SavedChangesScreen.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace savedChangesScenario {
using namespace booksync;
using namespace booksync::storage;
inline void require(bool ok, const char* what) {
  if (!ok) {
    LOG_ERR("C2", "Scenario failed: %s", what);
    std::_Exit(82);
  }
}
struct Runtime {
  LifecycleJournal journal{
      {"/.booksync/queue-c2.journal", "/.booksync/queue-c2.journal.tmp", "/.booksync/queue-c2.journal.bak"}};
  SavedChangesScan scanner;
  unsigned requests = 0;
  SavedChanges service{{this, inspect, sync, nullptr}};
  static bool inspect(void* raw, SavedChangesSummary& out) { return static_cast<Runtime*>(raw)->scanner.inspect(out); }
  static bool sync(void* raw) {
    ++static_cast<Runtime*>(raw)->requests;
    return true;
  }
  void fill(unsigned count) {
    while (journal.pending() < count) {
      uint64_t id = 0;
      require(journal.enqueue({0, "synthetic", "account", "book", "durable-capture", "checkpoint"}, id) ==
                  JournalResult::Ok,
              "enqueue");
    }
    service.settled();
  }
};
class ConfirmingAdapter final : public ServerAdapter {
 public:
  unsigned reconciled = 0;
  Capabilities capabilities() const override { return {}; }
  Snapshot cachedSnapshot() const override { return {}; }
  CommandStatus deliver(const SyncWriterToken&, Intent) override { return CommandStatus::Unavailable; }
  PhaseOutcome syncPhase(const SyncWriterToken&, const PhaseRequest& phase) override {
    if (phase.reconcile) ++reconciled;
    return PhaseOutcome::Confirmed;
  }
};
inline void capture(const char* directory, const char* name) {
  require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "render");
  RenderLock lock;
  std::filesystem::create_directories(directory);
  const auto path = std::filesystem::path(directory) / (std::string(name) + ".pgm");
  FILE* file = std::fopen(path.c_str(), "wb");
  require(file, "capture open");
  std::fprintf(file, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
  for (int y = 0; y < renderer.getScreenHeight(); ++y)
    for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, file);
  require(std::fclose(file) == 0, "capture close");
  if (const char* geometry = std::getenv("BOOKSYNC_KIT_GEOMETRY"))
    std::filesystem::copy_file(geometry, std::filesystem::path(directory) / (std::string(name) + ".geometry.txt"),
                               std::filesystem::copy_options::overwrite_existing);
}
inline bool tick() {
  const char* directory = std::getenv("BOOKSYNC_SAVED_CHANGES");
  if (!directory) return false;
  mappedInputManager.simulatorClearInputFrame();
  static Runtime runtime;
  static unsigned frame = 0, retiredPaints = 0;
  const auto f = frame++;
  {
    RenderLock lock;
    if (f == 0) {
      Storage.mkdir("/.booksync");
      require(runtime.journal.recover() == JournalResult::Ok, "recover");
      runtime.fill(18);
      require(runtime.journal.attempt(1, LifecyclePhase::Match) == JournalResult::Ok, "uncertain one");
      require(runtime.journal.attempt(2, LifecyclePhase::Match) == JournalResult::Ok, "uncertain two");
    }
    // First three states use the boot-composed production runtime, with real
    // SD records. Only remote confirmation is replaced for the owner phase.
    if (f >= 74) bindSavedChanges(&runtime.service);
    runtime.service.work();
  }
  auto key = [](MappedInputManager::Button button) { mappedInputManager.simulatorInjectRelease(button); };
  auto open = [&](SavedChangesScene scene = SavedChangesScene::Status) {
    showSavedChanges(renderer, mappedInputManager, offlineLibrary(), scene);
  };
  if (f == 8) showHomeSettings(renderer, mappedInputManager);
  if (f == 16 || f == 20) key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  if (f == 24) key(MappedInputManager::Button::Confirm);
  if (f == 32) {
    require(savedChangesScene() == SavedChangesScene::Status, "Settings reaches saved changes");
    require(!networkAdmission().isReading(), "non-reading saved-change admission");
    require(offlineLibrary().savedChanges().waiting == 18 && offlineLibrary().savedChanges().review == 2,
            "production runtime journal confirmed counts");
    capture(directory, "queue-status");
  }
  if (f == 36 || f == 56 || f == 88 || f == 108 || f == 124) key(MappedInputManager::Button::Back);
  if (f == 40) {
    RenderLock lock;
    runtime.fill(52);
  }
  if (f == 44 || f == 64 || f == 96) open();
  if (f == 52) {
    require(savedChangesScene() == SavedChangesScene::Near, "near capacity");
    capture(directory, "queue-near");
  }
  if (f == 60) {
    RenderLock lock;
    runtime.fill(64);
    uint64_t id = 999;
    require(runtime.journal.enqueue({0, "synthetic", "account", "book", "new", ""}, id) == JournalResult::Capacity &&
                id == 999,
            "full refuses without eviction");
  }
  if (f == 72) {
    require(savedChangesScene() == SavedChangesScene::Full, "full capacity");
    capture(directory, "queue-full");
  }
  if (f == 76) {
#if CROSSINK_APP_CAP_TOUCH
    if (mappedInputManager.hasTouch()) {
      int x = 0, y = 0;
      require(savedChangesControlCenter(1, x, y), "touch action");
      mappedInputManager.simulatorInjectTouchDown(x, y);
      mappedInputManager.simulatorInjectTouchRelease(x, y);
    } else
#endif
      key(MappedInputManager::Button::Confirm);
  }
  if (f == 84) {
    require(runtime.requests == 1 && savedChangesScene() == SavedChangesScene::Checking, "owner request, checking");
    capture(directory, "queue-reconcile");
  }
  if (f == 92) {
    RenderLock lock;
    static std::array<char, SyncOwner::ScratchBytes> scratch;
    ConfirmingAdapter adapter;
    SyncOwner owner(runtime.journal, adapter, "synthetic", "account", scratch.data(), scratch.size());
    require(owner.activate() == SyncResult::Ready, "sole owner");
    for (unsigned step = 0; step < 500 && runtime.journal.pending() > 2; ++step) {
      const auto result = owner.step();
      require(result == SyncResult::Advanced || result == SyncResult::Completed, "owner confirms or retains");
    }
    require(runtime.journal.pending() == 2 && adapter.reconciled == 2,
            "uncertain attempts reconciled before retirement");
    require(owner.deactivate() == SyncResult::Ready, "owner released");
    runtime.service.settled();
  }
  if (f == 104) {
    require(savedChangesScene() == SavedChangesScene::Recovered, "validated recovered capacity");
    capture(directory, "queue-recovered");
  }
  if (f == 112) open(SavedChangesScene::Downgrade);
  if (f == 120) capture(directory, "downgrade");
  if (f == 160) retiredPaints = savedChangesPaints();
  if (f == 172) {
    require(retiredPaints == savedChangesPaints(), "Back retires screen");
    require(runtime.journal.pending() == 2, "unconfirmed records preserved");
  }
  if (f == 176) {
    RenderLock lock;
    runtime.fill(64);
  }
  if (f == 180) open();
  if (f == 188) {
    require(savedChangesScene() == SavedChangesScene::Full, "saved books offered at capacity");
#if CROSSINK_APP_CAP_TOUCH
    if (mappedInputManager.hasTouch()) {
      int x = 0, y = 0;
      require(savedChangesControlCenter(2, x, y), "saved books touch action");
      mappedInputManager.simulatorInjectTouchDown(x, y);
      mappedInputManager.simulatorInjectTouchRelease(x, y);
    } else
#endif
      key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  }
  if (f == 190 && !mappedInputManager.hasTouch()) key(MappedInputManager::Button::Confirm);
  if (f == 196) require(activityManager.isCurrentActivityNamed("Library"), "full queue still opens saved Library");
  if (f == 200) key(MappedInputManager::Button::Back);
  if (f == 208) {
    require(activityManager.isCurrentActivityNamed("Settings"), "saved Library Back returns to Settings");
    require(runtime.journal.pending() == 64, "browsing never evicts pending records");
    LOG_INF("C2",
            "BookSync C2 PASS: 6 live service scenes, journal/owner transitions, Back; reset success awaits scope");
    std::_Exit(0);
  }
  return true;
}
}  // namespace savedChangesScenario
