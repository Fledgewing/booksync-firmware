// SPDX-License-Identifier: GPL-3.0-or-later
#include "ConnectionsScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <components/keyboard/keyboard.h>
#include <qrcode.h>

#include <atomic>
#include <cstdio>
#include <cstring>

#include "Bootstrap.h"
#include "ConnectionsRegionNames.h"
#include "ConnectionsText.h"
#include "activities/Activity.h"
#include "components/BookSyncPresentation.h"
namespace booksync {
namespace {
namespace kit = BookSyncPresentation;
namespace fui = freeink::ui;
using S = ConnectionScene;
using A = ConnectionAction;
#ifdef SIMULATOR
Rect targets[64];
bool controlsFit = false;
#endif
class ConnectionsActivity final : public Activity {
  Library& library;
  ConnectionView view{};
  ConnectionEntry entry{};
  // One screen-lifetime allocation holds the bounded cache, entry and 904-byte
  // QR workspace (~2 KiB including Activity). Too large for a task-local frame;
  // released on exit, and never allocated during drawing.
  uint8_t qrBytes[904]{};
  QRCode qr{};
  std::atomic<bool> painted{false};
  uint8_t focus = 0, selected = 0;
  bool privateConnection, shifted = false, symbols = false, qrReady = false, passwordVisible = false;
  kit::Frame frame() const { return kit::frame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()); }
  const ConnectionText& copy() const { return connectionText[unsigned(view.scene)]; }
  bool editing() const { return view.scene == S::WifiHidden || view.scene == S::WifiPassword; }
  const char* body() const {
    if (frame().textDevice) {
      if (view.scene == S::NetworkWait) return tr(STR_CONNECTION_NETWORK_WAIT_X3_BODY);
      if (view.scene == S::NetworkRefused) return tr(STR_CONNECTION_NETWORK_REFUSED_X3_BODY);
      if (view.scene == S::NetworkRecover) return tr(STR_CONNECTION_NETWORK_RECOVER_X3_BODY);
    }
    return view.scene == S::WifiPassword || view.scene == S::WifiJoining ? view.network.data() : I18N.get(copy().body);
  }
  int titleWidth() const {
    const auto f = frame();
    // Keep the captive heading on two lines on Pro/Classic, as in the specimen.
    return view.scene == S::WifiCaptive && !f.textDevice ? f.unit(400) : f.content().width;
  }
  int8_t entryBodyTracking() const {
    if (view.scene != S::WifiHidden || frame().textDevice) return 0;
    const int font = kit::font(kit::Type::Body);
    const int width = frame().content().width;
    // The specimen's name-entry instruction is one line. Tighten by at most
    // half a pixel per glyph; longer translations retain ordinary wrapping.
    for (int8_t tracking = 0; tracking >= -32; --tracking)
      if (renderer.getTextAdvanceXCss(font, body(), kit::weight(kit::Type::Body), tracking) <= width) return tracking;
    return 0;
  }
  kit::Flow contentFlow() const {
    // Reuse the existing bounded SSID sentence scratch for shared measurement.
    char text[192];
    formatBody(text, sizeof(text));
    const auto f = frame();
    auto flow = kit::flow(renderer, f, I18N.get(copy().title), text);
    const int titleExtra =
        kit::paragraphHeight(renderer, f, titleWidth(), I18N.get(copy().title), kit::Type::Title) -
        kit::paragraphHeight(renderer, f, f.content().width, I18N.get(copy().title), kit::Type::Title);
    flow.bodyY += titleExtra;
    flow.rowsY += titleExtra;
    if (entryBodyTracking()) flow.rowsY = flow.bodyY + frame().unit(26 + 22);
    return flow;
  }
  int detailsTop() const { return contentFlow().rowsY; }
  void formatBody(char* out, size_t size) const {
    if (view.scene == S::WifiSave || view.scene == S::WifiReady || view.scene == S::WifiForget)
      std::snprintf(out, size, I18N.get(copy().body), view.network.data());
    else
      std::snprintf(out, size, "%s", body());
  }
  unsigned rows() const {
    if (view.scene == S::WifiList) return view.networkCount + 1 + (view.more ? 1 : 0);
    if (view.scene == S::Relay) return 3;
    if (view.scene == S::RelayRegions) return 1 + view.regionCount + (view.more ? 1 : 0);
    if (view.scene == S::PrivateOff || view.scene == S::PairConnected) return 2;
    if (view.scene == S::PairScan) return 1;
    return 0;
  }
  bool approvalPicture() const { return view.scene == S::PairScan || view.scene == S::PairUnapproved; }
  int actionHeight() const {
    const auto a = frame().actions(0, copy().count);
    const auto& last = a.buttons[copy().count - 1];
    return last.y + last.height;
  }
  int qrScale() const {
    if (!qrReady || !approvalPicture()) return 0;
    // The mockup's 190px panel has a 2px outer outline. Fit the complete
    // encoded symbol plus four white modules on each side inside that outline.
    // High error correction protects the centered caption; version 17 keeps 2px modules.
    return (approvalPanel().width - frame().unit(4)) / (qr.size + 8);
  }
  Rect approvalPanel() const {
    const auto f = frame();
    const int size = f.unit(194);
    const int pictureTop = detailsTop() + static_cast<int>(rows()) * rowStep();
    // With an Approval row the QR has its own 16px top margin. Otherwise
    // the body's existing 22px bottom margin subsumes that margin.
    return Rect{f.content().x + (f.content().width - size) / 2, pictureTop + f.unit(rows() ? 14 : -2), size, size};
  }
  int approvalDetails() const {
    if (!qrReady || !approvalPicture()) return 0;
    // Preserve the approved action positions independently of the QR caption.
    return frame().unit(view.scene == S::PairScan ? 209 : 216);
  }
  int rowStep() const {
    const auto f = frame();
    if (!rows()) return f.unit(62);
    const int room = f.footer().y - f.unit(12) - detailsTop() - approvalDetails() - f.unit(22) - actionHeight();
    const int step = room / static_cast<int>(rows());
    return step > f.unit(62) ? f.unit(62) : step < f.unit(40) ? f.unit(40) : step;
  }
  Rect row(unsigned i) const {
    const auto f = frame();
    const int step = rowStep();
    return Rect{f.content().x, detailsTop() + static_cast<int>(i) * step, f.content().width, step};
  }
  Rect keyboardBounds() const {
    const auto f = frame();
    const int top = f.touch ? f.area.y + f.area.height - f.unit(130)
                            : detailsTop() + f.unit(view.scene == S::WifiPassword ? 124 : 62) + f.unit(18);
    return Rect{f.content().x, top, f.content().width, f.unit(118)};
  }
  Rect field() const { return frame().row(detailsTop()); }
  int actionTop() const {
    const auto f = frame();
    int y = detailsTop() + static_cast<int>(rows()) * rowStep();
    if (rows()) y += f.unit(22);
    if (editing())
      y = f.touch ? detailsTop() + f.unit(view.scene == S::WifiPassword ? 146 : 84)
                  : keyboardBounds().y + keyboardBounds().height + f.unit(22);
    y += approvalDetails();
    return y;
  }
  TouchActionButtons::Layout connectionActions() const { return frame().actions(actionTop(), copy().count); }
  bool extra() const { return view.scene == S::WifiPassword; }
  Rect extraBounds() const {
    return view.scene == S::WifiPassword ? frame().row(detailsTop() + frame().unit(62))
                                         : frame().row(frame().footer().y - frame().unit(54), 44);
  }
  unsigned keyboardStart() const { return rows() + copy().count + (view.scene == S::WifiPassword ? 1 : 0); }
  const fui::KeyboardLayout& keys() const {
    return fui::builtinKeyboardLayout(fui::KeyboardLayoutId::QwertyEn, shifted, symbols, false);
  }
  unsigned keyCount() const { return 30; }
  const fui::KeyboardKey* keyAt(unsigned index) const {
    static constexpr fui::KeyboardKey period{".", ".", fui::KeyKind::Normal, fui::StateNormal, '.'};
    if (index == 28) return &period;
    if (index < 19) {
      const auto& line = keys().rows[index < 10 ? 0 : 1];
      const unsigned column = index < 10 ? index : index - 10;
      // The SDK's second symbol page has only six keys in its middle row.
      static constexpr fui::KeyboardKey empty{"", "", fui::KeyKind::Normal, fui::StateNormal, 0};
      return column < line.count ? &line.keys[column] : &empty;
    }
    if (index >= 20 && index < 27) {
      unsigned normal = 0;
      const auto& line = keys().rows[2];
      for (unsigned i = 0; i < line.count; ++i)
        if (line.keys[i].kind == fui::KeyKind::Normal && normal++ == index - 20) return &line.keys[i];
    }
    const auto kind = index == 19 ? fui::KeyKind::Delete : index == 27 ? fui::KeyKind::Space : fui::KeyKind::Ok;
    for (unsigned r = 0; r < keys().rowCount; ++r)
      for (unsigned c = 0; c < keys().rows[r].count; ++c)
        if (keys().rows[r].keys[c].kind == kind) return &keys().rows[r].keys[c];
    return nullptr;
  }

  Rect keyBounds(unsigned index) const {
    const auto b = keyboardBounds();
    const int gap = frame().unit(5), height = frame().unit(36);
    // Divide edges, rather than each width, so the last key reaches the grid edge.
    const int pitch = b.width + gap;
    const int left = pitch * int(index % 10) / 10;
    const int right = pitch * int(index % 10 + 1) / 10 - gap;
    return Rect{b.x + left, b.y + int(index / 10) * (height + gap), right - left, height};
  }
  static bool inside(Rect r, int x, int y) { return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height; }
  void prepareQr() {
    qrReady = false;
    if (approvalPicture() && view.link[0]) {
      // Reserve enough redundancy for the specimen's centered 114x44 caption.
      // Version 17 is the largest retaining 2px modules inside this panel.
      // Version 17-H holds 280 byte-mode bytes (our public link is <=255),
      // with 2px modules plus four quiet modules inside the existing panel.
      // Reuse the activity allocation: +392 bytes, no per-paint allocation.
      constexpr uint8_t version = 17;
      const size_t length = std::strlen(view.link.data());
      qrReady = length <= 255 && qrcode_getBufferSize(version) <= sizeof(qrBytes) &&
                qrcode_initText(&qr, qrBytes, version, ECC_HIGH, view.link.data()) == 0;
      if (!qrReady) LOG_ERR("BSC", "Approval picture encoding failed");
    }
  }
  void connectionRefresh() {
    painted.store(false);
    library.readConnections(view);
    passwordVisible = false;
    if (editing())
      focus = keyboardStart();
    else if (view.scene == S::PrivateOff || view.scene == S::PairConnected || view.scene == S::PairScan)
      focus = rows();
    else
      focus = 0;
    selected = view.scene == S::Relay ? uint8_t(view.route) : 0;
    if (view.scene == S::RelayRegions) {
      for (unsigned i = 0; i < view.regionCount; ++i)
        if (view.regions[i].id == view.fixedRegion) selected = i + 1;
    }
    prepareQr();
    requestUpdate();
  }
  void connectionSend(A action, uint16_t choice = 0) {
    if (library.connectionCommand({view.epoch, view.revision, action, choice}, entry) == CommandStatus::Accepted)
      connectionRefresh();
  }
  void leave() {
    library.retireConnections(view.epoch);
    entry.clear();
    finish();
  }
  void connectionBack() {
    const auto before = view.revision;
    connectionSend(A::Back);
    if (view.revision == before) leave();
  }
  void primary(unsigned index) {
    const bool second = index != 0;
    switch (view.scene) {
      case S::WifiList:
        if (second)
          connectionSend(A::Scan);
        else if (selected < view.networkCount) {
          const bool immediate = view.networks[selected].saved || !view.networks[selected].secured;
          connectionSend(A::Choose, selected);
          if (immediate) connectionSend(A::Join);
        } else if (selected == view.networkCount)
          connectionSend(A::Hidden);
        else
          connectionSend(A::Next);
        break;
      case S::WifiEmpty:
        if (second)
          leave();
        else
          connectionSend(A::Scan);
        break;
      case S::WifiHidden:
        if (second)
          connectionBack();
        else
          connectionSend(A::Name);
        break;
      case S::WifiPassword:
        if (second)
          connectionBack();
        else
          connectionSend(A::Join);
        break;
      case S::WifiSave:
        connectionSend(second ? A::SkipSave : A::Save);
        break;
      case S::WifiReady:
        if (second)
          connectionSend(A::Scan);
        else
          leave();
        break;
      case S::WifiFailed:
        connectionSend(second || !view.network[0] ? A::Scan : A::EditPassword);
        break;
      case S::WifiCaptive:
        if (second)
          leave();
        else
          connectionSend(A::Scan);
        break;
      case S::WifiForget:
        if (second)
          connectionSend(A::Forget);
        else
          connectionBack();
        break;
      case S::PrivateOff:
        if (second)
          leave();
        else
          connectionSend(A::Pair);
        break;
      case S::PairScan:
      case S::PairUnapproved:
        if (second)
          leave();
        else
          connectionSend(A::Check);
        break;
      case S::PairConnected:
        if (second)
          connectionSend(A::Route);
        else
          leave();
        break;
      case S::PairFailed:
      case S::PairExpired:
      case S::PrivateRepair:
        if (second)
          leave();
        else
          connectionSend(A::Pair);
        break;
      case S::Relay:
        if (second)
          connectionBack();
        else if (selected == 2)
          connectionSend(A::Regions);
        else
          connectionSend(A::Region, selected);
        break;
      case S::RelayRegions:
        if (second)
          connectionBack();
        else if (selected == 0)
          connectionSend(A::Region, 0);
        else if (selected <= view.regionCount)
          connectionSend(A::Region, view.regions[selected - 1].id);
        else
          connectionSend(A::Next);
        break;
      case S::RelayEmpty:
        if (second)
          connectionBack();
        else
          connectionSend(A::Region, 0);
        break;
      case S::PrivateLogout:
        if (second)
          connectionSend(A::Unpair);
        else
          connectionBack();
        break;
      case S::NetworkRecover:
        if (second)
          leave();
        else
          connectionSend(privateConnection ? A::Pair : A::Scan);
        break;
      case S::PairNoWifi:
        if (second)
          leave();
        else {
          library.retireConnections(view.epoch);
          library.openConnections(false);
          privateConnection = false;
          connectionRefresh();
          connectionSend(A::Scan);
        }
        break;
      default:
        leave();
        break;
    }
  }
  void type(unsigned index) {
    const auto* key = keyAt(index);
    if (!key) return;
    if (key->kind == fui::KeyKind::Shift)
      shifted = !shifted;
    else if (key->kind == fui::KeyKind::Mode)
      symbols = !symbols;
    else if (key->value == fui::QWERTY_KEY_ENTER)
      primary(0);
    else {
      char* text = view.scene == S::WifiHidden ? entry.name.data() : entry.password.data();
      const size_t capacity = view.scene == S::WifiHidden ? entry.name.size() : entry.password.size();
      size_t used = std::strlen(text);
      if (key->value == fui::QWERTY_KEY_BACKSPACE) {
        if (used) text[used - 1] = 0;
      } else {
        const char* output = key->output ? key->output : key->value == fui::QWERTY_KEY_SPACE ? " " : "";
        const size_t n = std::strlen(output);
        if (used + n < capacity) std::memcpy(text + used, output, n + 1);
      }
    }
    requestUpdate();
  }
  unsigned controls() const { return keyboardStart() + (editing() ? keyCount() : extra() ? 1 : 0); }
  void activate(unsigned control) {
    if (control < rows()) {
      selected = control;
      if (view.scene == S::Relay && selected == 2)
        connectionSend(A::Regions);
      else if (view.scene == S::PairConnected)
        connectionSend(selected == 0 ? A::UnpairPrompt : A::Route);
      else if (view.scene == S::PrivateOff || view.scene == S::PairScan)
        primary(0);
    } else if (control < rows() + copy().count)
      primary(control - rows());
    else if (view.scene == S::WifiPassword && control == keyboardStart() - 1)
      passwordVisible = !passwordVisible;
    else if (editing())
      type(control - keyboardStart());
    else if (extra())
      connectionSend(A::ForgetPrompt);
    requestUpdate();
  }

 public:
  ConnectionsActivity(GfxRenderer& r, MappedInputManager& i, Library& l, bool p)
      : Activity("Connections", r, i), library(l), privateConnection(p) {}
  void onEnter() override {
    Activity::onEnter();
    if (!library.openConnections(privateConnection)) {
      LOG_ERR("BSC", "Connection service unavailable");
      finish();
      return;
    }
    connectionRefresh();
    connectionSend(privateConnection ? A::Private : A::Scan);
  }
  void onExit() override {
    library.retireConnections(view.epoch);
    entry.clear();
    std::memset(qrBytes, 0, sizeof(qrBytes));
#ifdef SIMULATOR
    for (auto& r : targets) r = Rect{};
#endif
    Activity::onExit();
  }
  void loop() override {
    RenderLock lock;
    if (painted.load()) library.connectionsPainted(view.epoch, view.revision);
    if (library.connectionsRevision() != view.revision) {
      const auto epoch = view.epoch;
      connectionRefresh();
      if (view.epoch != epoch) {
        leave();
        return;
      }
    }
    int x = 0, y = 0;
    const bool tap = mappedInput.wasScreenTapped(x, y);
    if (editing() && !frame().touch) {
      // The compact grid keeps the SDK's remaining input sets on button devices.
      if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Left))) {
        symbols = !symbols;
        requestUpdate();
        return;
      }
      if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Right))) {
        shifted = !shifted;
        requestUpdate();
        return;
      }
    }
    if (editing() && frame().touch) {
      int holdX = 0, holdY = 0;
      if (mappedInput.wasScreenLongPress(holdX, holdY)) {
        // Keep all SDK letter/symbol sets accessible without adding controls
        // to the approved dock: hold delete for symbols, confirm for case.
        if (inside(keyBounds(19), holdX, holdY))
          symbols = !symbols;
        else if (inside(keyBounds(29), holdX, holdY))
          shifted = !shifted;
        // A hold changes the layer once; its release must not type/submit.
        mappedInput.suppressCurrentTouchContact();
        requestUpdate();
        return;
      }
    }
    if (view.scene == S::WifiList) {
      int holdX = 0, holdY = 0;
      if (mappedInput.wasScreenLongPress(holdX, holdY)) {
        for (unsigned i = 0; i < view.networkCount; ++i) {
          if (view.networks[i].saved && inside(row(i), holdX, holdY)) {
            connectionSend(A::ForgetPrompt, i);
            return;
          }
        }
      }
      if (mappedInput.wasPressed(MappedInputManager::Button::Left) && selected < view.networkCount &&
          view.networks[selected].saved) {
        connectionSend(A::ForgetPrompt, selected);
        return;
      }
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) || (tap && inside(frame().back(), x, y)))
      connectionBack();
    else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) {
      focus = (focus + 1) % controls();
      if (focus < rows()) selected = focus;
      requestUpdate();
    } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
      focus = (focus + controls() - 1) % controls();
      if (focus < rows()) selected = focus;
      requestUpdate();
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm))
      activate(focus);
    else if (tap) {
      for (unsigned i = 0; i < rows(); ++i)
        if (inside(row(i), x, y)) {
          focus = i;
          activate(i);
          return;
        }
      const auto a = connectionActions();
      for (unsigned i = 0; i < copy().count; ++i)
        if (inside(a.buttons[i], x, y)) {
          primary(i);
          return;
        }
      if (extra() && inside(extraBounds(), x, y)) {
        activate(rows() + copy().count);
        return;
      }
      if (editing())
        for (unsigned i = 0; i < keyCount(); ++i)
          if (inside(keyBounds(i), x, y)) {
            type(i);
            return;
          }
    }
  }
  void render(RenderLock&&) override {
#ifdef SIMULATOR
    targets[62] = Rect{};
#endif
    renderer.clearScreen();
    const auto f = frame();
    kit::header(renderer, f, tr(STR_CONNECTIONS));
    const auto flow = contentFlow();
    kit::paragraph(renderer, f, Rect{f.content().x, f.content().y, f.content().width, f.unit(60)}, I18N.get(copy().cap),
                   kit::Type::Section);
    kit::paragraph(renderer, f, Rect{f.content().x, flow.titleY, titleWidth(), f.unit(120)}, I18N.get(copy().title),
                   kit::Type::Title);
    char text[192];
    formatBody(text, sizeof(text));
    const int8_t tracking = entryBodyTracking();
    if (tracking) {
      const int font = kit::font(kit::Type::Body);
      const auto style = kit::weight(kit::Type::Body);
      const auto data = renderer.getFontMap().find(font)->second.getData(style);
      const int y = flow.bodyY + (f.unit(26) - (data->ascender - data->descender)) / 2;
      renderer.drawTextCss(font, f.content().x, y, text, tracking, true, style);
    } else
      kit::paragraph(renderer, f, Rect{f.content().x, flow.bodyY, f.content().width, f.unit(160)}, text);
    for (unsigned i = 0; i < rows(); ++i) {
      const char* label = "";
      const char* value = "";
      if (view.scene == S::WifiList) {
        label = i < view.networkCount    ? view.networks[i].name.data()
                : i == view.networkCount ? tr(STR_CONNECTION_OTHER)
                                         : tr(STR_CONNECTION_MORE);
        if (i == view.networkCount) value = tr(STR_CONNECTION_ENTER_NAME);
        if (i < view.networkCount)
          value = view.networks[i].saved     ? tr(STR_CONNECTION_SAVED)
                  : view.networks[i].secured ? tr(STR_CONNECTION_PASSWORD)
                                             : "";
      } else if (view.scene == S::Relay) {
        label = i == 0 ? tr(STR_CONNECTION_AUTO) : i == 1 ? tr(STR_CONNECTION_LIBRARY) : tr(STR_CONNECTION_FIXED);
        if (i == selected) value = tr(STR_SELECTED);
      } else if (view.scene == S::PrivateOff) {
        label = i == 0 ? tr(STR_CONNECTION_STATUS) : tr(STR_CONNECTION_PAIRING);
        value = i == 0 ? tr(STR_CONNECTION_OFF) : tr(STR_CONNECTION_NOT_PAIRED);
      } else if (view.scene == S::PairConnected) {
        label = i == 0 ? tr(STR_CONNECTION_STATUS) : tr(STR_CONNECTION_ROUTE);
        value = i == 0                                        ? tr(STR_CONNECTION_ON)
                : view.route == ConnectionRoute::Automatic    ? tr(STR_CONNECTION_AUTO)
                : view.route == ConnectionRoute::MatchLibrary ? tr(STR_CONNECTION_LIBRARY)
                                                              : tr(STR_CONNECTION_FIXED);
      } else if (view.scene == S::PairScan) {
        label = tr(STR_CONNECTION_APPROVAL);
        value = tr(STR_CONNECTION_WAITING);
      } else
        label = i == 0                  ? tr(STR_CONNECTION_NEAREST)
                : i <= view.regionCount ? connectionRegionName(view.regions[i - 1].code.data())
                                        : tr(STR_CONNECTION_MORE);
      if (f.textDevice) {
        std::snprintf(text, sizeof(text), tr(STR_REMINDER_NUMBERED_FORMAT), i + 1, label);
        label = text;
      }
      kit::row(renderer, f, row(i), label, value, !f.touch && focus == i, false, false);
#ifdef SIMULATOR
      targets[i + 2] = row(i);
#endif
    }
    if (editing()) {
      const char* fieldLabel = view.scene == S::WifiHidden ? tr(STR_CONNECTION_NETWORK_NAME) : tr(STR_ACCOUNT_PASSWORD);
      if (f.textDevice) {
        std::snprintf(text, sizeof(text), tr(STR_REMINDER_NUMBERED_FORMAT), 1, fieldLabel);
        fieldLabel = text;
      }
      kit::row(renderer, f, field(), fieldLabel,
               view.scene == S::WifiHidden ? entry.name.data()
               : entry.password[0]         ? (passwordVisible ? entry.password.data() : tr(STR_ACCOUNT_MASKED))
                                           : tr(STR_ACCOUNT_NOT_ENTERED));
      for (unsigned i = 0; i < keyCount(); ++i) {
        const auto* key = keyAt(i);
        const auto r = keyBounds(i);
        const char* label = key->label                                ? key->label
                            : key->kind == fui::KeyKind::Shift        ? tr(STR_ACCOUNT_SHIFT)
                            : key->value == fui::QWERTY_KEY_BACKSPACE ? tr(STR_ACCOUNT_DELETE)
                            : key->value == fui::QWERTY_KEY_ENTER     ? tr(STR_SELECT)
                                                                      : " ";
        const bool keyFocus = !f.touch && focus == keyboardStart() + i;
        renderer.drawRoundedRect(r.x, r.y, r.width, r.height, 1, f.unit(5), true);
        if (keyFocus)
          renderer.drawRoundedRect(r.x - f.unit(5), r.y - f.unit(5), r.width + f.unit(10), r.height + f.unit(10), 3,
                                   f.unit(10), true);
        if (i == 19 || i == 29) {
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
        } else
          kit::text(renderer, f, r, i == 27 ? " " : label, kit::Type::Caption, true);
#ifdef SIMULATOR
        targets[i + 10] = r;
#endif
      }
    }
    if (qrReady && approvalPicture()) {
      const auto panel = approvalPanel();
      const int scale = qrScale();
      const int size = (qr.size + 8) * scale;
      const int left = panel.x + (panel.width - size) / 2 + 4 * scale;
      const int top = panel.y + (panel.height - size) / 2 + 4 * scale;
      renderer.drawRect(panel.x, panel.y, panel.width, panel.height, f.unit(2), true);
#ifdef SIMULATOR
      targets[62] = Rect{left, top, qr.size * scale, qr.size * scale};
#endif
      for (uint8_t r = 0; r < qr.size; ++r)
        for (uint8_t c = 0; c < qr.size; ++c)
          if (qrcode_getModule(&qr, c, r)) renderer.fillRect(left + c * scale, top + r * scale, scale, scale);
      // Paint the translated caption last on a solid backing, centered inside
      // the panel. High QR redundancy preserves the encoded approval link.
      const Rect caption{panel.x + (panel.width - f.unit(114)) / 2,
                         panel.y + (panel.height - f.unit(44)) / 2, f.unit(114), f.unit(44)};
      renderer.fillRect(caption.x, caption.y, caption.width, caption.height, false);
      renderer.drawRect(caption.x, caption.y, caption.width, caption.height, f.unit(2), true);
      kit::text(renderer, f, caption, tr(STR_CONNECTION_PHONE_SIGN_IN), kit::Type::Back, true);
    }
    const char* labels[] = {I18N.get(copy().primary), I18N.get(copy().secondary)};
    if (f.textDevice && focus != rows() && (editing() || focus < rows())) {
      // X3 marks the primary action even while a list row or keyboard owns focus.
      std::snprintf(text, sizeof(text), "› %s", labels[0]);
      labels[0] = text;
    }
    const auto a = connectionActions();
    kit::drawActions(renderer, f, a, labels, 0,
                     !f.touch && focus >= rows() && focus < rows() + copy().count ? focus - rows() : -1);
    if (view.scene == S::WifiPassword) {
      const char* showLabel = tr(STR_CONNECTION_SHOW_PASSWORD);
      if (f.textDevice) {
        std::snprintf(text, sizeof(text), tr(STR_REMINDER_NUMBERED_FORMAT), 2, showLabel);
        showLabel = text;
      }
      kit::row(renderer, f, extraBounds(), showLabel, passwordVisible ? tr(STR_CONNECTION_ON) : tr(STR_CONNECTION_OFF),
               !f.touch && focus == keyboardStart() - 1);
    } else if (extra())
      kit::pill(renderer, f, extraBounds(), tr(STR_CONNECTION_FORGET));
    if (editing() && f.touch) {
      auto dockFrame = f;
      dockFrame.area.height = keyboardBounds().y - f.unit(13) - f.area.y;
      kit::footer(renderer, dockFrame, tr(STR_CONNECTIONS));
      const int bottom = dockFrame.footer().y + dockFrame.footer().height;
      renderer.drawLine(f.area.x, bottom, f.area.x + f.area.width - 1, bottom);
    } else
      kit::footer(renderer, f, tr(STR_CONNECTIONS), f.touch ? nullptr : tr(STR_SERIES_BUTTON_HINT));
#ifdef SIMULATOR
    const auto& lastAction = a.buttons[copy().count - 1];
    controlsFit =
        lastAction.y + lastAction.height <= (editing() && f.touch ? keyboardBounds().y - f.unit(63) : f.footer().y) &&
        (!rows() || row(rows() - 1).y + row(rows() - 1).height <= a.buttons[0].y);
    if (editing())
      controlsFit = controlsFit && keyBounds(0).y >= field().y + field().height &&
                    keyBounds(29).y + keyBounds(29).height <= (f.touch ? f.area.y + f.area.height : a.buttons[0].y);
    targets[0] = a.buttons[0];
    targets[1] = copy().count > 1 ? a.buttons[1] : Rect{};
    targets[8] = extraBounds();
    targets[9] = f.back();
#endif
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    painted.store(true);
  }
};
static_assert(sizeof(ConnectionsActivity) <= 2200);
}  // namespace
void showConnections(GfxRenderer& renderer, MappedInputManager& input, bool privateConnection) {
  auto screen = makeUniqueNoThrow<ConnectionsActivity>(renderer, input, homeLibrary(), privateConnection);
  if (!screen) {
    LOG_ERR("BSC", "Connection screen allocation failed");
    return;
  }
  activityManager.pushActivity(std::move(screen));
}
#ifdef SIMULATOR
bool connectionControlsFit() { return controlsFit; }
bool connectionControl(unsigned i, int& x, int& y) {
  if (i >= 64 || targets[i].width <= 0) return false;
  x = targets[i].x + targets[i].width / 2;
  y = targets[i].y + targets[i].height / 2;
  return true;
}
#endif
}  // namespace booksync
