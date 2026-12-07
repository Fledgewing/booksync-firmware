// SPDX-License-Identifier: GPL-3.0-or-later
#include "SettingsControlScreen.h"

#include <AppCapabilities.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>

#include "AboutScreen.h"
#include "Bootstrap.h"
#include "CardControlScreen.h"
#include "ConnectionsScreen.h"
#include "ControlActions.h"
#include "FontAssetsScreen.h"
#include "NetworkPhase.h"
#include "SettingsControlRuntime.h"
#include "SettingsSecurityScreen.h"
#include "UpdateScreen.h"
#include "activities/Activity.h"
#include "activities/settings/ClockSyncActivity.h"
#include "booksync/interface/DeviceMetrics.h"
#include "booksync/ui/settings/DeviceControls.h"
#include "booksync/ui/settings/SettingsList.h"
#include "components/BookSyncPresentation.h"
#include "components/UITheme.h"
namespace booksync {
namespace {
namespace kit = BookSyncPresentation;
using Scene = ControlScene;
struct Copy {
  StrId title, body;
};
static constexpr Copy copy[] = {{StrId::STR_C4_HUB_TITLE, StrId::STR_C4_HUB_BODY},
                                {StrId::STR_C4_DISPLAY_TITLE, StrId::STR_C4_HUB_BODY},
                                {StrId::STR_C4_CALIBRATION_TITLE, StrId::STR_C4_CALIBRATION_BODY},
                                {StrId::STR_C4_CALIBRATION_EDIT_TITLE, StrId::STR_C4_CALIBRATION_EDIT_BODY},
                                {StrId::STR_C4_CALIBRATION_CORNERS_TITLE, StrId::STR_C4_CALIBRATION_CORNERS_BODY},
                                {StrId::STR_C4_CALIBRATION_RESET_TITLE, StrId::STR_C4_CALIBRATION_RESET_BODY},
                                {StrId::STR_C4_CALIBRATION_FAILED_TITLE, StrId::STR_C4_CALIBRATION_FAILED_BODY},
                                {StrId::STR_C4_LINES_TITLE, StrId::STR_C4_LINES_BODY},
                                {StrId::STR_C4_SHORTCUTS_TITLE, StrId::STR_C4_SHORTCUTS_BODY},
                                {StrId::STR_C4_SHORTCUT_CHOICE_TITLE, StrId::STR_C4_SHORTCUT_CHOICE_BODY},
                                {StrId::STR_C4_LIGHT_SCHEDULE_TITLE, StrId::STR_C4_LIGHT_SCHEDULE_BODY},
                                {StrId::STR_C4_LIGHT_CLOCK_TITLE, StrId::STR_C4_LIGHT_CLOCK_BODY},
                                {StrId::STR_C4_LIGHT_TIME_TITLE, StrId::STR_C4_LIGHT_TIME_BODY},
                                {StrId::STR_C4_SAVE_FAILED_TITLE, StrId::STR_C4_SAVE_FAILED_BODY}};
#ifdef SIMULATOR
Rect targets[14];
uint8_t currentScene = 255, currentFocus = 0;
#endif
class SettingsControlActivity final : public Activity {
  ControlPanel panel;
  SettingsControlEntry entry_;
  GfxRenderer::Orientation entryOrientation_;
  uint8_t focus = 0;
  mutable char valueText[48]{};
  kit::Frame frame() const { return kit::frame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()); }
  bool noLight() const {
    return !panel.draft().lightSupported && (panel.scene() == Scene::LightSchedule ||
                                             panel.scene() == Scene::LightClock || panel.scene() == Scene::LightTime);
  }
  const char* body() const {
    return noLight() ? tr(STR_C4_NO_LIGHT_BODY) : I18N.get(copy[unsigned(panel.scene())].body);
  }
  const char* title() const {
    if (noLight()) return tr(STR_C4_NO_LIGHT_TITLE);
    if (panel.scene() == Scene::LightTime && panel.field()) return tr(STR_C4_TIME_END);
    return I18N.get(copy[unsigned(panel.scene())].title);
  }
  kit::Flow controlLayout() const {
    auto result = baseLayout();
    result.actionsY = result.rowsY + visibleRows() * rowHeight() + previewHeight() + pagingHeight() + frame().unit(14);
    return result;
  }
  kit::Flow baseLayout() const {
    if (panel.scene() == Scene::Hub) {
      const auto c = frame().content();
      const int top = frame().safeTop;
      return {top, top + rowHeight(), top + rowHeight() + 12, 0};
    }
    return kit::flow(renderer, frame(), title(), body(), 0);
  }
  int bodyTop() const { return baseLayout().bodyY; }
  int rowsTop() const { return baseLayout().rowsY; }
  int rowHeight() const { return DeviceMetrics::target(gpio.deviceIsX3()); }
  int pagingHeight() const { return rows() > controlRowsPerPage() ? rowHeight() : 0; }
  uint8_t controlRowsPerPage() const {
    const int reserve =
        (panel.scene() == Scene::Hub ? 0 : frame().actions(0, controlActionCount(), false).container.height) +
        rowHeight() + 28;
    return std::max(1, (frame().footer().y - rowsTop() - reserve - previewHeight()) / rowHeight());
  }
  uint8_t firstRow() const { return focus < rows() ? focus / controlRowsPerPage() * controlRowsPerPage() : 0; }
  uint8_t visibleRows() const { return std::min<int>(controlRowsPerPage(), rows() - firstRow()); }
  Rect paging() const {
    return Rect{frame().content().x, rowsTop() + visibleRows() * rowHeight() + previewHeight(), frame().content().width,
                pagingHeight()};
  }
  uint8_t rows() const {
    if (noLight()) return 0;
    switch (panel.scene()) {
      case Scene::Hub:
        return 11 + CROSSINK_APP_CAP_VERIFIED_UPDATES + CROSSINK_APP_CAP_NATIVE_SETTINGS_ESCAPE;
      case Scene::Display:
        return panel.draft().sunlightSupported ? 3 : 2;
      case Scene::Calibration:
        return 5;
      case Scene::CalibrationEdit:
        return 3;
      case Scene::LightTime:
        return 2;
      case Scene::CalibrationCorners:
        return 4;
      case Scene::Lines:
        return 4;
      case Scene::Shortcuts:
        return 3;
      case Scene::ShortcutChoice:
        return 3;
      case Scene::LightSchedule:
        return 4;
      default:
        return 0;
    }
  }
  uint8_t controlActionCount() const {
    if (noLight()) return 1;
    switch (panel.scene()) {
      case Scene::Hub:
        return 0;
      case Scene::CalibrationEdit:
      case Scene::CalibrationCorners:
      case Scene::LightTime:
      case Scene::CalibrationReset:
      case Scene::CalibrationFailed:
      case Scene::Lines:
      case Scene::Shortcuts:
      case Scene::ShortcutChoice:
      case Scene::LightSchedule:
      case Scene::LightClock:
      case Scene::Calibration:
        return 2;
      default:
        return 1;
    }
  }
  uint8_t initialFocus() const {
    switch (panel.scene()) {
      case Scene::Calibration:
        return 6;
      case Scene::CalibrationEdit:
        return 3;
      case Scene::CalibrationCorners:
        return 4;
      default:
        return 0;
    }
  }
  int previewHeight() const {
    return panel.scene() == Scene::Calibration || panel.scene() == Scene::CalibrationEdit ||
                   panel.scene() == Scene::CalibrationCorners
               ? frame().unit(96)
               : 0;
  }
  int actionTop() const { return controlLayout().actionsY; }
  TouchActionButtons::Layout controlActions() const {
    return frame().actions(actionTop(), controlActionCount(), false);
  }
  Rect control(uint8_t index) const {
    if (index < rows()) {
      if (index < firstRow() || index >= firstRow() + visibleRows()) return Rect{};
      return Rect{frame().content().x, rowsTop() + (index - firstRow()) * rowHeight(), frame().content().width,
                  rowHeight()};
    }
    // The preview owns the existing restore intent without adding a sixth row.
    if (panel.scene() == Scene::Calibration && index == 5)
      return Rect{frame().content().x, rowsTop() + visibleRows() * rowHeight(), frame().content().width,
                  previewHeight()};
    return controlActions().buttons[index - rows() - (panel.scene() == Scene::Calibration ? 1 : 0)];
  }
  const char* rowLabel(uint8_t index) const {
    static constexpr StrId edges[] = {StrId::STR_TOP, StrId::STR_DIR_RIGHT, StrId::STR_BOTTOM, StrId::STR_DIR_LEFT};
    switch (panel.scene()) {
      case Scene::Hub: {
        static constexpr StrId ids[] = {StrId::STR_C4_DISPLAY_TITLE,
                                        StrId::STR_C4_LINES_TITLE,
                                        StrId::STR_C4_SHORTCUTS_TITLE,
                                        StrId::STR_C4_LIGHT_SCHEDULE_TITLE,
                                        StrId::STR_C4_PIN_SETTINGS_TITLE,
                                        StrId::STR_C4_CARD_HUB,
                                        StrId::STR_C4_FONT_ASSETS_TITLE,
                                        StrId::STR_WIFI_NETWORKS,
                                        StrId::STR_CONNECTION_PRIVATE_OFF_TITLE,
                                        StrId::STR_SCREEN_CALIBRATION,
                                        StrId::STR_ABOUT};
        if (index < 11) return I18N.get(ids[index]);
#if CROSSINK_APP_CAP_VERIFIED_UPDATES
        if (index == 11) return tr(STR_C3_UP_MENU_TITLE);
#endif
        return tr(STR_C4_MORE_SETTINGS);
      }
      case Scene::Display:
        return I18N.get(index == 0                                      ? StrId::STR_C4_CALIBRATION_TITLE
                        : index == 1 && panel.draft().sunlightSupported ? StrId::STR_C4_SUNLIGHT
                                                                        : StrId::STR_C4_REFRESH);
      case Scene::Calibration:
        return index < 4 ? I18N.get(edges[index])
                         : I18N.get(index == 4 ? StrId::STR_C4_CORNERS : StrId::STR_C4_RESTORE);
      case Scene::CalibrationEdit:
        return index == 0 ? I18N.get(edges[panel.field()])
                          : I18N.get(index == 1 ? StrId::STR_C4_DECREASE : StrId::STR_C4_INCREASE);
      case Scene::LightTime:
        return I18N.get(index ? StrId::STR_C4_MINUTE : StrId::STR_C4_HOUR);
      case Scene::CalibrationCorners:
        return I18N.get(index == 0   ? StrId::STR_C4_TOP_CORNERS
                        : index == 1 ? StrId::STR_C4_BOTTOM_CORNERS
                        : index == 2 ? StrId::STR_C4_DECREASE
                                     : StrId::STR_C4_INCREASE);
      case Scene::Lines: {
        static constexpr StrId ids[] = {StrId::STR_HOME_CONTROL_OFF, StrId::STR_RENDER_MODE_LIGHT, StrId::STR_MEDIUM,
                                        StrId::STR_DARK};
        return I18N.get(ids[index]);
      }
      case Scene::Shortcuts:
        return I18N.get(index == 0   ? StrId::STR_C4_SHORTCUT_BACK
                        : index == 1 ? StrId::STR_C4_SHORTCUT_MENU
                                     : StrId::STR_C4_SHORTCUT_PAGES);
      case Scene::ShortcutChoice:
        return I18N.get(index == 0   ? StrId::STR_C4_GO_HOME
                        : index == 1 ? StrId::STR_C4_READING_MENU
                                     : StrId::STR_C4_NOTHING);
      case Scene::LightSchedule: {
        static constexpr StrId ids[] = {StrId::STR_FRONTLIGHT_SCHEDULE, StrId::STR_START, StrId::STR_END,
                                        StrId::STR_C4_WAKE};
        return I18N.get(ids[index]);
      }
      default:
        return "";
    }
  }
  const char* controlRowValue(uint8_t index) const {
    const auto& d = panel.draft();
    switch (panel.scene()) {
      case Scene::Display:
        if (index == 0) return tr(STR_CALIBRATION_ADJUST);
        if (index == 1 && d.sunlightSupported)
          return I18N.get(d.sunlight ? StrId::STR_HOME_CONTROL_ON : StrId::STR_HOME_CONTROL_OFF);
        if (d.refresh == 5) return tr(STR_HOME_CONTROL_OFF);
        {
          static constexpr unsigned pages[] = {1, 5, 10, 15, 30};
          std::snprintf(valueText, sizeof(valueText), tr(STR_C4_EVERY_FORMAT), pages[d.refresh < 5 ? d.refresh : 0]);
          return valueText;
        }
      case Scene::Calibration:
        if (index >= 4) return tr(STR_CALIBRATION_ADJUST);
        std::snprintf(valueText, sizeof(valueText), tr(STR_C4_NUMBER_FORMAT), unsigned(d.edges[index]));
        return valueText;
      case Scene::CalibrationEdit:
        if (index) return I18N.get(index == 1 ? StrId::STR_C4_MINUS : StrId::STR_C4_PLUS);
        std::snprintf(valueText, sizeof(valueText), tr(STR_C4_NUMBER_FORMAT), unsigned(d.edges[panel.field()]));
        return valueText;
      case Scene::CalibrationCorners:
        if (index >= 2) return I18N.get(index == 2 ? StrId::STR_C4_MINUS : StrId::STR_C4_PLUS);
        std::snprintf(valueText, sizeof(valueText), tr(STR_C4_NUMBER_FORMAT), unsigned(d.corners[index]));
        return valueText;
      case Scene::Shortcuts:
        if (index == 1)
          return I18N.get(d.menuAction == 0 || d.menuAction == 30 ? StrId::STR_C4_READING_MENU : StrId::STR_CUSTOM);
        if (index == 2) return tr(STR_C4_TURN_PAGES);
        return I18N.get(d.backAction == 30   ? StrId::STR_C4_READING_MENU
                        : d.backAction == 26 ? StrId::STR_C4_GO_HOME
                        : d.backAction == 22 ? StrId::STR_C4_QUICK_ACTIONS
                        : d.backAction == 0  ? StrId::STR_C4_NOTHING
                                             : StrId::STR_CUSTOM);
      case Scene::LightSchedule:
        if (index == 0 || index == 3)
          return I18N.get((index == 0 ? d.schedule : d.restoreLight) ? StrId::STR_HOME_CONTROL_ON
                                                                     : StrId::STR_HOME_CONTROL_OFF);
        {
          const auto time = index == 1 ? d.lightStart : d.lightEnd;
          if (time == 0xffff) return tr(STR_ACCOUNT_NOT_SET);
          std::snprintf(valueText, sizeof(valueText), tr(STR_HOME_CLOCK_TIME_FORMAT), unsigned(time / 60),
                        unsigned(time % 60));
          return valueText;
        }
      case Scene::LightTime: {
        const auto time = panel.field() ? d.lightEnd : d.lightStart;
        std::snprintf(valueText, sizeof(valueText),
                      I18N.get(index ? StrId::STR_C4_PADDED_NUMBER_FORMAT : StrId::STR_C4_NUMBER_FORMAT),
                      unsigned(time == 0xffff ? 0
                               : index        ? time % 60
                                              : time / 60));
        return valueText;
      }
      default:
        return "";
    }
  }
  const char* actionLabel(uint8_t index) const {
    if (noLight()) return tr(STR_BACK);
    switch (panel.scene()) {
      case Scene::Hub:
#if CROSSINK_APP_CAP_VERIFIED_UPDATES
        if (!index) return tr(STR_C3_UP_MENU_TITLE);
        --index;
#endif
        return I18N.get(!CROSSINK_APP_CAP_NATIVE_SETTINGS_ESCAPE || index ? StrId::STR_BACK
                                                                          : StrId::STR_C4_MORE_SETTINGS);
      case Scene::Calibration:
      case Scene::Lines:
      case Scene::ShortcutChoice:
      case Scene::LightSchedule:
        return I18N.get(index ? StrId::STR_CANCEL : StrId::STR_SAVE);
      case Scene::CalibrationReset:
        return I18N.get(index ? StrId::STR_C4_RESTORE : StrId::STR_C4_KEEP_CHANGES);
      case Scene::CalibrationFailed:
        return I18N.get(index ? StrId::STR_CANCEL : StrId::STR_ACCOUNT_TRY_AGAIN);
      case Scene::Shortcuts:
        return I18N.get(index ? StrId::STR_BACK : StrId::STR_EDIT);
      case Scene::LightClock:
        return I18N.get(index ? StrId::STR_C4_LEAVE_OFF : StrId::STR_C4_SET_TIME);
      case Scene::CalibrationEdit:
      case Scene::CalibrationCorners:
      case Scene::LightTime:
        return I18N.get(index ? StrId::STR_CANCEL : StrId::STR_DONE);
      default:
        return tr(STR_BACK);
    }
  }
  bool validControlFocus(uint8_t index) const { return panel.scene() != Scene::Shortcuts || index == 0 || index >= 3; }
  uint8_t controlCount() const { return rows() + controlActionCount() + (panel.scene() == Scene::Calibration ? 1 : 0); }
  void activateControl(uint8_t index) {
    if (noLight()) {
      panel.back();
      focus = 0;
      return;
    }
    if (panel.scene() == Scene::Hub && index == 10) {
      showAbout(renderer, mappedInput);
      return;
    }
    if (panel.scene() == Scene::Hub && index == 9) {
      panel.openCalibration();
      focus = initialFocus();
      return;
    }
    if (panel.scene() == Scene::Hub && (index == 7 || index == 8)) {
      showConnections(renderer, mappedInput, index == 8);
      return;
    }
    if (panel.scene() == Scene::Hub && index == 6) {
      showFontAssets(renderer, mappedInput);
      return;
    }
    if (panel.scene() == Scene::Hub && index == 5) {
      showCardControls(renderer, mappedInput);
      return;
    }
    if (panel.scene() == Scene::Hub && index == 4) {
      showSettingsSecurity(renderer, mappedInput);
      return;
    }
    if (panel.scene() == Scene::Hub && index >= 11) {
#if CROSSINK_APP_CAP_VERIFIED_UPDATES
      if (index == 11) {
        showUpdates(renderer, mappedInput);
        return;
      }
      --index;
#endif
#if CROSSINK_APP_CAP_NATIVE_SETTINGS_ESCAPE
      if (index == 11)
        activityManager.goToSettings();
      else
        panel.back();
#else
      panel.back();
#endif
      return;
    }
    if (panel.scene() == Scene::LightClock && index == 0) {
      auto clock = makeUniqueNoThrow<ClockSyncActivity>(renderer, mappedInput);
      if (!clock) {
        LOG_ERR("BSC4", "Clock screen allocation failed");
        return;
      }
      activityManager.pushActivity(std::move(clock));
      return;
    }
    const auto before = panel.scene();
    panel.activateControlPanel(index);
    if (before != panel.scene()) focus = initialFocus();
  }

 public:
  SettingsControlActivity(GfxRenderer& renderer, MappedInputManager& input, SettingsControlEntry entry)
      : Activity("BookSync device settings", renderer, input),
        panel(homeLibrary()),
        entry_(entry),
        entryOrientation_(renderer.getOrientation()) {}
  void onEnter() override {
    Activity::onEnter();
    RenderLock lock;
    // Native calibration already used a portrait panel and restored its caller.
    // All native owned-leaf entries use the same bounded portrait settings kit.
    if (entry_ != SettingsControlEntry::Hub) renderer.setOrientation(GfxRenderer::Portrait);
    if (!enterSettingsControls(renderer)) {
      finish();
      return;
    }
    panel.enterControlsPanel(entry_);
    focus = initialFocus();
    requestUpdate();
  }
  void onExit() override {
    panel.retireControlsPanel();
    leaveSettingsControls();
    if (entry_ != SettingsControlEntry::Hub) renderer.setOrientation(entryOrientation_);
    Activity::onExit();
  }
  bool allowGlobalHomeSwipeGesture() const override { return false; }
  void loop() override {
    if (!networkDisplayReady()) return;
    RenderLock lock;
    const auto before = panel.scene();
    bool changed = workSettingsControls(renderer);
    changed = panel.pollControlsPanel() || changed;
    if (!panel.live()) {
      finish();
      return;
    }
    int x = 0, y = 0;
    const bool tap = mappedInput.wasScreenTapped(x, y);
    auto hit = [x, y](Rect r) { return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height; };
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) || (tap && hit(frame().back()))) {
      panel.back();
      changed = true;
    } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) {
      do {
        focus = (focus + 1) % controlCount();
      } while (!validControlFocus(focus));
      changed = true;
    } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
      do {
        focus = (focus + controlCount() - 1) % controlCount();
      } while (!validControlFocus(focus));
      changed = true;
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      activateControl(focus);
      changed = true;
    } else if ((tap && hit(paging())) || mappedInput.wasSwipe() == MappedInputManager::SwipeDir::Up ||
               mappedInput.wasSwipe() == MappedInputManager::SwipeDir::Down) {
      const bool previous =
          tap ? x < paging().x + paging().width / 2 : mappedInput.wasSwipe() == MappedInputManager::SwipeDir::Down;
      focus = previous ? (firstRow() >= controlRowsPerPage() ? firstRow() - controlRowsPerPage() : 0)
                       : std::min<int>(rows() - 1, firstRow() + controlRowsPerPage());
      changed = true;
    } else if (tap)
      for (uint8_t i = 0; i < controlCount(); ++i)
        if (validControlFocus(i) && hit(control(i))) {
          activateControl(i);
          changed = true;
          break;
        }
    if (before != panel.scene()) focus = initialFocus();
    if (!panel.live())
      finish();
    else if (changed)
      requestUpdate();
  }
  void render(RenderLock&&) override {
    if (!panel.live()) return;
#ifdef SIMULATOR
    currentScene = uint8_t(panel.scene());
    currentFocus = focus;
    for (auto& r : targets) r = Rect{};
    for (uint8_t i = 0; i < controlCount(); ++i) targets[i] = control(i);
#endif
    renderer.clearScreen();
    const auto f = frame();
#ifdef SIMULATOR
    if (panel.scene() == Scene::Hub) kit::auditFrame(f);
#endif
    const auto c = f.content();
    if (panel.scene() != Scene::Hub) kit::header(renderer, f, tr(STR_C4_SUBTITLE));
    if (panel.scene() == Scene::Hub) {
      kit::text(renderer, f, frame().back(), tr(STR_BACK), kit::Type::Body, true);
      kit::text(renderer, f, Rect{c.x + 108, baseLayout().titleY, c.width - 108, rowHeight()}, title(),
                kit::Type::Title);
    } else {
      const bool error = panel.scene() == Scene::CalibrationFailed || panel.scene() == Scene::SaveFailed;
      kit::section(renderer, f, Rect{c.x, c.y, c.width, f.unit(16)},
                   I18N.get(noLight()                                  ? StrId::STR_C4_UNAVAILABLE_CAP
                            : error                                    ? StrId::STR_CONNECTION_WIFI_FAILED_CAPTION
                            : panel.scene() == Scene::CalibrationReset ? StrId::STR_CONNECTION_WIFI_SAVE_CAPTION
                            : panel.scene() == Scene::LightClock       ? StrId::STR_CONNECTION_WIFI_CAPTIVE_CAPTION
                            : panel.scene() == Scene::CalibrationEdit || panel.scene() == Scene::CalibrationCorners ||
                                    panel.scene() == Scene::LightTime
                                ? StrId::STR_CONNECTION_WIFI_HIDDEN_CAPTION
                                : StrId::STR_ACCOUNT_READY));
      kit::paragraph(renderer, f, Rect{c.x, controlLayout().titleY, c.width, f.unit(100)}, title(), kit::Type::Title);
      kit::paragraph(renderer, f, Rect{c.x, bodyTop(), c.width, f.unit(100)}, body());
    }
    for (uint8_t i = firstRow(); i < firstRow() + visibleRows(); ++i) {
      const bool selected = panel.scene() == Scene::Lines            ? i == panel.draft().lines
                            : panel.scene() == Scene::ShortcutChoice ? panel.draft().backAction == (i == 0   ? 26
                                                                                                    : i == 1 ? 30
                                                                                                             : 0)
                                                                     : false;
      char numbered[128];
      const char* label = rowLabel(i);
      if (f.textDevice) {
        std::snprintf(numbered, sizeof(numbered), tr(STR_REMINDER_NUMBERED_FORMAT), unsigned(i + 1), label);
        label = numbered;
      }
      if (panel.scene() == Scene::Hub) {
        const auto r = control(i);
        renderer.drawRect(r.x, r.y, r.width, r.height, !f.touch && focus == i ? 3 : 1, true);
        kit::text(renderer, f, Rect{r.x + 12, r.y, r.width - 24, r.height}, label, kit::Type::Body);
      } else {
        kit::row(renderer, f, control(i), label, selected ? tr(STR_SELECTED) : controlRowValue(i),
                 !f.touch && focus == i);
      }
    }
    if (pagingHeight() && !mappedInput.hasTouch()) {
      auto r = paging();
      r.width /= 2;
      kit::text(renderer, f, r, tr(STR_HOME_PREV), kit::Type::Body, true);
      r.x += r.width;
      kit::text(renderer, f, r, tr(STR_HOME_NEXT), kit::Type::Body, true);
    }
    if (previewHeight()) {
      const Rect r{c.x, rowsTop() + visibleRows() * rowHeight(), c.width, previewHeight()};
      const int left = r.x, right = r.x + r.width - 1;
      const int top = r.y + f.unit(14), bottom = r.y + r.height - f.unit(4);
      for (int x = left; x < right; x += f.unit(8)) {
        const int end = std::min(x + f.unit(4), right);
        renderer.fillRect(x, top, end - x + 1, 2);
        renderer.fillRect(x, bottom - 1, end - x + 1, 2);
      }
      for (int y = top; y < bottom; y += f.unit(8)) {
        const int end = std::min(y + f.unit(4), bottom);
        renderer.fillRect(left, y, 2, end - y + 1);
        renderer.fillRect(right - 1, y, 2, end - y + 1);
      }
      if (panel.scene() == Scene::Calibration && !f.touch && focus == 5)
        renderer.drawRect(left, top, right - left + 1, bottom - top + 1, 2);
      static constexpr StrId hints[] = {StrId::STR_C4_PREVIEW, StrId::STR_C4_PREVIEW_HELP,
                                        StrId::STR_C4_PREVIEW_CORNERS};
      for (unsigned line = 0; line < 3; ++line) {
        const int y = r.y + f.unit(26 + line * 18);
        const char* label = I18N.get(hints[line]);
        kit::text(renderer, f, Rect{r.x, y, r.width, f.unit(18)}, label, kit::Type::Caption, true);
        if (line == 1) continue;
        // Draw the specimen's corner marks independently of font glyph coverage.
        const int width = renderer.getTextWidth(kit::font(kit::Type::Caption), label);
        const int l = r.x + (r.width - width) / 2 - f.unit(8), rr = r.x + (r.width + width) / 2 + f.unit(8);
        const int edgeY = y + f.unit(line == 0 ? 4 : 14), dy = f.unit(line == 0 ? 6 : -6);
        renderer.drawLine(l, edgeY, l + f.unit(6), edgeY);
        renderer.drawLine(l, edgeY, l, edgeY + dy);
        renderer.drawLine(rr - f.unit(6), edgeY, rr, edgeY);
        renderer.drawLine(rr, edgeY, rr, edgeY + dy);
      }
    }
    const char* labels[3] = {actionLabel(0), actionLabel(1), actionLabel(2)};
    if (controlActionCount())
      drawControlActions(renderer, f, controlActions(), labels, 0,
                         focus >= rows() + (panel.scene() == Scene::Calibration ? 1 : 0)
                             ? focus - rows() - (panel.scene() == Scene::Calibration ? 1 : 0)
                             : -1);
    kit::footer(renderer, f, title(), f.touch ? tr(STR_BOOKSYNC_FOOTER_HINT) : tr(STR_SERIES_BUTTON_HINT),
                tr(STR_BOOKSYNC_FOOTER_BRAND));
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  }
};
static_assert(sizeof(SettingsControlActivity) <= 768);
}  // namespace
void showDeviceSettings(GfxRenderer& renderer, MappedInputManager& input, SettingsControlEntry entry) {
  // One bounded activity allocation, <=768 bytes. Its draft survives multiple
  // frames; a stack object cannot outlive navigation. No task or framebuffer.
  auto screen = makeUniqueNoThrow<SettingsControlActivity>(renderer, input, entry);
  if (!screen) {
    LOG_ERR("BSC4", "Device settings allocation failed");
    return;
  }
  activityManager.pushActivity(std::move(screen));
}
#ifdef SIMULATOR
bool settingsControlCenter(uint8_t index, int& x, int& y) {
  RenderLock lock;
  if (index >= 14 || !targets[index].width) return false;
  x = targets[index].x + targets[index].width / 2;
  y = targets[index].y + targets[index].height / 2;
  return true;
}
uint8_t settingsControlFocus() {
  RenderLock lock;
  return currentFocus;
}
uint8_t settingsControlScene() {
  RenderLock lock;
  return currentScene;
}
#endif
}  // namespace booksync
