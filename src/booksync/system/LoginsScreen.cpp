// SPDX-License-Identifier: GPL-3.0-or-later
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <components/keyboard/keyboard.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "AccountScreen.h"
#include "activities/Activity.h"
#include "booksync/ui/account/Logins.h"
#include "components/BookSyncPresentation.h"
namespace booksync {
namespace {
namespace kit = BookSyncPresentation;
namespace fui = freeink::ui;
#ifdef SIMULATOR
Rect targets[64];
uint32_t paints = 0;
#endif
class LoginsActivity final : public Activity {
  Library& library_;
  Logins form_;
  char time_[6] = "--:--", battery_[12] = "--%";
  uint8_t key_ = 0;
  bool keys_ = false, shifted_ = false, symbols_ = false, expanded_ = false;
#ifdef SIMULATOR
  const char* specimen_ = nullptr;  // Scenario-owned static ID, never input/credentials.
#endif
  kit::Frame frame() const { return kit::frame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()); }
  int width() const { return renderer.getScreenWidth(); }
  int height() const { return renderer.getScreenHeight(); }
  Rect bodyRect(int y, int h) const { return Rect{16, y, width() - 32, h}; }
  int text(Rect r, const char* s, int size, int line, bool bold = false, bool serif = false, int align = 0,
           bool paint = true) const {
    return kit::accountText(renderer, frame(), r, s, size, line, bold, serif, align, paint);
  }
  bool isSyncLogin() const { return form_.service() == LoginService::Sync; }
  const char* serviceTitle() const { return isSyncLogin() ? tr(STR_LOGINS_SYNC) : tr(STR_LOGINS_OPDS); }
  const char* originLabel(LoginOrigin o) const {
    return o == LoginOrigin::User      ? tr(STR_LOGINS_ORIGIN_USER)
           : o == LoginOrigin::Account ? tr(STR_LOGINS_ORIGIN_ACCOUNT)
                                       : tr(STR_LOGINS_ORIGIN_NONE);
  }
  const char* title() const {
    switch (form_.page()) {
      case LoginPage::Overview:
        return tr(STR_ACCOUNT_YOUR_SERVER);
      case LoginPage::ConfirmSignOut:
        return tr(STR_LOGINS_SIGNOUT_TITLE);
      case LoginPage::ConfirmRemoval:
        return isSyncLogin() ? tr(STR_LOGINS_REMOVE_SYNC_TITLE) : tr(STR_LOGINS_REMOVE_OPDS_TITLE);
      case LoginPage::Origins:
        return tr(STR_LOGINS_SIGNED_IN);
      default:
        return serviceTitle();
    }
  }
  const char* signoutBody() const {
    const auto s = form_.view().syncOrigin, o = form_.view().catalogOrigin;
    static constexpr StrId copy[3][3] = {
        {StrId::STR_LOGINS_SIGNOUT_NONE_NONE, StrId::STR_LOGINS_SIGNOUT_NONE_USER,
         StrId::STR_LOGINS_SIGNOUT_NONE_ACCOUNT},
        {StrId::STR_LOGINS_SIGNOUT_USER_NONE, StrId::STR_LOGINS_SIGNOUT_USER_USER,
         StrId::STR_LOGINS_SIGNOUT_USER_ACCOUNT},
        {StrId::STR_LOGINS_SIGNOUT_ACCOUNT_NONE, StrId::STR_LOGINS_SIGNOUT_ACCOUNT_USER,
         StrId::STR_LOGINS_SIGNOUT_ACCOUNT_ACCOUNT}};
    return I18n::getInstance().get(copy[static_cast<unsigned>(s)][static_cast<unsigned>(o)]);
  }
  const char* errorTitle(LoginError e) const {
    switch (e) {
      case LoginError::Unauthorized:
        return tr(STR_LOGINS_UNAUTHORIZED);
      case LoginError::Unavailable:
        return tr(STR_LOGINS_UNAVAILABLE);
      case LoginError::Forbidden:
        return tr(STR_LOGINS_FORBIDDEN);
      case LoginError::Expired:
        return tr(STR_LOGINS_EXPIRED);
      case LoginError::Unsupported:
        return tr(STR_LOGINS_UNSUPPORTED);
      default:
        return tr(STR_LOGINS_FAILED);
    }
  }
  const char* errorBody(LoginError e) const {
    return e == LoginError::Unauthorized  ? tr(STR_LOGINS_UNAUTHORIZED_BODY)
           : e == LoginError::Unavailable ? tr(STR_LOGINS_UNAVAILABLE_BODY)
                                          : "";
  }
  const char* outcome(bool syncSlot) const {
    const auto o = syncSlot ? form_.view().syncOutcome : form_.view().catalogOutcome;
    switch (o) {
      case LoginOutcome::Kept:
        return syncSlot ? tr(STR_LOGINS_SYNC_KEPT) : tr(STR_LOGINS_OPDS_KEPT);
      case LoginOutcome::Created:
        return syncSlot ? tr(STR_LOGINS_SYNC_CREATED) : tr(STR_LOGINS_OPDS_CREATED);
      case LoginOutcome::Found:
        return syncSlot ? tr(STR_LOGINS_SYNC_FOUND) : tr(STR_LOGINS_OPDS_FOUND);
      case LoginOutcome::NotSet:
        return syncSlot ? tr(STR_LOGINS_SYNC_NOT_SET) : tr(STR_LOGINS_OPDS_NOT_SET);
      default:
        return syncSlot ? tr(STR_LOGINS_SYNC_UNKNOWN) : tr(STR_LOGINS_OPDS_UNKNOWN);
    }
  }
  Rect titleRect(int h = 120) const {
    auto r = bodyRect(96, h);
    // The retained serif is narrower than the gallery's Georgia title face.
    // A shared title measure preserves approved wrapping on Pro/Classic.
    if (!frame().textDevice) r.width = std::min(r.width, 420);
    return r;
  }
  int loginTitleHeight() const {
    return text(titleRect(), title(), frame().textDevice ? 25 : 26, 30, true, true, 0, false);
  }
  int subTop() const { return 96 + loginTitleHeight() + 12; }
  void formSubtitle(char (&out)[256]) const {
    std::snprintf(out, sizeof(out), "%s · %s", originLabel(form_.origin()),
                  isSyncLogin() ? tr(STR_LOGINS_SYNC_BODY) : tr(STR_LOGINS_OPDS_BODY));
  }
  int fieldsTop() const {
    char sub[256];
    formSubtitle(sub);
    return subTop() + text(bodyRect(subTop(), 160), sub, 14, 20, false, false, 0, false) + 14;
  }
  Rect field(uint8_t i) const { return bodyRect(fieldsTop() + (i * 654 + 5) / 10, 57); }
  int managementTop() const { return fieldsTop() + 196 + (isSyncLogin() ? 26 : 0); }
  int formActionsTop() const {
    const int rows = form_.page() == LoginPage::Entering ? 0 : form_.canReplace() + form_.canRemove();
    int y = managementTop() + rows * 54 + (rows ? 8 : 0);
    if (form_.error() != LoginError::None) {
      y += text(bodyRect(y, 180), errorTitle(form_.error()), 14, 20, true, false, 0, false) +
           text(bodyRect(y, 100), errorBody(form_.error()), 14, 20, false, false, 0, false) + 8;
    }
    return y + 6;
  }
  void hit(Rect r, uint8_t index) const {
#ifdef SIMULATOR
    if (index < 64) targets[index] = r;
#endif
  }
  void action(Rect r, const char* label, uint8_t index) const {
    hit(r, index);
    kit::accountAction(renderer, frame(), r, label, !keys_ && form_.focus() == index);
  }
  void pair(int y, const char* left, const char* right) const {
    const int w = (width() - 42) / 2;
    action(Rect{16, y, w, 50}, left, 0);
    action(Rect{26 + w, y, width() - 42 - w, 50}, right, 1);
  }
  void row(Rect r, const char* label, const char* value, uint8_t control, bool bold) const {
    hit(r, control);
    renderer.drawLine(r.x, r.y + r.height - 1, r.x + r.width - 1, r.y + r.height - 1);
    text(Rect{r.x + 6, r.y + 16, r.width - 35, 24}, label, 17, 22, bold);
    if (value) text(Rect{r.x + r.width / 2, r.y + 18, r.width / 2 - 6, 24}, value, 13, 18, false, false, 2);
    if (!frame().touch && form_.focus() == control && !keys_)
      renderer.drawRect(r.x - 4, r.y - 4, r.width + 8, r.height + 8, 3);
  }
  void chrome() const {
    const auto f = frame();
    text(Rect{14, 5, 100, 16}, time_, 12, 16);
    text(Rect{width() - 110, 5, 87, 16}, battery_, 12, 16, false, false, 2);
    // The approved status glyph is a filled slanted bar, not a battery outline.
    for (int y = 0; y < 5; ++y)
      renderer.drawLine(width() - 21 + (4 - y) / 2, 10 + y, width() - 15 + (4 - y) / 2, 10 + y);
    char back[40];
    std::snprintf(back, sizeof(back), tr(STR_BOOKSYNC_BACK_FORMAT), tr(STR_BACK));
    renderer.fillRect(16, 40, 60, 28, false);
    text(Rect{16, 43, 56, 20}, back, 14, 18);
    text(Rect{88, 37, width() - 104, 34}, tr(STR_ACCOUNT_YOUR_SERVER), 24, 32, true);
    renderer.drawLine(0, 76, width() - 1, 76);
    renderer.drawLine(0, height() - 38, width() - 1, height() - 38);
    text(Rect{16, height() - 28, 80, 16}, tr(STR_BOOKSYNC_NAME), 12, 16);
    text(Rect{105, height() - 28, width() - 121, 16}, f.touch ? tr(STR_LOGINS_TOUCH_HINT) : tr(STR_LOGINS_BUTTON_HINT),
         12, 16, false, false, 2);
  }
  const fui::KeyboardLayout& keyboard() const {
    return fui::builtinKeyboardLayout(fui::KeyboardLayoutId::QwertyEn, shifted_, symbols_, false);
  }
  uint8_t keyCount() const {
    if (!expanded_) return 31;
    uint8_t n = 0;
    for (uint8_t r = 0; r < keyboard().rowCount; ++r) n += keyboard().rows[r].count;
    return n;
  }
  const fui::KeyboardKey* keyAt(uint8_t i) const {
    if (expanded_) {
      for (uint8_t r = 0; r < keyboard().rowCount; ++r) {
        if (i < keyboard().rows[r].count) return &keyboard().rows[r].keys[i];
        i -= keyboard().rows[r].count;
      }
      return nullptr;
    }
    static constexpr fui::KeyboardKey punctuation[] = {{".", ".", fui::KeyKind::Normal, fui::StateNormal, '.'},
                                                       {",", ",", fui::KeyKind::Normal, fui::StateNormal, ','},
                                                       {"-", "-", fui::KeyKind::Normal, fui::StateNormal, '-'}};
    if (i >= 26 && i < 29) return &punctuation[i - 26];
    if (i < 19) return &keyboard().rows[i < 10 ? 0 : 1].keys[i < 10 ? i : i - 10];
    if (i >= 19 && i < 26) {
      uint8_t n = 0;
      for (uint8_t c = 0; c < keyboard().rows[2].count; ++c)
        if (keyboard().rows[2].keys[c].kind == fui::KeyKind::Normal && n++ == i - 19)
          return &keyboard().rows[2].keys[c];
    }
    const auto kind = i == 29 ? fui::KeyKind::Space : fui::KeyKind::Delete;
    for (uint8_t r = 0; r < keyboard().rowCount; ++r)
      for (uint8_t c = 0; c < keyboard().rows[r].count; ++c)
        if (keyboard().rows[r].keys[c].kind == kind) return &keyboard().rows[r].keys[c];
    return nullptr;
  }
  int keysTop() const { return height() - 38 - 180; }
  Rect keyBounds(uint8_t i) const {
    const int top = keysTop() + 10;
    if (!expanded_) {
      if (i >= 29) {
        const int w = (width() - 33) / 2;
        return Rect{14 + (i - 29) * (w + 5), top + 123, w, 36};
      }
      const int span = width() - 23;
      const int left = span * (i % 10) / 10, right = span * (i % 10 + 1) / 10 - 5;
      return Rect{14 + left, top + (i / 10) * 41, right - left, 36};
    }
    const int h = 152 / keyboard().rowCount;
    for (uint8_t r = 0; r < keyboard().rowCount; ++r) {
      const auto& row = keyboard().rows[r];
      int units = row.insetUnits * 2;
      for (uint8_t c = 0; c < row.count; ++c) units += row.keys[c].widthUnits;
      if (i < row.count) {
        int before = row.insetUnits;
        for (uint8_t c = 0; c < i; ++c) before += row.keys[c].widthUnits;
        return Rect{14 + (width() - 28) * before / units, top + r * h,
                    (width() - 28) * row.keys[i].widthUnits / units - 3, h - 4};
      }
      i -= row.count;
    }
    return Rect{};
  }
  void activateKey(bool held) {
    if (held && !expanded_ && key_ == 30) {
      form_.nextLoginField();
      keys_ = false;
      return;
    }
    if (held && !expanded_ && key_ == 29) {
      expanded_ = true;
      key_ = 0;
      return;
    }
    const auto* key = keyAt(key_);
    if (!key) return;
    if (key->kind == fui::KeyKind::Shift)
      shifted_ = !shifted_;
    else if (key->kind == fui::KeyKind::Mode)
      symbols_ = !symbols_;
    else if (key->value == fui::QWERTY_KEY_BACKSPACE)
      form_.eraseLoginByte();
    else if (key->value == fui::QWERTY_KEY_ENTER) {
      form_.nextLoginField();
      keys_ = false;
    } else if (key->output)
      for (const char* p = key->output; *p; ++p) form_.appendLoginByte(*p);
    else if (key->value == fui::QWERTY_KEY_SPACE)
      form_.appendLoginByte(' ');
  }
  void paintKeys() const {
    renderer.drawLine(0, keysTop(), width() - 1, keysTop());
    for (uint8_t i = 0; i < keyCount(); ++i) {
      const auto r = keyBounds(i);
      hit(r, i + 16);
      renderer.drawRoundedRect(r.x, r.y, r.width, r.height, 1, 4, true);
      if (!frame().touch && keys_ && key_ == i)
        renderer.drawRoundedRect(r.x - 3, r.y - 3, r.width + 6, r.height + 6, 2, 7, true);
      const auto* key = keyAt(i);
      char letter[2]{};
      const char* label = key ? key->label : "";
      if (!label && key && key->kind == fui::KeyKind::Shift) label = tr(STR_ACCOUNT_SHIFT);
      if (!expanded_ && i == 29) label = tr(STR_LOGINS_SPACE_SYMBOLS);
      if (!expanded_ && i == 30) label = tr(STR_LOGINS_DELETE_NEXT);
      text(Rect{r.x + 2, r.y + 9, r.width - 4, r.height - 12}, label ? label : "", 14, 18, false, false, 1);
    }
  }
  void paintForm() const {
    char sub[256];
    formSubtitle(sub);
    text(bodyRect(subTop(), 160), sub, 14, 20);
    const char* labels[] = {tr(STR_ACCOUNT_SERVER), tr(STR_ACCOUNT_USER),
                            isSyncLogin() ? tr(STR_LOGINS_KEY_LABEL) : tr(STR_ACCOUNT_PASSWORD)};
    const char* values[] = {form_.entry().server.data(), form_.entry().user.data(),
                            form_.entry().password[0] ? tr(STR_LOGINS_MASKED) : ""};
    const char* placeholders[] = {tr(STR_LOGINS_SERVER_PLACEHOLDER), tr(STR_LOGINS_USER_PLACEHOLDER),
                                  tr(STR_LOGINS_SECRET_PLACEHOLDER)};
    for (uint8_t i = 0; i < 3; ++i) {
      const auto r = field(i);
      hit(r, i + 2);
      renderer.drawRoundedRect(r.x, r.y, r.width, r.height, 1, frame().textDevice ? 0 : 5, true);
      text(Rect{r.x + 10, r.y + 8, r.width - 20, 16}, labels[i], 12, 16);
      text(Rect{r.x + 10, r.y + 27, r.width - 20, 22}, values[i][0] ? values[i] : placeholders[i], 16, 21);
      if (!frame().touch && !keys_ && form_.focus() == i + 2)
        renderer.drawRect(r.x - 3, r.y - 3, r.width + 6, r.height + 6, 2);
    }
    if (isSyncLogin()) {
      const auto r = bodyRect(fieldsTop() + 196, 26);
      hit(r, 5);
      const int box = form_.derived() ? 11 : 7;
      renderer.drawRect(r.x + 1, r.y + 6, box, box);
      if (form_.derived()) {
        renderer.drawLine(r.x + 3, r.y + 11, r.x + 5, r.y + 14);
        renderer.drawLine(r.x + 5, r.y + 14, r.x + 10, r.y + 8);
      }
      text(Rect{r.x + box + 4, r.y + 4, r.width - box - 4, 20}, tr(STR_LOGINS_DERIVED), 14, 18);
      if (!frame().touch && !keys_ && form_.focus() == 5) renderer.drawRect(r.x - 2, r.y, r.width + 4, r.height, 2);
    }
    int y = managementTop();
    uint8_t i = form_.managementStart();
    if (form_.page() != LoginPage::Entering) {
      if (form_.canReplace()) {
        row(bodyRect(y, 54), tr(STR_LOGINS_REPLACE), "›", i++, false);
        y += 54;
      }
      if (form_.canRemove()) {
        row(bodyRect(y, 54), isSyncLogin() ? tr(STR_LOGINS_REMOVE_SYNC) : tr(STR_LOGINS_REMOVE_OPDS), "›", i, false);
        y += 60;
      }
    }
    if (form_.error() != LoginError::None) {
      y += text(bodyRect(y, 140), errorTitle(form_.error()), 14, 20, true);
      text(bodyRect(y, 100), errorBody(form_.error()), 14, 20);
    }
    pair(formActionsTop(), tr(STR_CANCEL), tr(STR_LOGINS_SAVE));
    if (form_.page() == LoginPage::Entering) paintKeys();
  }
  void paintSummary() const {
    int y = subTop();
    const int w = width() - 32;
    renderer.drawRoundedRect(16, y, w, 91, 1, frame().textDevice ? 0 : 11, true);
    text(Rect{29, y + 10, w - 50, 26}, tr(STR_LOGINS_ACCOUNT), 20, 26, true);
    arrows(width() - 50, y + 10);
    text(Rect{29, y + 47, w - 26, 20}, form_.view().signedIn ? tr(STR_LOGINS_SIGNED_IN) : tr(STR_ACCOUNT_NOT_SIGNED_IN),
         14, 20);
    y += 103;
    renderer.drawRoundedRect(16, y, w, 166, 1, frame().textDevice ? 0 : 11, true);
    text(Rect{29, y + 10, w - 50, 26}, tr(STR_LOGINS_LOGINS), 20, 26, true);
    arrows(width() - 50, y + 10);
    row(Rect{29, y + 47, w - 26, 54}, tr(STR_LOGINS_SYNC), originLabel(form_.view().syncOrigin), 0, true);
    row(Rect{29, y + 101, w - 26, 54}, tr(STR_LOGINS_OPDS), originLabel(form_.view().catalogOrigin), 1, true);
    y += 178;
    y += text(bodyRect(y, 150), tr(STR_LOGINS_SUMMARY_BODY), 14, 20);
    y += 14;
    action(bodyRect(y, 50), form_.view().signedIn ? tr(STR_LOGINS_SIGN_IN_AGAIN) : tr(STR_LOGINS_SIGN_IN), 2);
    y += 60;
    if (form_.view().signedIn) {
      action(bodyRect(y, 50), tr(STR_LOGINS_SIGN_OUT), 3);
      y += 60;
    }
    action(bodyRect(y, 50), tr(STR_LOGINS_CLOSE), form_.view().signedIn ? 4 : 3);
  }
  void arrows(int x, int y) const {
    renderer.drawLine(x, y + 10, x + 19, y + 10);
    renderer.drawLine(x + 14, y + 7, x + 19, y + 10);
    renderer.drawLine(x + 14, y + 13, x + 19, y + 10);
    renderer.drawLine(x, y + 16, x + 19, y + 16);
    renderer.drawLine(x, y + 16, x + 5, y + 13);
    renderer.drawLine(x, y + 16, x + 5, y + 19);
  }

 public:
  LoginsActivity(GfxRenderer& r, MappedInputManager& input, Library& library)
      : Activity("Logins", r, input), library_(library), form_(library) {}
  void onEnter() override {
    Activity::onEnter();
    form_.enterLogins();
    refreshStatus();
    requestUpdate();
#ifdef SIMULATOR
    current_ = this;
#endif
  }
  void refreshStatus() {
    const auto clock = library_.clockStatus();
    if (clock.hasDateTime())
      std::snprintf(time_, sizeof(time_), "%02u:%02u", clock.local.hour % 24, clock.local.minute % 60);
    // The cached device publication is sampled outside paint. No device I/O.
    const auto d = library_.deviceStatus();
    if (d.battery.percentKnown) std::snprintf(battery_, sizeof(battery_), "%u%%", unsigned(d.battery.percent));
  }
  void onExit() override {
    form_.retireLogins();
#ifdef SIMULATOR
    current_ = nullptr;
    for (auto& r : targets) r = Rect{};
#endif
    Activity::onExit();
  }
  void loop() override {
    RenderLock lock;
    if (activityManager.navigationPending()) return;
    bool changed = form_.pollLogins();
    if (!form_.live()) {
      finish();
      return;
    }
    int x = 0, y = 0;
    unsigned long held = 0;
    const bool tapped = mappedInput.wasScreenTapped(x, y, held);
    auto inside = [&](Rect r) { return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height; };
    const auto before = form_.page();
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) || (tapped && inside(Rect{0, 25, 80, 51}))) {
      keys_ = false;
      form_.backLogins();
      changed = true;
    } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) {
      if (keys_) {
        if (key_ + 1 < keyCount())
          ++key_;
        else
          keys_ = false;
      } else
        form_.stepLogins(1);
      changed = true;
    } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
      if (keys_) {
        if (key_)
          --key_;
        else
          keys_ = false;
      } else if (form_.page() == LoginPage::Entering && form_.focus() == 0) {
        keys_ = true;
        key_ = 0;
      } else
        form_.stepLogins(-1);
      changed = true;
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      if (keys_)
        activateKey(mappedInput.getHeldTime() >= 600);
      else {
        const auto control = form_.focus();
        form_.activateLoginControl();
        if (form_.page() == LoginPage::Entering && control >= 2 && control < 5) {
          keys_ = true;
          key_ = 0;
        }
      }
      changed = true;
    } else if (tapped) {
      for (uint8_t i = 0; i < form_.controls(); ++i) {
        Rect r = controlBounds(i);
        if (inside(r)) {
          form_.chooseLoginControl(i);
          keys_ = form_.page() == LoginPage::Entering && i >= 2 && i < 5;
          changed = true;
          break;
        }
      }
      if (form_.page() == LoginPage::Entering)
        for (uint8_t i = 0; i < keyCount(); ++i)
          if (inside(keyBounds(i))) {
            key_ = i;
            keys_ = true;
            activateKey(held >= 600);
            changed = true;
            break;
          }
    }
    if (before != form_.page() && form_.page() != LoginPage::Entering) keys_ = false;
    if (before != form_.page() && form_.page() == LoginPage::Overview) expanded_ = shifted_ = symbols_ = false;
    if (form_.signInRequested()) {
      form_.acknowledgeSignIn();
      auto child = createAccountSignIn(renderer, mappedInput, library_);
      if (child)
        startActivityForResult(std::move(child), [this](const ActivityResult& r) {
          RenderLock resultLock;
          if (const auto* v = std::get_if<AccountSignInResult>(&r.data))
            form_.signedInResult({v->originOwner, v->originEpoch}, {v->owner, v->epoch});
          form_.pollLogins();
          requestUpdate();
        });
    }
    if (!form_.live())
      finish();
    else if (changed)
      requestUpdate();
  }
  Rect controlBounds(uint8_t i) const {
    // Simulator and production hit testing share the paint geometry below.
    // Build deterministic rectangles without retaining a second UI tree.
    if (form_.page() == LoginPage::Editing || form_.page() == LoginPage::Entering) {
      if (i >= 2 && i < 5) return field(i - 2);
      if (isSyncLogin() && i == 5) return bodyRect(fieldsTop() + 196, 26);
      if (i >= form_.managementStart()) return bodyRect(managementTop() + (i - form_.managementStart()) * 54, 54);
      const int w = (width() - 42) / 2;
      return Rect{i ? 26 + w : 16, formActionsTop(), i ? width() - 42 - w : w, 50};
    }
    if (form_.page() == LoginPage::Overview) {
      const int top = subTop() + 103;
      if (i < 2) return Rect{29, top + 47 + i * 54, width() - 58, 54};
      int y = top + 178 + text(bodyRect(0, 150), tr(STR_LOGINS_SUMMARY_BODY), 14, 20, false, false, 0, false) + 14;
      return bodyRect(y + (i - 2) * 60, 50);
    }
    int y = subTop();
    if (form_.page() == LoginPage::ConfirmSignOut || form_.page() == LoginPage::ConfirmRemoval) {
      const char* s = form_.page() == LoginPage::ConfirmSignOut ? signoutBody()
                      : isSyncLogin()                           ? tr(STR_LOGINS_REMOVE_SYNC_BODY)
                                                                : tr(STR_LOGINS_REMOVE_OPDS_BODY);
      y += 5 + text(bodyRect(0, 500), s, 17, 25, false, false, 0, false) + 14;
      const int w = (width() - 42) / 2;
      return Rect{i ? 26 + w : 16, y, i ? width() - 42 - w : w, 50};
    }
    if (form_.page() == LoginPage::Submitting)
      y += 20 + 14 + 20 + 14;
    else if (form_.page() == LoginPage::Origins) {
      y += text(bodyRect(0, 200), outcome(true), 17, 25, false, false, 0, false) + 12;
      y += text(bodyRect(0, 200), outcome(false), 17, 25, false, false, 0, false) + 14;
    }
    return bodyRect(y, 50);
  }
  void render(RenderLock&&) override {
    if (!form_.live()) return;
#ifdef SIMULATOR
    ++paints;
    for (auto& r : targets) r = Rect{};
#endif
    renderer.clearScreen();
    chrome();
#ifdef SIMULATOR
    if (specimen_ && std::strncmp(specimen_, "login-", 6) == 0) {
      const auto e = !std::strcmp(specimen_, "login-unauthorized")  ? LoginError::Unauthorized
                     : !std::strcmp(specimen_, "login-unavailable") ? LoginError::Unavailable
                     : !std::strcmp(specimen_, "login-forbidden")   ? LoginError::Forbidden
                     : !std::strcmp(specimen_, "login-expired")     ? LoginError::Expired
                                                                    : LoginError::Failed;
      int y = 96 + text(titleRect(150), errorTitle(e), frame().textDevice ? 25 : 26, 30, true, true);
      y += 17;
      if (*errorBody(e)) {
        y += text(bodyRect(y, 160), errorBody(e), 17, 25);
        y += 17;
      }
      action(bodyRect(y, 50), tr(STR_BACK), 0);
      renderer.displayBuffer(HalDisplay::FAST_REFRESH);
      return;
    }
#endif
    text(titleRect(), title(), frame().textDevice ? 25 : 26, 30, true, true);
    if (form_.page() == LoginPage::Overview)
      paintSummary();
    else if (form_.page() == LoginPage::Editing || form_.page() == LoginPage::Entering)
      paintForm();
    else if (form_.page() == LoginPage::ConfirmSignOut || form_.page() == LoginPage::ConfirmRemoval) {
      const auto* body = form_.page() == LoginPage::ConfirmSignOut ? signoutBody()
                         : isSyncLogin()                           ? tr(STR_LOGINS_REMOVE_SYNC_BODY)
                                                                   : tr(STR_LOGINS_REMOVE_OPDS_BODY);
      text(bodyRect(subTop() + 5, 500), body, 17, 25);
      const auto r = controlBounds(0);
      pair(r.y, form_.page() == LoginPage::ConfirmSignOut ? tr(STR_LOGINS_STAY) : tr(STR_LOGINS_KEEP),
           form_.page() == LoginPage::ConfirmSignOut ? tr(STR_LOGINS_SIGN_OUT) : tr(STR_LOGINS_REMOVE));
    } else if (form_.page() == LoginPage::Origins) {
      int y = subTop();
      y += text(bodyRect(y, 200), outcome(true), 17, 25) + 12;
      y += text(bodyRect(y, 200), outcome(false), 17, 25) + 14;
      action(bodyRect(y, 50), tr(STR_DONE), 0);
    } else {
      text(bodyRect(subTop(), 30), tr(STR_LOGINS_SAVING), 14, 20);
      text(bodyRect(subTop() + 34, 60),
           isSyncLogin() ? tr(STR_LOGINS_SYNC_SAVING_BODY) : tr(STR_LOGINS_OPDS_SAVING_BODY), 14, 20);
      action(controlBounds(0), tr(STR_CANCEL), 0);
    }
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  }
#ifdef SIMULATOR
  static LoginsActivity* current_;
  uint8_t pageProbe() const { return static_cast<uint8_t>(form_.page()); }
  uint8_t focusProbe() const { return form_.focus(); }
  bool keyInkProbe(Rect r) const {
    for (int y = r.y + 4; y < r.y + r.height - 4; ++y)
      for (int x = r.x + 4; x < r.x + r.width - 4; ++x)
        if (renderer.isPixelBlack(x, y)) return true;
    return false;
  }
  void review(const char* state) {
    specimen_ = state;
    if (!std::strcmp(state, "logins-summary")) return;
    if (!std::strncmp(state, "login-", 6)) {
      form_.stepLogins(-1);
      form_.stepLogins(-1);
      return;
    }
    if (!std::strncmp(state, "signout-", 8)) {
      form_.chooseLoginControl(3);
      return;
    }
    if (!std::strncmp(state, "origin-result-", 14)) {
      const auto origin = form_.view().ticket;
      // Fixture publishes a correlated account completion before this call.
      const auto adopted = library_.accountView().ticket;
      form_.signedInResult(origin, adopted);
      return;
    }
    form_.chooseLoginControl(!std::strncmp(state, "opds-", 5) ? 1 : 0);
    if (std::strstr(state, "entry")) {
      form_.chooseLoginControl(2);
      for (const char* p = tr(STR_LOGINS_SERVER_ENTERED); *p; ++p) form_.appendLoginByte(*p);
      form_.nextLoginField();
      for (const char* p = tr(STR_LOGINS_USER_ENTERED); *p; ++p) form_.appendLoginByte(*p);
      form_.nextLoginField();
      form_.appendLoginByte('x');
      keys_ = true;
      key_ = 0;
      if (std::strstr(state, "derived")) form_.chooseLoginControl(5);
    } else if (std::strstr(state, "saving"))
      form_.chooseLoginControl(1);
    else if (std::strstr(state, "remove"))
      form_.chooseLoginControl(form_.controls() - 1);
  }
#endif
};
static_assert(sizeof(LoginsActivity) <= 4096);
#ifdef SIMULATOR
LoginsActivity* LoginsActivity::current_ = nullptr;
#endif
}  // namespace
void showLogins(GfxRenderer& renderer, MappedInputManager& input, Library& library) {
  // <=4 KiB activity: two bounded transient entry/command buffers cannot fit on
  // the C3 task stack. One fallible allocation lasts until exit, no paint churn.
  auto screen = makeUniqueNoThrow<LoginsActivity>(renderer, input, library);
  if (!screen) {
    LOG_ERR("BSL", "Cannot allocate logins screen");
    return;
  }
  activityManager.replaceActivity(std::move(screen));
}
#ifdef SIMULATOR
bool loginsControlCenter(uint8_t i, int& x, int& y) {
  RenderLock lock;
  if (i >= 64 || targets[i].width <= 0) return false;
  x = targets[i].x + targets[i].width / 2;
  y = targets[i].y + targets[i].height / 2;
  return true;
}
bool loginsControlInk(uint8_t index) {
  RenderLock lock;
  if (index >= 64 || targets[index].width < 9 || targets[index].height < 9) return false;
  return LoginsActivity::current_ && LoginsActivity::current_->keyInkProbe(targets[index]);
}
uint32_t loginsPaints() {
  RenderLock lock;
  return paints;
}
uint8_t loginsPage() {
  RenderLock lock;
  return LoginsActivity::current_ ? LoginsActivity::current_->pageProbe() : 255;
}
uint8_t loginsFocus() {
  RenderLock lock;
  return LoginsActivity::current_ ? LoginsActivity::current_->focusProbe() : 255;
}
void loginsReviewState(const char* state) {
  RenderLock lock;
  if (LoginsActivity::current_) LoginsActivity::current_->review(state);
}
#endif
}  // namespace booksync
