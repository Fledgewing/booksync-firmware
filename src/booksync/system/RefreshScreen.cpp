// SPDX-License-Identifier: GPL-3.0-or-later
#include "RefreshScreen.h"

#include <I18n.h>
#include <Memory.h>

#include <cstdio>

#include "ControlActions.h"
#include "LibrarySync.h"
#include "NetworkPhase.h"
#include "activities/Activity.h"
#include "components/OptionPopup.h"
namespace booksync {
namespace {
namespace kit = BookSyncPresentation;
DeliveryTicket fullApproval{};
class FullRefreshOffer final : public Activity {
  OptionPopup popup_;
  DeliveryTicket owner_;
  FullRefreshReason reason_;

 public:
  FullRefreshOffer(GfxRenderer& r, MappedInputManager& i, DeliveryTicket owner, FullRefreshReason reason)
      : Activity("Full refresh offer", r, i), owner_(owner), reason_(reason) {}
  void onEnter() override {
    Activity::onEnter();
    const auto reason = reason_ == FullRefreshReason::Repair      ? StrId::STR_REFRESH_QUICK_REPAIR
                        : reason_ == FullRefreshReason::FirstSync ? StrId::STR_REFRESH_QUICK_FIRST
                                                                  : StrId::STR_REFRESH_QUICK_UNAVAILABLE;
    const char* options[] = {tr(STR_BACK), tr(STR_REFRESH_FULL)};
    popup_.show(I18N.get(reason), options, 2, 0, [this](int index) {
      if (index == 1) fullApproval = owner_;
      finish();
    });
    popup_.setPrimaryOptionIndex(1);
    requestUpdate();
  }
  void loop() override {
    if (!popup_.handleInput(mappedInput, [this] { requestUpdate(); })) finish();
  }
  void render(RenderLock&&) override { popup_.processRender(renderer, mappedInput); }
};
class RefreshScreen final : public Activity {
  uint8_t focus_ = 0;
  bool closing_ = false;
  RefreshView painted_{};
  uint32_t at_ = 0;
  kit::Frame frame() const { return kit::screenFrame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()); }
  uint8_t count() const { return uint8_t((painted_.running ? 2 : 3) - (mappedInput.hasTouch() ? 1 : 0)); }
  void leaveRefresh() {
    libraryRefreshCancel();
    closing_ = true;
  }
  Rect action(uint8_t n) const {
    const auto f = frame();
    return f.actions(f.content().y + f.unit(340), count()).buttons[n];
  }
  void activate(uint8_t n) {
    const uint8_t action = n + (mappedInput.hasTouch() ? 1 : 0);
    if (action == 0)
      leaveRefresh();
    else if (!painted_.running && action == 1) {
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
        return tr(STR_REFRESH_MEMORY_PAUSE);
      case RefreshStep::Quarantined:
        return tr(STR_REFRESH_QUARANTINED);
      default:
        return tr(STR_REFRESH_PAUSED);
    }
  }

 public:
  RefreshScreen(GfxRenderer& r, MappedInputManager& i) : Activity("Library refresh", r, i) {}
  void onEnter() override {
    // This observer can enter while the worker owns SD and the C3 framebuffer.
    // Its built-in typography is already registered at boot; no font SD load.
    requestUpdate();
  }
  bool observesNetworkWork() const override { return true; }
  bool allowGlobalHomeSwipeGesture() const override { return false; }
  void onExit() override {
    libraryRefreshHidden();
    Activity::onExit();
  }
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
      leaveRefresh();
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
      if (mappedInput.hasTouch() && x >= back.x && x < back.x + back.width && y >= back.y && y < back.y + back.height)
        this->leaveRefresh();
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
    if (f.touch)
      kit::header(renderer, f, tr(STR_HOME_SYNC_NOW));
    else {
      const auto h = f.header();
      kit::text(renderer, f, Rect{c.x, h.y + f.unit(8), c.width, f.unit(25)}, tr(STR_BOOKSYNC_NAME), kit::Type::Brand);
      kit::text(renderer, f, Rect{c.x, h.y + f.unit(32), c.width, f.unit(25)}, tr(STR_HOME_SYNC_NOW),
                kit::Type::Caption);
      renderer.drawLine(h.x, h.y + h.height, h.x + h.width - 1, h.y + h.height);
    }

    kit::paragraph(renderer, f, Rect{c.x, c.y, c.width, f.unit(70)}, tr(STR_REFRESH_TITLE), kit::Type::Title);
    char stepText[128];
    const uint8_t step = painted_.step == RefreshStep::Inventory ? 1 : painted_.step == RefreshStep::Metadata ? 2 : 3;
    const bool numbered = painted_.running && painted_.step != RefreshStep::Preparing;
    if (numbered)
      snprintf(stepText, sizeof(stepText), tr(STR_REFRESH_STEP_FORMAT), unsigned(step), phase(painted_.step));
    else
      snprintf(stepText, sizeof(stepText), "%s", phase(painted_.step));
    kit::paragraph(renderer, f, Rect{c.x, c.y + f.unit(80), c.width, f.unit(70)}, stepText);
    if (painted_.step == RefreshStep::Memory)
      kit::paragraph(renderer, f, Rect{c.x, c.y + f.unit(160), c.width, f.unit(130)}, tr(STR_REFRESH_MEMORY_HELP));
    if (painted_.step != RefreshStep::Preparing && painted_.step != RefreshStep::Memory) {
      char text[80];
      if (painted_.step == RefreshStep::Complete)
        snprintf(text, sizeof(text),
                 (painted_.done == 1 ? tr(STR_REFRESH_DISCOVERED_ONE_FORMAT) : tr(STR_REFRESH_DISCOVERED_FORMAT)),
                 static_cast<unsigned long>(painted_.done));
      else if (painted_.total)
        snprintf(text, sizeof(text),
                 (painted_.step == RefreshStep::Finishing ? tr(STR_REFRESH_CHECK_COUNT_FORMAT)
                                                          : (painted_.total == 1 ? tr(STR_REFRESH_STEP_COUNT_ONE_FORMAT)
                                                                                 : tr(STR_REFRESH_STEP_COUNT_FORMAT))),
                 static_cast<unsigned long>(painted_.done), static_cast<unsigned long>(painted_.total));
      else if (painted_.done)
        snprintf(text, sizeof(text),
                 (painted_.done == 1 ? tr(STR_REFRESH_DISCOVERED_ONE_FORMAT) : tr(STR_REFRESH_DISCOVERED_FORMAT)),
                 static_cast<unsigned long>(painted_.done));
      else
        snprintf(text, sizeof(text), "%s", tr(STR_REFRESH_WAITING_PAGE));
      if (painted_.step == RefreshStep::Complete ||
          (painted_.running && (painted_.total || painted_.done || painted_.step == RefreshStep::Inventory ||
                                painted_.step == RefreshStep::Metadata)))
        kit::text(renderer, f, Rect{c.x, c.y + f.unit(165), c.width, f.unit(40)}, text, kit::Type::Body);
      if (painted_.total || painted_.percent) {
        const int y = c.y + f.unit(222), h = f.unit(10);
        renderer.drawRect(c.x, y, c.width, h, true);
        renderer.fillRect(c.x, y, c.width * painted_.percent / 100, h, true);
        snprintf(text, sizeof(text), tr(STR_REFRESH_OVERALL_FORMAT), unsigned(painted_.percent));
        kit::text(renderer, f, Rect{c.x, c.y + f.unit(240), c.width, f.unit(32)}, text, kit::Type::Body);
      }
    }

    const char* deviceLabels[] = {tr(STR_BACK), painted_.running ? tr(STR_CANCEL) : tr(STR_REFRESH_START_OVER),
                                  tr(STR_CANCEL)};
    const char* const* labels = deviceLabels + (f.touch ? 1 : 0);
    drawControlActions(renderer, f, f.actions(c.y + f.unit(340), count()), labels, -1, focus_);
    kit::footer(renderer, f, tr(STR_REFRESH_TITLE), f.touch ? nullptr : tr(STR_SERIES_BUTTON_HINT),
                tr(STR_BOOKSYNC_FOOTER_BRAND));
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    libraryRefreshPainted();
  }
};
}  // namespace
bool offerFullRefresh(GfxRenderer& renderer, MappedInputManager& input, DeliveryTicket owner,
                      FullRefreshReason reason) {
  if (activityManager.hasActivityNamed("Full refresh offer")) return true;
  // One small foreground popup owner; no network buffers or catalog allocations.
  auto offer = makeUniqueNoThrow<FullRefreshOffer>(renderer, input, owner, reason);
  if (!offer) {
    LOG_ERR("BSC", "Full refresh offer unavailable");
    return false;
  }
  fullApproval = {};
  activityManager.pushActivity(std::move(offer));
  return true;
}
bool takeFullRefreshApproval(DeliveryTicket& owner) {
  if (activityManager.hasActivityNamed("Full refresh offer") || !fullApproval.owner) return false;
  owner = fullApproval;
  fullApproval = {};
  return true;
}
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
