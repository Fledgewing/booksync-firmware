// SPDX-License-Identifier: GPL-3.0-or-later
#include "FinishRecoveryScreen.h"
#ifdef SIMULATOR
#include <I18n.h>
#include <Memory.h>
#if CROSSINK_SCALABLE_FONTS
#include <ScalableBuiltins.h>
#endif

#include <cstdio>

#include "activities/Activity.h"
#include "fontIds.h"
namespace booksync {
namespace kit = BookSyncPresentation;
Rect finishRecoverySheet(const kit::Frame& f) {
  const int bottom = f.area.y + f.area.height - f.unit(48);
  return Rect{f.area.x, bottom - f.unit(480), f.area.width, f.unit(480)};
}
Rect finishRecoveryControl(const kit::Frame& f, FinishRecoveryAction a) {
  const auto s = finishRecoverySheet(f);
  if (a == FinishRecoveryAction::Undo)
    return Rect{s.x + s.width - f.unit(104), s.y + f.unit(19), f.unit(84), f.unit(52)};
  const int width = (s.width - f.unit(52)) / 2;
  return Rect{s.x + f.unit(20) + (a == FinishRecoveryAction::Home ? width + f.unit(12) : 0),
              s.y + s.height - f.unit(68), width, f.unit(52)};
}
namespace {
void action(const GfxRenderer& r, const kit::Frame& f, Rect b, const char* label, bool focus) {
  const int radius = f.textDevice ? 0 : f.unit(24);
  r.drawRoundedRect(b.x, b.y, b.width, b.height, 1, radius, true);
  if (focus && !f.touch)
    r.drawRoundedRect(b.x - f.unit(4), b.y - f.unit(4), b.width + f.unit(8), b.height + f.unit(8), f.textDevice ? 2 : 3,
                      radius + (f.textDevice ? 0 : f.unit(4)), true);
  char text[128];
  std::snprintf(text, sizeof(text), "%s%s", focus && f.textDevice ? "› " : "", label);
  kit::text(r, f, Rect{b.x + f.unit(12), b.y, b.width - f.unit(24), b.height}, text, kit::Type::Label, !f.textDevice);
}
// Recovery headings are larger than action labels, matching the 22px design.
void heading(const GfxRenderer& r, Rect b, const char* label, int id = UI_10_FONT_ID) {
  const auto ink = r.getTextVerticalBounds(id, label, EpdFontFamily::BOLD);
  r.beginTextClip(b.x, b.y, b.width, b.height);
  r.drawText(id, b.x, b.y + (b.height - ink.bottom + ink.top) / 2 - ink.top, label, true, EpdFontFamily::BOLD);
  r.endTextClip();
}
class FinishRecoveryActivity final : public Activity {
  Library& port_;
  FinishRecoveryView view_{};
  FinishRecoveryAction focus_ = FinishRecoveryAction::BackToBook;
  bool live_ = false;
  kit::Frame frame() const { return kit::frame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()); }
  void activate(FinishRecoveryAction a) {
    if (a == FinishRecoveryAction::Undo && view_.state != FinishRecoveryState::ResultUnknown) return;
    if (!port_.finishRecoveryAction({view_.lifetime, view_.event, a})) return;
    if (a == FinishRecoveryAction::Undo) {
      // The provider publishes only after durable acceptance; no optimistic
      // restoration, timers, automatic retry or work from render().
      view_.state = FinishRecoveryState::UndoPending;
      FinishRecoveryView next;
      next = port_.finishRecoveryView();
      if (next.available && next.lifetime == view_.lifetime && next.event == view_.event) {
        next.title.back() = 0;
        if (next.state != FinishRecoveryState::ResultUnknown) view_ = next;
      }
      focus_ = FinishRecoveryAction::BackToBook;
      requestUpdate();
    } else {
      live_ = false;
      if (a == FinishRecoveryAction::Home)
        activityManager.goHome();
      else
        finish();
    }
  }

 public:
  FinishRecoveryActivity(GfxRenderer& r, MappedInputManager& i, Library& p)
      : Activity("FinishRecovery", r, i), port_(p) {}
  bool requiresFreshBackdrop() const override { return true; }
  bool allowGlobalHomeGesture() const override { return false; }
  bool allowFrontlightPanelGesture() const override { return false; }
  void onEnter() override {
    Activity::onEnter();
    view_ = port_.finishRecoveryView();
    live_ = view_.available && view_.lifetime && view_.event &&
            unsigned(view_.state) <= unsigned(FinishRecoveryState::PreviousUnknown);
    view_.title.back() = 0;
    if (!live_) {
      finish();
      return;
    }
#if CROSSINK_SCALABLE_FONTS
    // Reuse the reader's existing fallible serif family cache, once outside
    // paint. C3 uses its retained flash bitmap face without this allocation.
    ensureScalableBuiltinFamily(renderer, 1);
#endif
    requestUpdate();
  }
  void onExit() override {
    live_ = false;
    Activity::onExit();
  }
  void loop() override {
    RenderLock lock;
    if (!live_) return;
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      activate(FinishRecoveryAction::BackToBook);
      return;
    }
    if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) {
      focus_ = focus_ == FinishRecoveryAction::Undo ? FinishRecoveryAction::BackToBook : FinishRecoveryAction::Home;
      requestUpdate();
    } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
      focus_ = focus_ == FinishRecoveryAction::Home                ? FinishRecoveryAction::BackToBook
               : view_.state == FinishRecoveryState::ResultUnknown ? FinishRecoveryAction::Undo
                                                                   : FinishRecoveryAction::BackToBook;
      requestUpdate();
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      activate(focus_);
    }
    if (!live_) return;
    int x = 0, y = 0;
    if (mappedInput.wasScreenTapped(x, y)) {
      const auto f = frame();
      if (y < finishRecoverySheet(f).y) {
        activate(FinishRecoveryAction::BackToBook);
        return;
      }
      for (const auto a : {FinishRecoveryAction::BackToBook, FinishRecoveryAction::Home, FinishRecoveryAction::Undo}) {
        const auto b = finishRecoveryControl(f, a);
        if (x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height) {
          activate(a);
          break;
        }
      }
    }
  }
  void render(RenderLock&&) override {
    if (live_) {
      drawFinishRecovery(renderer, frame(), view_, focus_);
      renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    }
  }
};
}  // namespace
void drawFinishRecovery(const GfxRenderer& r, const kit::Frame& f, const FinishRecoveryView& v,
                        FinishRecoveryAction focus) {
  const auto s = finishRecoverySheet(f);
  r.fillRect(s.x, s.y, s.width, s.height, false);
  r.fillRect(s.x, s.y, s.width, f.unit(3));
  const bool undo = v.state == FinishRecoveryState::UndoPending;
  const bool unknown = v.state == FinishRecoveryState::PreviousUnknown;
  const char* status = undo ? tr(STR_FINISH_UNDO_PENDING) : tr(STR_FINISH_MARKED);
  const int statusWidth = s.width - f.unit(v.state == FinishRecoveryState::ResultUnknown ? 136 : 40);
  if (undo || f.textDevice)
    heading(r, Rect{s.x + f.unit(20), s.y + f.unit(19), statusWidth, f.unit(52)}, status, BOOKSYNC_BODY_FONT_ID);
  // Checkmark is decoration; X3 deliberately remains text-only. Draw it rather
  // than relying on a glyph that is absent from the compact retained font.
  if (!undo && !f.textDevice) {
    r.fillRect(s.x + f.unit(20), s.y + f.unit(37), f.unit(16), f.unit(17), false);
    r.drawLine(s.x + f.unit(21), s.y + f.unit(45), s.x + f.unit(25), s.y + f.unit(49));
    r.drawLine(s.x + f.unit(25), s.y + f.unit(49), s.x + f.unit(32), s.y + f.unit(39));
    heading(r, Rect{s.x + f.unit(40), s.y + f.unit(19), statusWidth - f.unit(20), f.unit(52)}, status,
            BOOKSYNC_BODY_FONT_ID);
  }
  kit::text(r, f, Rect{s.x + f.unit(20), s.y + f.unit(83), s.width - f.unit(40), f.unit(33)}, v.title.data(),
            kit::Type::Title);
  kit::text(r, f, Rect{s.x + f.unit(20), s.y + f.unit(120), s.width - f.unit(40), f.unit(19)}, tr(STR_FINISH_META),
            kit::Type::Value);
  const char* first = undo ? tr(STR_FINISH_UNDO_WAIT) : unknown ? tr(STR_FINISH_PRIOR_BODY) : tr(STR_FINISH_WAIT);
  const char* second = undo ? tr(STR_FINISH_UNDO_SAVED) : unknown ? tr(STR_FINISH_PRIOR_KEEP) : tr(STR_FINISH_SAVED);
  const int panelX = s.x + f.unit(20), panelY = s.y + f.unit(155), panelW = s.width - f.unit(40);
  const int innerW = panelW - f.unit(30);
  const int firstH = kit::paragraphHeight(r, f, innerW, first);
  const int secondH = kit::paragraphHeight(r, f, innerW, second);
  const int panelH = f.unit(72) + firstH + secondH;
  r.drawRoundedRect(panelX, panelY, panelW, panelH, 1, f.textDevice ? 0 : f.unit(10), true);
  heading(r, Rect{panelX + f.unit(15), panelY + f.unit(14), innerW, f.unit(27)},
          undo      ? tr(STR_FINISH_UNDO_HEADING)
          : unknown ? tr(STR_FINISH_PRIOR_HEADING)
                    : tr(STR_FINISH_HEADING));
  kit::paragraph(r, f, Rect{panelX + f.unit(15), panelY + f.unit(49), innerW, firstH}, first);
  kit::paragraph(r, f, Rect{panelX + f.unit(15), panelY + f.unit(57) + firstH, innerW, secondH}, second);
  kit::text(r, f, Rect{panelX, panelY + panelH + f.unit(12), panelW, f.unit(20)}, tr(STR_FINISH_KEEP),
            kit::Type::Value);
  if (v.state == FinishRecoveryState::ResultUnknown)
    action(r, f, finishRecoveryControl(f, FinishRecoveryAction::Undo),
           f.textDevice ? tr(STR_FINISH_UNDO_NUMBERED) : tr(STR_FINISH_UNDO), focus == FinishRecoveryAction::Undo);
  const auto back = FinishRecoveryAction::BackToBook, home = FinishRecoveryAction::Home;
  action(r, f, finishRecoveryControl(f, back),
         f.textDevice
             ? (v.state == FinishRecoveryState::ResultUnknown ? tr(STR_FINISH_BACK_TWO) : tr(STR_FINISH_BACK_ONE))
             : tr(STR_FINISH_BACK),
         focus == back);
  action(r, f, finishRecoveryControl(f, home),
         f.textDevice
             ? (v.state == FinishRecoveryState::ResultUnknown ? tr(STR_FINISH_HOME_THREE) : tr(STR_FINISH_HOME_TWO))
             : tr(STR_HOME),
         focus == home);
}
std::unique_ptr<Activity> createFinishRecovery(GfxRenderer& r, MappedInputManager& i, Library& p) {
  // Foreground ActivityManager ownership, one allocation per user-opened sheet;
  // no per-frame allocation and no copied backdrop/framebuffer.
  auto activity = makeUniqueNoThrow<FinishRecoveryActivity>(r, i, p);
  if (!activity)
    LOG_ERR("F20", "Cannot allocate finish recovery presentation");
  else
    LOG_INF("F20", "Recovery activity allocation: %u bytes", unsigned(sizeof(FinishRecoveryActivity)));
  return activity;
}
}  // namespace booksync
#endif
