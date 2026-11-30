// SPDX-License-Identifier: GPL-3.0-or-later
#include "SettingsSecurityScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include "Bootstrap.h"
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
    {StrId::STR_C4_PIN_FORGOT_TITLE, StrId::STR_C4_PIN_FORGOT_BODY},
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
  int securityBodyTop() const {
    const auto f = securityFrame();
    return f.content().y + f.unit(26) +
           kit::paragraphHeight(renderer, f, f.content().width, I18N.get(securityCopy[unsigned(memo.scene)].title),
                                kit::Type::Title) +
           f.unit(16);
  }
  int securityRowsTop() const {
    const auto f = securityFrame();
    return securityBodyTop() +
           kit::paragraphHeight(renderer, f, f.content().width, I18N.get(securityCopy[unsigned(memo.scene)].body)) +
           f.unit(22);
  }
  uint8_t securityActionCount() const {
    return memo.scene == Scene::Unavailable || memo.scene == Scene::Forgot ? 1 : 2;
  }
  Rect securityControl(uint8_t index) const {
    const auto f = securityFrame();
    const int top = securityRowsTop();
    if (index < 2)
      return f
          .actions(top + (entry()                         ? f.unit(f.touch ? 68 : 236)
                          : memo.scene == Scene::Settings ? f.unit(68)
                                                          : 0),
                   securityActionCount())
          .buttons[index];
    if (index == 14) return f.row(top, 52);
    if (index == 15) return f.row(f.footer().y - f.unit(32), 28);
    if (!f.touch && entry() && index == 2) return Rect{f.content().x, top + f.unit(142), f.content().width, f.unit(52)};
    const int key = index - 2;
    const int width = (f.content().width - f.unit(16)) / 3;
    return Rect{f.content().x + (key % 3) * (width + f.unit(8)), f.footer().y - f.unit(218) + (key / 3) * f.unit(44),
                width, f.unit(40)};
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
        return I18N.get(i ? StrId::STR_C4_RECOVERY : StrId::STR_BACK);
      case Scene::Wrong:
      case Scene::Mismatch:
      case Scene::SaveFailed:
        return I18N.get(i ? StrId::STR_BACK : StrId::STR_RETRY);
      default:
        return tr(STR_BACK);
    }
  }
  bool securityValidFocus(uint8_t i) const {
    return i < securityActionCount() || (entry() && (securityFrame().touch ? i >= 2 && i < 14 : i == 2)) ||
           (i == 14 && memo.scene == Scene::Settings && memo.configured && memo.authorized) ||
           (i == 15 && (memo.scene == Scene::Unlock || memo.scene == Scene::Wrong));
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
          // Q4 has no approved verifier yet. Recovery cannot dispatch code removal.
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
    const bool tap = mappedInput.wasScreenTapped(x, y);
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
      dispatchSecurity(SecurityAction::Back);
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
                 I18N.get(memo.scene == Scene::Repeat     ? StrId::STR_C4_CHOICE
                          : memo.scene == Scene::Forgot   ? StrId::STR_C4_NEXT_STEPS
                          : entry()                       ? StrId::STR_C4_ENTER_DETAILS
                          : memo.scene == Scene::Remove   ? StrId::STR_C4_CHOICE
                          : memo.scene == Scene::Settings ? StrId::STR_C4_READY
                                                          : StrId::STR_C4_ATTENTION));
    kit::paragraph(renderer, f, Rect{c.x, c.y + f.unit(26), c.width, f.unit(100)},
                   I18N.get(securityCopy[unsigned(memo.scene)].title), kit::Type::Title);
    kit::paragraph(renderer, f, Rect{c.x, securityBodyTop(), c.width, f.unit(100)},
                   I18N.get(securityCopy[unsigned(memo.scene)].body));
    if (entry()) {
      const char* mask[] = {"", "•", "••", "•••", "••••"};
      char numbered[128];
      std::snprintf(numbered, sizeof(numbered), tr(STR_REMINDER_NUMBERED_FORMAT), 1u, tr(STR_C4_CODE));
      kit::row(renderer, f, securityControl(14), f.textDevice ? numbered : tr(STR_C4_CODE),
               mask[memo.entered <= 4 ? memo.entered : 0]);
      if (f.touch)
        for (uint8_t i = 0; i < 12; ++i) {
          char digit[2] = {char('1' + i), 0};
          const auto key = securityControl(i + 2);
          kit::pill(renderer, f, key, i < 9 ? digit : i == 10 ? "0" : "");
          // These approved keypad symbols are not in the bundled text font.
          // Draw their strokes rather than rendering a missing-glyph marker.
          const int x = key.x + key.width / 2, y = key.y + key.height / 2;
          if (i == 9) {
            renderer.drawLine(x - f.unit(9), y, x - f.unit(3), y - f.unit(6));
            renderer.drawLine(x - f.unit(3), y - f.unit(6), x + f.unit(9), y - f.unit(6));
            renderer.drawLine(x + f.unit(9), y - f.unit(6), x + f.unit(9), y + f.unit(6));
            renderer.drawLine(x + f.unit(9), y + f.unit(6), x - f.unit(3), y + f.unit(6));
            renderer.drawLine(x - f.unit(3), y + f.unit(6), x - f.unit(9), y);
            renderer.drawLine(x, y - f.unit(3), x + f.unit(6), y + f.unit(3));
            renderer.drawLine(x, y + f.unit(3), x + f.unit(6), y - f.unit(3));
          } else if (i == 11) {
            renderer.drawLine(x - f.unit(7), y, x - f.unit(2), y + f.unit(5));
            renderer.drawLine(x - f.unit(2), y + f.unit(5), x + f.unit(8), y - f.unit(6));
          }
        }
      if (!f.touch) {
        const int top = securityRowsTop();
        kit::text(renderer, f, Rect{c.x, top + f.unit(78), c.width, f.unit(28)}, tr(STR_C4_DIGIT_CHANGE),
                  kit::Type::Caption, true);
        char hint[96];
        std::snprintf(hint, sizeof(hint), tr(STR_C4_DIGIT_HINT_FORMAT), std::min<unsigned>(memo.entered + 1, 4));
        kit::text(renderer, f, Rect{c.x, top + f.unit(108), c.width, f.unit(28)}, hint, kit::Type::Caption, true);
        for (uint8_t d = 0; d < 4; ++d) {
          char digit[2] = {char('0' + candidate), 0};
          kit::pill(renderer, f, Rect{c.x + d * c.width / 4, top + f.unit(142), c.width / 4 - f.unit(6), f.unit(52)},
                    d == memo.entered ? digit : "•", focus == 2 && d == memo.entered);
        }
      }
    } else if (memo.scene == Scene::Settings)
      kit::row(renderer, f, securityControl(14), tr(STR_C4_PIN_SETTINGS_TITLE),
               I18N.get(memo.configured ? StrId::STR_ON : StrId::STR_OFF), !f.touch && focus == 14);
    const char* labels[] = {securityActionLabel(0), securityActionLabel(1)};
    kit::drawActions(renderer, f,
                     f.actions(securityRowsTop() + (entry()                         ? f.unit(f.touch ? 68 : 236)
                                                    : memo.scene == Scene::Settings ? f.unit(68)
                                                                                    : 0),
                               securityActionCount()),
                     labels, 0, focus < 2 ? focus : -1);
    if (memo.scene == Scene::Unlock || memo.scene == Scene::Wrong)
      kit::text(renderer, f, securityControl(15), tr(STR_C4_PIN_FORGOT_TITLE), kit::Type::Caption);
    kit::footer(renderer, f, I18N.get(securityCopy[unsigned(memo.scene)].title),
                f.touch ? tr(STR_BOOKSYNC_FOOTER_HINT) : tr(STR_SERIES_BUTTON_HINT), tr(STR_C4_VERSION));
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
