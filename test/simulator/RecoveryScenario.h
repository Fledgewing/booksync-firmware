// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#ifdef SIMULATOR
#include <Logging.h>
#include <SDL.h>
#include <array>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "activities/Activity.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/system/RecoveryRuntime.h"
#include "booksync/system/RecoveryScreen.h"
#include "booksync/system/StorageScreen.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace recoveryScenario {
using namespace booksync;
inline void require(bool ok, const char* why) {
  if (!ok) {
    LOG_ERR("C5", "%s", why);
    std::fflush(nullptr);
    std::_Exit(85);
  }
}
inline const char* name(RecoveryScene scene) {
  static constexpr const char* names[] = {"crash-summary",   "crash-empty", "diagnostics",   "export-confirm",
                                          "export-progress", "export-done", "export-failed", "recovery-start",
                                          "report-clear",    "first-run",   "upgrade-news",  "recovery-active"};
  return names[unsigned(scene)];
}
inline void capture(const char* directory, const char* label) {
  require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "capture render");
  RenderLock lock;
  std::filesystem::create_directories(directory);
  const auto path = std::filesystem::path(directory) / (std::string(label) + ".pgm");
  FILE* out = std::fopen(path.c_str(), "wb");
  require(out, "capture file");
  std::fprintf(out, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
  // Capture the presented panel, not the restored monochrome working buffer.
  display.presentIfNeeded();
  SDL_Renderer* panel = nullptr;
  for (uint32_t id = 1; id < 32; ++id)
    if (auto* window = SDL_GetWindowFromID(id))
      if (auto* candidate = SDL_GetRenderer(window)) panel = candidate;
  const int width = renderer.getScreenWidth(), height = renderer.getScreenHeight();
  int w = 0, h = 0;
  require(panel && !SDL_GetRendererOutputSize(panel, &w, &h) && w == width - 4 && h == height - 4 && w <= 1024,
          "native panel dimensions");
  // Host-only scanline; absent from every embedded build.
  std::array<uint32_t, 1024> scanline{};
  for (int y = 0; y < height; ++y) {
    if (y >= 2 && y < height - 2) {
      SDL_Rect row{0, y - 2, w, 1};
      require(!SDL_RenderReadPixels(panel, &row, SDL_PIXELFORMAT_ARGB8888, scanline.data(), w * 4), "native panel pixels");
    }
    for (int x = 0; x < width; ++x)
      std::fputc(x < 2 || x >= width - 2 || y < 2 || y >= height - 2 ? 255 : scanline[x - 2] & 255, out);
  }
  std::fclose(out);
}
inline void press(unsigned control) {
#if CROSSINK_APP_CAP_TOUCH
  if (mappedInputManager.hasTouch()) {
    int x = 0, y = 0;
    require(recoveryControlCenter(control, x, y), "live action bounds");
    mappedInputManager.simulatorInjectTouchDown(x, y);
    mappedInputManager.simulatorInjectTouchRelease(x, y);
    return;
  }
#endif
  if (control == 1) {
    // Focus is changed on its own frame by callers on button profiles.
    mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  } else
    mappedInputManager.simulatorInjectRelease(control == 2 ? MappedInputManager::Button::Back
                                                           : MappedInputManager::Button::Confirm);
}
inline void storageBack() {
#if CROSSINK_APP_CAP_TOUCH
  if (mappedInputManager.hasTouch()) {
    int x = 0, y = 0;
    require(storageBackCenter(x, y), "live Storage Back bounds");
    mappedInputManager.simulatorInjectTouchDown(x, y);
    mappedInputManager.simulatorInjectTouchRelease(x, y);
    return;
  }
#endif
  mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
}
inline bool tick() {
  const char* directory = std::getenv("BOOKSYNC_RECOVERY_CAPTURES");
  if (!directory) return false;
  const char* mode = std::getenv("BOOKSYNC_RECOVERY_MODE");
  require(mode, "mode");
  static unsigned frame = 0;
  const unsigned f = frame++;
  mappedInputManager.simulatorClearInputFrame();
  auto& library = homeLibrary();
  const auto view = library.recoveryView();
  if (!std::strcmp(mode, "upgrader")) {
    if (f == 10) {
      require(!view.live && activityManager.isHomeActivity(), "retained B2 notice precedes Home news");
      int x = 0, y = 0;
#if CROSSINK_APP_CAP_TOUCH
      if (mappedInputManager.hasTouch()) {
        require(noticeControlCenter(2, x, y), "retained notice Back target");
        mappedInputManager.simulatorInjectTouchDown(x, y);
        mappedInputManager.simulatorInjectTouchRelease(x, y);
      } else
#endif
        mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
    }
    if (f == 30) {
      require(view.live && view.scene == RecoveryScene::News, "upgrade news appears only after returning to Home");
      capture(directory, "upgrade-news");
      press(2);
    }
    if (f == 50) {
      require(activityManager.isHomeActivity() && !library.recoveryNoticePending(),
              "news checkpoint returns Home once");
      capture(directory, "back");
      LOG_INF("C5", "BookSync C5 PASS: retained upgrade notice then Home-only news and durable dismissal");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    return true;
  }
  if (!std::strcmp(mode, "persisted")) {
    if (f == 10) {
      require(!view.live && !library.recoveryNoticePending(), "normal reboot keeps setup/news checkpoint");
      require(!basicRecoveryActive(), "basic policy expires on next normal boot");
      require(activityManager.isHomeActivity(), "normal reboot reaches Home without recovery overlay");
      capture(directory, "normal-reboot");
      LOG_INF("C5", "BookSync C5 PASS: durable setup/news, report persistence and normal-font policy after reboot");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    return true;
  }
  if (!std::strcmp(mode, "storage-preview")) {
    const char* facts = std::getenv("BOOKSYNC_RECOVERY_STORAGE_FACTS");
    require(facts, "Storage preview has synthetic hardware facts");
    if (f == 10) {
      require(view.live && view.scene == RecoveryScene::FirstRun, "preview starts with real first-run service");
      press(2);
    }
    if (f == 25) showHomeSettings(renderer, mappedInputManager);
    if (f >= 30 && f <= 54 && (f - 30) % 2 == 0)
      mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
    if (f == 65) capture(directory, "settings-entry");
    if (f == 70) mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
    if (f == 85) {
      require(activityManager.isCurrentActivityNamed("Storage"), "preview opens production Settings Storage");
      const auto status = library.storageStatus();
      const bool ready = !std::strcmp(facts, "ready");
      const bool low = !std::strcmp(facts, "low");
      require(status.needsAttention == !ready && status.spaceKnown == (ready || low),
              "projected attention and size certainty");
      require(ready || low                     ? status.card == StorageCard::Ready
              : !std::strcmp(facts, "missing") ? status.card == StorageCard::Missing
                                               : status.card == StorageCard::Unknown,
              "projected card evidence");
      if (ready || low)
        require(status.totalBytes == 59600000000ull && status.freeBytes == (ready ? 34900000000ull : 600000000ull),
                "decimal fixture facts preserved");
      if (!std::strcmp(facts, "unknown"))
        require(status.totalBytes == 59600000000ull, "known total survives free-space failure");
      capture(directory, "storage");
      storageBack();
    }
    if (f == 105) {
      require(activityManager.isCurrentActivityNamed("Home menu") && !view.live,
              "Storage preview Back returns Settings");
      capture(directory, "back");
      LOG_INF("C5", "BookSync C5 PASS: Storage presentation facts=%s; production Library/projector/screen and Back",
              facts);
      std::fflush(nullptr);
      std::_Exit(0);
    }
    return true;
  }
  static uint32_t seen = 0;
  static unsigned captures = 0;
  // Observe real service transitions (including the synchronous progress paint).
  if (view.live && view.revision != seen) {
    seen = view.revision;
    capture(directory, name(view.scene));
    ++captures;
    if (!std::strcmp(mode, "progress-back") && view.scene == RecoveryScene::ExportProgress) press(2);
  }
  if (!std::strcmp(mode, "storage") && f >= 112) {
    static RecoveryView failed;
    static std::string ledger;
    const auto sd = std::filesystem::path(std::getenv("CROSSPOINT_SIM_SD"));
    const auto readLedger = [&]() {
      std::ifstream input(sd / ".booksync/recovery.v2", std::ios::binary);
      require(input.good(), "read original report ledger");
      return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    };
    if (f == 112) {
      require(view.live && view.scene == RecoveryScene::ExportFailed && view.reports == 1, "real card export failure");
      failed = view;
      ledger = readLedger();
    }
#if !CROSSINK_APP_CAP_TOUCH
    if (f == 115)
      mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
#endif
    if (f == 118) press(1);
    if (f == 128) {
      require(activityManager.isCurrentActivityNamed("Storage"), "failed export opens device Storage child");
      const auto storage = library.storageStatus();
      require(storage.card == StorageCard::Ready && storage.spaceKnown && storage.freeBytes <= storage.totalBytes,
              "real HAL card and free-space status published by Library");
      require(view.owner == failed.owner && view.revision == failed.revision && view.reports == 1,
              "Storage does not retire or change failed report");
      require(readLedger() == ledger, "Storage is read only");
      capture(directory, "storage");
      storageBack();
    }
    if (f == 138) {
      require(activityManager.isCurrentActivityNamed("Recovery") && view.scene == RecoveryScene::ExportFailed &&
                  view.owner == failed.owner && view.revision == failed.revision && view.reports == 1,
              "Storage Back restores exact failed report with Try again");
      require(readLedger() == ledger, "Back keeps original report bytes");
      capture(directory, "storage-back");
    }
    if (f == 145) require(std::filesystem::remove(sd / "BookSync/recovery"), "repair simulated export directory");
    if (f == 150) press(0);
    if (f == 165) {
      require(view.scene == RecoveryScene::ExportDone && view.reports == 1, "Try again exports original report");
      require(readLedger() == ledger, "retry keeps original report ledger");
      capture(directory, "retry-done");
      press(2);
    }
    if (f == 180) press(2);
    if (f >= 200 && f <= 212 && (f - 200) % 3 == 0)
      mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
    if (f == 218) capture(directory, "settings-storage-entry");
    if (f == 220) mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
    if (f == 230) {
      require(activityManager.isCurrentActivityNamed("Storage"), "Settings opens same Storage screen");
      capture(directory, "settings-storage");
      storageBack();
    }
    if (f == 245) {
      require(activityManager.isCurrentActivityNamed("Home menu") && !view.live, "Storage Back returns Settings");
      capture(directory, "back");
      LOG_INF("C5",
              "BookSync C5 PASS: live failed export -> Storage -> exact failure -> successful Try again; Settings "
              "Storage Back");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    return true;
  }
  if (f == 10) require(view.live && view.scene == RecoveryScene::FirstRun, "fresh Home offers optional setup");
  if (f == 12) press(2);
  if (f == 25) {
    require(activityManager.isHomeActivity(), "welcome Back returns Home");
    showHomeSettings(renderer, mappedInputManager);
  }
  const bool basicBack = !std::strcmp(mode, "basic-back");
  const bool activeBack = !std::strcmp(mode, "active-back");
  const bool clearBack = !std::strcmp(mode, "clear-back");
  const bool confirmBack = !std::strcmp(mode, "confirm-back");
  const bool progressBack = !std::strcmp(mode, "progress-back");
  // Combined menu adds Device settings, Sync and the three C2 entries.
  const unsigned entry = 5 + ((!std::strcmp(mode, "basic") || basicBack || activeBack)       ? 4
                         : (!std::strcmp(mode, "clear") || clearBack)                   ? 5
                         : (!std::strcmp(mode, "first") || !std::strcmp(mode, "setup")) ? 6
                         : (!std::strcmp(mode, "news") || !std::strcmp(mode, "review")) ? 7
                         : !std::strcmp(mode, "summary") || !std::strcmp(mode, "empty") ? 2
                                                                                        : 3);
  if (f >= 35 && f < 35 + entry * 3 && (f - 35) % 3 == 0)
    mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  if (f == 65) capture(directory, "settings-entry");
  if (f == 70) mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  if (f == 85) require(view.live, "Settings entry opens live Library recovery");
  if (!std::strcmp(mode, "export") || !std::strcmp(mode, "failed") || !std::strcmp(mode, "storage") || confirmBack ||
      progressBack) {
    if (f == 90) {
      require(view.scene == RecoveryScene::Options, "export entry options");
      press(0);
    }
#if !CROSSINK_APP_CAP_TOUCH
    if (f == 96 && !confirmBack)
      mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
#endif
    if (f == 100) {
      require(view.scene == RecoveryScene::ExportConfirm, "export consent");
      press(confirmBack ? 2 : 1);
    }
    if (f == 112)
      require(view.scene == (confirmBack || progressBack    ? RecoveryScene::Options
                             : !std::strcmp(mode, "failed") ? RecoveryScene::ExportFailed
                                                            : RecoveryScene::ExportDone),
              "real export outcome");
    if (f == 120) press(2);
    if (f == 130)
      require(confirmBack || progressBack ? !view.live : view.scene == RecoveryScene::Options,
              "export Back returns to origin");
  } else if (!std::strcmp(mode, "basic") || basicBack || activeBack) {
    if (f == 90) {
      require(view.scene == RecoveryScene::BasicConfirm, "basic confirmation");
      press(basicBack ? 2 : 0);
    }
    if (f == 105 && basicBack) require(!view.live && !view.basic, "basic confirmation Back cancels");
    if (f == 105 && !basicBack) {
      require(view.scene == RecoveryScene::BasicActive && view.basic, "verified basic mode");
      require(basicRecoveryActive(), "volatile runtime policy");
      press(activeBack ? 2 : 0);
    }
  } else if (!std::strcmp(mode, "clear") || clearBack) {
#if !CROSSINK_APP_CAP_TOUCH
    if (f == 90 && !clearBack)
      mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
#endif
    if (f == 95) {
      require(view.scene == RecoveryScene::ClearConfirm, "delete confirmation");
      press(clearBack ? 2 : 1);
    }
    if (f == 110)
      require(clearBack ? !view.live && view.reports == 1 : view.scene == RecoveryScene::Empty && view.reports == 0,
              "delete or Back preserves exact report count");
    if (f == 120 && !clearBack) press(2);
  } else if (!std::strcmp(mode, "setup") || !std::strcmp(mode, "review")) {
#if !CROSSINK_APP_CAP_TOUCH
    if (f == 90)
      mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
#endif
    if (f == 95) press(1);
    if (f == 115) {
      require(!library.recoveryView().live, "checkpoint retires optional screen");
      require(!std::strcmp(mode, "setup") ? activityManager.isCurrentActivityNamed("ServiceChoice")
                                          : activityManager.isHomeActivity(),
              "approved setup/review destination");
      capture(directory, "destination");
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
    }
  } else {
    if (f == 95) press(2);
  }
  if (f == 140 && library.recoveryView().live) press(2);
  if (f == 155) {
    require(!library.recoveryView().live, "Back retires recovery view");
    if (view.basic || !std::strcmp(mode, "review"))
      require(activityManager.isHomeActivity(), "basic/review goes Home");
    else
      require(activityManager.isCurrentActivityNamed("Home menu"), "Back returns Settings");
    capture(directory, "back");
    const auto old = view;
    require(library.recoveryAction({old.owner, old.revision, RecoveryAction::Primary}) != CommandStatus::Accepted,
            "closed command refused");
  }
  static uint32_t generationBeforeExportScan = 0;
  if (!std::strcmp(mode, "export") && f == 160) activityManager.goHome();
  if (!std::strcmp(mode, "export") && f == 175) {
    generationBeforeExportScan = library.catalogSummary().provenance.generation;
    require(library.submit(Intent::Refresh) == CommandStatus::Accepted, "refresh after exporting a report");
  }
  if (!std::strcmp(mode, "export") && f == 210) {
    const auto counts = library.catalogSummary();
    require(counts.provenance.generation > generationBeforeExportScan &&
                counts.onCard.availability == Availability::Ready && counts.onCard.value == 1,
            "diagnostic export stays out of saved books; preserved TXT remains counted");
    capture(directory, "export-not-a-book");
  }
  if (f == (!std::strcmp(mode, "export") ? 215 : 165)) {
    require(!library.recoveryNoticePending(), "optional notice does not reopen");
    LOG_INF("C5", "BookSync C5 PASS: mode=%s transitions=%u live service, input, export and Back", mode, captures);
    std::fflush(nullptr);
    std::_Exit(0);
  }
  return true;
}
}  // namespace recoveryScenario
#endif
