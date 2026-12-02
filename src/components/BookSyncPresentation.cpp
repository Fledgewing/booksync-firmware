// SPDX-License-Identifier: GPL-3.0-or-later
#include "BookSyncPresentation.h"

#include <I18n.h>
#include <Utf8.h>
#include <BitmapHelpers.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#ifdef SIMULATOR
#include <cstdlib>
#endif
#include "AppCapabilities.h"
#include "UITheme.h"
#include "fontIds.h"
namespace BookSyncPresentation {
namespace {
#ifdef SIMULATOR
GeometrySink geometrySink = nullptr;
#endif
// CSS tracks spaces as well as letters, with 1/64px precision.
int textWidth(const GfxRenderer& r, int id, const char* label, EpdFontFamily::Style style, int8_t spacing) {
  return spacing ? r.getTextAdvanceXCss(id, label, style, spacing) : r.getTextWidth(id, label, style);
}
// Record actual measured ink before clipping, so the simulator test detects
// overflow instead of hiding it. This instrumentation is absent on devices.
void record(const GfxRenderer& r, Rect box, int id, int x, int y, const char* label, EpdFontFamily::Style style,
            int8_t spacing = 0) {
#ifdef SIMULATOR
  const auto bounds = r.getTextVerticalBounds(id, label, style, BidiUtils::BidiBaseDir::AUTO, spacing);
  const Rect ink{x, y + bounds.top, textWidth(r, id, label, style, spacing),
                 bounds.bottom - bounds.top};
  if (geometrySink)
    geometrySink(ink, label,
                 ink.x >= box.x && ink.y >= box.y && ink.x + ink.width <= box.x + box.width &&
                     ink.y + ink.height <= box.y + box.height);
  if (const char* path = std::getenv("BOOKSYNC_KIT_GEOMETRY")) {
    if (FILE* f = std::fopen(path, "a")) {
      const auto ink = r.getTextVerticalBounds(id, label, style, BidiUtils::BidiBaseDir::AUTO, spacing);
      std::fprintf(f, "text %d %d %d %d %d %d %d %d\n", box.x, box.y, box.width, box.height, x, y + ink.top,
                   textWidth(r, id, label, style, spacing), ink.bottom - ink.top);
      std::fclose(f);
    }
  }
#endif
}
void draw(const GfxRenderer& r, Rect box, int id, int x, int y, const char* label, EpdFontFamily::Style style,
          bool black, int8_t spacing = 0) {
  record(r, box, id, x, y, label, style, spacing);
  r.beginTextClip(box.x, box.y, box.width, box.height);
  r.drawTextCss(id, x, y, label, spacing, black, style);
  r.endTextClip();
}
unsigned prefix(const GfxRenderer& r, int id, const char* label, char (&out)[128], int width,
                EpdFontFamily::Style style, int8_t spacing = 0) {
  unsigned n = 0;
  while (label[n] && n < sizeof(out) - 5) {
    unsigned end = n + 1;
    while (label[end] && (static_cast<unsigned char>(label[end]) & 0xc0) == 0x80) ++end;
    if (end >= sizeof(out) - 4) break;
    std::memcpy(out + n, label + n, end - n);
    out[end] = 0;
    if (textWidth(r, id, out, style, spacing) > width) {
      out[n] = 0;
      break;
    }
    n = end;
  }
  out[n] = 0;
  return n;
}
}  // namespace
#ifdef SIMULATOR
void setGeometrySink(GeometrySink sink) { geometrySink = sink; }
#endif
EpdFontFamily::Style weight(Type type) {
  return type == Type::Body || type == Type::Value || type == Type::Caption || type == Type::Serif
             ? EpdFontFamily::REGULAR
             : EpdFontFamily::BOLD;
}
Rect Frame::header() const { return Rect{area.x, area.y, area.width, unit(58)}; }
Rect Frame::back() const { return Rect{area.x + unit(12), std::max(area.y + unit(7), int(safeTop)), unit(74), unit(44)}; }
Rect Frame::backLink() const { return Rect{area.x + unit(12), area.y + unit(3), unit(50), unit(50)}; }
Rect Frame::icon() const { return Rect{area.x + area.width - unit(54), area.y + unit(7), unit(44), unit(44)}; }
Rect Frame::footer() const { return Rect{area.x, area.y + area.height - unit(footerPixels), area.width, unit(footerPixels)}; }
Rect Frame::content() const {
  const int left = std::max(area.x + unit(18), int(safeLeft));
  const int right = std::min(area.x + area.width - unit(18), int(safeRight));
  const int top = std::max(area.y + unit(textDevice ? 80 : 84), int(safeTop));
  return Rect{left, top, right - left, footer().y - top - unit(textDevice ? 22 : 26)};
}
Rect Frame::row(int y, int height) const { return Rect{content().x, y, content().width, unit(height)}; }
TouchActionButtons::Layout Frame::actions(int y, uint8_t count, bool stacked) const {
  const auto c = content();
  const int h = unit(textDevice ? 44 : 50), gap = unit(14);
  const Rect bounds{c.x, y, c.width, stacked ? h * count + gap * (count ? count - 1 : 0) : h};
  return stacked ? TouchActionButtons::vertical(bounds, count, h, gap)
                 : TouchActionButtons::horizontal(bounds, count, gap);
}
Frame frame(const GfxRenderer& r, bool touch, bool textDevice) {
  const auto safe = UITheme::getInstance().getScreenSafeArea(r, false, false);
  return {Rect{0, 0, r.getScreenWidth(), r.getScreenHeight()}, touch, textDevice,
          int16_t(safe.y), int16_t(safe.x + safe.width), int16_t(safe.y + safe.height), int16_t(safe.x)};
}
int font(Type type, bool textDevice) {
  switch (type) {
    case Type::Title:
      // CSS serif titles are 28px; X3's separate sans role is 25px.
      return textDevice ? UI_12_FONT_ID : BOOKSYNC_TITLE_FONT_ID;
    case Type::Label:
      return BOOKSYNC_ROW_FONT_ID;
    case Type::Button:
      return BOOKSYNC_LABEL_FONT_ID;
    case Type::Back:
      return BOOKSYNC_BACK_FONT_ID;
    case Type::SurfaceButton:
      return BOOKSYNC_SURFACE_BUTTON_FONT_ID;
    case Type::WidgetLabel:
#if CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
      return BOOKSYNC_LABEL_FONT_ID;
#else
      return BOOKSYNC_WIDGET_LABEL_FONT_ID;
#endif
    case Type::WidgetTitle:
#if CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
      return BOOKSYNC_BODY_FONT_ID;
#else
      return BOOKSYNC_WIDGET_TITLE_FONT_ID;
#endif
    case Type::WidgetEyebrow:
#if CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
      return BOOKSYNC_CAPTION_FONT_ID;
#else
      return BOOKSYNC_WIDGET_EYEBROW_FONT_ID;
#endif
    case Type::WidgetAction:
#if CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
      return BOOKSYNC_CAPTION_FONT_ID;
#else
      return BOOKSYNC_WIDGET_ACTION_FONT_ID;
#endif
    case Type::WidgetCount:
#if CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
      return BOOKSYNC_CAPTION_FONT_ID;
#else
      return BOOKSYNC_WIDGET_COUNT_FONT_ID;
#endif
    case Type::Clock:
#if CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
      return UI_12_FONT_ID; // Rich clocks are excluded on C3.
#else
      return BOOKSYNC_CLOCK_FONT_ID;
#endif
    case Type::Serif:
#if CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
      return UI_12_FONT_ID; // Word is excluded on C3; retain an existing fallback.
#else
      return BOOKSYNC_SERIF_FONT_ID;
#endif
    case Type::Dialog:
      return BOOKSYNC_DIALOG_FONT_ID;
    case Type::SurfaceTitle:
      return BOOKSYNC_DIALOG_FONT_ID;
    case Type::Brand:
      return BOOKSYNC_BODY_FONT_ID;
    case Type::Body:
      return BOOKSYNC_BODY_FONT_ID;
    case Type::Value:
      return BOOKSYNC_VALUE_FONT_ID;
    case Type::Caption:
    case Type::Section:
      return BOOKSYNC_CAPTION_FONT_ID;
    default:
      return BOOKSYNC_BODY_FONT_ID;
  }
}
int lineHeight(Type type, bool textDevice) {
  switch (type) {
    case Type::Title: return textDevice ? 30 : 33;
    case Type::Dialog: return 28;
    case Type::Body: case Type::Serif: return 26;
    case Type::Caption: case Type::Section: return 16;
    case Type::Label: return 22;
    case Type::Button: return 21;
    case Type::Back: case Type::Value: case Type::SurfaceButton: return 18;
    case Type::Brand: return 23;
    case Type::WidgetLabel: return 19;
    case Type::WidgetTitle: return 24;
    case Type::WidgetAction: return 18;
    case Type::WidgetEyebrow: return 14;
    case Type::Clock: return 37;
    case Type::WidgetCount: return 13;
    case Type::SurfaceTitle: return 30;
    default: return 24;
  }
}
PixelFace sansFace(int pixels, bool surface, bool bold) {
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
  if (surface && pixels <= 14) return {BOOKSYNC_SURFACE_CAPTION_FONT_ID, 12};
  if (surface && bold && pixels >= 22) return {BOOKSYNC_DIALOG_FONT_ID, 23};
  if (surface) return {BOOKSYNC_SURFACE_FONT_ID, 18};
#endif
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
  if (pixels <= 8 && !bold) return {BOOKSYNC_MICRO8_FONT_ID, 8};
  if (pixels <= 9) return {BOOKSYNC_MICRO9_FONT_ID, 9};
  if (pixels == 10) return {BOOKSYNC_MICRO10_FONT_ID, 10};
  if (pixels == 11) return {BOOKSYNC_MICRO11_FONT_ID, 11};
  if (pixels == 13) return {BOOKSYNC_MICRO13_FONT_ID, 13};
#endif
  if (pixels <= 12) return {BOOKSYNC_CAPTION_FONT_ID, 12};
  if (pixels <= 14 && !bold) return {BOOKSYNC_VALUE_FONT_ID, 14};
  if (pixels <= 14) return {BOOKSYNC_BACK_FONT_ID, 14};
  return {BOOKSYNC_BODY_FONT_ID, 18};
}
void nativeSmallText(int& id, int& scale, bool bold) {
  if ((id != UI_10_FONT_ID && id != SMALL_FONT_ID) || scale > 210) return;
  // Legacy widget adapters use 128 for micro captions and 144/160 for
  // provenance. These are role selectors, not the old 22px face's CSS size.
  const int pixels = scale <= 128 ? 10 : scale <= 160 ? 11 : id == SMALL_FONT_ID ? 12 : bold ? 15 : 14;
  if (pixels > 14) return;
  const auto face = sansFace(pixels, false, bold);
  id = face.id;
  scale = 256; // Never resample micro text; C3 clamps to its native caption.
}
bool clockDigits(const char* text) {
  if (!text || !*text) return false;
  for (const auto* p = text; *p; ++p) if ((*p < '0' || *p > '9') && *p != ':') return false;
  return true;
}
Frame surfaceFrame(const GfxRenderer& r, bool touch, bool textDevice) {
  auto f = frame(r, touch, textDevice);
  f.area.y += f.unit(24);
  f.area.height -= f.unit(24);
  f.footerPixels = 37;
  f.surface = true;
  return f;
}
Flow flow(const GfxRenderer& r, const Frame& f, const char* heading, const char* body, unsigned rows, int rowPixels) {
  Flow result{};
  const auto c = f.content();
  result.titleY = c.y + f.unit(28); // 15.6px caption + 12px title margin.
  result.bodyY = result.titleY + paragraphHeight(r, f, c.width, heading, Type::Title) + f.unit(16);
  result.rowsY = result.bodyY + (body && *body ? paragraphHeight(r, f, c.width, body) + f.unit(22) : 0);
  result.actionsY = result.rowsY + rows * f.unit(rowPixels) + (rows ? f.unit(22) : 0);
  return result;
}
Rect dialogBounds(const GfxRenderer& r, const Frame& f, const char* label) {
  const int width = f.area.width - f.unit(32);
  const int h = paragraphHeight(r, f, width - f.unit(68), label, Type::Dialog) + f.unit(112);
  return Rect{f.area.x + f.unit(16), (f.header().y + f.header().height + f.footer().y - h + 1) / 2, width, h};
}
Rect dialogTitle(const Frame& f, Rect b) { return Rect{b.x + f.unit(18), b.y + f.unit(18), b.width - f.unit(68), b.height - f.unit(112)}; }
Rect dialogAction(const Frame& f, Rect b) { return Rect{b.x + f.unit(18), b.y + b.height - f.unit(68), b.width - f.unit(36), f.unit(50)}; }
void coverPlaceholder(const GfxRenderer& r, Rect b, Rect halo, bool gray) {
  const auto mode = r.getRenderMode();
  if (mode != GfxRenderer::BW) {
    const auto pixel = grayPlanePixel(2, mode == GfxRenderer::GRAYSCALE_MSB, r.grayPlanesAreAbsolute());
    if (pixel.write) r.fillRect(b.x + 1, b.y + 1, b.width - 2, b.height - 2, pixel.black);
    return;
  }
  r.fillRect(b.x + 1, b.y + 1, b.width - 2, b.height - 2, gray);
  if (gray) return; // Black base is lightened by the native grayscale overlay.
  // Single-pixel, staggered 1/16 coverage approximates #eee on monochrome panels.
  for (int y = b.y + 1; y < b.y + b.height - 1; ++y)
    for (int x = b.x + 1; x < b.x + b.width - 1; ++x)
      if ((y & 1) == 0 && ((x + ((y & 6) >> 1) * 3) & 7) == 0) r.drawPixel(x, y);
  // Keep background dots out of the number's ink and its immediate surround.
  r.fillRect(halo.x, halo.y, halo.width, halo.height, false);
}
namespace {
int roleFont(Type type, const Frame& f) {
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
  if (f.surface && (type == Type::Caption || type == Type::Section)) return BOOKSYNC_SURFACE_CAPTION_FONT_ID;
  if (f.surface && (type == Type::Body || type == Type::Brand)) return BOOKSYNC_SURFACE_FONT_ID;
#endif
  return font(type, f.textDevice);
}
}  // namespace
void text(const GfxRenderer& r, const Frame& f, Rect box, const char* label, Type type, bool centered, bool black) {
  if (!label || box.width <= 0 || box.height <= 0) return;
  const int id = roleFont(type, f);
  const auto style = weight(type);
  const int8_t spacing = type == Type::Section ? 69 : type == Type::Dialog ? -26 : type == Type::WidgetEyebrow ? 35 : type == Type::Clock ? -87 : 0;
  char visible[128];
  unsigned n = prefix(r, id, label, visible, box.width, style, spacing);
  if (label[n]) {
    while (true) {
      std::memcpy(visible + n, "…", 4);
      if (textWidth(r, id, visible, style, spacing) <= box.width) break;
      if (!n) {
        visible[0] = 0;
        break;
      }
      do {
        --n;
      } while (n && (static_cast<unsigned char>(visible[n]) & 0xc0) == 0x80);
      visible[n] = 0;
    }
  }
  const auto ink = r.getTextVerticalBounds(id, visible, style, BidiUtils::BidiBaseDir::AUTO, spacing);
  const int x =
      box.x +
      (centered ? (box.width - textWidth(r, id, visible, style, spacing)) / 2 : 0);
  const auto found = r.getFontMap().find(id);
  if (found == r.getFontMap().end()) {
    LOG_ERR("BSUI", "Missing typography face %d", id);
    return;
  }
  const auto data = found->second.getData(style);
  // CSS aligns a shared face baseline, not each string's individual ink centre.
  int y = box.y + (box.height - (data->ascender - data->descender)) / 2;
  if (y + ink.top < box.y) y = box.y - ink.top;
  if (y + ink.bottom > box.y + box.height) y = box.y + box.height - ink.bottom;
  draw(r, box, id, x, y, visible, style, black, spacing);
}
static int layoutParagraph(const GfxRenderer& r, const Frame& f, Rect box, const char* label, Type type, bool paint) {
  const int id = roleFont(type, f), line = f.unit(lineHeight(type, f.textDevice));
  int y = box.y;
  while (*label && y + line <= box.y + box.height) {
    char visible[128];
    unsigned n = prefix(r, id, label, visible, box.width, weight(type), type == Type::Section ? 69 : type == Type::Dialog ? -26 : type == Type::WidgetEyebrow ? 35 : 0);
    if (!n) break;
    if (label[n]) {
      unsigned word = n;
      while (word && label[word] != ' ') --word;
      if (word) n = word;
    }
    visible[n] = 0;
    if (paint) text(r, f, Rect{box.x, y, box.width, line}, visible, type);
    y += line;
    label += n;
    while (*label == ' ') ++label;
  }
  return y;
}
int paragraph(const GfxRenderer& r, const Frame& f, Rect box, const char* label, Type type) {
  return layoutParagraph(r, f, box, label, type, true);
}
int paragraphHeight(const GfxRenderer& r, const Frame& f, int width, const char* label, Type type) {
  return layoutParagraph(r, f, Rect{0, 0, width, 4096}, label, type, false);
}

void backCapsule(const GfxRenderer& r, const Frame& f) {
  const auto b = f.back();
  r.drawRoundedRect(b.x, b.y, b.width, b.height, 2, b.height / 2, true);
  char label[64];
  std::snprintf(label, sizeof(label), tr(STR_BOOKSYNC_BACK_FORMAT), tr(STR_BACK));
  text(r, f, b, label, Type::Back, true);
}
void headerAction(const GfxRenderer& r, const Frame& f, const char* label, bool search, bool focused) {
  const auto i = f.icon();
  r.drawRoundedRect(i.x, i.y, i.width, i.height, focused ? 2 : 1, i.width / 2, true);
  if (search) {
    const int diameter = f.unit(16), x = i.x + f.unit(10), y = i.y + f.unit(10);
    r.drawRoundedRect(x, y, diameter, diameter, 1, diameter / 2, true);
    r.drawLine(x + diameter - 1, y + diameter - 1, x + diameter + f.unit(7), y + diameter + f.unit(7));
  } else
    text(r, f, i, label, Type::Label, true);
}
void backLink(const GfxRenderer& r, const Frame& f) {
  char label[128];
  std::snprintf(label, sizeof(label), tr(STR_BOOKSYNC_BACK_FORMAT), tr(STR_BACK));
  text(r, f, f.backLink(), label, Type::Caption);
}
void header(const GfxRenderer& r, const Frame& f, const char* subtitle, const char* iconLabel, bool pageTitle,
            const char* backOverride, bool backEnabled, bool disabledBadge) {
#ifdef SIMULATOR
  if (const char* path = std::getenv("BOOKSYNC_KIT_GEOMETRY")) {
    if (FILE* log = std::fopen(path, "a")) {
      std::fprintf(log, "frame %d %d %d %d\n", f.area.x, f.area.y, f.area.width, f.area.height);
      std::fclose(log);
    }
  }
#endif
  const auto h = f.header();
  const int right = iconLabel ? f.icon().x - f.unit(10) : h.x + h.width - f.unit(12);
  if (pageTitle) {
    backLink(r, f);
    const int x = h.x + f.unit(74);
    text(r, f, Rect{x, h.y + f.unit(3), right - x, f.unit(50)}, subtitle, Type::SurfaceTitle);
  } else {
    auto b = f.back();
    if (backOverride)
      b.width = std::max(b.width, r.getTextWidth(font(backEnabled ? Type::Back : Type::Caption), backOverride) + f.unit(32));
    if (disabledBadge && !backEnabled) b.width = std::min(b.width, h.width / 2);
    if (backEnabled || disabledBadge) r.drawRoundedRect(b.x, b.y, b.width, b.height, 2, b.height / 2, true);
    char backLabel[128];
    std::snprintf(backLabel, sizeof(backLabel), tr(STR_BOOKSYNC_BACK_FORMAT), tr(STR_BACK));
    text(r, f, b, backOverride ? backOverride : backLabel, backEnabled ? Type::Back : Type::Caption, true);
    const int x = b.x + b.width + f.unit(14);
    text(r, f, Rect{x, h.y + f.unit(8), right - x, f.unit(24)}, tr(STR_BOOKSYNC_NAME), Type::Brand);
    text(r, f, Rect{x, h.y + f.unit(32), right - x, f.unit(16)}, subtitle, Type::Caption);
  }
  if (iconLabel) {
    const auto i = f.icon();
    r.drawRoundedRect(i.x, i.y, i.width, i.height, 1, i.width / 2, true);
    text(r, f, i, iconLabel, Type::Label, true);
  }
  r.drawLine(h.x, h.y + h.height, h.x + h.width - 1, h.y + h.height);
}
void footer(const GfxRenderer& r, const Frame& f, const char*, const char* leading, const char* trailing) {
  const auto b = f.footer();
  r.drawLine(b.x, b.y, b.x + b.width - 1, b.y);
  const int pad = f.unit(18), available = (b.width - 3 * pad) / 2;
  const Rect left{b.x + pad, b.y + f.unit(8), available, b.height - f.unit(16)};
  const char* hint = leading ? leading : tr(STR_BOOKSYNC_FOOTER_HINT);
  const char* brand = trailing ? trailing : tr(STR_BOOKSYNC_FOOTER_BRAND);
  const int width = std::min(available, textWidth(r, roleFont(Type::Caption, f), brand, weight(Type::Caption), 0));
  text(r, f, Rect{left.x, left.y, b.width - 3 * pad - width, left.height}, hint, Type::Caption);
  text(r, f, Rect{b.x + b.width - pad - width, left.y, width, left.height}, brand, Type::Caption);
}
void outline(const GfxRenderer& r, const Frame& f, Rect b, bool focused, bool rounded) {
  TouchActionButtons::Layout layout;
  layout.container = b;
  layout.buttons[0] = b;
  layout.count = 1;
  const char* labels[] = {""};
  TouchActionButtons::draw(r, layout, labels, -1, focused ? 0 : -1, font(Type::Label),
                           rounded ? TouchActionButtons::Appearance::Rounded : TouchActionButtons::Appearance::Text,
                           f.touch);
}
void pill(const GfxRenderer& r, const Frame& f, Rect b, const char* label, bool focused) {
  outline(r, f, b, focused);
  text(r, f, b, label, Type::Value, true);
}
void section(const GfxRenderer& r, const Frame& f, Rect box, const char* label) {
  text(r, f, box, label, Type::Section);
}
void row(const GfxRenderer& r, const Frame& f, Rect b, const char* label, const char* value, bool focused, bool chevron,
         bool selected) {
  r.drawLine(b.x, b.y + b.height - 1, b.x + b.width - 1, b.y + b.height - 1);
  if ((focused && !f.touch) || selected)
    r.drawRoundedRect(b.x, b.y, b.width, b.height, focused && !f.touch ? (f.surface ? 2 : BookSyncStyle::rowFocusWidth(f.textDevice)) : 1, f.textDevice ? 0 : f.unit(9), true);
  const int pad = f.unit(10), reserved = chevron ? f.unit(22) : 0;
  const int valueWidth = value && *value ? std::min(b.width / 2, r.getTextWidth(font(Type::Value), value)) : 0;
  text(r, f, Rect{b.x + pad, b.y + 2, b.width - 2 * pad - reserved - valueWidth - (valueWidth ? pad : 0), b.height - 4},
       label, Type::Label);
  if (valueWidth)
    text(r, f, Rect{b.x + b.width - pad - reserved - valueWidth, b.y + 2, valueWidth, b.height - 4}, value,
         Type::Value);
  if (chevron) text(r, f, Rect{b.x + b.width - reserved, b.y + 2, reserved, b.height - 4}, "›", Type::Label);
}
void choicePill(const GfxRenderer& r, const Frame& f, Rect b, const char* label, const char* value, bool focused) {
  TouchActionButtons::Layout layout;
  layout.container = b;
  layout.count = 1;
  layout.buttons[0] = b;
  const char* empty[] = {""};
  TouchActionButtons::draw(
      r, layout, empty, -1, focused ? 0 : -1, font(Type::Label),
      f.textDevice ? TouchActionButtons::Appearance::Text : TouchActionButtons::Appearance::Rounded, f.touch);
  const int pad = f.unit(12), valueWidth = std::min(b.width * 55 / 100, r.getTextWidth(font(Type::Caption), value));
  char title[128];
  std::snprintf(title, sizeof(title), "%s%s", f.textDevice && focused ? "› " : "", label);
  text(r, f, Rect{b.x + pad, b.y + 2, b.width - valueWidth - 3 * pad, b.height - 4}, title, Type::Label);
  text(r, f, Rect{b.x + b.width - pad - valueWidth, b.y + 2, valueWidth, b.height - 4}, value, Type::Caption);
}
void actionPills(const GfxRenderer& r, const Frame& f, const TouchActionButtons::Layout& layout,
                 const char* const* labels, int primary, int focused) {
  // The retained helper owns shapes/focus and shared hit-test geometry; the
  // kit owns bounded typography, including long translated action labels.
  const char* empty[] = {"", "", "", ""};
  TouchActionButtons::draw(
      r, layout, empty, primary, focused, font(Type::Label),
      f.textDevice ? TouchActionButtons::Appearance::Text : TouchActionButtons::Appearance::Rounded, f.touch,
      f.surface ? BookSyncStyle::ActionKind::Surface : BookSyncStyle::ActionKind::Screen);
  for (uint8_t i = 0; i < layout.count; ++i) {
    const auto b = layout.buttons[i];
    char label[128];
    const bool arrow = !f.touch && (f.textDevice || f.surface) && i == focused;
    std::snprintf(label, sizeof(label), "%s%s", arrow ? "› " : "", labels[i]);
    const auto type = f.surface ? Type::SurfaceButton : Type::Button;
    text(r, f, Rect{b.x + f.unit(12), b.y + 2, b.width - f.unit(24), b.height - 4}, label, type, !f.textDevice,
         !(f.touch && i == primary));
  }
}
void drawActions(const GfxRenderer& renderer, const Frame& frame, const TouchActionButtons::Layout& layout,
                 const char* const* labels, int primary, int focused) {
  actionPills(renderer, frame, layout, labels, primary, focused);
}
}  // namespace BookSyncPresentation

// Keep every kit component in real-image size measurements before its screens
// are migrated. Never invoked by production navigation.
extern "C" void booksync_presentation_link(const GfxRenderer& renderer) {
  namespace kit = BookSyncPresentation;
  const auto f = kit::frame(renderer, false, false);
  const auto c = f.content();
  kit::header(renderer, f, tr(STR_ACCOUNT_YOUR_SERVER), "+");
  kit::footer(renderer, f, tr(STR_ACCOUNT_YOUR_SERVER));
  kit::row(renderer, f, f.row(c.y), tr(STR_ACCOUNT_ACCOUNT), tr(STR_ACCOUNT_AVAILABLE), true, true);
  kit::section(renderer, f, f.row(c.y), tr(STR_UPGRADE_CARRIED));
  kit::paragraph(renderer, f, c, tr(STR_ACCOUNT_OUT_BODY), kit::Type::Title);
  const char* labels[] = {tr(STR_ACCOUNT_SIGN_IN), tr(STR_CANCEL)};
  kit::drawActions(renderer, f, f.actions(c.y, 2), labels, 0, 0);
  kit::drawActions(renderer, f, f.actions(c.y, 2, false), labels, 0, 0);
}

namespace BookSyncPresentation {
int accountText(const GfxRenderer& r, const Frame& f, Rect box, const char* label, int pixels, int line, bool bold,
                bool serif, int align, bool paint) {
  if (!label || !*label || box.width <= 0) return 0;
  auto face = sansFace(pixels, pixels >= 15, bold);
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
  if (pixels == 14 && !bold) face = {BOOKSYNC_ACCOUNT_VALUE_FONT_ID, 14};
#else
  if (pixels == 13 && !bold) face = {BOOKSYNC_ACCOUNT_META_FONT_ID, 13};
#endif
  if (pixels <= 14) pixels = face.sourcePixels;  // Keep tiny hinted roles native, including C3's 12px fallback.
  if (serif)
    face = {font(Type::Title, f.textDevice), f.textDevice ? 25 : 28};
  else if (bold && pixels == 17)
    face = {font(Type::Label), 17};
  else if (bold && pixels == 15)
    face = {font(Type::Button), 16};
  else if (bold && pixels >= 20)
    face = {UI_12_FONT_ID, 25};
  const int scale = (256 * pixels + face.sourcePixels / 2) / face.sourcePixels;
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const auto* cursor = reinterpret_cast<const unsigned char*>(label);
  int y = box.y;
  while (*cursor) {
    char part[128];
    unsigned length = 0, lastSpace = 0;
    const auto* start = cursor;
    int width = 0, spaceWidth = 0;
    while (*cursor && *cursor != '\n' && length + 5 < sizeof(part)) {
      const auto* before = cursor;
      const auto cp = utf8NextCodepoint(&cursor);
      int32_t advance = 0;
      int top = 0;
      r.getCodepointMetrics(face.id, cp, style, advance, top);
      const int next = (advance * scale / 256 + 8) / 16;
      if (width + next > box.width && length) {
        cursor = before;
        break;
      }
      if (cp == ' ') {
        lastSpace = length;
        spaceWidth = width;
      }
      while (before != cursor) part[length++] = char(*before++);
      width += next;
    }
    if (*cursor && *cursor != '\n' && lastSpace) {
      cursor = start + lastSpace + 1;
      length = lastSpace;
      width = spaceWidth;
    }
    part[length] = 0;
    const int x = align == 1 ? box.x + (box.width - width) / 2 : align == 2 ? box.x + box.width - width : box.x;
    const int baseline = y + (line + pixels) / 2 - pixels / 6 - (!bold && !serif ? 1 : 0);
    if (paint && y + line <= box.y + box.height) {
      const auto* glyph = reinterpret_cast<const unsigned char*>(part);
      int pen = x;
      while (*glyph) pen += r.drawScaledCodepoint(face.id, utf8NextCodepoint(&glyph), style, pen, baseline, scale);
    }
    y += line;
    if (*cursor == '\n') ++cursor;
    while (*cursor == ' ') ++cursor;
  }
  return y - box.y;
}
void accountAction(const GfxRenderer& r, const Frame& f, Rect box, const char* label, bool focused) {
  const int radius = f.textDevice ? 0 : f.unit(25);
  r.drawRoundedRect(box.x, box.y, box.width, box.height, 2, radius, true);
  if (focused && !f.touch)
    r.drawRoundedRect(box.x - 5, box.y - 5, box.width + 10, box.height + 10, 3, radius ? radius + 5 : 0, true);
  char caption[128];
  if (focused && !f.touch) {
    std::snprintf(caption, sizeof(caption), tr(STR_LOGINS_FOCUSED_FORMAT), label);
    label = caption;
  }
  accountText(r, f, Rect{box.x + 10, box.y + 14, box.width - 20, box.height - 24}, label, 15, 20, true, false,
              f.textDevice ? 0 : 1);
}
}  // namespace BookSyncPresentation
