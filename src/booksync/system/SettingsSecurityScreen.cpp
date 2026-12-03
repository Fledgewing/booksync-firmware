// SPDX-License-Identifier: GPL-3.0-or-later
#include "SettingsSecurityScreen.h"

#include <AppCapabilities.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include "Bootstrap.h"
#include "ControlActions.h"
#include "NetworkPhase.h"
#include "SettingsSecurityRuntime.h"
#include "activities/Activity.h"
#include "components/BookSyncPresentation.h"
namespace booksync {
namespace {
namespace kit = BookSyncPresentation;
using Scene = SecurityScene;
struct SecurityCopy {
  StrId title, body;
};
static constexpr SecurityCopy securityCopy[] = {
    {StrId::STR_C4_PIN_SETTINGS_TITLE, StrId::STR_C4_PIN_SETTINGS_BODY},
    {StrId::STR_C4_PIN_NEW_TITLE, StrId::STR_C4_PIN_NEW_BODY},
    {StrId::STR_C4_PIN_REPEAT_TITLE, StrId::STR_C4_PIN_REPEAT_BODY},
    {StrId::STR_C4_PIN_UNLOCK_TITLE, StrId::STR_C4_PIN_UNLOCK_BODY},
    {StrId::STR_C4_PIN_WRONG_TITLE, StrId::STR_C4_PIN_WRONG_BODY},
    {StrId::STR_C4_PIN_REMOVE_TITLE, StrId::STR_C4_PIN_REMOVE_BODY},
#if CROSSINK_APP_CAP_SETTINGS_CODE_USB_RECOVERY
    {StrId::STR_C4_PIN_FORGOT_TITLE, StrId::STR_C4_PIN_RECOVERY_USB_BODY},
#else
    {StrId::STR_C4_PIN_FORGOT_TITLE, StrId::STR_C4_PIN_RECOVERY_STEPS_BODY},
#endif
    {StrId::STR_C4_PIN_MISMATCH_TITLE, StrId::STR_C4_PIN_MISMATCH_BODY},
    {StrId::STR_C4_PIN_SAVE_FAILED_TITLE, StrId::STR_C4_PIN_SAVE_FAILED_BODY},
    {StrId::STR_C4_PIN_UNAVAILABLE_TITLE, StrId::STR_C4_PIN_UNAVAILABLE_BODY}};
#ifdef SIMULATOR
Rect securityTargets[16];
uint8_t securityScene = 255, securityFocus = 0, securityDigit = 0;
#endif
class SettingsSecurityActivity final : public Activity {
  Library& library;
  SecurityView memo{};
  uint8_t focus = 0, candidate = 0;
  const bool gate;
  kit::Frame securityFrame() const { return kit::frame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()); }
  bool entry() const {
    return memo.scene == Scene::Choose || memo.scene == Scene::Repeat || memo.scene == Scene::Unlock;
  }
  kit::Flow securityLayout() const {
    return kit::flow(renderer, securityFrame(), I18N.get(securityCopy[unsigned(memo.scene)].title),
                     I18N.get(securityCopy[unsigned(memo.scene)].body));
  }
  int securityBodyTop() const { return securityLayout().bodyY; }
  int securityRowsTop() const { return securityLayout().rowsY; }
  uint8_t securityActionCount() const {
    return memo.scene == Scene::Unavailable || memo.scene == Scene::Forgot ? 1 : 2;
  }
  kit::Frame securityFooterFrame() const {
    auto f = securityFrame();
    if (entry() && f.touch) f.area.height -= f.unit(208);
    return f;
  }
  Rect securityControl(uint8_t index) const {
    const auto f = securityFrame();
    const int top = securityRowsTop();
    if (index < 2)
      return f
          .actions(top + (entry()                         ? f.unit(f.touch ? 84 : 216)
                          : memo.scene == Scene::Settings ? f.unit(84)
                                                          : 0),
                   securityActionCount())
          .buttons[index];
    if (index == 14) return f.row(top, 62);
    if (index == 15) return f.row(securityFooterFrame().footer().y - f.unit(32), 28);
    if (!f.touch && entry() && index == 2) return Rect{f.content().x, top + f.unit(142), f.content().width, f.unit(52)};
    const int key = index - 2;
    const int width = f.unit(90), gap = f.unit(5);
    const int left = f.area.x + (f.area.width - 3 * width - 2 * gap) / 2;
    return Rect{left + (key % 3) * (width + gap), f.area.y + f.area.height - f.unit(195) + (key / 3) * f.unit(47),
                width, f.unit(42)};
  }
  const char* securityActionLabel(uint8_t i) const {
    switch (memo.scene) {
      case Scene::Settings:
        return I18N.get(i                                     ? StrId::STR_BACK
                        : memo.configured && !memo.authorized ? StrId::STR_C4_UNLOCK
                                                              : StrId::STR_C4_SET_CODE);
      case Scene::Choose:
        return I18N.get(i ? StrId::STR_CANCEL : StrId::STR_CONTINUE);
      case Scene::Repeat:
        return I18N.get(i ? StrId::STR_CANCEL : StrId::STR_SAVE);
      case Scene::Unlock:
        return I18N.get(i ? StrId::STR_BACK : StrId::STR_C4_UNLOCK);
      case Scene::Remove:
        return I18N.get(i ? StrId::STR_C4_REMOVE_CODE : StrId::STR_C4_KEEP_CODE);
      case Scene::Forgot:
        return tr(STR_BACK);
      case Scene::Wrong:
        return I18N.get(i ? StrId::STR_BACK : StrId::STR_ACCOUNT_TRY_AGAIN);
      case Scene::Mismatch:
      case Scene::SaveFailed:
        return I18N.get(i ? StrId::STR_CANCEL : StrId::STR_ACCOUNT_TRY_AGAIN);
      default:
        return tr(STR_BACK);
    }
  }
  bool securityValidFocus(uint8_t i) const {
    return i < securityActionCount() || (entry() && (securityFrame().touch ? i >= 2 && i < 14 : i == 2)) ||
           (i == 14 && memo.scene == Scene::Settings && memo.configured && memo.authorized);
  }
  void dispatchSecurity(SecurityAction action, uint8_t digit = 0) {
    library.settingsSecurityAction({memo.epoch, memo.revision, action, digit});
    memo = library.settingsSecurityView();
  }
  void activateSecurity(uint8_t index) {
    if (!securityValidFocus(index) || memo.pending) return;
    if (entry() && !securityFrame().touch && index == 2) {
      dispatchSecurity(SecurityAction::Digit, candidate);
      candidate = 0;
      if (memo.entered == 4) focus = 0;
      return;
    }
    if (index >= 2 && index < 14) {
      const unsigned key = index - 2;
      if (key < 9)
        dispatchSecurity(SecurityAction::Digit, key + 1);
      else if (key == 9)
        dispatchSecurity(SecurityAction::Erase);
      else if (key == 10)
        dispatchSecurity(SecurityAction::Digit, 0);
      else
        dispatchSecurity(SecurityAction::Confirm);
    } else if (index == 14)
      dispatchSecurity(SecurityAction::Remove);
    else if (index == 15)
      dispatchSecurity(SecurityAction::Forgot);
    else
      switch (memo.scene) {
        case Scene::Settings:
          dispatchSecurity(index                                 ? SecurityAction::Back
                           : memo.configured && !memo.authorized ? SecurityAction::Unlock
                                                                 : SecurityAction::SetCode);
          break;
        case Scene::Choose:
        case Scene::Repeat:
        case Scene::Unlock:
          dispatchSecurity(index ? SecurityAction::Back : SecurityAction::Confirm);
          break;
        case Scene::Wrong:
        case Scene::Mismatch:
        case Scene::SaveFailed:
          dispatchSecurity(index ? SecurityAction::Back : SecurityAction::Retry);
          break;
        case Scene::Remove:
          dispatchSecurity(index ? SecurityAction::Confirm : SecurityAction::Back);
          break;
        case Scene::Forgot:
          // Recovery is physical deletion on a computer; this screen never removes a code.
          if (!index) dispatchSecurity(SecurityAction::Back);
          break;
        default:
          dispatchSecurity(SecurityAction::Back);
          break;
      }
  }

 public:
  SettingsSecurityActivity(GfxRenderer& r, MappedInputManager& i, bool gate)
      : Activity("BookSync settings code", r, i), library(homeLibrary()), gate(gate) {}
  void onEnter() override {
    Activity::onEnter();
    if (!enterSettingsSecurity(gate)) {
      finish();
      return;
    }
    memo = library.settingsSecurityView();
    focus = entry() && !mappedInput.hasTouch() ? 2 : 0;
    requestUpdate();
  }
  void onExit() override {
    leaveSettingsSecurity();
    Activity::onExit();
  }
  bool blocksGlobalInput() const override { return true; }
  bool allowGlobalHomeSwipeGesture() const override { return false; }
  void loop() override {
    if (!networkDisplayReady()) return;
    RenderLock lock;
    bool changed = workSettingsSecurity();
    const auto before = memo.scene;
    const auto latest = library.settingsSecurityView();
    changed = changed || memo.revision != latest.revision;
    memo = latest;
    int x = 0, y = 0;
    unsigned long heldMs = 0;
    const bool tap = mappedInput.wasScreenTapped(x, y, heldMs);
    const auto f = securityFrame();
    auto hit = [x, y](Rect r) { return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height; };
    if (!f.touch && entry() && focus == 2 &&
        (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down)) ||
         mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up)))) {
      candidate =
          (candidate + (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down)) ? 1 : 9)) %
          10;
      changed = true;
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Back) && !f.touch && entry() && memo.entered) {
      dispatchSecurity(SecurityAction::Erase);
      candidate = 0;
      focus = 2;
      changed = true;
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Back) || (tap && hit(f.back()))) {
      // Recovery stays available through a held Back without adding a link to
      // the approved unlock/error specimen. It never removes the code.
      const bool recovery =
          (memo.scene == Scene::Unlock || memo.scene == Scene::Wrong || memo.scene == Scene::Unavailable) &&
          (tap ? heldMs : mappedInput.getHeldTime()) >= 800;
      dispatchSecurity(recovery ? SecurityAction::Forgot : SecurityAction::Back);
      changed = true;
    } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) {
      do {
        focus = (focus + 1) % 16;
      } while (!securityValidFocus(focus));
      changed = true;
    } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
      do {
        focus = (focus + 15) % 16;
      } while (!securityValidFocus(focus));
      changed = true;
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      activateSecurity(focus);
      changed = true;
    } else if (tap)
      for (uint8_t i = 0; i < 16; ++i)
        if (securityValidFocus(i) && hit(securityControl(i))) {
          activateSecurity(i);
          changed = true;
          break;
        }
    if (before != memo.scene) {
      candidate = 0;
      focus = entry() && !f.touch ? 2 : 0;
    }
    if (!memo.open) {
      if (memo.authorized && gate) setResult(OptionSelectionResult{1});
      finish();
    } else if (changed)
      requestUpdate();
  }
  void render(RenderLock&&) override {
    if (!memo.open) return;
    renderer.clearScreen();
    const auto f = securityFrame();
    const auto c = f.content();
#ifdef SIMULATOR
    securityScene = uint8_t(memo.scene);
    securityFocus = focus;
    securityDigit = candidate;
    for (uint8_t i = 0; i < 16; ++i) securityTargets[i] = securityValidFocus(i) ? securityControl(i) : Rect{};
#endif
    kit::header(renderer, f, tr(STR_C4_SUBTITLE));
    kit::section(renderer, f, Rect{c.x, c.y, c.width, f.unit(16)},
                 I18N.get(memo.scene == Scene::Repeat     ? StrId::STR_CONNECTION_WIFI_SAVE_CAPTION
                          : memo.scene == Scene::Forgot   ? StrId::STR_CONNECTION_WIFI_CAPTIVE_CAPTION
                          : entry()                       ? StrId::STR_CONNECTION_WIFI_HIDDEN_CAPTION
                          : memo.scene == Scene::Remove   ? StrId::STR_CONNECTION_WIFI_SAVE_CAPTION
                          : memo.scene == Scene::Settings ? StrId::STR_ACCOUNT_READY
                                                          : StrId::STR_CONNECTION_WIFI_FAILED_CAPTION));
    kit::paragraph(renderer, f, Rect{c.x, securityLayout().titleY, c.width, f.unit(100)},
                   I18N.get(securityCopy[unsigned(memo.scene)].title), kit::Type::Title);
    // Flow measures the same body used for painting and Back hit testing.
    const int bodyHeight =
        memo.scene == Scene::Forgot ? securityRowsTop() - securityBodyTop() - f.unit(22) : f.unit(100);
    kit::paragraph(renderer, f, Rect{c.x, securityBodyTop(), c.width, bodyHeight},
                   I18N.get(securityCopy[unsigned(memo.scene)].body));
    char numbered[128];
    if (entry()) {
      const char* mask[] = {"", "•", "••", "•••", "••••"};
      std::snprintf(numbered, sizeof(numbered), tr(STR_REMINDER_NUMBERED_FORMAT), 1u, tr(STR_C4_CODE));
      kit::row(renderer, f, securityControl(14), f.textDevice ? numbered : tr(STR_C4_CODE),
               mask[memo.entered > 0 && memo.entered <= 4 ? memo.entered : 4]);
      if (f.touch) {
        const int dock = f.area.y + f.area.height - f.unit(208);
        renderer.drawLine(f.area.x, dock, f.area.x + f.area.width - 1, dock);
        for (uint8_t i = 0; i < 12; ++i) {
          char digit[2] = {char('1' + i), 0};
          const auto key = securityControl(i + 2);
          kit::keyboardKey(renderer, f, key,
                           i < 9     ? digit
                           : i == 10 ? "0"
                                     : "",
                           false,
                           i == 9    ? kit::KeySymbol::Erase
                           : i == 11 ? kit::KeySymbol::Accept
                                     : kit::KeySymbol::None);
        }
      }
      if (!f.touch) {
        const int top = securityRowsTop();
        kit::text(renderer, f, Rect{c.x, top + f.unit(86), c.width, f.unit(18)}, tr(STR_C4_DIGIT_CHANGE),
                  kit::Type::Caption, true);
        char hint[96];
        std::snprintf(hint, sizeof(hint), tr(STR_C4_DIGIT_HINT_FORMAT), std::min<unsigned>(memo.entered + 1, 4));
        kit::text(renderer, f, Rect{c.x, top + f.unit(104), c.width, f.unit(18)}, hint, kit::Type::Caption, true);
        const int edgeTop = top + f.unit(76), edgeBottom = top + f.unit(136);
        for (int x = c.x; x < c.x + c.width; x += f.unit(8)) {
          const int end = std::min(x + f.unit(4), c.x + c.width - 1);
          renderer.fillRect(x, edgeTop, end - x + 1, 2);
          renderer.fillRect(x, edgeBottom - 1, end - x + 1, 2);
        }
        for (int y = edgeTop; y <= edgeBottom; y += f.unit(8)) {
          const int end = std::min(y + f.unit(4), edgeBottom);
          renderer.fillRect(c.x, y, 2, end - y + 1);
          renderer.fillRect(c.x + c.width - 2, y, 2, end - y + 1);
        }
        for (uint8_t d = 0; d < 4; ++d) {
          char digit[2] = {char('0' + candidate), 0};
          const int gap = f.unit(5), width = (c.width - 3 * gap) / 4;
          const Rect cell{c.x + d * (width + gap), top + f.unit(152), width, f.unit(42)};
          renderer.drawRoundedRect(cell.x, cell.y, cell.width, cell.height, 1, f.unit(5), true);
          kit::text(renderer, f, cell, d == memo.entered ? digit : "•", kit::Type::Caption, true);
          if (focus == 2 && d == memo.entered)
            TouchActionButtons::drawFocus(renderer, cell, BookSyncStyle::FocusKind::Action, f.unit(5));
        }
      }
    } else if (memo.scene == Scene::Settings) {
      const char* label = tr(STR_C4_PIN_SETTINGS_TITLE);
      if (f.textDevice) {
        std::snprintf(numbered, sizeof(numbered), tr(STR_REMINDER_NUMBERED_FORMAT), 1u, label);
        label = numbered;
      }
      kit::row(renderer, f, securityControl(14), label,
               I18N.get(memo.configured ? StrId::STR_HOME_CONTROL_ON : StrId::STR_HOME_CONTROL_OFF),
               !f.touch && focus == 14);
    }
    const char* labels[] = {securityActionLabel(0), securityActionLabel(1)};
    drawControlActions(renderer, f,
                       f.actions(securityRowsTop() + (entry()                         ? f.unit(f.touch ? 84 : 216)
                                                      : memo.scene == Scene::Settings ? f.unit(84)
                                                                                      : 0),
                                 securityActionCount()),
                       labels, 0, focus < 2 ? focus : -1);
    kit::footer(renderer, securityFooterFrame(), I18N.get(securityCopy[unsigned(memo.scene)].title),
                f.touch ? tr(STR_BOOKSYNC_FOOTER_HINT) : tr(STR_SERIES_BUTTON_HINT), tr(STR_BOOKSYNC_FOOTER_BRAND));
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  }
};
static_assert(sizeof(SettingsSecurityActivity) <= 512);
}  // namespace
std::unique_ptr<Activity> createSettingsSecurityGate(GfxRenderer& r, MappedInputManager& i) {
  // <=512-byte activity; typed state and keypad reuse one bounded member, no task/framebuffer.
  auto screen = makeUniqueNoThrow<SettingsSecurityActivity>(r, i, true);
  if (!screen) LOG_ERR("BSC4", "Settings code screen allocation failed");
  return screen;
}
void showSettingsSecurity(GfxRenderer& r, MappedInputManager& i) {
  auto screen = makeUniqueNoThrow<SettingsSecurityActivity>(r, i, false);
  if (!screen) {
    LOG_ERR("BSC4", "Settings code screen allocation failed");
    return;
  }
  activityManager.pushActivity(std::move(screen));
}
#ifdef SIMULATOR
bool settingsSecurityControlCenter(uint8_t i, int& x, int& y) {
  RenderLock lock;
  if (i >= 16 || !securityTargets[i].width) return false;
  x = securityTargets[i].x + securityTargets[i].width / 2;
  y = securityTargets[i].y + securityTargets[i].height / 2;
  return true;
}
uint8_t settingsSecurityDigit() {
  RenderLock lock;
  return securityDigit;
}
uint8_t settingsSecurityFocus() {
  RenderLock lock;
  return securityFocus;
}
uint8_t settingsSecurityScene() {
  RenderLock lock;
  return securityScene;
}
#endif
}  // namespace booksync
