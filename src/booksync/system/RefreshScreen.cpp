// SPDX-License-Identifier: GPL-3.0-or-later
#include "RefreshScreen.h"

#include <I18n.h>
#include <Memory.h>

#include <cstdio>

#include "ControlActions.h"
#include "LibrarySync.h"
#include "NetworkPhase.h"
#include "activities/Activity.h"
namespace booksync {
namespace {
namespace kit = BookSyncPresentation;
class RefreshScreen final : public Activity {
  uint8_t focus_ = 0;
  bool closing_ = false;
  RefreshView painted_{};
  uint32_t at_ = 0;
  kit::Frame frame() const { return kit::frame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()); }
  uint8_t count() const { return painted_.running ? 2 : 3; }
  Rect action(uint8_t n) const {
    const auto f = frame();
    return f.actions(f.content().y + f.unit(340), count()).buttons[n];
  }
  void activate(uint8_t n) {
    if (n == 0) {
      libraryRefreshCancel();
      closing_ = true;
    } else if (count() == 3 && n == 1) {
      libraryRefreshStartOver();
      focus_ = 0;
    } else
      libraryRefreshCancel();
  }
  static const char* phase(RefreshStep step) {
    switch (step) {
      case RefreshStep::Preparing:
        return tr(STR_REFRESH_PREPARING);
      case RefreshStep::Inventory:
        return tr(STR_REFRESH_INVENTORY);
      case RefreshStep::Metadata:
        return tr(STR_REFRESH_METADATA);
      case RefreshStep::Reading:
        return tr(STR_REFRESH_READING);
      case RefreshStep::Finishing:
        return tr(STR_REFRESH_FINISHING);
      case RefreshStep::Complete:
        return tr(STR_REFRESH_COMPLETE);
      case RefreshStep::Memory:
        return tr(STR_CATALOG_LOW_MEMORY);
      case RefreshStep::Quarantined:
        return tr(STR_REFRESH_QUARANTINED);
      default:
        return tr(STR_REFRESH_PAUSED);
    }
  }

 public:
  RefreshScreen(GfxRenderer& r, MappedInputManager& i) : Activity("Library refresh", r, i) {}
  void onEnter() override {
    Activity::onEnter();
    requestUpdate();
  }
  bool allowGlobalHomeSwipeGesture() const override { return false; }
  void onExit() override { Activity::onExit(); }
  void loop() override {
    if (!networkDisplayReady()) return;  // C3 retains its last truthful static frame while borrowing RAM.
    if (closing_ && !librarySyncBusy()) {
      finish();
      return;
    }
    const auto view = libraryRefreshView();
    const bool changed = view.step != painted_.step || view.done != painted_.done || view.total != painted_.total ||
                         view.percent != painted_.percent || view.etaSeconds != painted_.etaSeconds ||
                         view.running != painted_.running;
    if (changed && (view.step != painted_.step || uint32_t(millis() - at_) >= 5000)) requestUpdate();
    int x = 0, y = 0;
    const bool tap = mappedInput.wasScreenTapped(x, y);
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      activate(0);
      return;
    }
    if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down)))
      focus_ = (focus_ + 1) % count();
    else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up)))
      focus_ = (focus_ + count() - 1) % count();
    else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      activate(focus_);
      requestUpdate();
    } else if (tap) {
      const auto back = frame().back();
      if (x >= back.x && x < back.x + back.width && y >= back.y && y < back.y + back.height) activate(0);
      for (uint8_t i = 0; i < count(); ++i) {
        const auto r = action(i);
        if (x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height) {
          activate(i);
          break;
        }
      }
      requestUpdate();
    } else
      return;
    requestUpdate();
  }
  void render(RenderLock&&) override {
    painted_ = libraryRefreshView();
    at_ = millis();
    if (focus_ >= count()) focus_ = 0;
    renderer.clearScreen();
    const auto f = frame();
    const auto c = f.content();
    kit::header(renderer, f, tr(STR_HOME_SYNC_NOW));
    kit::paragraph(renderer, f, Rect{c.x, c.y, c.width, f.unit(70)}, tr(STR_REFRESH_TITLE), kit::Type::Title);
    kit::paragraph(renderer, f, Rect{c.x, c.y + f.unit(80), c.width, f.unit(70)}, phase(painted_.step));
    if (painted_.step != RefreshStep::Preparing) {
      char text[80];
      if (painted_.total)
        snprintf(text, sizeof(text), tr(STR_REFRESH_COUNT_FORMAT), static_cast<unsigned long>(painted_.done),
                 static_cast<unsigned long>(painted_.total));
      else if (painted_.done)
        snprintf(text, sizeof(text), tr(STR_REFRESH_DISCOVERED_FORMAT), static_cast<unsigned long>(painted_.done));
      else
        snprintf(text, sizeof(text), "%s", tr(STR_CATALOG_LOADING_SAVED));
      kit::text(renderer, f, Rect{c.x, c.y + f.unit(165), c.width, f.unit(40)}, text, kit::Type::Body);
      if (painted_.total || painted_.percent) {
        const int y = c.y + f.unit(222), h = f.unit(10);
        renderer.drawRect(c.x, y, c.width, h, true);
        renderer.fillRect(c.x, y, c.width * painted_.percent / 100, h, true);
        snprintf(text, sizeof(text), tr(STR_REFRESH_PERCENT_FORMAT), unsigned(painted_.percent));
        kit::text(renderer, f, Rect{c.x, c.y + f.unit(240), c.width, f.unit(32)}, text, kit::Type::Body);
      }
      if (painted_.etaSeconds && painted_.running) {
        snprintf(text, sizeof(text), tr(STR_REFRESH_ETA_FORMAT),
                 static_cast<unsigned long>((uint64_t(painted_.etaSeconds) + 59) / 60));
        kit::text(renderer, f, Rect{c.x, c.y + f.unit(290), c.width, f.unit(32)}, text, kit::Type::Body);
      }
    }
    const char* labels[] = {tr(STR_BACK), count() == 3 ? tr(STR_REFRESH_START_OVER) : tr(STR_CANCEL), tr(STR_CANCEL)};
    drawControlActions(renderer, f, f.actions(c.y + f.unit(340), count()), labels, -1, focus_);
    kit::footer(renderer, f, tr(STR_REFRESH_TITLE), f.touch ? nullptr : tr(STR_SERIES_BUTTON_HINT),
                tr(STR_BOOKSYNC_FOOTER_BRAND));
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    libraryRefreshPainted();
  }
};
}  // namespace
bool showLibraryRefresh(GfxRenderer& r, MappedInputManager& i) {
  if (activityManager.hasActivityNamed("Library refresh")) return true;
  auto screen = makeUniqueNoThrow<RefreshScreen>(r, i);
  if (!screen) {
    LOG_ERR("BSC", "Refresh screen allocation failed");
    return false;
  }
  activityManager.pushActivity(std::move(screen));
  return true;
}
}  // namespace booksync
