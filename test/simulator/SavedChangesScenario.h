// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "RecoveryFixtureSetup.h"
#include <Logging.h>
#include <SDL.h>

#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <thread>

#include "CrossPointSettings.h"
#include "activities/Activity.h"
#include "booksync/services/Account.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/services/SyncOwner.h"
#include "booksync/storage/LayoutStore.h"
#include "booksync/storage/RemindersStore.h"
#include "booksync/storage/SettingsGeneration.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/system/CatalogScreen.h"
#include "booksync/system/LibrarySync.h"
#include "booksync/system/NetworkPhase.h"
#include "booksync/system/RemindersRuntime.h"
#include "booksync/system/SavedChangesScreen.h"
extern GfxRenderer renderer;
extern HalDisplay display;
extern MappedInputManager mappedInputManager;
namespace savedChangesScenario {
using namespace booksync;
using namespace booksync::storage;
constexpr PublishPaths Paths{"/.booksync/queue-c2.journal", "/.booksync/queue-c2.journal.tmp",
                             "/.booksync/queue-c2.journal.bak"};
inline void require(bool ok, const char* what) {
  if (!ok) {
    LOG_ERR("C2", "Scenario failed: %s", what);
    std::_Exit(82);
  }
}
// Reuse #112's production Library -> SyncRuntime -> admitted-worker fixture.
// Only the private remote adapter is synthetic; no UI model/service is replaced.
class ConfirmingAdapter final : public ServerAdapter {
 public:
  std::atomic<unsigned> calls{0}, reconciled{0};
  std::atomic<bool> prime{true}, release{false}, holdAdmission{true};
  std::array<char, SyncOwner::ScratchBytes> scratch{};  // Borrowed by the worker, never its task stack.
  Capabilities capabilities() const override { return {}; }
  Snapshot cachedSnapshot() const override { return {}; }
  AuthCapabilities authCapabilities() const override { return {true, true, true}; }
  AuthResult restoreLogin(const CredentialCapture&) override { return {AuthError::None, 1}; }
  CommandStatus deliver(const SyncWriterToken&, Intent) override { return CommandStatus::Unavailable; }
  bool recoverSyncCopies(DeliveryTicket) override { return prime.load() || !holdAdmission.load(); }
  PhaseOutcome syncPhase(const SyncWriterToken&, const PhaseRequest& phase) override {
    if (phase.reconcile) ++reconciled;
    return PhaseOutcome::Confirmed;
  }
  SyncWorkResult synchronize(Account&, const SyncWorkRequest& request, SyncPublication& publication) override {
    ++calls;
    if (prime.load()) return SyncWorkResult::Complete;  // Empty automatic startup run, before seeding records.
    while (!release.load() && request.permitted()) std::this_thread::yield();
    if (!request.permitted()) return SyncWorkResult::Unavailable;
    LifecycleJournal journal(Paths);
    require(journal.recover() == JournalResult::Ok, "worker journal recovery");
    SyncOwner owner(
        journal, *this, "synthetic", "account", scratch.data(), scratch.size(),
        [](SyncCheckpoint checkpoint, uint64_t, unsigned, void* context) {
          if (checkpoint == SyncCheckpoint::Finished) ++*static_cast<uint32_t*>(context);
        },
        &publication.confirmedChanges);
    require(owner.activate() == SyncResult::Ready, "sole admitted owner");
    for (unsigned step = 0; step < 500 && journal.pending() > 2; ++step) {
      if (!request.permitted()) return SyncWorkResult::Unavailable;
      const auto result = owner.step();
      require(result == SyncResult::Advanced || result == SyncResult::Completed, "owner confirms or retains");
    }
    require(journal.pending() == 2, "worker preserves two unconfirmed records");
    require(owner.deactivate() == SyncResult::Ready, "owner released");
    return SyncWorkResult::Unavailable;  // Remaining work is explicitly unconfirmed, never Complete.
  }
};
inline uint32_t hashFile(const char* path) {
  auto file = Storage.open(path, O_RDONLY);
  require(bool(file), "preserved file open");
  uint32_t hash = 2166136261u;
  char bytes[64];
  while (file.available()) {
    const int n = file.read(bytes, sizeof(bytes));
    require(n > 0, "preserved file read");
    for (int i = 0; i < n; ++i) hash = (hash ^ uint8_t(bytes[i])) * 16777619u;
  }
  require(file.close(), "preserved file close");
  return hash;
}
struct Runtime {
  ConfirmingAdapter adapter;
  Account account{adapter};
  CredentialCapture credential;
  LifecycleJournal journal{Paths};
  // Simulator-only static test workspace; no production task-stack payloads.
  RemindersStore reminderStore{{"/.booksync/reminders", "/.booksync/reminders.tmp", "/.booksync/reminders.bak"}};
  ReminderData reminderSeed{};
  ReminderList reminderList{};
  LayoutStore layout{
      {"/.booksync/home-layout.json", "/.booksync/home-layout.json.tmp", "/.booksync/home-layout.json.bak"},
      Layout::deviceClass(),
      nullptr,
      nullptr,
      true};
  HomePage page{};
  static constexpr const char* preservedPaths[] = {"/.booksync/home-layout.json", "/.booksync/reminders",
                                                   "/.booksync/queue-c2.journal", "/saved.txt",
                                                   "/.crosspoint/c2-preserved",   "/.booksync/c2-original-upgrade"};
  uint32_t preservedHashes[6]{};
  uint8_t nativeClock = 0, nativeOrientation = 0, nativeTimeout = 0;
  uint64_t accountEpoch = 0;
  uint32_t syncOwner = 0;
  void checkPreserved() {
    for (unsigned i = 0; i < 6; ++i)
      require(hashFile(preservedPaths[i]) == preservedHashes[i], "reset preserves original bytes");
    require(SETTINGS.clockFormat == nativeClock && SETTINGS.orientation == nativeOrientation &&
                SETTINGS.sleepTimeoutMinutes == nativeTimeout,
            "native preferences preserved");
    require(journal.recover() == JournalResult::Ok && journal.pending() == 2, "reset preserves pending work");
    require(account.snapshot().syncReady && account.snapshot().ticket.epoch == accountEpoch &&
                account.snapshot().syncOwner == syncOwner,
            "reset preserves restored sync sign-in and epoch");
  }
  void checkSettings(bool defaults) {
    layout.load();
    require(layout.project(0, page) && page.revision == (defaults ? 1u : 17u), "whole Home layout and widget options");
    reminderRuntime().list(reminderList);
    require(reminderList.count == 1 && reminderList.rows[0].fields.intervalMinutes == (defaults ? 20 : 45) &&
                reminderList.rows[0].fields.enabled == !defaults,
            "whole reminder defaults or previous values");
  }
  void fill(unsigned count) {
    require(!librarySyncBusy(), "producer excludes admitted worker");
    require(journal.recover() == JournalResult::Ok, "producer recovery");
    while (journal.pending() < count) {
      uint64_t id = 0;
      require(journal.enqueue({0, "synthetic", "account", "book", "durable-capture", "checkpoint"}, id) ==
                  JournalResult::Ok,
              "enqueue");
    }
  }
};
inline void capture(const char* directory, const char* name) {
  // On C3 the actual last prepainted Checking panel remains while the one
  // framebuffer is lent. No additional render is requested during that lease.
  if (networkDisplayReady()) require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "render");
  RenderLock lock;
  std::filesystem::create_directories(directory);
  const auto path = std::filesystem::path(directory) / (std::string(name) + ".pgm");
  FILE* file = std::fopen(path.c_str(), "wb");
  require(file, "capture open");
  std::fprintf(file, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
  // Presented pixels include gray separators, unlike the restored BW buffer.
  // Host-only scanline workspace; none of this enters the embedded image.
  display.presentIfNeeded();
  SDL_Renderer* panel = nullptr;
  for (uint32_t id = 1; id < 32; ++id)
    if (auto* window = SDL_GetWindowFromID(id))
      if (auto* candidate = SDL_GetRenderer(window)) panel = candidate;
  const int width = renderer.getScreenWidth(), height = renderer.getScreenHeight();
  int w = 0, h = 0;
  require(panel && !SDL_GetRendererOutputSize(panel, &w, &h) && w == width - 4 && h == height - 4 && w <= 1024,
          "presented panel dimensions");
  std::array<uint32_t, 1024> scanline{};
  for (int y = 0; y < height; ++y) {
    if (y >= 2 && y < height - 2) {
      SDL_Rect row{0, y - 2, w, 1};
      require(!SDL_RenderReadPixels(panel, &row, SDL_PIXELFORMAT_ARGB8888, scanline.data(), w * 4), "panel scanline");
    }
    for (int x = 0; x < width; ++x)
      std::fputc(x < 2 || x >= width - 2 || y < 2 || y >= height - 2 ? 255 : scanline[x - 2] & 255, file);
  }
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
  const auto rawFrame = frame++;
  const auto f = rawFrame < 176 ? rawFrame : rawFrame >= 304 ? rawFrame - 128 : UINT32_MAX;
  auto key = [](MappedInputManager::Button button) { mappedInputManager.simulatorInjectRelease(button); };
  auto open = [&] { showSavedChanges(renderer, mappedInputManager, offlineLibrary()); };
  auto activate = [&](uint8_t choice) {
#if CROSSINK_APP_CAP_TOUCH
    if (mappedInputManager.hasTouch()) {
      int x = 0, y = 0;
      require(savedChangesControlCenter(choice + 1, x, y), "touch action");
      mappedInputManager.simulatorInjectTouchDown(x, y);
      mappedInputManager.simulatorInjectTouchRelease(x, y);
      return;
    }
#endif
    if (choice)
      key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
    else
      key(MappedInputManager::Button::Confirm);
  };
  if (f == 0) {
    require(booksync::simulator::acknowledgeRecoveryNoticesForFixture(), "acknowledge optional setup notices");
    char secret[] = "synthetic";
    require(runtime.credential.capture(LoginKind::Sync, "synthetic", "reader", secret, sizeof(secret) - 1),
            "private login capture");
    require(runtime.account.restoreLogin(runtime.credential, runtime.account.snapshot().ticket) == AuthError::None,
            "private login restore");
    AccountView view;
    view.ticket = runtime.account.snapshot().ticket;
    view.service = 1;
    view.available = view.syncSupported = view.syncReady = true;
    publishAccountView(view);
    initializeLibrarySync(runtime.account, runtime.adapter);
    showHome(renderer, mappedInputManager, HalDisplay::FULL_REFRESH);
  }
  if (f == 2)
    require(offlineLibrary().selectService({runtime.account.snapshot().ticket, 1}) == CommandStatus::Accepted,
            "initial service");
  if (f == 4) {
    if (librarySyncBusy()) {
      --frame;
      return true;
    }
    require(runtime.adapter.calls.load() == 1, "automatic empty sync settled");
    runtime.adapter.calls.store(0);
    runtime.adapter.prime.store(false);
    require(offlineLibrary().selectService({runtime.account.snapshot().ticket, 1}) == CommandStatus::Accepted,
            "same service");
    RenderLock lock;
    Storage.mkdir("/.booksync");
    runtime.fill(20);
    runtime.reminderSeed.interval = 45;
    runtime.reminderSeed.enabled = true;
    require(runtime.reminderStore.save(runtime.reminderSeed), "seed custom reminders through real codec");
    reminderRuntime().reloadSettings();
    require(Storage.exists("/saved.txt"), "saved book seeded before boot indexing");
    require(runtime.journal.attempt(1, LifecyclePhase::Match) == JournalResult::Ok, "uncertain one");
    require(runtime.journal.attempt(2, LifecyclePhase::Match) == JournalResult::Ok, "uncertain two");
  }
  if (f == 8) showHomeSettings(renderer, mappedInputManager);
  // Widgets, Reminders, Device settings, Sync precede Saved changes.
  if (f >= 12 && f <= 21 && (f - 12) % 3 == 0)
    key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  if (f == 24) key(MappedInputManager::Button::Confirm);
  if (f == 32) {
    require(savedChangesScene() == SavedChangesScene::Status && !networkAdmission().isReading(),
            "Settings reaches admitted saved changes");
    require(offlineLibrary().savedChanges().waiting == 18 && offlineLibrary().savedChanges().review == 2,
            "production runtime confirmed counts");
    capture(directory, "queue-status");
  }
  if (f == 36 || f == 56 || f == 80 || f == 96 || f == 164) key(MappedInputManager::Button::Back);
  if (f == 40) {
    RenderLock lock;
    runtime.fill(52);
  }
  if (f == 44 || f == 64 || f == 108 || f == 180) open();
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
  if (f == 76 || f == 116) activate(0);
  if (f == 84) {
    require(runtime.adapter.calls.load() == 0, "deferred sync has not launched a worker");
    open();
  }
  if (f == 86) runtime.adapter.holdAdmission.store(false);
  if (f == 92) {
    if (!librarySyncBusy() || runtime.adapter.calls.load() != 1) {
      --frame;
      return true;
    }
    require(savedChangesScene() == SavedChangesScene::Checking, "prepainted Checking before admitted worker");
    capture(directory, "queue-reconcile");
  }
  if (f == 100) {
    if (librarySyncBusy()) {
      --frame;
      return true;
    }
  }
  if (f == 104) {
    require(activityManager.isCurrentActivityNamed("Home menu"), "Back drains worker and returns Settings");
    RenderLock lock;
    require(runtime.journal.recover() == JournalResult::Ok && runtime.journal.pending() == 64,
            "Back preserves all pending records");
    retiredPaints = savedChangesPaints();
  }
  if (f == 106) require(retiredPaints == savedChangesPaints(), "retired presentation never paints");
  if (f == 120) {
    if (!librarySyncBusy() || runtime.adapter.calls.load() != 2) {
      --frame;
      return true;
    }
  }
  if (f == 124) runtime.adapter.release.store(true);
  if (f == 128) {
    if (librarySyncBusy()) {
      --frame;
      return true;
    }
    RenderLock lock;
    require(runtime.journal.recover() == JournalResult::Ok && runtime.journal.pending() == 2 &&
                runtime.adapter.reconciled.load() == 2,
            "real joined owner confirms before retirement");
  }
  if (f == 136) {
    require(savedChangesScene() == SavedChangesScene::Recovered, "validated recovered capacity");
    capture(directory, "queue-recovered");
  }
  if (f == 140) activate(0);
  if (f == 148) key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  if (f == 152) key(MappedInputManager::Button::Confirm);
  if (f == 160) {
    require(savedChangesScene() == SavedChangesScene::Downgrade, "Settings reaches downgrade warning");
    capture(directory, "downgrade");
  }
  if (f == 172) {
    RenderLock lock;
    for (unsigned i = 0; i < 6; ++i) runtime.preservedHashes[i] = hashFile(Runtime::preservedPaths[i]);
    runtime.accountEpoch = runtime.account.snapshot().ticket.epoch;
    runtime.syncOwner = runtime.account.snapshot().syncOwner;
    runtime.nativeClock = SETTINGS.clockFormat;
    runtime.nativeOrientation = SETTINGS.orientation;
    runtime.nativeTimeout = SETTINGS.sleepTimeoutMinutes;
    runtime.checkSettings(false);
  }
  if (rawFrame == 176) key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  if (rawFrame == 180 || rawFrame == 200 || rawFrame == 216 || rawFrame == 248 || rawFrame == 284)
    key(MappedInputManager::Button::Confirm);
  if (rawFrame == 188) {
    require(savedChangesScene() == SavedChangesScene::ResetConfirm, "Settings reaches reset confirmation");
    capture(directory, "reset-confirm");
  }
  if (rawFrame == 192) activate(0);  // Keep settings.
  if (rawFrame == 196 || rawFrame == 212 || rawFrame == 244 || rawFrame == 300) {
    require(activityManager.isCurrentActivityNamed("Home menu"), "reset Back/Keep/Cancel returns Settings");
    RenderLock lock;
    runtime.checkPreserved();
    runtime.checkSettings(rawFrame == 300);
  }
  if (rawFrame == 208 || rawFrame == 292) key(MappedInputManager::Button::Back);
  if (rawFrame == 212) require(Storage.mkdir("/.booksync/settings-generation.tmp"), "block real selector staging");
  if (rawFrame == 224 || rawFrame == 256) activate(1);
  if ((rawFrame == 226 || rawFrame == 258) && !mappedInputManager.hasTouch()) key(MappedInputManager::Button::Confirm);
  if (rawFrame == 232 || rawFrame == 264) {
    require(savedChangesScene() == SavedChangesScene::ResetFailed, "real staging failure reaches reset-failed");
    RenderLock lock;
    runtime.checkPreserved();
    runtime.checkSettings(false);
    require(storage::ownedSettings().generation() == 0, "failure leaves old settings generation active");
    if (rawFrame == 232) {
      lock.unlock();
      capture(directory, "reset-failed");
    }
  }
  if (rawFrame == 236) activate(1);  // Cancel failure.
  if (rawFrame == 238 && !mappedInputManager.hasTouch()) key(MappedInputManager::Button::Confirm);
  if (rawFrame == 268) {
    const char* sd = std::getenv("CROSSPOINT_SIM_SD");
    require(sd && std::filesystem::remove(std::filesystem::path(sd) / ".booksync/settings-generation.tmp"),
            "remove staging fault");
    activate(0);  // Try again through the same Library command, not a fixture model.
  }
  if (rawFrame == 276) {
    require(savedChangesScene() == SavedChangesScene::ResetDone, "confirmed atomic reset reaches reset-done");
    {
      RenderLock lock;
      runtime.checkPreserved();
      runtime.checkSettings(true);
      storage::SettingsGeneration reboot;
      PublishPaths selected{};
      require(reboot.paths(storage::SettingsFile::Reminders, selected) && reboot.generation() == 1 &&
                  !Storage.exists(selected.current),
              "restart selects whole default generation");
    }
    capture(directory, "reset-done");
  }
  if (rawFrame == 280) activate(0);
  if (rawFrame == 288)
    require(savedChangesScene() == SavedChangesScene::ResetConfirm, "previous Done cannot complete a new confirmation");
  if (f == 176) {
    RenderLock lock;
    runtime.fill(64);
  }
  if (f == 188) activate(1);
  if (f == 190 && !mappedInputManager.hasTouch()) key(MappedInputManager::Button::Confirm);
  if (f == 196) require(activityManager.isCurrentActivityNamed("Library"), "full queue still opens saved Library");
  if (f == 200) key(MappedInputManager::Button::Back);
  if (f == 208) {
    require(activityManager.isCurrentActivityNamed("Home menu"), "saved Library Back returns to Settings");
    require(runtime.journal.pending() == 64, "browsing never evicts pending records");
  }
  if (f == 212) open();
  if (f == 220) activate(1);
  if (f == 222 && !mappedInputManager.hasTouch()) key(MappedInputManager::Button::Confirm);
  if (f == 228) {
    const auto* catalog = catalogSceneController();
    if (!catalog || catalog->catalogVisibleRows() != 1) {
      --frame;
      return true;
    }
    key(MappedInputManager::Button::Confirm);
  }
  if (f == 236) {
    if (!activityManager.isReaderActivity()) {
      --frame;
      return true;
    }
    require(networkAdmission().isReading(), "saved-book reading gate restored");
    require(runtime.journal.pending() == 64 && runtime.adapter.calls.load() == 2,
            "reading cannot evict or start another writer");
    LOG_INF("C2",
            "BookSync C2 PASS: 9 production-runtime scenes, admitted worker/owner, Back cancellation and saved-book "
            "reading; atomic settings-only reset, failure/Cancel/retry and preservation");
    std::_Exit(0);
  }
  return true;
}
}  // namespace savedChangesScenario
