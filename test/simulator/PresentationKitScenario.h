// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "I18n.h"
#include "components/BookSyncPresentation.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace presentationKitScenario {
[[noreturn]] inline void kitExit(int code) {
  if (code) std::fprintf(stderr, "Presentation kit assertion %d failed\n", code);
  std::fflush(nullptr);
  std::_Exit(code);
}
inline char alignmentLabel[128]{};
inline Rect alignmentInk{};
inline bool alignmentFound = false;
inline void actionInk(Rect ink, const char* label, bool fits) {
  if (std::strcmp(label, alignmentLabel) == 0 && fits && ink.width > 0) {
    alignmentInk = ink;
    alignmentFound = true;
  }
}
inline bool fullPager = false;
inline void pagerInk(Rect ink, const char* label, bool fits) {
  if (std::strstr(label, "‹ 1 / 6 ›") != nullptr && fits && ink.width > 0) fullPager = true;
}
inline bool tick() {
  const char* out = std::getenv("BOOKSYNC_KIT_CAPTURES");
  if (!out) return false;
  namespace kit = BookSyncPresentation;
  RenderLock lock;
  const auto f = kit::frame(renderer, mappedInputManager.hasTouch(), gpio.deviceIsX3());
  const auto c = f.content();
  if (f.textDevice) {
    // The same C3 image can boot an older X4. It needs the 28px serif
    // role even when reader resources have not been loaded.
    auto classic = f;
    classic.textDevice = false;
    const int id = kit::font(kit::Type::Title, false);
    const char* heading = "No room for more saved changes";
    const int width = renderer.getTextWidth(id, heading, EpdFontFamily::BOLD);
    const int height = kit::paragraphHeight(renderer, classic, 444, heading, kit::Type::Title);
    if (width <= 0 || width > 444 || height != kit::lineHeight(kit::Type::Title, false) ||
        renderer.getLineHeight(id) <= 0)
      kitExit(44);
    std::printf("C3 X4 title: width=%d lines=1, registered face PASS\n", width);
  }
  // Pinned Orbify mockups.html c8c514c5: .title is bold 28px with no
  // tracking, inside 480 - 2*18 = 444px. Exercise production measurement
  // and wrapping; checking only clip bounds would accept the old two lines.
  if (!f.textDevice) {
    static const char* const headings[] = {"No room for more saved changes", "Not enough space for the update",
                                           "This update is for another reader", "Search is unavailable for this file"};
    for (const char* probe : headings) {
      std::printf("Native heading metrics: width=%d height=%d line=%d\n",
                  renderer.getTextWidth(kit::font(kit::Type::Title), probe, EpdFontFamily::BOLD),
                  kit::paragraphHeight(renderer, f, c.width, probe, kit::Type::Title),
                  kit::lineHeight(kit::Type::Title));
    }
    std::fflush(nullptr);
    const int id = kit::font(kit::Type::Title);
    const int line = f.unit(kit::lineHeight(kit::Type::Title, f.textDevice));
    for (const char* heading : headings) {
      const int width = renderer.getTextWidth(id, heading, EpdFontFamily::BOLD);
      const int height = kit::paragraphHeight(renderer, f, c.width, heading, kit::Type::Title);
      std::printf("heading: width=%d available=%d lines=%d %s\n", width, c.width, height / line, heading);
      std::fflush(nullptr);
      if (width <= 0 || width > c.width || height != line) kitExit(42);
      // Negative control: narrowing the real container must still wrap.
      if (kit::paragraphHeight(renderer, f, width / 2, heading, kit::Type::Title) <= line) kitExit(43);
    }
  }
  // Resolve roles through the production registry on each profile. This fails
  // for the former regular Row family even if every glyph remains present.
  static constexpr kit::Type boldRoles[] = {kit::Type::Section,      kit::Type::Title,        kit::Type::Label,
                                            kit::Type::Button,       kit::Type::Back,         kit::Type::Brand,
                                            kit::Type::WidgetLabel,  kit::Type::WidgetTitle,  kit::Type::WidgetEyebrow,
                                            kit::Type::WidgetAction, kit::Type::SurfaceButton};
  for (const auto role : boldRoles) {
    if (kit::weight(role) != EpdFontFamily::BOLD) kitExit(65);
    const auto& family = renderer.getFontMap().at(kit::font(role, f.textDevice));
    if (family.getData(kit::weight(role)) != family.getData(EpdFontFamily::BOLD)) kitExit(66);
    if (!family.findGlyphData('B', kit::weight(role)).glyph) kitExit(67);
  }
  for (const auto role : {kit::Type::Caption, kit::Type::Body, kit::Type::Value, kit::Type::Serif})
    if (kit::weight(role) != EpdFontFamily::REGULAR) kitExit(68);
  if (kit::font(kit::Type::Label, f.textDevice) != UI_10_FONT_ID ||
      kit::font(kit::Type::Button, f.textDevice) != UI_10_FONT_ID)
    kitExit(69);
  const auto& rowFamily = renderer.getFontMap().at(UI_10_FONT_ID);
  const auto rowB = rowFamily.getGlyphData('B', kit::weight(kit::Type::Label));
  const auto* rowBits = renderer.getGlyphBitmap(rowB.fontData, rowB.glyph);
  unsigned rowInk = 0;
  for (unsigned bit = 0; bit < rowB.glyph->width * rowB.glyph->height; ++bit)
    rowInk += (rowBits[bit / 8] >> (7 - bit % 8)) & 1;
  // Inter Bold 17px B has 85 black pixels; Regular has only 58.
  if (rowInk < 72) kitExit(70);
  const auto& buttonFamily = renderer.getFontMap().at(UI_10_FONT_ID);
  const auto buttonB = buttonFamily.getGlyphData('B', kit::weight(kit::Type::Button));
  const auto* buttonBits = renderer.getGlyphBitmap(buttonB.fontData, buttonB.glyph);
  unsigned buttonInk = 0;
  for (unsigned bit = 0; bit < buttonB.glyph->width * buttonB.glyph->height; ++bit)
    buttonInk += (buttonBits[bit / 8] >> (7 - bit % 8)) & 1;
  if (buttonInk < 64) kitExit(71);  // Inter Bold 16px B = 73; Regular = 59.
  // Exercise the real components too: a correct registry alone would miss a
  // future action/row call site accidentally selecting the meta-text role.
  const Rect weightBox{64, 100, 240, 50};
  const auto weightLayout = TouchActionButtons::horizontal(weightBox, 1);
  const char* weightLabels[] = {"B"};
  const auto weightFrame = [&]() {
    if (const char* geometry = std::getenv("BOOKSYNC_KIT_GEOMETRY"))
      if (FILE* file = std::fopen(geometry, "a")) {
        std::fprintf(file, "frame 0 0 %d %d\n", renderer.getScreenWidth(), renderer.getScreenHeight());
        std::fclose(file);
      }
  };
  // Touch capsules curve into this crop. Subtract the same empty control's
  // pixels so this measures glyph weight independently of its outline.
  weightFrame();
  renderer.clearScreen();
  const char* emptyWeightLabels[] = {""};
  kit::drawActions(renderer, f, weightLayout, emptyWeightLabels, -1, -1);
  std::array<bool, 240 * 50> buttonOutline{};
  for (int y = 0; y < weightBox.height; ++y)
    for (int x = 0; x < weightBox.width; ++x)
      buttonOutline[y * weightBox.width + x] = renderer.isPixelBlack(weightBox.x + x, weightBox.y + y);
  weightFrame();
  renderer.clearScreen();
  kit::drawActions(renderer, f, weightLayout, weightLabels, -1, -1);
  unsigned paintedButtonInk = 0;
  for (int y = weightBox.y + 5; y < weightBox.y + weightBox.height - 5; ++y)
    for (int x = weightBox.x + (f.textDevice ? 8 : 20); x < weightBox.x + weightBox.width - 8; ++x)
      paintedButtonInk +=
          renderer.isPixelBlack(x, y) && !buttonOutline[(y - weightBox.y) * weightBox.width + x - weightBox.x];
  unsigned reinforcedButtonInk = 0;
  for (unsigned y = 0; y < buttonB.glyph->height; ++y)
    for (unsigned x = 0; x <= buttonB.glyph->width; ++x) {
      const auto bit = [&](unsigned column) {
        const unsigned offset = y * buttonB.glyph->width + column;
        return (buttonBits[offset / 8] >> (7 - offset % 8)) & 1;
      };
      reinforcedButtonInk += (x < buttonB.glyph->width && bit(x)) || (x && bit(x - 1));
    }
  if (paintedButtonInk != reinforcedButtonInk) kitExit(72);
  weightFrame();
  renderer.clearScreen();
  kit::row(renderer, f, weightBox, "B", "");
  unsigned paintedRowInk = 0;
  for (int y = weightBox.y + 5; y < weightBox.y + weightBox.height - 5; ++y)
    for (int x = weightBox.x + 10; x < weightBox.x + 24; ++x) paintedRowInk += renderer.isPixelBlack(x, y);
  if (paintedRowInk != rowInk) kitExit(73);
  std::printf("Weight roles: row-title=BOLD button-label=BOLD; resolved B ink row=%u button=%u; all roles PASS\n",
              rowInk, buttonInk);
  // The outlined paused badge has the same CSS role as Back, despite not
  // accepting input. Compare actual component pixels; a registry check alone
  // missed the previous call site choosing the regular caption face.
  const auto headerPixels = [&](bool enabled, bool badge) {
    renderer.clearScreen();
    kit::header(renderer, f, "Card transfer", nullptr, false, "Please wait", enabled, badge);
    uint64_t hash = 14695981039346656037ULL;
    const auto bounds = f.header();
    for (int y = bounds.y; y < bounds.y + bounds.height; ++y)
      for (int x = bounds.x; x < bounds.x + bounds.width; ++x) {
        hash ^= renderer.isPixelBlack(x, y);
        hash *= 1099511628211ULL;
      }
    return hash;
  };
  const auto enabledHeader = headerPixels(true, false);
  if (enabledHeader != headerPixels(false, true)) kitExit(74);
  if (enabledHeader == headerPixels(false, false)) kitExit(75);
  std::puts("Paused badge: bold Back pixels; plain status remains caption PASS");

  // Tight same-word foreground density, threshold 128 in the 1-bit buffer.
  // Immutable mockup witnesses: Try in #119/#128 (max 0.385508), Filter
  // in #117 (0.397728). Both polarity paths must clear the same 0.8 floor.
  const auto density = [&](Rect box, bool black) {
    int left = box.x + box.width, top = box.y + box.height, right = box.x, bottom = box.y;
    unsigned ink = 0;
    for (int y = box.y; y < box.y + box.height; ++y)
      for (int x = box.x; x < box.x + box.width; ++x)
        if (renderer.isPixelBlack(x, y) == black) {
          ++ink;
          left = std::min(left, x);
          right = std::max(right, x + 1);
          top = std::min(top, y);
          bottom = std::max(bottom, y + 1);
        }
    return ink ? float(ink) / ((right - left) * (bottom - top)) : 0.0f;
  };
  for (bool surface : {false, true}) {
    auto actionFrame = f;
    actionFrame.surface = surface;
    for (int primary : {-1, 0}) {
      weightFrame();
      renderer.clearScreen();
      const char* labels[] = {"Try"};
      kit::actionPills(renderer, actionFrame, weightLayout, labels, primary, -1);
      const float value = density(Rect{weightBox.x + 12, weightBox.y + 7, weightBox.width - 24, weightBox.height - 14},
                                  !(f.touch && primary == 0));
      std::printf("Action density: surface=%d primary=%d density=%.6f ratio=%.6f\n", surface, primary, value,
                  value / 0.385508f);
      if (value / 0.385508f < 0.8f) kitExit(74);
    }
  }
  weightFrame();
  renderer.clearScreen();
  kit::pill(renderer, f, weightBox, "Filter");
  if (density(Rect{weightBox.x + 12, weightBox.y + 7, weightBox.width - 24, weightBox.height - 14}, true) / 0.397728f <
      0.8f)
    kitExit(75);
  weightFrame();
  renderer.clearScreen();
  kit::keyboardKey(renderer, f, weightBox, "H");
  if (density(Rect{weightBox.x + 12, weightBox.y + 7, weightBox.width - 24, weightBox.height - 14}, true) / 0.488637f <
      0.8f)
    kitExit(76);
  const char* notice = "No eligible books after this position. Nothing will wrap to the beginning.";
  const auto sf = kit::surfaceFrame(renderer, f.touch, f.textDevice);
  const auto dialog = kit::dialogBounds(renderer, sf, notice);
  const int dialogHeight =
      kit::paragraphHeight(renderer, sf, kit::dialogTitle(sf, dialog).width, notice, kit::Type::Dialog);
  std::printf("dialog: lines=%d height=%d\n", dialogHeight / sf.unit(kit::lineHeight(kit::Type::Dialog)),
              dialog.height);
  if (!f.textDevice && dialogHeight != 3 * sf.unit(kit::lineHeight(kit::Type::Dialog))) {
    std::fflush(nullptr);
    kitExit(46);
  }
  if (!f.textDevice) {
    // Pinned f40w CSS: Iowan regular 24px; source advance is 101.33px.
    const int widgetLabelWidth =
        renderer.getTextWidth(kit::font(kit::Type::WidgetLabel), "Word of the day", EpdFontFamily::BOLD);
    std::printf("Widget label: width=%d target=117.05\n", widgetLabelWidth);
    if (widgetLabelWidth < 113 || widgetLabelWidth > 120) {
      std::fflush(nullptr);
      kitExit(53);
    }
    const int bookWidth =
        renderer.getTextWidth(kit::font(kit::Type::WidgetTitle), "The Orchard Map", EpdFontFamily::BOLD);
    const int resumeWidth = renderer.getTextWidth(kit::font(kit::Type::WidgetAction), "Resume", EpdFontFamily::BOLD);
    const int eyebrowWidth =
        renderer.getTextAdvanceXCss(kit::font(kit::Type::WidgetEyebrow), "READING", EpdFontFamily::BOLD, 35);
    std::printf("Widget roles: book=%d resume=%d eyebrow=%d\n", bookWidth, resumeWidth, eyebrowWidth);
    if (bookWidth < 170 || bookWidth > 181 || resumeWidth < 43 || resumeWidth > 49 || eyebrowWidth < 50 ||
        eyebrowWidth > 57) {
      std::fflush(nullptr);
      kitExit(54);
    }
    const int termWidth = renderer.getTextWidth(kit::font(kit::Type::Serif), "luminous", EpdFontFamily::REGULAR);
    std::printf("Word term: width=%d target=101.33\n", termWidth);
    if (termWidth < 98 || termWidth > 104) {
      std::fflush(nullptr);
      kitExit(50);
    }
    const char* rollback =
        "Use the previous verified version saved on this reader. New saved changes may need this version to be sent.";
    const int rollbackHeight = kit::paragraphHeight(renderer, f, c.width, rollback);
    std::printf("rollback body: lines=%d\n", rollbackHeight / kit::lineHeight(kit::Type::Body));
    if (rollbackHeight != 3 * kit::lineHeight(kit::Type::Body)) {
      std::fflush(nullptr);
      kitExit(49);
    }
    const auto layout = kit::flow(renderer, f, "No room for more saved changes",
                                  "Existing changes are kept. New changes cannot be queued for sending.");
    std::printf("Native flow metrics: title=%d body=%d actions=%d\n", layout.titleY, layout.bodyY, layout.actionsY);
    // The page title leads the content directly under the header rule (no
    // eyebrow caption above it); body and actions follow in order.
    if (layout.titleY != c.y || layout.bodyY <= layout.titleY || layout.actionsY <= layout.bodyY) kitExit(47);
  }
  renderer.clearScreen();
  const Rect strokeBox{64, 100, 240, 50};
  const auto strokeLayout = TouchActionButtons::horizontal(strokeBox, 1);
  const char* strokeLabels[] = {""};
  TouchActionButtons::draw(
      renderer, strokeLayout, strokeLabels, -1, 0, 0,
      f.textDevice ? TouchActionButtons::Appearance::Text : TouchActionButtons::Appearance::Rounded, f.touch);
  for (int y = 100; y < 103; ++y)
    if (renderer.isPixelBlack(184, y) != (y < 102)) kitExit(62);
  for (int y = 95; y < 100; ++y) {
    const bool expected = !f.touch && y < (f.textDevice ? 97 : 98);
    if (renderer.isPixelBlack(184, y) != expected) kitExit(63);
  }
  if (!f.touch && renderer.isPixelBlack(59, 95) != f.textDevice) kitExit(64);
  std::puts("Focus pixels: 2px border, Classic 3px/2px gap, X3 square 2px/3px gap PASS");
  for (bool surface : {false, true}) {
    auto footerFrame = f;
    footerFrame.surface = surface;
    renderer.clearScreen();
    kit::header(renderer, footerFrame, "Pager regression");
    fullPager = false;
    kit::setGeometrySink(pagerInk);
    kit::footer(renderer, footerFrame, "", "Library", "‹ 1 / 6 ›");
    kit::setGeometrySink(nullptr);
    const bool visibleFooter = footerFrame.footer().height > 0 && !CROSSINK_APP_CAP_TOUCH;
    if (fullPager != visibleFooter) kitExit(59);
  }
  std::puts(CROSSINK_APP_CAP_TOUCH ? "Footer: touch uses no hint strip PASS"
                                   : "Footer: full ‹ 1 / 6 › fits both shared caption faces PASS");
  renderer.clearScreen();
  const Rect halo{43, 40, 10, 18};
  kit::coverPlaceholder(renderer, Rect{32, 32, 34, 34}, halo);
  int placeholderInk = 0;
  for (int y = 33; y < 65; ++y)
    for (int x = 33; x < 65; ++x) {
      const bool ink = renderer.isPixelBlack(x, y);
      const bool clean = x >= halo.x && x < halo.x + halo.width && y >= halo.y && y < halo.y + halo.height;
      if (clean && ink) kitExit(48);
      placeholderInk += ink;
    }
  if (placeholderInk < 45 || placeholderInk > 60) kitExit(48);
  for (auto mode : {GfxRenderer::GRAYSCALE_LSB, GfxRenderer::GRAYSCALE_MSB}) {
    renderer.clearScreen(0x00);
    renderer.setRenderMode(mode);
    kit::coverPlaceholder(renderer, Rect{32, 32, 34, 34}, Rect(), true);
    for (int y = 33; y < 65; ++y)
      for (int x = 33; x < 65; ++x)
        if (renderer.isPixelBlack(x, y) != (mode == GfxRenderer::GRAYSCALE_LSB)) kitExit(60);
  }
  renderer.setRenderMode(GfxRenderer::BW);
  std::puts("Placeholder: clean digit halo and uniform native gray planes PASS");
  const int captionFont = kit::font(kit::Type::Caption);
  const int oldTracking = renderer.getTextAdvanceX(captionFont, "A B", EpdFontFamily::BOLD, 0, 2);
  const int cssTracking = renderer.getTextAdvanceXCss(captionFont, "A B", EpdFontFamily::BOLD, 64);
  if (cssTracking != oldTracking + 2) kitExit(51);
  int previousRight = 0;
  for (bool css : {false, true}) {
    renderer.clearScreen();
    if (css)
      renderer.drawTextCss(captionFont, 40, 40, "A B", 64, true, EpdFontFamily::BOLD);
    else
      renderer.drawText(captionFont, 40, 40, "A B", true, EpdFontFamily::BOLD, BidiUtils::BidiBaseDir::AUTO, 2);
    int right = 0;
    for (int y = 40; y < 80; ++y)
      for (int x = 32; x < 160; ++x)
        if (renderer.isPixelBlack(x, y)) right = std::max(right, x);
    if (css && right != previousRight + 2) kitExit(52);
    previousRight = right;
  }
  std::puts("CSS tracking: measured and rendered space gaps +2px PASS");
  // Render the actual surface face, not a synthetic glyph. A connected dot
  // and stem (the retained UI face's low threshold) must not pass as a dot.
  for (const int pixels : {18, 20}) {
    renderer.clearScreen();
    const auto face = kit::sansFace(pixels, true, true);
    renderer.drawScaledCodepoint(face.id, 'i', EpdFontFamily::BOLD, 40, 80, pixels * 256 / face.sourcePixels);
    int bands = 0, firstBandPixels = 0;
    bool previous = false;
    for (int y = 40; y <= 80; ++y) {
      int ink = 0;
      for (int x = 32; x < 72; ++x) ink += renderer.isPixelBlack(x, y);
      if (ink && !previous) ++bands;
      if (bands == 1) firstBandPixels += ink;
      previous = ink != 0;
    }
    std::printf("glyph i: %dpx bands=%d dot_pixels=%d\n", pixels, bands, firstBandPixels);
    if (bands != 2 || firstBandPixels == 0) {
      std::fflush(nullptr);
      kitExit(45);
    }
  }
#if CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
  // Extended Latin is supplied by the registered UI fallback after the C3
  // role subsets stop at Latin-1. Verify real ink, not just a nonzero advance.
  renderer.clearScreen();
  for (const uint32_t codepoint : {0x0141u, 0x2044u}) {
    renderer.clearScreen();
    int32_t fallbackAdvance = 0;
    int fallbackTop = 0;
    const int bodyFace = kit::font(kit::Type::Body);
    if (!renderer.getCodepointMetrics(bodyFace, codepoint, EpdFontFamily::REGULAR, fallbackAdvance, fallbackTop) ||
        fallbackAdvance <= 0)
      kitExit(55);
    renderer.drawScaledCodepoint(bodyFace, codepoint, EpdFontFamily::REGULAR, 40, 80, 256);
    unsigned fallbackInk = 0;
    for (int y = 40; y <= 80; ++y)
      for (int x = 32; x < 80; ++x) fallbackInk += renderer.isPixelBlack(x, y);
    if (!fallbackInk) kitExit(56);
  }
#if !CROSSINK_SCALABLE_FONTS
  // U+0149 exists in the retained Bitter face but not the Inter UI fallback.
  // The retained component family is separate from the native sans title.
  // Compare actual compressed fallback glyph pixels to the original face.
  renderer.clearScreen();
  const int serifFace = BOOKSYNC_TITLE_FONT_ID;
  renderer.drawScaledCodepoint(serifFace, 0x0149, EpdFontFamily::BOLD, 40, 80, 256);
  renderer.drawScaledCodepoint(BITTER_14_FONT_ID, 0x0149, EpdFontFamily::BOLD, 104, 80, 256);
  unsigned serifInk = 0;
  for (int y = 40; y <= 80; ++y)
    for (int x = 32; x < 80; ++x) {
      const bool actual = renderer.isPixelBlack(x, y);
      serifInk += actual;
      if (actual != renderer.isPixelBlack(x + 64, y)) kitExit(57);
    }
  if (!serifInk) kitExit(58);
  std::puts("C3 serif fallback: legacy glyph pixels PASS");
#endif
  std::puts("C3 extended Latin fallback: actual ink PASS");
#endif
  // Render the actual registered faces, not a second font rasterizer. A fixed
  // 40x24 canvas compares advances and ink without a new framebuffer.
  const auto probeBits = [&](int id, const char* label, EpdFontFamily::Style style) {
    renderer.clearScreen();
    const auto* cursor = reinterpret_cast<const unsigned char*>(label);
    int x = 40;
    while (*cursor) x += renderer.drawScaledCodepoint(id, utf8NextCodepoint(&cursor), style, x, 60, 256);
    uint64_t hash = 1469598103934665603ULL;
    for (int y = 36; y < 64; ++y)
      for (int px = 36; px < 84; ++px) hash = (hash ^ renderer.isPixelBlack(px, y)) * 1099511628211ULL;
    return hash;
  };
  struct SmallProbe {
    int font;
    int pixels;
    EpdFontFamily::Style style;
  };
  const SmallProbe probes[] = {
      {BOOKSYNC_CAPTION_FONT_ID, 12, EpdFontFamily::REGULAR},
      {BOOKSYNC_CAPTION_FONT_ID, 12, EpdFontFamily::BOLD},
      {BOOKSYNC_VALUE_FONT_ID, 14, EpdFontFamily::REGULAR},
      {BOOKSYNC_BACK_FONT_ID, 14, EpdFontFamily::BOLD},
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
      {BOOKSYNC_MICRO8_FONT_ID, 8, EpdFontFamily::REGULAR},
      {BOOKSYNC_MICRO9_FONT_ID, 9, EpdFontFamily::REGULAR},
      {BOOKSYNC_MICRO9_FONT_ID, 9, EpdFontFamily::BOLD},
      {BOOKSYNC_MICRO10_FONT_ID, 10, EpdFontFamily::REGULAR},
      {BOOKSYNC_MICRO10_FONT_ID, 10, EpdFontFamily::BOLD},
      {BOOKSYNC_MICRO11_FONT_ID, 11, EpdFontFamily::REGULAR},
      {BOOKSYNC_MICRO11_FONT_ID, 11, EpdFontFamily::BOLD},
      {BOOKSYNC_MICRO13_FONT_ID, 13, EpdFontFamily::REGULAR},
      {BOOKSYNC_MICRO13_FONT_ID, 13, EpdFontFamily::BOLD},
      {BOOKSYNC_WIDGET_EYEBROW_FONT_ID, 11, EpdFontFamily::BOLD},
      {BOOKSYNC_WIDGET_ACTION_FONT_ID, 12, EpdFontFamily::BOLD},
      {BOOKSYNC_WIDGET_COUNT_FONT_ID, 10, EpdFontFamily::BOLD},
      {BOOKSYNC_SURFACE_CAPTION_FONT_ID, 12, EpdFontFamily::REGULAR},
      {BOOKSYNC_SURFACE_CAPTION_FONT_ID, 12, EpdFontFamily::BOLD},
#endif
  };
  for (const int legacyScale : {128, 144, 160, 192}) {
    int id = SMALL_FONT_ID, scale = legacyScale;
    kit::nativeSmallText(id, scale);
    const int pixels = legacyScale <= 128 ? 10 : legacyScale <= 160 ? 11 : 12;
    if (id != kit::sansFace(pixels).id || scale != 256) kitExit(89);
  }
  // Larger legacy body requests belong to the consumer's existing body
  // adapter; the micro resolver must not shrink them into a caption.
  for (const int original : {UI_10_FONT_ID, SMALL_FONT_ID}) {
    for (const int requested : {224, 256}) {
      int id = original, scale = requested;
      kit::nativeSmallText(id, scale);
      if (id != original || scale != requested) kitExit(94);
    }
  }
  for (const auto& p : probes) {
    for (const auto cp : {'t', 'r', '6', '8', 'B', 'm', 'd', '1', 'l', 'I', 'x'})
      if (!renderer.getFontMap().at(p.font).findGlyphData(cp, p.style).glyph) kitExit(80);
    if (!renderer.getFontMap().at(p.font).findGlyphData(0x03B4, p.style).glyph) kitExit(81);
    for (const auto pair : {std::pair{"t", "r"}, {"6", "δ"}, {"8", "B"}, {"rn", "m"}, {"cl", "d"}, {"1", "l"}})
      if (probeBits(p.font, pair.first, p.style) == probeBits(p.font, pair.second, p.style)) kitExit(82);
    probeBits(p.font, "x", p.style);
    int top = 64, bottom = 0, maxStem = 0;
    for (int x = 36; x < 84; ++x) {
      int stem = 0;
      for (int y = 36; y < 64; ++y) {
        if (renderer.isPixelBlack(x, y)) {
          top = std::min(top, y);
          bottom = std::max(bottom, y);
          ++stem;
        }
      }
      maxStem = std::max(maxStem, stem);
    }
    if (bottom - top + 1 < (p.pixels <= 10 ? 4 : 5) || maxStem < 2) kitExit(83);
    probeBits(p.font, "t", p.style);
    int crossbar = 0, vertical = 0;
    for (int y = 36; y < 64; ++y) {
      int row = 0;
      for (int x = 36; x < 84; ++x) row += renderer.isPixelBlack(x, y);
      crossbar = std::max(crossbar, row);
    }
    for (int x = 36; x < 84; ++x) {
      int stem = 0;
      for (int y = 36; y < 64; ++y) stem += renderer.isPixelBlack(x, y);
      vertical = std::max(vertical, stem);
    }
    if (crossbar < 3 || vertical < 4) kitExit(84);
    std::printf("Small text: %dpx style=%d xheight=%d t-stem=%d crossbar=%d distinct PASS\n", p.pixels, int(p.style),
                bottom - top + 1, vertical, crossbar);
  }
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
  // The copy-derived Latin subsets must retain the registered language
  // fallbacks too. Cyrillic is deliberately outside each native interval.
  for (const int id : {BOOKSYNC_MICRO8_FONT_ID, BOOKSYNC_MICRO9_FONT_ID, BOOKSYNC_MICRO10_FONT_ID,
                       BOOKSYNC_MICRO11_FONT_ID, BOOKSYNC_MICRO13_FONT_ID, BOOKSYNC_WIDGET_COUNT_FONT_ID}) {
    const auto& family = renderer.getFontMap().at(id);
    for (const auto style : {EpdFontFamily::REGULAR, EpdFontFamily::BOLD}) {
      const auto approximation = family.findGlyphData(0x2248, style);
      if (!approximation.glyph || approximation.fontData != family.getData(style)) kitExit(93);
      const auto glyph = family.findGlyphData(0x0416, style);
      if (!glyph.glyph || glyph.fontData == family.getData(style)) kitExit(91);
      renderer.clearScreen();
      renderer.drawScaledCodepoint(id, 0x0416, style, 40, 60, 256);
      unsigned ink = 0;
      for (int y = 36; y < 64; ++y)
        for (int x = 36; x < 84; ++x) ink += renderer.isPixelBlack(x, y);
      if (!ink) kitExit(92);
    }
  }
  std::puts("Small roles: retained language fallback glyph pixels PASS");
  if (kit::font(kit::Type::Clock) != BOOKSYNC_CLOCK_FONT_ID || kit::weight(kit::Type::Clock) != EpdFontFamily::BOLD ||
      kit::lineHeight(kit::Type::Clock) != 37)
    kitExit(90);
  const auto& digits = renderer.getFontMap().at(kit::font(kit::Type::Clock));
  for (uint32_t cp = '0'; cp <= ':'; ++cp)
    if (!digits.findGlyphData(cp, EpdFontFamily::BOLD).glyph) kitExit(85);
  if (digits.findGlyphData('A', EpdFontFamily::BOLD).glyph || !kit::clockDigits("12:34") || kit::clockDigits("unknown"))
    kitExit(86);
  const auto digit = digits.getGlyphData('6', EpdFontFamily::BOLD);
  if (digit.glyph->height < 24 || digit.glyph->height > 27) kitExit(87);
#endif
  // Export native pixels for review. X3 renders its active caption/meta roles;
  // rich-widget micro text and the clock remain capability-excluded.
  const auto dumpProbe = [&](const char* name) {
    const auto dir = std::filesystem::path(out) / "legibility";
    std::filesystem::create_directories(dir);
    FILE* image = std::fopen((dir / name).c_str(), "wb");
    if (!image) kitExit(88);
    std::fprintf(image, "P5\n480 430\n255\n");
    for (int y = 0; y < 430; ++y)
      for (int x = 0; x < 480; ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, image);
    std::fclose(image);
  };
  renderer.clearScreen();
  unsigned n = 0;
  for (const auto& p : probes) {
    char heading[32];
    std::snprintf(heading, sizeof(heading), "%dpx %s", p.pixels, p.style == EpdFontFamily::BOLD ? "bold" : "regular");
    renderer.drawText(BOOKSYNC_CAPTION_FONT_ID, 8, 4 + n * 24, heading);
    int x = 120;
    const auto* cursor = reinterpret_cast<const unsigned char*>("t r 6 δ 8 B rn m cl d 1 l I");
    while (*cursor) x += renderer.drawScaledCodepoint(p.font, utf8NextCodepoint(&cursor), p.style, x, 20 + n * 24, 256);
    ++n;
  }
  dumpProbe("probe.pgm");
  renderer.clearScreen();
  n = 0;
  for (const int pixels : {10, 11, 12, 13, 14}) {
    const auto face = kit::sansFace(pixels);
    int x = 12;
    const auto* cursor = reinterpret_cast<const unsigned char*>("186 h known · 14 unknown dates · known total");
    while (*cursor)
      x += renderer.drawScaledCodepoint(face.id, utf8NextCodepoint(&cursor), EpdFontFamily::REGULAR, x, 30 + n * 36,
                                        256);
    ++n;
  }
  dumpProbe("year-text-fixture.pgm");
  const char* names[] = {"header-footer", "rows", "actions-stacked", "actions-pair", "type", "sections"};
  std::filesystem::create_directories(out);
  for (unsigned i = 0; i < 6; ++i) {
    renderer.clearScreen();
    kit::header(renderer, f, tr(STR_ACCOUNT_YOUR_SERVER), i == 0 ? "+" : nullptr);
    if (i == 1) {
      kit::row(renderer, f, f.row(c.y), tr(STR_ACCOUNT_ACCOUNT), tr(STR_ACCOUNT_NOT_SIGNED_IN), true, true);
      kit::row(renderer, f, f.row(c.y + f.unit(62)), tr(STR_ACCOUNT_SYNC), tr(STR_ACCOUNT_AVAILABLE), false, true);
    } else if (i == 2 || i == 3) {
      const char* labels[] = {tr(STR_ACCOUNT_SIGN_IN), tr(STR_CANCEL)};
      const auto layout = f.actions(c.y + f.unit(100), 2, i == 2);
      std::snprintf(alignmentLabel, sizeof(alignmentLabel), "%s%s", f.textDevice && !f.touch ? "› " : "", labels[0]);
      alignmentFound = false;
      kit::setGeometrySink(actionInk);
      if (i == 2)
        kit::drawActions(renderer, f, layout, labels, 0, 0);
      else
        kit::drawActions(renderer, f, layout, labels, 0, 0, kit::ActionAlignment::Centered);
      kit::setGeometrySink(nullptr);
      if (!alignmentFound) kitExit(75);
      const auto button = layout.buttons[0];
      const bool centered = i == 3 || !f.textDevice;
      if (centered) {
        if (std::abs(2 * (alignmentInk.x - button.x) + alignmentInk.width - button.width) > 1) kitExit(76);
      } else if (alignmentInk.x != button.x + f.unit(12)) {
        kitExit(77);
      }
      std::printf("Action alignment: mode=%s centered=%d prefix=%d PASS\n", i == 2 ? "default" : "Series", centered,
                  f.textDevice && !f.touch);
    } else if (i == 4) {
      int y = kit::paragraph(renderer, f, Rect{c.x, c.y, c.width, f.unit(80)}, tr(STR_ACCOUNT_YOUR_SERVER),
                             kit::Type::Title);
      y = kit::paragraph(renderer, f, Rect{c.x, y + f.unit(20), c.width, f.unit(100)}, tr(STR_ACCOUNT_OUT_BODY));
      kit::text(renderer, f, f.row(y + f.unit(20)), tr(STR_ACCOUNT_SIGN_IN), kit::Type::Label);
    } else if (i == 5) {
      kit::section(renderer, f, f.row(c.y, 28), tr(STR_UPGRADE_CARRIED));
      kit::paragraph(renderer, f, Rect{c.x, c.y + f.unit(36), c.width, f.unit(100)}, tr(STR_UPGRADE_RETAINED));
    }
    kit::footer(renderer, f, tr(STR_ACCOUNT_YOUR_SERVER));
    const auto path = std::filesystem::path(out) / (std::string(names[i]) + ".pgm");
    FILE* image = std::fopen(path.c_str(), "wb");
    if (!image) kitExit(41);
    std::fprintf(image, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, image);
    std::fclose(image);
  }
  std::puts("BookSync FK kit PASS: 6 component renders");
  std::fflush(nullptr);
  kitExit(0);
}
}  // namespace presentationKitScenario
