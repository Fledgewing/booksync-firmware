// SPDX-License-Identifier: GPL-3.0-or-later
#include "AboutScreen.h"

#include <AboutDiagnostics.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>

#include "AboutRuntime.h"
#include "Bootstrap.h"
#include "ControlActions.h"
#include "NetworkPhase.h"
#include "activities/Activity.h"
#include "booksync/ui/settings/About.h"
#include "components/BookSyncPresentation.h"
namespace booksync {
namespace {
namespace kit = BookSyncPresentation;
#ifdef SIMULATOR
Rect aboutTargets[4];
uint8_t currentAboutScene = 0, currentAboutFocus = 0, currentAboutPage = 0, currentAboutPages = 0;
#endif
class AboutScreenActivity final : public Activity {
  AboutRuntime runtime_;
  AboutPanel panel_;
  uint8_t focus_ = 0;
  // Only the page counter needs formatting. Privacy paragraphs remain separate
  // translated strings so a long translation cannot truncate the exclusions.
  mutable char bodyText_[32]{};
  kit::Frame frame() const { return kit::settingsFrame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()); }
  [[gnu::cold, gnu::noinline]]
  const char* title() const {
    if (panel_.scene() == AboutScene::Scope) return tr(STR_SUPPORT_SCOPE);
    if (panel_.scene() == AboutScene::Confirm) return tr(STR_SUPPORT_EXPORT_SHORT);
    return tr(STR_ABOUT);
  }
  [[gnu::cold, gnu::noinline]]
  const char* body() const {
    switch (panel_.scene()) {
      case AboutScene::Details:
        std::snprintf(bodyText_, sizeof(bodyText_), tr(STR_HOME_PAGE_FORMAT), unsigned(panel_.page() + 1),
                      unsigned(panel_.pageCount()));
        return bodyText_;
      case AboutScene::Confirm:
        return panel_.includesBook() ? tr(STR_SUPPORT_CONFIRM_BOOK) : tr(STR_SUPPORT_CONFIRM_DEVICE);
      case AboutScene::Exporting:
        return tr(STR_LOADING);
      case AboutScene::ExportResult:
        switch (panel_.status().exportState) {
          case AboutExportState::Saved:
            return tr(STR_SUPPORT_SAVED);
          case AboutExportState::BackupRetained:
            return tr(STR_SUPPORT_SAVED_BACKUP);
          case AboutExportState::RecoveryRequired:
            return tr(STR_SUPPORT_RECOVERY);
          default:
            return tr(STR_SUPPORT_FAILED);
        }
      default:
        return tr(STR_SUPPORT_EXCLUSIONS);
    }
  }
  uint8_t count() const {
    switch (panel_.scene()) {
      case AboutScene::Details:
        return 4;
      case AboutScene::Scope:
        return panel_.status().bookAvailable ? 3 : 2;
      case AboutScene::Confirm:
        return 2;
      case AboutScene::Exporting:
        return 0;
      default:
        return 1;
    }
  }
  const char* action(uint8_t i) const {
    switch (panel_.scene()) {
      case AboutScene::Details: {
        static constexpr StrId ids[] = {StrId::STR_HOME_PAGE_PREVIOUS, StrId::STR_HOME_PAGE_NEXT,
                                        StrId::STR_SUPPORT_EXPORT_SHORT, StrId::STR_BACK};
        return I18N.get(ids[i]);
      }
      case AboutScene::Scope:
        return I18N.get(i == 0   ? StrId::STR_CANCEL
                        : i == 1 ? StrId::STR_SUPPORT_DEVICE_ONLY
                                 : StrId::STR_SUPPORT_INCLUDE_EPUB);
      case AboutScene::Confirm:
        return I18N.get(i == 0 ? StrId::STR_CANCEL : StrId::STR_CONFIRM);
      default:
        return tr(STR_BACK);
    }
  }
  [[gnu::cold, gnu::noinline]]
  uint8_t aboutCapacity() const {
    const auto f = frame();
    const auto flow = kit::flow(renderer, f, tr(STR_ABOUT), "");
    const int reserve = f.actions(0, 2, false).container.height + f.unit(64 + 22 + 22);
    const SettingsListPage list;
    return list.fitSettingsRows(flow.rowsY, f.footer().y - reserve, f.unit(SettingsListPage::RowPixels),
                                AboutPanel::RowsPerPage);
  }
  [[gnu::cold, gnu::noinline]]
  kit::Flow aboutLayout() const {
    auto result = kit::flow(renderer, frame(), title(), panel_.scene() == AboutScene::Details ? "" : body());
    if (panel_.scene() == AboutScene::Details) {
      result.actionsY += panel_.diagnosticCount() * frame().unit(SettingsListPage::RowPixels);
      result.actionsY += frame().unit(22);
    }
    if (panel_.scene() == AboutScene::Confirm)
      result.actionsY += kit::paragraphHeight(renderer, frame(), frame().content().width, tr(STR_SUPPORT_EXCLUSIONS)) +
                         frame().unit(22);
    return result;
  }
  [[gnu::cold, gnu::noinline]]
  Rect control(uint8_t i) const {
    const auto f = frame();
    if (panel_.scene() == AboutScene::Details) {
      // Two horizontal pairs keep paging, export and Back legible on X3.
      return f.actions(aboutLayout().actionsY + f.unit((i / 2) * 64), 2, false).buttons[i % 2];
    }
    return f.actions(aboutLayout().actionsY, count()).buttons[i];
  }
  void activateAboutControl(uint8_t i) {
    const auto scene = panel_.scene();
    panel_.activateAboutPanel(i);
    if (scene != panel_.scene()) focus_ = 0;  // Native export defaults to Cancel.
  }

 public:
  AboutScreenActivity(GfxRenderer& renderer, MappedInputManager& input)
      : Activity("BookSync About", renderer, input), panel_(runtime_) {}
  [[gnu::cold, gnu::noinline]]
  void onEnter() override {
    Activity::onEnter();
    runtime_.enterAboutRuntime();
    panel_.pageSize(aboutCapacity());
    requestUpdate();
  }
  void onExit() override { Activity::onExit(); }
  bool allowGlobalHomeSwipeGesture() const override { return panel_.scene() == AboutScene::Details; }
  [[gnu::cold, gnu::noinline]]
  void loop() override {
    if (!networkDisplayReady()) return;
    // Native SD/export work must never execute while holding the render lock.
    const bool worked = runtime_.workAboutRuntime();
    RenderLock lock;
    panel_.refresh();
    bool changed = worked;
    const uint8_t capacity = aboutCapacity();
    if (capacity != panel_.capacity()) {
      panel_.pageSize(capacity);
      focus_ = 0;
      changed = true;
    }
    int x = 0, y = 0;
    const bool tap = mappedInput.wasScreenTapped(x, y);
    auto hit = [x, y](Rect r) { return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height; };
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) || (tap && hit(frame().back()))) {
      panel_.back();
      focus_ = 0;
      changed = true;
    } else if (count() && mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) {
      focus_ = (focus_ + 1) % count();
      changed = true;
    } else if (count() && mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
      focus_ = (focus_ + count() - 1) % count();
      changed = true;
    } else if (count() && mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      activateAboutControl(focus_);
      changed = true;
    } else if (tap) {
      for (uint8_t i = 0; i < count(); ++i)
        if (hit(control(i))) {
          activateAboutControl(i);
          changed = true;
          break;
        }
    }
    if (!panel_.live())
      finish();
    else if (changed)
      requestUpdate();
  }
  [[gnu::cold, gnu::noinline]]
  void render(RenderLock&&) override {
    renderer.clearScreen();
    const auto f = frame();
    const auto c = f.content();
    const auto flow = aboutLayout();
#ifdef SIMULATOR
    currentAboutScene = uint8_t(panel_.scene());
    currentAboutFocus = focus_;
    currentAboutPage = panel_.page();
    currentAboutPages = panel_.pageCount();
    for (auto& r : aboutTargets) r = Rect{};
    for (uint8_t i = 0; i < count(); ++i) aboutTargets[i] = control(i);
#endif
    kit::header(renderer, f, tr(STR_C4_SUBTITLE));
    kit::section(renderer, f, Rect{c.x, c.y, c.width, f.unit(16)},
                 panel_.scene() == AboutScene::Details ? body() : tr(STR_ACCOUNT_READY));
    kit::paragraph(renderer, f, Rect{c.x, flow.titleY, c.width, f.unit(100)}, title(), kit::Type::Title);
    if (panel_.scene() != AboutScene::Details)
      kit::paragraph(renderer, f, Rect{c.x, flow.bodyY, c.width, flow.rowsY - flow.bodyY}, body());
    if (panel_.scene() == AboutScene::Confirm)
      kit::paragraph(renderer, f, Rect{c.x, flow.rowsY, c.width, flow.actionsY - flow.rowsY},
                     tr(STR_SUPPORT_EXCLUSIONS));
    if (panel_.scene() == AboutScene::Details) {
      int y = flow.rowsY;
      for (uint8_t i = 0; i < panel_.diagnosticCount(); ++i) {
        const auto& row = panel_.row(i);
        const int height = f.unit(SettingsListPage::RowPixels);
        kit::row(renderer, f, f.row(y, SettingsListPage::RowPixels),
                 I18N.get(AboutDiagnostics::label(AboutDiagnostics::Field(row.field))), row.value.data());
        y += height;
      }
    }
    if (panel_.scene() == AboutScene::Details) {
      const char* paging[] = {action(0), action(1)};
      const char* actions[] = {action(2), action(3)};
      drawControlActions(renderer, f, f.actions(flow.actionsY, 2, false), paging, -1, focus_ < 2 ? focus_ : -1);
      drawControlActions(renderer, f, f.actions(flow.actionsY + f.unit(64), 2, false), actions, 0,
                         focus_ >= 2 ? focus_ - 2 : -1);
    } else if (count()) {
      const char* actions[] = {action(0), count() > 1 ? action(1) : "", count() > 2 ? action(2) : ""};
      drawControlActions(renderer, f, f.actions(flow.actionsY, count()), actions,
                         panel_.scene() == AboutScene::Confirm ? 1 : -1, focus_);
    }
    kit::footer(renderer, f, title(), f.touch ? tr(STR_BOOKSYNC_FOOTER_HINT) : tr(STR_SERIES_BUTTON_HINT),
                tr(STR_BOOKSYNC_FOOTER_BRAND));
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  }
};
static_assert(sizeof(AboutScreenActivity) <= 2304);
}  // namespace
void showAbout(GfxRenderer& renderer, MappedInputManager& input) {
  // One foreground allocation owns the bounded snapshot, page and privacy text
  // until Back. No process-lifetime workspace, task or framebuffer.
  auto screen = makeUniqueNoThrow<AboutScreenActivity>(renderer, input);
  if (!screen) {
    LOG_ERR("BSABOUT", "About allocation failed");
    return;
  }
  activityManager.pushActivity(std::move(screen));
}
#ifdef SIMULATOR
bool aboutControlCenter(uint8_t i, int& x, int& y) {
  RenderLock lock;
  if (i >= 4 || !aboutTargets[i].width) return false;
  x = aboutTargets[i].x + aboutTargets[i].width / 2;
  y = aboutTargets[i].y + aboutTargets[i].height / 2;
  return true;
}
uint8_t aboutScene() {
  RenderLock lock;
  return currentAboutScene;
}
uint8_t aboutFocus() {
  RenderLock lock;
  return currentAboutFocus;
}
uint8_t aboutPage() {
  RenderLock lock;
  return currentAboutPage;
}
uint8_t aboutPageCount() {
  RenderLock lock;
  return currentAboutPages;
}
#endif
}  // namespace booksync
