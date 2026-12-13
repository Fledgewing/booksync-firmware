// SPDX-License-Identifier: GPL-3.0-or-later
#include "BookSyncPresentation.h"

#include <BitmapHelpers.h>
#include <I18n.h>
#include <Logging.h>
#include <Utf8.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#ifdef SIMULATOR
#include <cstdlib>
#endif
#include "AppCapabilities.h"
#include "UITheme.h"
#include "booksync/interface/DeviceMetrics.h"
#include "fontIds.h"
#include "icons/booksyncIcons.h"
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
            int8_t spacing = 0, bool reinforce = false) {
#ifdef SIMULATOR
  const auto bounds = r.getTextVerticalBounds(id, label, style, BidiUtils::BidiBaseDir::AUTO, spacing);
  const Rect ink{x, y + bounds.top, textWidth(r, id, label, style, spacing) + int(reinforce),
                 bounds.bottom - bounds.top};
  if (geometrySink)
    geometrySink(ink, label,
                 ink.x >= box.x && ink.y >= box.y && ink.x + ink.width <= box.x + box.width &&
                     ink.y + ink.height <= box.y + box.height);
  if (geometrySink && std::getenv("BOOKSYNC_DETAIL_WORDS")) {
    char prefix[128], word[132];  // Native simulator audit only, not device stack storage.
    for (unsigned start = 0; label[start];) {
      while (label[start] == ' ') ++start;
      if (!label[start]) break;
      unsigned end = start;
      while (label[end] && label[end] != ' ') ++end;
      if (end >= sizeof(prefix)) break;
      std::memcpy(prefix, label, start);
      prefix[start] = 0;
      const int left = textWidth(r, id, prefix, style, spacing);
      std::snprintf(word, sizeof(word), "@w:%.*s", int(end - start), label + start);
      const auto b = r.getTextVerticalBounds(id, word + 3, style);
      geometrySink(
          Rect{x + left, y + b.top, textWidth(r, id, word + 3, style, spacing) + int(reinforce), b.bottom - b.top},
          word, true);
      start = end;
    }
  }
  if (const char* path = std::getenv("BOOKSYNC_KIT_GEOMETRY")) {
    if (FILE* f = std::fopen(path, "a")) {
      const auto ink = r.getTextVerticalBounds(id, label, style, BidiUtils::BidiBaseDir::AUTO, spacing);
      std::fprintf(f, "text %d %d %d %d %d %d %d %d\n", box.x, box.y, box.width, box.height, x, y + ink.top,
                   textWidth(r, id, label, style, spacing) + int(reinforce), ink.bottom - ink.top);
      std::fclose(f);
    }
  }
#endif
}
void draw(const GfxRenderer& r, Rect box, int id, int x, int y, const char* label, EpdFontFamily::Style style,
          bool black, int8_t spacing = 0, bool reinforce = false) {
  record(r, box, id, x, y, label, style, spacing, reinforce);
  r.beginTextClip(box.x, box.y, box.width, box.height);
  r.drawTextCss(id, x, y, label, spacing, black, style);
  if (reinforce) r.drawTextCss(id, x + 1, y, label, spacing, black, style);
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
void auditText(Rect bounds, const char* label) {
  if (geometrySink && label && *label) geometrySink(bounds, label, true);
}
#endif
EpdFontFamily::Style weight(Type type) {
  return type == Type::Body || type == Type::Value || type == Type::Caption || type == Type::CoverCaption ||
                 type == Type::Serif
             ? EpdFontFamily::REGULAR
             : EpdFontFamily::BOLD;
}
Rect Frame::header() const { return Rect{area.x, area.y, area.width, unit(kHeaderPixels)}; }
Rect Frame::back() const {
  return Rect{area.x + unit(12), std::max(area.y + unit(5), int(safeTop)), unit(92),
              booksync::DeviceMetrics::target(textDevice)};
}
Rect Frame::backLink() const {
  return Rect{area.x + unit(12), area.y + unit(3), unit(kBackLinkPixels), booksync::DeviceMetrics::target(textDevice)};
}
Rect Frame::icon() const {
  const int size = booksync::DeviceMetrics::target(textDevice);
  return Rect{area.x + area.width - unit(12) - size, area.y + unit(4), size, size};
}

Rect Frame::footer() const {
  if (touch && !navigationFooter) return Rect{area.x, safeBottom, area.width, 0};
  return Rect{area.x, area.y + area.height - unit(footerPixels), area.width, unit(footerPixels)};
}
Rect Frame::content() const {
  const int left = std::max(area.x + unit(kMarginPixels), int(safeLeft));
  const int right = std::min(area.x + area.width - unit(kMarginPixels), int(safeRight));
  const int top = std::max(header().y + header().height + unit(kContentGap), int(safeTop));
  return Rect{left, top, right - left, footer().y - top - unit(textDevice ? 22 : 26)};
}
Rect Frame::row(int y, int height) const {
  return Rect{content().x, y, content().width, std::max(unit(height), booksync::DeviceMetrics::target(textDevice))};
}
TouchActionButtons::Layout Frame::actions(int y, uint8_t count, bool stacked) const {
  const auto c = content();
  const int h = booksync::DeviceMetrics::target(textDevice), gap = unit(kActionGap);
  const Rect bounds{c.x, y, c.width, stacked ? h * count + gap * (count ? count - 1 : 0) : h};
  return stacked ? TouchActionButtons::vertical(bounds, count, h, gap)
                 : TouchActionButtons::horizontal(bounds, count, gap);
}
Frame frame(const GfxRenderer& r, bool touch, bool textDevice) {
  const auto safe = UITheme::getInstance().getScreenSafeArea(r, false, false);
  return {Rect{0, 0, r.getScreenWidth(), r.getScreenHeight()},
          touch,
          textDevice,
          int16_t(safe.y),
          int16_t(safe.x + safe.width),
          int16_t(safe.y + safe.height),
          int16_t(safe.x)};
}
int font(Type type, bool textDevice) {
  if (type == Type::WidgetLabel || type == Type::WidgetTitle || type == Type::WidgetAction ||
      type == Type::WidgetEyebrow || type == Type::WidgetCount || type == Type::Clock || type == Type::Serif ||
      type == Type::CoverCaption)
    return widgetFont(type);
  if (type == Type::Display) return BOOKSYNC_TITLE_FONT_ID;
  if (type == Type::Title || type == Type::Dialog || type == Type::SurfaceTitle) return UI_12_FONT_ID;
  return UI_10_FONT_ID;
}

int widgetFont(Type type) {
  switch (type) {
    case Type::Body:
      return BOOKSYNC_BODY_FONT_ID;
    case Type::Value:
      return BOOKSYNC_VALUE_FONT_ID;
    case Type::Caption:
      return BOOKSYNC_CAPTION_FONT_ID;
    case Type::Button:
      return BOOKSYNC_LABEL_FONT_ID;
    case Type::Back:
      return BOOKSYNC_BACK_FONT_ID;
    case Type::CoverCaption:
      return BOOKSYNC_COVER_CAPTION_FONT_ID;
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
    case Type::WidgetLabel:
      return BOOKSYNC_WIDGET_LABEL_FONT_ID;
    case Type::WidgetTitle:
      return BOOKSYNC_WIDGET_TITLE_FONT_ID;
    case Type::WidgetEyebrow:
      return BOOKSYNC_WIDGET_EYEBROW_FONT_ID;
    case Type::WidgetAction:
      return BOOKSYNC_WIDGET_ACTION_FONT_ID;
    case Type::WidgetCount:
      return BOOKSYNC_WIDGET_COUNT_FONT_ID;
    case Type::Clock:
      return BOOKSYNC_CLOCK_FONT_ID;
    case Type::Serif:
      return BOOKSYNC_SERIF_FONT_ID;
#else
    case Type::WidgetLabel:
      return BOOKSYNC_LABEL_FONT_ID;
    case Type::WidgetTitle:
      return BOOKSYNC_BODY_FONT_ID;
    case Type::WidgetEyebrow:
    case Type::WidgetAction:
    case Type::WidgetCount:
      return BOOKSYNC_CAPTION_FONT_ID;
    case Type::Clock:
    case Type::Serif:
      return UI_12_FONT_ID;
#endif
    default:
      return font(type);
  }
}

int lineHeight(Type type, bool textDevice) {
  if (type == Type::WidgetLabel) return 19;
  if (type == Type::WidgetTitle) return 24;
  if (type == Type::WidgetAction) return 18;
  if (type == Type::WidgetEyebrow) return 14;
  if (type == Type::WidgetCount) return 13;
  if (type == Type::Clock) return 37;
  if (type == Type::Serif) return 26;
  if (type == Type::CoverCaption) return 16;
  if (type == Type::Display) return 43;
  return type == Type::Title || type == Type::Dialog || type == Type::SurfaceTitle ? 30 : 25;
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
  // Home widget captions stay pinned to the approved widget CSS sizes.
  const int pixels = scale <= 128 ? 10 : scale <= 160 ? 11 : id == SMALL_FONT_ID ? 12 : bold ? 15 : 14;
  if (pixels > 14) return;
  const auto face = sansFace(pixels, false, bold);
  id = face.id;
  scale = 256;  // Never resample micro text; C3 clamps to its native caption.
}
bool clockDigits(const char* text) {
  if (!text || !*text) return false;
  for (const auto* p = text; *p; ++p)
    if ((*p < '0' || *p > '9') && *p != ':') return false;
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
Frame screenFrame(const GfxRenderer& r, bool touch, bool textDevice) {
  auto f = frame(r, touch, textDevice);
  f.area.y += f.unit(kScreenTopGap);
  f.area.height -= f.unit(kScreenTopGap);
  return f;
}
Flow flow(const GfxRenderer& r, const Frame& f, const char* heading, const char* body, unsigned rows, int rowPixels) {
  Flow result{};
  const auto c = f.content();
  result.titleY = c.y;  // The page title leads the content directly under the header rule.
  result.bodyY = result.titleY + paragraphHeight(r, f, c.width, heading, Type::Title) + f.unit(16);
  result.rowsY = result.bodyY + (body && *body ? paragraphHeight(r, f, c.width, body) + f.unit(22) : 0);
  result.actionsY = result.rowsY + rows * std::max(f.unit(rowPixels), booksync::DeviceMetrics::target(f.textDevice)) +
                    (rows ? f.unit(22) : 0);
  return result;
}
Rect dialogBounds(const GfxRenderer& r, const Frame& f, const char* label) {
  const int width = f.area.width - f.unit(32);
  const int h = paragraphHeight(r, f, width - f.unit(68), label, Type::Dialog) + f.unit(112);
  return Rect{f.area.x + f.unit(16), (f.header().y + f.header().height + f.footer().y - h + 1) / 2, width, h};
}
Rect dialogTitle(const Frame& f, Rect b) {
  return Rect{b.x + f.unit(18), b.y + f.unit(18), b.width - f.unit(68), b.height - f.unit(112)};
}
Rect dialogAction(const Frame& f, Rect b) {
  return Rect{b.x + f.unit(18), b.y + b.height - f.unit(68), b.width - f.unit(36), f.unit(50)};
}
void dimBackdrop(const GfxRenderer& r, Rect area) {
  if (r.supportsTextGrayscale()) return;  // Keep the original ink as the gray base mask.
  for (int y = area.y; y < area.y + area.height; ++y)
    for (int x = area.x; x < area.x + area.width; ++x)
      if ((x & 3) || (y & 3)) r.drawPixel(x, y, false);
}
bool containsRoundedPixel(Rect b, int radius, int x, int y) {
  if (x < b.x || x >= b.x + b.width || y < b.y || y >= b.y + b.height) return false;
  const int r = std::clamp(radius, 0, std::min(b.width, b.height) / 2);
  const int dx = std::max({b.x + r - x, 0, x - (b.x + b.width - r - 1)});
  const int dy = std::max({b.y + r - y, 0, y - (b.y + b.height - r - 1)});
  return dx * dx + dy * dy <= r * r;
}
void encodePlane(const GfxRenderer& r, Rect backdrop, Rect foreground, bool msb, Rect shadow, int foregroundRadius,
                 int shadowRadius) {
  for (int y = 0; y < r.getScreenHeight(); ++y)
    for (int x = 0; x < r.getScreenWidth(); ++x) {
      const bool dim = x >= backdrop.x && x < backdrop.x + backdrop.width && y >= backdrop.y &&
                       y < backdrop.y + backdrop.height && !containsRoundedPixel(foreground, foregroundRadius, x, y) &&
                       !containsRoundedPixel(shadow, shadowRadius, x, y);
      const auto pixel = grayPlanePixel(r.isPixelBlack(x, y) ? (dim ? 2 : 0) : 3, msb, r.grayPlanesAreAbsolute());
      r.drawPixel(x, y, pixel.write ? pixel.black : true);
    }
}
void coverPlaceholder(const GfxRenderer& r, Rect b, Rect halo, bool gray) {
  const auto mode = r.getRenderMode();
  if (mode != GfxRenderer::BW) {
    const auto pixel = grayPlanePixel(2, mode == GfxRenderer::GRAYSCALE_MSB, r.grayPlanesAreAbsolute());
    if (pixel.write) r.fillRect(b.x + 1, b.y + 1, b.width - 2, b.height - 2, pixel.black);
    return;
  }
  r.fillRect(b.x + 1, b.y + 1, b.width - 2, b.height - 2, gray);
  if (gray) return;  // Black base is lightened by the native grayscale overlay.
  // Single-pixel, staggered 1/16 coverage approximates #eee on monochrome panels.
  for (int y = b.y + 1; y < b.y + b.height - 1; ++y)
    for (int x = b.x + 1; x < b.x + b.width - 1; ++x)
      if ((y & 1) == 0 && ((x + ((y & 6) >> 1) * 3) & 7) == 0) r.drawPixel(x, y);
  // Keep background dots out of the number's ink and its immediate surround.
  r.fillRect(halo.x, halo.y, halo.width, halo.height, false);
}
namespace {
int roleFont(Type type, const Frame& f) {
  // Surface captions and Back share the native UI face with every other
  // screen; only cover captions keep their compact face under thumbnails.
  if (f.surface && type == Type::CoverCaption) return widgetFont(type);
  return font(type, f.textDevice);
}

}  // namespace
void text(const GfxRenderer& r, const Frame& f, Rect box, const char* label, Type type, bool centered, bool black,
          bool reinforce) {
  if (!label || box.width <= 0 || box.height <= 0) return;
  reinforce = false;  // Native bold outlines already carry the intended weight.
  int id = roleFont(type, f);
  const auto style = weight(type);
  // Focus chevrons consume space on button-only readers. Retain the full
  // existing action wording using its compact face before adding ellipsis.
  if (f.surface && type == Type::SurfaceButton && r.getTextWidth(id, label, style) > box.width)
    id = BOOKSYNC_SURFACE_BUTTON_FONT_ID;
  const int8_t spacing = type == Type::Clock ? -87 : type == Type::WidgetEyebrow ? 35 : 0;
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
  const int x = box.x + (centered ? (box.width - textWidth(r, id, visible, style, spacing)) / 2 : 0);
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
  // Filled and outlined actions share the same ink weight on every profile.
  // Compact pills opt in below without thickening unrelated values/captions.
  reinforce = reinforce || type == Type::Button || type == Type::SurfaceButton;
  draw(r, box, id, x, y, visible, style, black, spacing, reinforce);
}
// A page title that fits on one line is drawn at display size so it reads at
// arm's length; longer or non-ASCII titles keep the wrapping title face.
static bool displayTitle(const GfxRenderer& r, const char* label, int width) {
  for (const char* p = label; *p; ++p)
    if (static_cast<unsigned char>(*p) >= 0x80) return false;
  return textWidth(r, font(Type::Display), label, weight(Type::Display), 0) <= width;
}
static int layoutParagraph(const GfxRenderer& r, const Frame& f, Rect box, const char* label, Type type, bool paint) {
  if (type == Type::Title && label && displayTitle(r, label, box.width)) type = Type::Display;
  const int id = roleFont(type, f), line = f.unit(lineHeight(type, f.textDevice));
  int y = box.y;
  while (*label && y + line <= box.y + box.height) {
    char visible[128];
    unsigned n = prefix(r, id, label, visible, box.width, weight(type),
                        type == Type::Section         ? 69
                        : type == Type::Dialog        ? -26
                        : type == Type::WidgetEyebrow ? 35
                                                      : 0);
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

void keyboardKey(const GfxRenderer& r, const Frame& f, Rect key, const char* label, bool focused, KeySymbol symbol) {
  r.drawRoundedRect(key.x, key.y, key.width, key.height, focused ? 2 : 1, f.unit(5), true);
  if (symbol == KeySymbol::None) {
    text(r, f, key, label, Type::Caption, true, true, true);
    return;
  }
  const int x = key.x + key.width / 2, y = key.y + key.height / 2;
  if (symbol == KeySymbol::Accept) {
    r.drawLine(x - f.unit(7), y, x - f.unit(2), y + f.unit(5));
    r.drawLine(x - f.unit(2), y + f.unit(5), x + f.unit(8), y - f.unit(6));
  } else {
    r.drawLine(x - f.unit(9), y, x - f.unit(3), y - f.unit(6));
    r.drawLine(x - f.unit(3), y - f.unit(6), x + f.unit(9), y - f.unit(6));
    r.drawLine(x + f.unit(9), y - f.unit(6), x + f.unit(9), y + f.unit(6));
    r.drawLine(x + f.unit(9), y + f.unit(6), x - f.unit(3), y + f.unit(6));
    r.drawLine(x - f.unit(3), y + f.unit(6), x - f.unit(9), y);
    r.drawLine(x, y - f.unit(3), x + f.unit(6), y + f.unit(3));
    r.drawLine(x, y + f.unit(3), x + f.unit(6), y - f.unit(3));
  }
}
void detailText(const GfxRenderer& r, const Frame& f, Rect box, const char* label, int pixels, bool centered) {
  const bool serif = pixels != 16;
  const int id = font(serif ? Type::Title : Type::Body, false);
  const auto style = serif ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const int scale = f.unit(pixels) * 256 / (serif ? 28 : 18);
  const int line = f.unit((pixels * 6 + 4) / 5);
  const auto* cursor = reinterpret_cast<const unsigned char*>(label);
  int y = box.y;
  r.beginTextClip(box.x, box.y, box.width, box.height);
  while (*cursor && y + line <= box.y + box.height) {
    char part[128];
    unsigned length = 0, lastSpace = 0;
    const auto* start = cursor;
    int width = 0, spaceWidth = 0;
    while (*cursor && length + 5 < sizeof(part)) {
      const auto* before = cursor;
      const auto cp = utf8NextCodepoint(&cursor);
      int32_t advance = 0;
      int top = 0;
      r.getCodepointMetrics(id, cp, style, advance, top);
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
    if (*cursor && lastSpace) {
      cursor = start + lastSpace + 1;
      length = lastSpace;
      width = spaceWidth;
    }
    part[length] = 0;
    const int baseline = y + (line * 10 + f.unit(pixels) * 7 + 10) / 20;
    int x = box.x + (centered ? (box.width - width) / 2 : 0);
#ifdef SIMULATOR
    // Scaled book-line glyphs publish their line rectangle; the parity audit
    // measures actual ink inside it from the unmodified native capture.
    if (geometrySink) geometrySink(Rect{x, y, width, line}, part, width <= box.width);
#endif
    const auto* glyph = reinterpret_cast<const unsigned char*>(part);
#ifdef SIMULATOR
    const auto* wordStart = glyph;
    int wordX = x;
#endif
    while (*glyph) {
#ifdef SIMULATOR
      const auto* before = glyph;
#endif
      const auto cp = utf8NextCodepoint(&glyph);
      const int advance = r.drawScaledCodepoint(id, cp, style, x, baseline, scale);
#ifdef SIMULATOR
      if (geometrySink && std::getenv("BOOKSYNC_DETAIL_WORDS") && (cp == ' ' || !*glyph)) {
        const auto* end = cp == ' ' ? before : glyph;
        const int right = cp == ' ' ? x : x + advance;
        if (end > wordStart) {
          char word[132];
          std::snprintf(word, sizeof(word), "@w:%.*s", int(end - wordStart), wordStart);
          geometrySink(Rect{wordX, y, right - wordX, line}, word, true);
        }
        wordStart = glyph;
        wordX = x + advance;
      }
#endif
      x += advance;
    }
    y += line;
    while (*cursor == ' ') ++cursor;
  }
  r.endTextClip();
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
    r.drawIcon(icon_booksync_search_25.bits, i.x + (i.width - 25) / 2, i.y + (i.height - 25) / 2, 25);
  } else
    text(r, f, i, label, Type::Label, true);
}
void backLink(const GfxRenderer& r, const Frame& f) {
  char label[128];
  std::snprintf(label, sizeof(label), tr(STR_BOOKSYNC_BACK_FORMAT), tr(STR_BACK));
  text(r, f, f.backLink(), label, Type::Back, false, true);
}
#ifdef SIMULATOR
void auditFrame(const Frame& f) {
  if (const char* path = std::getenv("BOOKSYNC_KIT_GEOMETRY")) {
    if (FILE* log = std::fopen(path, "a")) {
      std::fprintf(log, "frame %d %d %d %d\n", f.area.x, f.area.y, f.area.width, f.area.height);
      std::fclose(log);
    }
  }
}
#endif
void header(const GfxRenderer& r, const Frame& f, const char* subtitle, const char* iconLabel, bool pageTitle,
            const char* backOverride, bool backEnabled, bool disabledBadge) {
#ifdef SIMULATOR
  auditFrame(f);
#endif
  const auto h = f.header();
  const int right = iconLabel ? f.icon().x - f.unit(10) : h.x + h.width - f.unit(12);
  if (pageTitle) {
    backLink(r, f);
    char backLabel[128];
    std::snprintf(backLabel, sizeof(backLabel), tr(STR_BOOKSYNC_BACK_FORMAT), tr(STR_BACK));
    const int linkWidth =
        std::min(f.backLink().width, textWidth(r, font(Type::Back), backLabel, weight(Type::Back), 0));
    const int x = f.backLink().x + linkWidth + f.unit(kActionGap);
    text(r, f, Rect{x, h.y + f.unit(3), right - x, f.unit(50)}, subtitle, Type::SurfaceTitle);
  } else {
    // One header on every native screen: a large Back and nothing else. The
    // page names itself once, in its own display-size title under the rule,
    // so there is no brand line, no subtitle and no second heading. Screens
    // without a Back still pass a label so the caller keeps a single call.
    auto b = f.back();
    const auto backType = backEnabled || disabledBadge ? Type::Label : Type::Caption;
    char backLabel[128];
    std::snprintf(backLabel, sizeof(backLabel), tr(STR_BOOKSYNC_BACK_FORMAT), tr(STR_BACK));
    const char* label = backOverride ? backOverride : backLabel;
    b.width = std::max(b.width, textWidth(r, font(backType), label, weight(backType), 0) + f.unit(36));
    if (disabledBadge && !backEnabled) b.width = std::min(b.width, h.width / 2);
    if (backEnabled || disabledBadge) r.drawRoundedRect(b.x, b.y, b.width, b.height, 2, b.height / 2, true);
    text(r, f, b, label, backType, true);
  }
  if (iconLabel) {
    const auto i = f.icon();
    r.drawRoundedRect(i.x, i.y, i.width, i.height, 1, i.width / 2, true);
    text(r, f, i, iconLabel, Type::Label, true);
  }
  r.drawLine(h.x, h.y + h.height, h.x + h.width - 1, h.y + h.height);
}
void footer(const GfxRenderer& r, const Frame& f, const char*, const char* leading, const char* trailing) {
  if (f.touch || CROSSINK_APP_CAP_TOUCH) return;
  const auto b = f.footer();
  r.drawLine(b.x, b.y, b.x + b.width - 1, b.y);
  char hint[128];
  std::snprintf(hint, sizeof(hint), "%s · %s", leading ? leading : tr(STR_BOOKSYNC_FOOTER_HINT),
                trailing ? trailing : tr(STR_BOOKSYNC_FOOTER_BRAND));
  const Rect line{b.x + 12, b.y, b.width - 24, b.height};
  // A long button hint keeps every word: it falls back to the compact
  // caption face rather than losing its tail to an ellipsis.
  const bool fits = textWidth(r, roleFont(Type::Caption, f), hint, weight(Type::Caption), 0) <= line.width;
  text(r, f, line, hint, fits || !f.surface ? Type::Caption : Type::CoverCaption, true);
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
  text(r, f, b, label, Type::Value, true, true, true);
}
int pillWidth(const GfxRenderer& r, const Frame& f, const char* label, int minimum) {
  return std::max(minimum, textWidth(r, font(Type::Value), label, weight(Type::Value), 0) + 2 * f.unit(16));
}
void pager(const GfxRenderer& r, const Frame& f, Rect b, unsigned page, unsigned pages) {
  if (pages < 2) return;
  const int side = std::min(b.width / 4, f.unit(96));
  const Rect previous{b.x, b.y, side, b.height}, next{b.x + b.width - side, b.y, side, b.height};
  // Both sides stay tappable; the chevron font matches the row chevron.
  outline(r, f, previous);
  text(r, f, previous, "\xE2\x80\xB9", Type::Label, true);
  outline(r, f, next);
  text(r, f, next, "\xE2\x80\xBA", Type::Label, true);
  char label[24];
  std::snprintf(label, sizeof(label), tr(STR_HOME_PAGE_FORMAT), page + 1, pages);
  text(r, f, Rect{b.x + side, b.y, b.width - 2 * side, b.height}, label, Type::Value, true);
}
void section(const GfxRenderer& r, const Frame& f, Rect box, const char* label) {
  box.height = std::max(box.height, lineHeight(Type::Section, f.textDevice));
  text(r, f, box, label, Type::Section);
}
void row(const GfxRenderer& r, const Frame& f, Rect b, const char* label, const char* value, bool focused, bool chevron,
         bool selected) {
  r.drawLine(b.x, b.y + b.height - 1, b.x + b.width - 1, b.y + b.height - 1);
  if ((focused && !f.touch) || selected)
    r.drawRoundedRect(b.x, b.y, b.width, b.height,
                      focused && !f.touch ? (f.surface ? 2 : BookSyncStyle::rowFocusWidth(f.textDevice)) : 1,
                      f.textDevice ? 0 : f.unit(9), true);
  const int pad = f.unit(10), reserved = chevron ? f.unit(22) : 0;
  const int valueWidth =
      value && *value ? std::min(b.width / 2, r.getTextWidth(font(Type::Value, f.textDevice), value)) : 0;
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
  const int pad = f.unit(12), valueWidth = std::min(b.width * 55 / 100, r.getTextWidth(font(Type::Caption), value) + 1);
  char title[128];
  std::snprintf(title, sizeof(title), "%s%s", f.textDevice && focused ? "› " : "", label);
  text(r, f, Rect{b.x + pad, b.y + 2, b.width - valueWidth - 3 * pad, b.height - 4}, title, Type::Label);
  text(r, f, Rect{b.x + b.width - pad - valueWidth, b.y + 2, valueWidth, b.height - 4}, value, Type::Caption, false,
       true, true);
}
void actionPills(const GfxRenderer& r, const Frame& f, const TouchActionButtons::Layout& layout,
                 const char* const* labels, int primary, int focused, ActionAlignment alignment, int labelOffsetY,
                 bool specimenFocus, bool reinforceLabel, int radiusOverride) {
  // The retained helper owns shapes/focus and shared hit-test geometry; the
  // kit owns bounded typography, including long translated action labels.
  const char* empty[] = {"", "", "", ""};
  TouchActionButtons::draw(
      r, layout, empty, primary, focused, font(Type::Label),
      f.textDevice
          ? (specimenFocus ? TouchActionButtons::Appearance::TextSpecimen : TouchActionButtons::Appearance::Text)
          : (specimenFocus ? TouchActionButtons::Appearance::RoundedSpecimen : TouchActionButtons::Appearance::Rounded),
      f.touch, f.surface ? BookSyncStyle::ActionKind::Surface : BookSyncStyle::ActionKind::Screen, radiusOverride);
  const bool centered = alignment == ActionAlignment::Centered || !f.textDevice;
  for (uint8_t i = 0; i < layout.count; ++i) {
    const auto b = layout.buttons[i];
    char label[128];
    const bool arrow = !f.touch && (f.textDevice || f.surface) && i == focused;
    std::snprintf(label, sizeof(label), "%s%s", arrow ? "› " : "", labels[i]);
    const auto type = f.surface ? Type::SurfaceButton : Type::Button;
    text(r, f, Rect{b.x + f.unit(12), b.y + 2 + labelOffsetY, b.width - f.unit(24), b.height - 4}, label, type,
         centered, !(f.touch && i == primary), reinforceLabel);
  }
}
void drawActions(const GfxRenderer& renderer, const Frame& frame, const TouchActionButtons::Layout& layout,
                 const char* const* labels, int primary, int focused, ActionAlignment alignment, bool specimenFocus) {
  actionPills(renderer, frame, layout, labels, primary, focused, alignment, 0, specimenFocus);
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
