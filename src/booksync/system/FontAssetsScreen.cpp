// SPDX-License-Identifier: GPL-3.0-or-later
#include "FontAssetsScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <SdCardFontSystem.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "Bootstrap.h"
#include "ControlActions.h"
#include "NetworkPhase.h"
#include "activities/Activity.h"
#include "booksync/services/FontAssets.h"
#include "booksync/services/LocalLibrary.h"
#include "components/BookSyncPresentation.h"
namespace booksync {
namespace {
namespace kit = BookSyncPresentation;
// One <=216-byte process-lifetime transaction owner retains its epoch across
// screen destruction. A later screen must reject requests from the old one.
FontAssets activeFonts;
#ifdef SIMULATOR
Rect fontTargets[8];
uint8_t fontScene = 255, fontFocus = 0;
bool failFont = false;
#endif
bool fontCatalog(void*, uint16_t page, FontAssetsView& v) {
  sdFontSystem.ensureRegistry();
  const auto& registry = sdFontSystem.registry();
  if (registry.lastDiscoveryFailed()) return false;
  const auto& families = registry.getFamilies();
  // Installed card families replace the unselected alternate built-in row.
  // Always retain the current built-in selection and the no-card fallback.
  const bool includeSans =
      families.empty() || (!SETTINGS.sdFontFamilyName[0] && SETTINGS.fontFamily == CrossPointSettings::LEXENDDECA);
  v.total = 1 + unsigned(includeSans) + families.size();
  v.catalog = registry.revision();
  v.count = 0;
  v.bookFonts = SETTINGS.publisherFonts;
  const unsigned start = page * 3;
  if (start >= v.total) return false;
  for (unsigned i = start; i < v.total && v.count < v.rows.size(); ++i) {
    auto& row = v.rows[v.count++];
    row = {};
    const bool builtin = i == 0 || (includeSans && i == 1);
    const unsigned family = builtin ? 0 : i - 1 - unsigned(includeSans);
    row.key = builtin ? i : family + 2;
    const char* name =
        builtin ? (i == 0 ? tr(STR_HOME_GLYPH_SERIF) : tr(STR_C4_BUILTIN_SANS)) : families[family].name.c_str();
    size_t length = std::min(std::strlen(name), row.name.size() - 1);
    while (length && (static_cast<unsigned char>(name[length]) & 0xc0) == 0x80) --length;
    std::memcpy(row.name.data(), name, length);
    row.name[length] = 0;
    row.selected =
        SETTINGS.sdFontFamilyName[0]
            ? !builtin && families[family].name == SETTINGS.sdFontFamilyName
            : builtin && SETTINGS.fontFamily == (i == 0 ? CrossPointSettings::BITTER : CrossPointSettings::LEXENDDECA);
    if (row.selected) v.picked = v.count - 1;
  }
  return true;
}
bool applyFontAsset(void* context, uint16_t key, uint32_t catalog) {
  auto& renderer = *static_cast<GfxRenderer*>(context);
  const auto& registry = sdFontSystem.registry();
  if (key >= 2 && (catalog != registry.revision() || key - 2 >= registry.getFamilies().size())) return false;
  const auto beforeFamily = SETTINGS.fontFamily;
  char beforeName[sizeof(SETTINGS.sdFontFamilyName)];
  std::memcpy(beforeName, SETTINGS.sdFontFamilyName, sizeof(beforeName));
  if (key < 2) {
    SETTINGS.fontFamily = key == 0 ? CrossPointSettings::BITTER : CrossPointSettings::LEXENDDECA;
    SETTINGS.sdFontFamilyName[0] = 0;
  } else {
    const auto& name = registry.getFamilies()[key - 2].name;
    if (name.size() >= sizeof(SETTINGS.sdFontFamilyName)) return false;
    std::snprintf(SETTINGS.sdFontFamilyName, sizeof(SETTINGS.sdFontFamilyName), "%s", name.c_str());
  }
  bool failed = false;
#ifdef SIMULATOR
  failed = failFont;
  failFont = false;
#endif
  if (!failed) sdFontSystem.ensureLoaded(renderer);
  if (failed || (key >= 2 && (!SETTINGS.sdFontFamilyName[0] ||
                              !sdFontSystem.resolveFontId(SETTINGS.sdFontFamilyName, SETTINGS.readerFontPointSize)))) {
    SETTINGS.fontFamily = CrossPointSettings::BITTER;
    SETTINGS.sdFontFamilyName[0] = 0;
    sdFontSystem.ensureLoaded(renderer);
    if (!SETTINGS.saveToFile()) LOG_ERR("BSC4", "Built-in font fallback could not be persisted");
    return false;
  }
  if (SETTINGS.saveToFile()) return true;
  SETTINGS.fontFamily = beforeFamily;
  std::memcpy(SETTINGS.sdFontFamilyName, beforeName, sizeof(beforeName));
  sdFontSystem.ensureLoaded(renderer);
  return false;
}
class FontAssetsActivity final : public Activity {
  FontAssets& fonts;
  FontAssetsView memo{};
  uint64_t painted = 0;
  uint8_t focus = 0;
  kit::Frame fontFrame() const { return kit::settingsFrame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()); }
  FontAssetPorts fontPorts() { return {&renderer, fontCatalog, applyFontAsset}; }
  const char* fontTitle() const {
    return I18N.get(memo.scene == FontAssetScene::List      ? StrId::STR_C4_FONT_ASSETS_TITLE
                    : memo.scene == FontAssetScene::Loading ? StrId::STR_C4_FONT_LOADING_TITLE
                                                            : StrId::STR_C4_FONT_ERROR_TITLE);
  }
  const char* fontBody() const {
    return I18N.get(memo.scene == FontAssetScene::List      ? StrId::STR_C4_FONT_ASSETS_BODY
                    : memo.scene == FontAssetScene::Loading ? StrId::STR_C4_FONT_LOADING_BODY
                                                            : StrId::STR_C4_FONT_ERROR_BODY);
  }
  kit::Flow fontLayout() const {
    return kit::flow(renderer, fontFrame(), fontTitle(), fontBody(),
                     memo.scene == FontAssetScene::List ? memo.count + 1 : 0);
  }
  int fontBodyTop() const { return fontLayout().bodyY; }
  int fontRowsTop() const { return fontLayout().rowsY; }
  int fontActionsTop() const { return fontLayout().actionsY; }
  uint8_t fontActionCount() const { return memo.scene == FontAssetScene::Loading ? 1 : 2; }
  uint8_t fontCount() const {
    return memo.scene == FontAssetScene::List ? memo.count + 2 + (memo.total > 3 ? 2 : 0) : fontActionCount();
  }
  Rect fontControl(uint8_t i) const {
    auto f = fontFrame();
    if (memo.scene != FontAssetScene::List) return f.actions(fontActionsTop(), fontActionCount()).buttons[i];
    if (i < memo.count) return f.row(fontRowsTop() + i * f.unit(62));
    if (i < memo.count + 2) return f.actions(fontActionsTop(), 2).buttons[i - memo.count];
    return f.actions(fontActionsTop() + f.unit(128), 2, false).buttons[i - memo.count - 2];
  }
  const char* fontActionLabel(uint8_t i) const {
    if (memo.scene == FontAssetScene::Loading) return tr(STR_CANCEL);
    if (memo.scene == FontAssetScene::Error)
      return I18N.get(i ? StrId::STR_C4_CHOOSE_ANOTHER : StrId::STR_C4_USE_BUILTIN);
    return I18N.get(i ? StrId::STR_BACK : StrId::STR_CONNECTION_RELAY_REGIONS_PRIMARY);
  }
  void dispatchFont(FontAssetAction a, uint16_t value = 0) {
    homeLibrary().fontAssetAction({memo.epoch, memo.revision, a, value});
    memo = homeLibrary().fontAssetsView();
  }
  void activateFont(uint8_t i) {
    if (memo.scene == FontAssetScene::Loading) {
      dispatchFont(FontAssetAction::Back);
      return;
    }
    if (memo.scene == FontAssetScene::Error) {
      dispatchFont(i ? FontAssetAction::Retry : FontAssetAction::UseBuiltin);
      return;
    }
    if (i < memo.count)
      dispatchFont(FontAssetAction::Pick, i);
    else if (i == memo.count)
      dispatchFont(FontAssetAction::Apply);
    else if (i == memo.count + 1)
      dispatchFont(FontAssetAction::Back);
    else if (i == memo.count + 2 && memo.page)
      dispatchFont(FontAssetAction::Page, memo.page - 1);
    else if (i == memo.count + 3 && (memo.page + 1) * 3 < memo.total)
      dispatchFont(FontAssetAction::Page, memo.page + 1);
  }

 public:
  FontAssetsActivity(GfxRenderer& r, MappedInputManager& i) : Activity("BookSync fonts", r, i), fonts(activeFonts) {}
  void onEnter() override {
    Activity::onEnter();
    RenderLock lock;
    if (!fonts.enterFonts(fontPorts())) {
      LOG_ERR("BSC4", "Font view unavailable");
      finish();
      return;
    }
    bindFontAssetAccess({&fonts, [](void* c) { return static_cast<FontAssets*>(c)->fontView(); },
                         [](void* c, FontAssetRequest r) { return static_cast<FontAssets*>(c)->submitFonts(r); }});
    memo = homeLibrary().fontAssetsView();
    focus = 0;
    requestUpdate();
  }
  void onExit() override {
    fonts.retireFonts(memo.epoch);
    bindFontAssetAccess({});
    Activity::onExit();
  }
  bool allowGlobalHomeSwipeGesture() const override { return false; }
  void loop() override {
    if (!networkDisplayReady()) return;
    RenderLock lock;
    bool changed = false;
    const auto before = memo.scene;
    int x = 0, y = 0;
    const bool tap = mappedInput.wasScreenTapped(x, y);
    auto f = fontFrame();
    auto hit = [x, y](Rect r) { return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height; };
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) || (tap && hit(f.back()))) {
      dispatchFont(FontAssetAction::Back);
      changed = true;
    } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) {
      focus = (focus + 1) % fontCount();
      changed = true;
    } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
      focus = (focus + fontCount() - 1) % fontCount();
      changed = true;
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      activateFont(focus);
      changed = true;
    } else if (tap)
      for (uint8_t i = 0; i < fontCount(); ++i)
        if (hit(fontControl(i))) {
          activateFont(i);
          changed = true;
          break;
        }
    if (!memo.open) {
      finish();
      return;
    }
    if (memo.scene != FontAssetScene::Loading || memo.revision == painted)
      changed = fonts.workFonts(fontPorts()) || changed;
    memo = homeLibrary().fontAssetsView();
    if (before != memo.scene) {
      focus = 0;
      changed = true;
    }
    if (changed) requestUpdate();
  }
  void render(RenderLock&&) override {
    if (!memo.open) return;
    renderer.clearScreen();
    auto f = fontFrame();
    auto c = f.content();
#ifdef SIMULATOR
    fontScene = uint8_t(memo.scene);
    fontFocus = focus;
    for (uint8_t i = 0; i < 8; ++i) fontTargets[i] = i < fontCount() ? fontControl(i) : Rect{};
#endif
    kit::header(renderer, f, tr(STR_C4_SUBTITLE));
    kit::section(renderer, f, Rect{c.x, c.y, c.width, f.unit(16)},
                 I18N.get(memo.scene == FontAssetScene::List      ? StrId::STR_ACCOUNT_READY
                          : memo.scene == FontAssetScene::Loading ? StrId::STR_CONNECTION_WIFI_SCAN_CAPTION
                                                                  : StrId::STR_CONNECTION_WIFI_FAILED_CAPTION));
    kit::paragraph(renderer, f, Rect{c.x, fontLayout().titleY, c.width, f.unit(110)}, fontTitle(), kit::Type::Title);
    kit::paragraph(renderer, f, Rect{c.x, fontBodyTop(), c.width, f.unit(120)}, fontBody());
    if (memo.scene == FontAssetScene::List) {
      for (uint8_t i = 0; i < memo.count; ++i) {
        char numbered[128];
        const char* label = memo.rows[i].name.data();
        if (f.textDevice) {
          std::snprintf(numbered, sizeof(numbered), tr(STR_REMINDER_NUMBERED_FORMAT), unsigned(i + 1), label);
          label = numbered;
        }
        kit::row(renderer, f, fontControl(i), label, memo.picked == i ? tr(STR_SELECTED) : "", !f.touch && focus == i);
      }
      char bookFontsLabel[128];
      std::snprintf(bookFontsLabel, sizeof(bookFontsLabel), tr(STR_REMINDER_NUMBERED_FORMAT), unsigned(memo.count + 1),
                    tr(STR_C4_BOOK_FONTS));
      kit::row(renderer, f, f.row(fontRowsTop() + memo.count * f.unit(62)),
               f.textDevice ? bookFontsLabel : tr(STR_C4_BOOK_FONTS),
               I18N.get(memo.bookFonts == 0   ? StrId::STR_HOME_CONTROL_OFF
                        : memo.bookFonts == 1 ? StrId::STR_C4_ACCENTS_ONLY
                                              : StrId::STR_PUBLISHER_FONTS_ALL));
    }
    const char* labels[] = {fontActionLabel(0), fontActionLabel(1)};
    drawControlActions(renderer, f, f.actions(fontActionsTop(), fontActionCount()), labels, 0,
                       memo.scene == FontAssetScene::List ? (focus >= memo.count ? focus - memo.count : -1) : focus);
    if (memo.scene == FontAssetScene::List && memo.total > 3) {
      const char* pages[] = {tr(STR_HOME_PREV), tr(STR_HOME_NEXT)};
      drawControlActions(renderer, f, f.actions(fontActionsTop() + f.unit(128), 2, false), pages, -1, -1);
    }
    kit::footer(renderer, f, fontTitle(), f.touch ? tr(STR_BOOKSYNC_FOOTER_HINT) : tr(STR_SERIES_BUTTON_HINT),
                tr(STR_BOOKSYNC_FOOTER_BRAND));
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    painted = memo.revision;
  }
};
static_assert(sizeof(FontAssetsActivity) <= 1024);
}  // namespace
void showFontAssets(GfxRenderer& r, MappedInputManager& i) {
  // The <=1 KiB catalog/view must survive navigation. One fallible activity
  // allocation owns it; no extra framebuffer or worker is created.
  auto screen = makeUniqueNoThrow<FontAssetsActivity>(r, i);
  if (!screen) {
    LOG_ERR("BSC4", "Font screen allocation failed");
    return;
  }
  activityManager.pushActivity(std::move(screen));
}
#ifdef SIMULATOR
bool fontAssetControlCenter(uint8_t i, int& x, int& y) {
  RenderLock lock;
  if (i >= 8 || !fontTargets[i].width) return false;
  x = fontTargets[i].x + fontTargets[i].width / 2;
  y = fontTargets[i].y + fontTargets[i].height / 2;
  return true;
}
uint8_t fontAssetFocus() {
  RenderLock lock;
  return fontFocus;
}
uint8_t fontAssetScene() {
  RenderLock lock;
  return fontScene;
}
void failNextFontAssetLoad() { failFont = true; }
#endif
}  // namespace booksync
