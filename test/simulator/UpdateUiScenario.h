// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#ifdef SIMULATOR
#include <atomic>
#include <chrono>

#include "../fixtures/update_descriptor/Flash.h"
#include "CrossPointState.h"
#include "RecoveryScenario.h"
#include "booksync/services/StorageStatus.h"
#include "booksync/system/SettingsControlScreen.h"
#include "booksync/system/UpdateNetwork.h"
#include "booksync/system/UpdateRuntime.h"
#include "booksync/system/UpdateScreen.h"
#include "booksync/system/UpdateStage.h"
#include "booksync/system/Worker.h"
namespace updateUiScenario {
// Updates owns monochrome framebuffer evidence, as on its PR head and in
// captureProgressSample. C5's presented-panel helper also captures grayscale
// and intentionally whites the simulator's 2px bezel; do not inherit that
// different capture contract through a borrowed fixture helper.
inline void capture(const char* directory, const char* label) {
  recoveryScenario::require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "capture render");
  RenderLock lock;
  std::filesystem::create_directories(directory);
  const auto path = std::filesystem::path(directory) / (std::string(label) + ".pgm");
  FILE* out = std::fopen(path.c_str(), "wb");
  recoveryScenario::require(out, "capture file");
  std::fprintf(out, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
  for (int y = 0; y < renderer.getScreenHeight(); ++y)
    for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, out);
  std::fclose(out);
}
inline unsigned tickNumber = 0;
using namespace booksync;
using namespace booksync::update;
inline void require(bool b, const char* text) { recoveryScenario::require(b, text); }
inline std::filesystem::path sdpath(const char* p) {
  return std::filesystem::path(std::getenv("CROSSPOINT_SIM_SD")) / p;
}
struct Slots final : HalUpdateIo {
#if defined(SIMULATOR_DEVICE_X3)
  update_test::Flash flash{Board::C3};
#elif defined(SIMULATOR_DEVICE_X4_CLASSIC)
  update_test::Flash flash{Board::Classic};
#else
  update_test::Flash flash{Board::Pro};
#endif
  bool slots(HalUpdateSlots& o) override { return flash.slots(o); }
  bool readLayout(size_t a, uint8_t* b, size_t c) override { return flash.readLayout(a, b, c); }
  bool readSlot(uint8_t a, size_t b, uint8_t* c, size_t d) override { return flash.readSlot(a, b, c, d); }
  bool eraseInactive(size_t a, size_t b) override { return flash.eraseInactive(a, b); }
  bool writeInactive(size_t a, const uint8_t* b, size_t c) override { return flash.writeInactive(a, b, c); }
  bool selectInactive() override { return flash.selectInactive(); }
  void save(bool boot) {
    for (unsigned i = 0; i < 2; ++i) {
      std::ofstream out(sdpath(i ? "slot1" : "slot0"), std::ios::binary);
      out.write(reinterpret_cast<char*>(flash.images[i].data()), flash.capacity);
    }
    std::ofstream state(sdpath("slots"));
    state << unsigned(boot ? flash.next : flash.current);
  }
  void restartUpdate() override {
    save(true);
    LOG_INF("C3UI", "verified restart boundary");
    std::fflush(nullptr);
    std::_Exit(86);
  }
};
struct Source {
  update_test::Signer signer;
  Slots slots;
  std::vector<uint8_t> source, target;
  Feed::Release selected{};
  std::string feed, signature, payload;
  const std::string* response = nullptr;
  size_t offset = 0;
  std::atomic<bool> gate{false};
  bool firmware = false, network = false, space = false;
  const char* mode;
  Source(const char* m) : mode(m) {
    source = update_test::image(slots.flash, "0.12.0-rc.2");
    uint8_t hash[32];
    SHA256(source.data(), source.size(), hash);
    target = update_test::image(slots.flash, "0.12.0", hash);
    if (!std::strcmp(m, "board")) {
      update_test::Flash other(slots.flash.board == Board::Pro ? Board::C3 : Board::Pro);
      target = update_test::image(other, "0.12.0", hash);
    }
    if (!std::strcmp(m, "layout")) {
      target[116] ^= 1;
      update_test::put32(target.data() + 260, descriptorCrc(target.data() + 96, 164));
      uint8_t sum = 0xef;
      for (size_t i = 32; i < 65536; ++i) sum ^= target[i];
      target[65551] = sum;
      SHA256(target.data(), 65552, target.data() + 65552);
    }
    const char* stem = slots.flash.board == Board::Pro       ? "firmware-x4-pro"
                       : slots.flash.board == Board::Classic ? "firmware-x4-classic"
                                                             : "firmware-x3-x4";
    selected = update_test::release(signer, target, "0.12.0", stem);
    std::string url = std::string("https://synthetic/") + selected.firmwareUrl;
    std::snprintf(selected.firmwareUrl, sizeof(selected.firmwareUrl), "%s", url.c_str());
    feed = update_test::releaseFeed(selected);
    signature = update_test::feedSignature(signer, feed);
    payload.assign(reinterpret_cast<const char*>(target.data()), target.size());
    if (!std::strcmp(m, "signature")) payload[500] ^= 1;
    network = !std::strcmp(m, "network");
    space = !std::strcmp(m, "space");
    std::ifstream state(sdpath("slots"));
    unsigned current = 0;
    if (state >> current) {
      slots.flash.current = slots.flash.next = current;
      for (unsigned i = 0; i < 2; ++i) {
        std::ifstream in(sdpath(i ? "slot1" : "slot0"), std::ios::binary);
        in.read(reinterpret_cast<char*>(slots.flash.images[i].data()), slots.flash.capacity);
        require(bool(in), "persistent slots");
      }
    } else
      std::memcpy(slots.flash.images[0].data(), source.data(), source.size());
    slots.flash.writeOk = std::strcmp(m, "fault") != 0;
  }
  FetchIo io() {
    return {this,
            [](void* p, const char* url, const char* spool, size_t max, bool firmware) {
              auto& f = *static_cast<Source*>(p);
              f.offset = 0;
              f.firmware = firmware;
              f.response = firmware ? &f.payload : std::strstr(url, ".sig") ? &f.signature : &f.feed;
              if (f.response->size() > max) return 0;
              if (firmware) {
                auto path = sdpath(spool[0] == '/' ? spool + 1 : spool);
                std::filesystem::create_directories(path.parent_path());
                std::ofstream out(path, std::ios::binary);
                out.write(f.response->data(), f.response->size());
                if (!out) return 0;
              }
              return 200;
            },
            [](void* p, char* out, size_t count) {
              auto& f = *static_cast<Source*>(p);
              if (!f.response) return -1;
              const size_t stop = (f.payload.size() * 42 + 99) / 100;
              if (f.firmware && f.offset >= stop) {
                while (!f.gate.load() && UpdateNetwork::sourcePermittedForScenario())
                  std::this_thread::sleep_for(std::chrono::milliseconds(1));
                if (!UpdateNetwork::sourcePermittedForScenario()) return -1;
              }
              size_t n = std::min(count, f.response->size() - f.offset);
              if (f.firmware && f.offset < stop) n = std::min(n, stop - f.offset);
              std::memcpy(out, f.response->data() + f.offset, n);
              f.offset += n;
              return int(n);
            },
            [](void* p) {
              auto& f = *static_cast<Source*>(p);
              return f.response && f.offset == f.response->size() && !(f.firmware && f.network) ? 200 : 0;
            },
            [](void* p) { static_cast<Source*>(p)->response = nullptr; },
            [](void*) { return true; },
            [](void* p) -> uint64_t { return static_cast<Source*>(p)->space ? 0 : 16 * 1024 * 1024; }};
  }
};
inline bool press(unsigned choice) {
  // One physical release per observed control. Repeating a queued Confirm on
  // the next loop would activate the next screen's default action (e.g. Back).
  static uint64_t lastRevision = 0;
  static unsigned lastTick = 0;
  static unsigned lastChoice = 99, lastFocus = 99;
  static bool lastMenu = false, lastDetails = false;

  require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "fresh focus observation");
  const auto revision = homeLibrary().updateView().revision;
  const auto focus = updateFocusedChoice();
  const bool menu = updateMenuVisible(), details = updateDetailsVisible();
  if (revision == lastRevision && choice == lastChoice && focus == lastFocus && menu == lastMenu &&
      details == lastDetails && tickNumber - lastTick < 4)
    return false;
  lastTick = tickNumber;
  lastRevision = revision;
  lastChoice = choice;
  lastFocus = focus;
  lastMenu = menu;
  lastDetails = details;

#if CROSSINK_APP_CAP_TOUCH
  if (mappedInputManager.hasTouch()) {
    int x = 0, y = 0;
    require(updateControlCenter(choice, x, y), "live update action bounds");
    mappedInputManager.simulatorInjectTouchDown(x, y);
    mappedInputManager.simulatorInjectTouchRelease(x, y);
    return true;
  }
#endif
  if (choice == 4) {
    mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
    return true;
  }
  if (updateFocusedChoice() == choice) {
    mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
    return true;
  }
  mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  return false;
}
inline bool tick() {
  const char* directory = std::getenv("BOOKSYNC_UPDATE_UI_CAPTURES");
  if (!directory) return false;
  const char* mode = std::getenv("BOOKSYNC_UPDATE_UI_MODE");
  require(mode, "mode");
  static Source source(mode);
  static unsigned frame = 0, entered = 0, step = 0, stable = 0;
  static uint64_t revision = 0;

  ++frame;
  ++tickNumber;
  mappedInputManager.simulatorClearInputFrame();
  require(frame < 20000, "update scenario timeout");
  if (frame == 5) {
    require(updateScenarioBoot(), "fresh process boot");
    auto bytes = source.slots.flash.current ? source.target : source.source;
    NativeConfig c{update_test::metadata(bytes), !std::strcmp(mode, "root") ? "" : source.signer.rootHex.c_str()};
    LOG_INF("C3UI", "hardware board=%u descriptor=%u asset=%s", unsigned(source.slots.flash.board),
            unsigned(c.build.board), source.selected.firmwareUrl);
    require(c.build.board == source.slots.flash.board, "synthetic running board descriptor");
    require(updateScenarioPorts({&source.slots, c, source.io(), source.slots.flash.current ? "0.12.0" : "0.12.0-rc.2"}),
            "native slot and transport composition");
  }
  if (frame == 10) {
    showDeviceSettings(renderer, mappedInputManager);
    return true;
  }
  if (frame > 13 && !entered) {
    if (activityManager.isCurrentActivityNamed("BookSync device settings")) {
      require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "Settings focus observation");
      // Updates is the first hub action, after all rows. Discover the published
      // targets so #120's appended Connections rows do not redirect this fixture.
      unsigned count = 0;
      int targetX = 0, targetY = 0;
      while (count < UINT8_MAX && settingsControlCenter(count, targetX, targetY)) ++count;
      const unsigned actions = (CROSSINK_APP_CAP_NATIVE_SETTINGS_ESCAPE ? 2 : 1) + CROSSINK_APP_CAP_VERIFIED_UPDATES;
      require(CROSSINK_APP_CAP_VERIFIED_UPDATES && count > actions, "Settings Updates action published");
      const unsigned index = count - actions;
      LOG_INF("C3UI", "Settings input focus=%u target=%u", unsigned(settingsControlFocus()), index);
#if CROSSINK_APP_CAP_TOUCH
      if (mappedInputManager.hasTouch()) {
        int x = 0, y = 0;
        require(settingsControlCenter(index, x, y), "Settings Updates target");
        mappedInputManager.simulatorInjectTouchDown(x, y);
        mappedInputManager.simulatorInjectTouchRelease(x, y);
      } else
#endif
        mappedInputManager.simulatorInjectRelease(
            settingsControlFocus() == index ? MappedInputManager::Button::Confirm
                                            : mappedInputManager.menuButton(MappedInputManager::Button::Down));
    } else if (activityManager.isCurrentActivityNamed("BookSyncUpdates")) {
      entered = frame;
      capture(directory, "settings-updates-entry");
    }
    return true;
  }
  if (frame <= entered + 3 || !entered) return true;
  if (step == 20) {
    if (activityManager.isReaderActivity()) {
      capture(directory, "back-to-book");
      require(!networkAdmission().busy(), "book returns with no update lease");
      LOG_INF("C3UI", "BookSync C3 UI PASS deferred real reader");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    return true;
  }
  if (step == 30 && activityManager.isCurrentActivityNamed("Storage")) {
    require(!homeLibrary().updateView().revision, "Storage child retires update session");
    capture(directory, "storage-child");
    recoveryScenario::storageBack();
    step = 31;
    return true;
  }
  if (step == 50 && activityManager.isCurrentActivityNamed("Recovery")) {
    require(!homeLibrary().updateView().revision, "news child retires update session");
    require(homeLibrary().recoveryView().scene == RecoveryScene::News, "actual What changed child");
    capture(directory, "what-changed");
    recoveryScenario::press(2);
    step = 51;
    return true;
  }
  if (step == 40 && updateDetailsVisible()) {
    capture(directory, "layout-details");
    press(4);
    step = 41;
    return true;
  }
  require(activityManager.isCurrentActivityNamed("BookSyncUpdates") || step >= 11, "update foreground");
  require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered,
          "observed screen is freshly painted");
  auto v = homeLibrary().updateView();
  static constexpr const char* names[] = {
      "unavailable", "ready",   "download",         "check", "space", "network", "deferred",    "confirm",
      "install",     "restart", "signature",        "root",  "board", "layout",  "interrupted", "rollback",
      "no-rollback", "success", "rollback-progress"};
  if (v.revision != revision) {
    revision = v.revision;
    stable = 0;
    capture(directory, updateMenuVisible() ? "updates-menu" : names[unsigned(v.screen)]);
    LOG_INF("C3UI", "live screen %s", names[unsigned(v.screen)]);
    if (v.screen == UpdateScreen::Install || v.screen == UpdateScreen::RollbackProgress) {
      const unsigned percent = v.screen == UpdateScreen::Install ? 76 : 60;
      const auto path = std::filesystem::path(directory) / (std::string(names[unsigned(v.screen)]) + "-mid.pgm");
      require(captureUpdateProgressSample(path.c_str(), percent), "mid-progress render sample");
      const auto after = homeLibrary().updateView();
      require(after.screen == v.screen && after.revision == v.revision && after.percent == v.percent,
              "render sample cannot alter live update value");
      // Restore the actual snapshot before any service work or later capture.
      const auto live = std::filesystem::path(directory) / (std::string(names[unsigned(v.screen)]) + ".pgm");
      require(captureUpdateProgressSample(live.c_str(), v.percent), "restore live progress render");
    }
  } else
    ++stable;
  if (!stable && (v.screen == UpdateScreen::Install || v.screen == UpdateScreen::Restart ||
                  v.screen == UpdateScreen::RollbackProgress)) {
    require(!v.canLeave, "destructive progress refuses Back");
    if (v.screen == UpdateScreen::Install) require(source.slots.flash.erases == 0, "real Install paint precedes erase");
    press(4);
    return true;
  }
  if (stable < 2) return true;
  if (step == 51 && v.screen == UpdateScreen::Success) {
    capture(directory, "news-back");
    press(4);
    step = 1;
    return true;
  }
  if (step == 60 && v.screen == UpdateScreen::Ready) step = 10;
  if (step == 31 && v.screen == UpdateScreen::Space) {
    require(!updateMenuVisible(), "Storage Back preserves revalidated space result");
    capture(directory, "storage-back");
    step = 10;
  }
  if (step == 41 && !updateDetailsVisible()) {
    require(v.screen == UpdateScreen::Layout, "details Back preserves layout failure");
    capture(directory, "details-back");
    step = 10;
  }
  if (step == 0) {
    if (updateMenuVisible()) {
      press(!std::strcmp(mode, "no-rollback") ? 1 : 0);
      return true;
    }
    if (v.screen == UpdateScreen::Ready) {
      press(0);
      return true;
    }
    if (v.screen == UpdateScreen::Download) {
      if (v.percent >= 42) {
        require(v.percent == 42, "real transfer progress");
        capture(directory, "download-42");
        if (!std::strcmp(mode, "cancel")) {
          press(0);
          step = 60;
          return true;
        }
        source.gate.store(true);
      }
      return true;
    }
    if (v.screen == UpdateScreen::Confirm) {
      if (!std::strcmp(mode, "install") || !std::strcmp(mode, "fault")) {
        press(1);
        return true;
      }
      if (!std::strcmp(mode, "deferred")) {
        press(0);
        return true;
      }
      step = 10;
    } else if (v.screen == UpdateScreen::Install) {
      press(4);
      return true;
    } else if (v.screen == UpdateScreen::Restart || v.screen == UpdateScreen::RollbackProgress) {
      press(4);
      return true;
    } else if (v.screen == UpdateScreen::Unavailable && !v.canCheck) {
      require(!std::strcmp(mode, "fault") && source.slots.flash.erases && source.slots.flash.selects == 0,
              "uncertain write never successful");
      source.slots.save(false);
      std::fflush(nullptr);
      std::_Exit(87);
    } else if (v.screen == UpdateScreen::Success) {
      if (!std::strcmp(mode, "success")) {
        if (press(1)) step = 50;
        return true;
      }
      step = 10;
    } else if (v.screen == UpdateScreen::Deferred) {
      APP_STATE.openEpubPath = "/books/preserved.txt";
      press(0);
      step = 20;
      return true;
    } else if (v.screen == UpdateScreen::Space) {
      bindStorageStatus([]() { return projectStorageStatus(StorageCard::Ready, 59600000000ull, 59600000000ull); });
      press(0);
      step = 30;
      return true;
    } else if (v.screen == UpdateScreen::Layout) {
      if (press(1)) step = 40;
      return true;
    } else if (v.screen == UpdateScreen::Interrupted || v.screen == UpdateScreen::NoRollback)
      step = 10;
    else if (v.screen == UpdateScreen::Network || v.screen == UpdateScreen::Signature ||
             v.screen == UpdateScreen::Root || v.screen == UpdateScreen::Board || v.screen == UpdateScreen::Layout ||
             v.screen == UpdateScreen::Space)
      step = 10;
  }
  if (step == 1 && updateMenuVisible()) {
    press(1);
    return true;
  }
  if (step == 1 && v.screen == UpdateScreen::Rollback) step = 2;
  if (step == 2 && v.screen == UpdateScreen::Rollback) {
    press(1);
    return true;
  }
  if (step == 10) {
    require(v.canLeave, "Back is admitted");
    require(source.slots.flash.erases == 0, "non-install path never erases");
    press(4);
    step = 11;
    return true;
  }
  if (step == 11 && updateMenuVisible()) {
    capture(directory, "back-menu");
    press(4);
    step = 12;
    return true;
  }
  if (step == 12) {
    require(!activityManager.isCurrentActivityNamed("BookSyncUpdates"), "Back returns parent");
    require(!networkAdmission().busy() && !networkWorkerRunning(), "Back joins producer and retires lease");
    LOG_INF("C3UI", "BookSync C3 UI PASS %s", mode);
    std::fflush(nullptr);
    std::_Exit(0);
  }
  return true;
}
}  // namespace updateUiScenario
#endif
