// SPDX-License-Identifier: GPL-3.0-or-later
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <components/keyboard/keyboard.h>

#include <cstring>

#include "AccountScreen.h"
#include "Memory.h"
#include "NetworkPhase.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "booksync/ui/account/AccountForm.h"
#include "components/BookSyncPresentation.h"
#include "components/UITheme.h"
#include "fontIds.h"
namespace booksync {
namespace {
namespace fui = freeink::ui;
namespace kit = BookSyncPresentation;
// Foreground presentation fence, guarded by RenderLock. These scalars describe
// the completed frame; they do not retain another view or framebuffer.
bool formVisible = false;
uint64_t paintedForm = 0, paintedRevision = 0;
AccountScene paintedScene = AccountScene::Out;
#ifdef SIMULATOR
uint32_t formPaints = 0;
Rect formTargets[64];
#endif
class AccountFormActivity final : public Activity {
  AccountForm form;
  bool shifted = false, symbols = false, expandedKeys = false;
  uint8_t control = 0;
  mutable char failureText_[64]{};
  kit::Frame presentation() const { return kit::screenFrame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()); }
  kit::Frame paragraphFrame() const {
    auto f = presentation();
    // Keep the approved paragraph measure on wider panels. Fields and controls
    // still use the runtime canvas; Flow and paragraph painting share this cap.
    const int extra = f.content().width - f.unit(444);
    if (extra > 0) f.area.width -= extra;
    return f;
  }
  kit::Flow contentFlow() const {
    const auto f = paragraphFrame();
    const auto scene = form.view().scene;
    const bool hasRows = scene == AccountScene::Out || scene == AccountScene::In || scene == AccountScene::Limited ||
                         scene == AccountScene::Manual;
    return kit::flow(renderer, f, title(), body(), hasRows ? 3 : 0);
  }
  int formContentTop() const { return contentFlow().titleY; }
  int bodyTop() const { return contentFlow().bodyY; }
  int detailsTop() const { return contentFlow().rowsY; }
  Rect keyboardBounds() const {
    const auto f = presentation();
    const int height = f.unit(expandedKeys ? 172 : 118);
    // Button devices open the grid below the actions, but never into the
    // footer now that content starts below the shared top gap.
    const int footerTop = f.footer().y - height - f.unit(12);
    const int top =
        f.touch ? footerTop : std::min(footerTop, actionTop() + f.unit(2 * (f.textDevice ? 44 : 50) + 14 + 18));
    return Rect{f.content().x, top, f.content().width, height};
  }
  Rect fieldBounds(uint8_t index) const {
    const auto f = presentation();
    return f.row(detailsTop() + index * f.unit(62));
  }
  int actionTop() const { return contentFlow().actionsY; }
  TouchActionButtons::Layout actionLayout() const { return presentation().actions(actionTop(), form.actions()); }
  Rect actionBounds(uint8_t index) const { return actionLayout().buttons[index]; }
  const fui::KeyboardLayout& formKeyboardLayout() const {
    return fui::builtinKeyboardLayout(fui::KeyboardLayoutId::QwertyEn, shifted, symbols, false);
  }
  uint8_t keyCount() const {
    if (!expandedKeys) return 30;
    uint8_t count = 0;
    for (uint8_t r = 0; r < formKeyboardLayout().rowCount; ++r) count += formKeyboardLayout().rows[r].count;
    return count;
  }
  // SDK key tables supply labels, output and controls. One geometry function is
  // shared by touch hit testing and drawing on every profile.
  Rect keyBounds(uint8_t index) const {
    const auto b = keyboardBounds();
    if (!expandedKeys) {
      const auto f = presentation();
      const int gap = f.unit(5), height = f.unit(36);
      const int column = index % 10;
      const int left = (b.width + gap) * column / 10;
      const int right = (b.width + gap) * (column + 1) / 10 - gap;
      return Rect{b.x + left, b.y + (index / 10) * (height + gap), right - left, height};
    }
    const auto& l = formKeyboardLayout();
    const int height = b.height / l.rowCount;
    for (uint8_t r = 0; r < l.rowCount; ++r) {
      const auto& row = l.rows[r];
      int units = row.insetUnits * 2;
      for (uint8_t c = 0; c < row.count; ++c) units += row.keys[c].widthUnits;
      if (index < row.count) {
        int before = row.insetUnits;
        for (uint8_t c = 0; c < index; ++c) before += row.keys[c].widthUnits;
        return Rect{b.x + b.width * before / units, b.y + r * height, b.width * row.keys[index].widthUnits / units - 3,
                    height - 4};
      }
      index -= row.count;
    }
    return Rect{};
  }
  const fui::KeyboardKey* keyAt(uint8_t index) const {
    if (!expandedKeys) {
      static constexpr fui::KeyboardKey period{".", ".", fui::KeyKind::Normal, fui::StateNormal, '.'};
      if (index == 28) return &period;
      const auto& layout = formKeyboardLayout();
      if (index < 19) return &layout.rows[index < 10 ? 0 : 1].keys[index < 10 ? index : index - 10];
      if (index >= 20 && index < 27) {
        uint8_t normal = 0;
        const auto& row = layout.rows[2];
        for (uint8_t i = 0; i < row.count; ++i)
          if (row.keys[i].kind == fui::KeyKind::Normal && normal++ == index - 20) return &row.keys[i];
      }
      const auto kind = index == 19 ? fui::KeyKind::Delete : index == 27 ? fui::KeyKind::Space : fui::KeyKind::Ok;
      for (uint8_t r = 0; r < layout.rowCount; ++r)
        for (uint8_t c = 0; c < layout.rows[r].count; ++c)
          if (layout.rows[r].keys[c].kind == kind) return &layout.rows[r].keys[c];
      return nullptr;
    }
    for (uint8_t r = 0; r < formKeyboardLayout().rowCount; ++r) {
      const auto& row = formKeyboardLayout().rows[r];
      if (index < row.count) return &row.keys[index];
      index -= row.count;
    }
    return nullptr;
  }
  static bool inside(Rect r, int x, int y) { return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height; }
  const char* title() const {
    switch (form.view().scene) {
      case AccountScene::Manual:
        return tr(STR_ACCOUNT_MANUAL_TITLE);
      case AccountScene::Busy:
        return tr(STR_ACCOUNT_BUSY_TITLE);
      case AccountScene::Expired:
        return tr(STR_ACCOUNT_EXPIRED_TITLE);
      case AccountScene::Failed:
        return tr(STR_ACCOUNT_FAILED_TITLE);
      case AccountScene::Old:
        return tr(STR_ACCOUNT_OLD_TITLE);
      default:
        return tr(STR_ACCOUNT_YOUR_SERVER);
    }
  }
  const char* body() const {
    switch (form.view().scene) {
      case AccountScene::Out:
        return tr(STR_ACCOUNT_OUT_BODY);
      case AccountScene::In:
        return tr(STR_ACCOUNT_IN_BODY);
      case AccountScene::Limited:
        return tr(STR_ACCOUNT_LIMITED_BODY);
      case AccountScene::Manual:
        return tr(STR_ACCOUNT_MANUAL_BODY);
      case AccountScene::Busy:
        return tr(STR_ACCOUNT_BUSY_BODY);
      case AccountScene::Expired:
        return tr(STR_ACCOUNT_EXPIRED_BODY);
      case AccountScene::Failed:
        if (form.view().failure == SignInReason::WrongCredentials) return tr(STR_ACCOUNT_WRONG_CREDENTIALS);
        if (form.view().failure == SignInReason::Unreachable) return tr(STR_ACCOUNT_UNREACHABLE);
        if (form.view().failure == SignInReason::ServerReply && form.view().httpStatus) {
          std::snprintf(failureText_, sizeof(failureText_), tr(STR_ACCOUNT_HTTP_FORMAT),
                        unsigned(form.view().httpStatus));
          return failureText_;
        }
        return tr(STR_ACCOUNT_FAILED_BODY);
      default:
        return tr(STR_ACCOUNT_OLD_BODY);
    }
  }
  const char* actionLabel(uint8_t index) const {
    switch (form.view().scene) {
      case AccountScene::Out:
        return index == 0 ? tr(STR_ACCOUNT_SIGN_IN) : tr(STR_ACCOUNT_USE_SAVED);
      case AccountScene::In:
        return index == 0 ? tr(STR_ACCOUNT_SIGN_IN_AGAIN) : tr(STR_BACK);
      case AccountScene::Limited:
      case AccountScene::Old:
        return tr(STR_BACK);
      case AccountScene::Busy:
        return tr(STR_CANCEL);
      case AccountScene::Manual:
        return index == 0 ? tr(STR_CANCEL) : tr(STR_ACCOUNT_SIGN_IN);
      case AccountScene::Expired:
        return index == 0 ? tr(STR_ACCOUNT_START_AGAIN) : tr(STR_CANCEL);
      case AccountScene::Failed:
        return index == 0 ? tr(STR_ACCOUNT_TRY_AGAIN) : tr(STR_CANCEL);
      default:
        return index == 0 ? tr(STR_ACCOUNT_TRY_AGAIN) : tr(STR_CANCEL);
    }
  }
  void activateControl(bool held = false) {
    // The approved compact grid opens the complete SDK keyboard by holding '.'.
    // This keeps punctuation, numbers and case available for real credentials.
    if (held && !expandedKeys && control == 33) {
      expandedKeys = true;
      control = 5;
      return;
    }
    if (control < 2)
      form.chooseForm(control);
    else if (control < 5) {
      while (form.field() != control - 2) form.advanceFormField();
    } else if (const auto* key = keyAt(control - 5)) {
      if (key->kind == fui::KeyKind::Shift)
        shifted = !shifted;
      else if (key->kind == fui::KeyKind::Mode)
        symbols = !symbols;
      else if (key->value == fui::QWERTY_KEY_BACKSPACE)
        form.eraseForm();
      else if (key->value == fui::QWERTY_KEY_ENTER)
        form.advanceFormField();
      else if (key->output)
        for (const char* p = key->output; *p; ++p) form.appendForm(*p);
      else if (key->value == fui::QWERTY_KEY_SPACE)
        form.appendForm(' ');
      if (control >= keyCount() + 5) control = 5;
    }
  }

 public:
  AccountFormActivity(GfxRenderer& renderer, MappedInputManager& input, Library& library)
      : Activity("AccountForm", renderer, input), form(library) {}
  void onEnter() override {
    Activity::onEnter();
    setNetworkReading(!installNetworkMemory());
    formVisible = true;
    paintedForm = paintedRevision = 0;
    paintedScene = AccountScene::Out;
    form.enterForm();
    requestUpdate();
  }
  void onExit() override {
    form.retireForm();
    formVisible = false;
    setNetworkReading(true);
#ifdef SIMULATOR
    for (auto& target : formTargets) target = Rect{};
#endif
    Activity::onExit();
  }
  void loop() override {
    RenderLock lock;
    bool changed = form.pollForm();
    if (!form.live()) {
      activityManager.popActivity();
      return;
    }
    if (changed) control = 0;
    int x = 0, y = 0;
    unsigned long heldMs = 0;
    const bool tapped = mappedInput.wasScreenTapped(x, y, heldMs);
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) || (tapped && inside(presentation().back(), x, y)))
      form.retireForm();
    else if (form.view().scene == AccountScene::Manual) {
      if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) {
        if (control + 1 < 5 + keyCount()) ++control;
        changed = true;
      } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
        if (control) --control;
        changed = true;
      } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
        activateControl(mappedInput.getHeldTime() >= 600);
        changed = true;
      } else if (tapped) {
        for (uint8_t i = 0; i < 2; ++i)
          if (inside(actionBounds(i), x, y)) {
            control = i;
            activateControl();
            changed = true;
          }
        for (uint8_t i = 0; i < 3; ++i)
          if (inside(fieldBounds(i), x, y)) {
            control = i + 2;
            activateControl();
            changed = true;
          }
        for (uint8_t i = 0; i < keyCount(); ++i)
          if (inside(keyBounds(i), x, y)) {
            control = i + 5;
            activateControl(heldMs >= 600);
            changed = true;
            break;
          }
      }
    } else {
      if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) {
        form.stepForm(1);
        changed = true;
      } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
        form.stepForm(-1);
        changed = true;
      } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
        form.activateForm();
        changed = true;
      } else if (tapped)
        for (uint8_t i = 0; i < form.actions(); ++i)
          if (inside(actionBounds(i), x, y)) {
            form.chooseForm(i);
            changed = true;
            break;
          }
    }
    if (!form.live())
      activityManager.popActivity();
    else if (changed)
      requestUpdate();
  }
  void render(RenderLock&&) override {
    if (!form.live()) return;
#ifdef SIMULATOR
    ++formPaints;
    for (auto& target : formTargets) target = Rect{};
    for (uint8_t i = 0; i < form.actions(); ++i) formTargets[i] = actionBounds(i);
    if (form.view().scene == AccountScene::Manual) {
      for (uint8_t i = 0; i < 3; ++i) formTargets[i + 2] = fieldBounds(i);
      for (uint8_t i = 0; i < keyCount() && i + 5 < 64; ++i) formTargets[i + 5] = keyBounds(i);
    }
#endif
    renderer.clearScreen();
    const auto f = presentation();
    const auto c = f.content();
    const auto paragraph = paragraphFrame();
    const auto text = paragraph.content();
    kit::header(renderer, f, tr(STR_ACCOUNT_YOUR_SERVER));
    kit::paragraph(renderer, paragraph, Rect{text.x, formContentTop(), text.width, f.unit(80)}, title(),
                   kit::Type::Title);
    kit::paragraph(renderer, paragraph, Rect{text.x, bodyTop(), text.width, f.unit(120)}, body());
    const auto scene = form.view().scene;
    if (scene == AccountScene::Out || scene == AccountScene::In || scene == AccountScene::Limited) {
      const auto& a = form.view().account;
      const char* labels[] = {tr(STR_ACCOUNT_ACCOUNT), tr(STR_ACCOUNT_SYNC), tr(STR_ACCOUNT_CATALOG)};
      const bool supported[] = {a.accountSupported, a.syncSupported, a.catalogSupported};
      const bool ready[] = {a.signedIn, a.syncReady, a.catalogReady};
      for (uint8_t i = 0; i < 3; ++i) {
        const auto r = fieldBounds(i);
        kit::row(renderer, f, r, labels[i],
                 !supported[i] ? tr(STR_ACCOUNT_NOT_SUPPORTED)
                 : ready[i]    ? (i == 0 ? tr(STR_ACCOUNT_SIGNED_IN) : tr(STR_ACCOUNT_AVAILABLE))
                               : (i == 0 ? tr(STR_ACCOUNT_NOT_SIGNED_IN) : tr(STR_ACCOUNT_NOT_SET)));
      }
    }
    if (scene == AccountScene::Manual) {
      const char* labels[] = {tr(STR_ACCOUNT_SERVER), tr(STR_ACCOUNT_USER), tr(STR_ACCOUNT_PASSWORD)};
      const char* values[] = {form.entry().server.data(), form.entry().user.data(), tr(STR_ACCOUNT_MASKED)};
      for (uint8_t i = 0; i < 3; ++i) {
        const auto r = fieldBounds(i);
        kit::row(renderer, f, r, labels[i], values[i][0] ? values[i] : tr(STR_ACCOUNT_NOT_ENTERED), control == i + 2,
                 false, control >= 5 && form.field() == i);
      }
      if (f.touch) {
        const int y = keyboardBounds().y - f.unit(13);
        renderer.drawLine(f.area.x, y, f.area.x + f.area.width - 1, y);
      }
      for (uint8_t i = 0; i < keyCount(); ++i) {
        const auto r = keyBounds(i);
        const auto* key = keyAt(i);
        renderer.drawRoundedRect(r.x, r.y, r.width, r.height, expandedKeys && control == i + 5 ? 2 : 1, f.unit(5),
                                 true);
        if (!f.touch && !expandedKeys && (control == i + 5 || (i == 0 && control == 0)))
          renderer.drawRoundedRect(r.x - f.unit(5), r.y - f.unit(5), r.width + f.unit(10), r.height + f.unit(10), 3,
                                   f.unit(10), true);
        if (!expandedKeys && (i == 19 || i == 29)) {
          const int cx = r.x + r.width / 2, cy = r.y + r.height / 2;
          if (i == 29) {
            renderer.drawLine(cx - 7, cy, cx - 2, cy + 5);
            renderer.drawLine(cx - 2, cy + 5, cx + 8, cy - 6);
          } else {
            renderer.drawLine(cx - 10, cy, cx - 4, cy - 7);
            renderer.drawLine(cx - 4, cy - 7, cx + 9, cy - 7);
            renderer.drawLine(cx + 9, cy - 7, cx + 9, cy + 7);
            renderer.drawLine(cx + 9, cy + 7, cx - 4, cy + 7);
            renderer.drawLine(cx - 4, cy + 7, cx - 10, cy);
            renderer.drawLine(cx - 2, cy - 3, cx + 4, cy + 3);
            renderer.drawLine(cx - 2, cy + 3, cx + 4, cy - 3);
          }
          continue;
        }
        char letter[2]{};
        const char* label = key->label;
        if (!expandedKeys) {
          if (key->output && key->output[0] >= 'a' && key->output[0] <= 'z') {
            letter[0] = key->output[0] - 'a' + 'A';
            label = letter;
          } else if (i == 27)
            label = " ";
        }
        if (!label)
          label = key->kind == fui::KeyKind::Shift          ? tr(STR_ACCOUNT_SHIFT)
                  : key->value == fui::QWERTY_KEY_BACKSPACE ? tr(STR_ACCOUNT_DELETE)
                  : key->value == fui::QWERTY_KEY_ENTER     ? tr(STR_ACCOUNT_NEXT_FIELD)
                                                            : tr(STR_ACCOUNT_SPACE);
        kit::text(renderer, f, Rect{r.x + 3, r.y + 2, r.width - 6, r.height - 4}, label,
                  expandedKeys ? kit::Type::Body : kit::Type::Value, true, true, true);
      }
    }

    const char* labels[3]{};
    for (uint8_t i = 0; i < form.actions(); ++i) labels[i] = actionLabel(i);
    kit::drawActions(renderer, f, actionLayout(), labels, 0,
                     scene == AccountScene::Manual ? control < 2 ? control : -1 : form.focus());
    kit::footer(renderer, f, title(), f.touch ? nullptr : tr(STR_SERIES_BUTTON_HINT));
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    paintedForm = form.view().form;
    paintedRevision = form.view().revision;
    paintedScene = scene;
  }
};
static_assert(sizeof(AccountFormActivity) <= 4096);
}  // namespace
bool accountFormWorkFrameReady(uint64_t form, uint64_t revision) {
  return !formVisible || (paintedScene == AccountScene::Busy && paintedForm == form && paintedRevision == revision);
}
void showAccountForm(GfxRenderer& renderer, MappedInputManager& input, Library& library) {
  // <=4 KiB foreground activity holds the entry, cached view and QR workspace;
  // too large for a task stack, freed by ActivityManager on exit. No extra framebuffer.
  auto screen = makeUniqueNoThrow<AccountFormActivity>(renderer, input, library);
  if (!screen) {
    LOG_ERR("BSA", "Cannot allocate account screen");
    return;
  }
  activityManager.replaceActivity(std::move(screen));
}
#ifdef SIMULATOR
bool accountFormControlCenter(uint8_t index, int& x, int& y) {
  RenderLock lock;
  if (index >= 64 || formTargets[index].width <= 0) return false;
  const auto r = formTargets[index];
  x = r.x + r.width / 2;
  y = r.y + r.height / 2;
  return true;
}
uint32_t accountFormPaints() {
  RenderLock lock;
  return formPaints;
}
#endif
}  // namespace booksync
