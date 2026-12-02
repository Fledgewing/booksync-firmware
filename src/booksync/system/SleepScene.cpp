// SPDX-License-Identifier: GPL-3.0-or-later
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#ifdef SIMULATOR
#include <cstdlib>
#endif

#include "AppCapabilities.h"
#include "components/BookSyncSleepScene.h"

namespace BookSyncPresentation {
#if CROSSINK_APP_CAP_BOOKSYNC_SLEEP
namespace {
constexpr int TextPixels = 20;
uint32_t nextScalar(const unsigned char*& next) {
  uint32_t cp = *next++;
  unsigned continuation = cp < 0x80 ? 0 : cp < 0xe0 ? 1 : cp < 0xf0 ? 2 : 3;
  if (continuation) cp &= (1u << (6 - continuation)) - 1;
  while (continuation-- && *next) cp = (cp << 6) | (*next++ & 63);
  return cp;
}
int scaledPen(int32_t advance, int pixels, bool bold = false) {
  // The sleep gallery uses SF system text, narrower than the shared Inter
  // role. Calibrate cumulative advances, not per-glyph rounded positions:
  // the approved 20px first line is 339px and must fit the 340px column.
  if (!bold && (pixels == 19 || pixels == 20)) advance = advance * 965 / 1000;
  return (advance + 8) / 16;
}
int labelWidth(const GfxRenderer& r, const char* text) {
  const auto face = sansFace(TextPixels);
  const int scale = TextPixels * 256 / face.sourcePixels;
  int32_t advance = 0;
  uint32_t previous = 0;
  const auto* next = reinterpret_cast<const unsigned char*>(text);
  while (*next) {
    const auto cp = nextScalar(next);
    int32_t glyphAdvance = 0;
    int top = 0;
    r.getCodepointMetrics(face.id, cp, EpdFontFamily::REGULAR, glyphAdvance, top);
    if (previous) advance += r.getKerning(face.id, previous, cp, EpdFontFamily::REGULAR) * 16 * scale / 256;
    advance += glyphAdvance * scale / 256;
    previous = cp;
  }
  return scaledPen(advance, TextPixels);
}
void label(const GfxRenderer& r, Rect box, const char* value, int pixels = TextPixels, bool bold = false) {
#ifdef SIMULATOR
  if (std::getenv("BOOKSYNC_SLEEP_TRACE"))
    std::printf("SLEEPINK %d %d %d %d %d %d %s\n", box.x, box.y, box.width, box.height, pixels, bold, value);
#endif
  const auto face = sansFace(pixels, false, bold);
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const int scale = pixels * 256 / face.sourcePixels;
  const auto ink = r.getScaledTextInkBounds(face.id, value, style, scale);
  const int baseline = box.y + (box.height - (ink.bottom - ink.top)) / 2 - ink.top;
  int32_t advance = 0;
  uint32_t previous = 0;
  r.beginTextClip(box.x, box.y, box.width, box.height);
  const auto* next = reinterpret_cast<const unsigned char*>(value);
  while (*next) {
    const auto cp = nextScalar(next);
    int32_t glyphAdvance = 0;
    int top = 0;
    r.getCodepointMetrics(face.id, cp, style, glyphAdvance, top);
    if (previous) advance += r.getKerning(face.id, previous, cp, style) * 16 * scale / 256;
    r.drawScaledCodepoint(face.id, cp, style, box.x + scaledPen(advance, pixels, bold), baseline, scale, true, true);
    advance += glyphAdvance * scale / 256;
    previous = cp;
  }
  r.endTextClip();
}
// Bounded in-place UTF-8 ellipsis, also used for the second horizontal line.
void fit(const GfxRenderer& r, char* text, int width, size_t capacity) {
  size_t n = std::strlen(text);
  if (labelWidth(r, text) <= width) return;
  while (n) {
    do {
      --n;
    } while (n && (static_cast<unsigned char>(text[n]) & 0xc0) == 0x80);
    text[n] = 0;
    if (n + 4 <= capacity && labelWidth(r, text) + labelWidth(r, "…") <= width) break;
  }
  std::memcpy(text + n, "…", 4);
}
void horizontalLabel(const GfxRenderer& r, Rect box, char* text, size_t capacity) {
  if (labelWidth(r, text) <= box.width) {
    label(r, box, text);
    return;
  }
  // Last word that fits the first of at most two horizontal lines. Long
  // unbroken words and the final line are bounded at a scalar boundary.
  size_t split = 0;
  for (size_t i = 0; text[i]; ++i) {
    if (text[i] != ' ') continue;
    text[i] = 0;
    const bool fits = labelWidth(r, text) <= box.width;
    text[i] = ' ';
    if (!fits) break;
    split = i;
  }
  if (split) {
    text[split] = 0;
    label(r, Rect{box.x, box.y + box.height / 2 - 24, box.width, 24}, text);
    fit(r, text + split + 1, box.width, capacity - split - 1);
    label(r, Rect{box.x, box.y + box.height / 2, box.width, 24}, text + split + 1);
  } else {
    fit(r, text, box.width, capacity);
    label(r, box, text);
  }
}
void plate(const GfxRenderer& r, Rect box, char* value, size_t capacity, bool vertical) {
  r.fillRect(box.x, box.y, box.width, box.height, false);
  r.drawRect(box.x, box.y, box.width, box.height);
  const Rect content{box.x + 11, box.y + 1, box.width - 22, box.height - 2};
  if (vertical) {
    fit(r, value, content.width, capacity);
    label(r, content, value);
  } else {
    horizontalLabel(r, content, value, capacity);
  }
}
}  // namespace
#endif
int sleepExtras(GfxRenderer& r, const booksync::SleepExtras& extras, bool paint) {
#if CROSSINK_APP_CAP_BOOKSYNC_SLEEP
  using booksync::SleepExtraStyle;
  if (extras.style == SleepExtraStyle::None) return 0;
  // 241-byte scratch preserves every permitted scalar without allocating. It
  // is reused for wrapping/ellipsis; no framebuffer or image scratch is added.
  auto bounded = booksync::boundedSleepExtras(extras);
  auto& text = bounded.text;
  const bool battery = extras.batteryKnown && extras.batteryPercent <= 100;
  if (!text[0] && !battery) return 0;
  char percent[8]{};
  if (battery) std::snprintf(percent, sizeof(percent), tr(STR_SERIES_PERCENT_FORMAT), unsigned(extras.batteryPercent));
  const int width = r.getScreenWidth(), height = r.getScreenHeight();
  const bool bar = extras.style == SleepExtraStyle::Bar;
  const int batteryWidth = battery ? labelWidth(r, percent) + (bar ? 18 : 40) : 0;
  const int textWidth = std::min(width * 71 / 100, width - 34 - batteryWidth);
  const bool twoLines = text[0] && labelWidth(r, text.data()) > textWidth;
  const auto layout = booksync::sleepExtraLayout(extras.style, height, twoLines);
  if (!paint) return layout.bandHeight;
  const int inset = (std::min(width, height) * 2 + 50) / 100;
  if (extras.style == SleepExtraStyle::Bar) {
    const int top = height - layout.bandHeight;
    r.fillRect(0, top, width, layout.bandHeight, false);
    r.drawLine(0, top, width - 1, top);
    r.drawLine(0, top + 1, width - 1, top + 1);
    if (text[0]) horizontalLabel(r, Rect{12, top, textWidth, layout.bandHeight}, text.data(), text.size());
  } else if (text[0]) {
    const auto orientation = r.getOrientation();
    if (layout.vertical) {
      // Rotate coordinates against the existing framebuffer, then restore the
      // caller's orientation. Both left and right read toward their own edge.
      const auto turn = extras.style == SleepExtraStyle::Right ? 3 : 1;
      r.setOrientation(static_cast<GfxRenderer::Orientation>((int(orientation) + turn) % 4));
    }
    const int plateWidth = std::min(r.getScreenWidth() * 90 / 100, labelWidth(r, text.data()) + 22);
    const bool wrapped = !layout.vertical && labelWidth(r, text.data()) > plateWidth - 22;
    const int plateHeight = wrapped ? 68 : 44;
    int y = inset;
    if (extras.style == SleepExtraStyle::Bottom) y = height - inset - plateHeight;
    plate(r, Rect{(r.getScreenWidth() - plateWidth) / 2, y, plateWidth, plateHeight}, text.data(), text.size(),
          layout.vertical);
    r.setOrientation(orientation);
  }
  if (battery) {
    const int x = bar || layout.batteryRight ? width - (bar ? 12 : inset) - batteryWidth : inset;
    const int y = bar ? height - (layout.bandHeight + 44) / 2 : layout.batteryTop ? inset : height - inset - 44;
    if (!bar) {
      r.fillRect(x, y, batteryWidth, 44, false);
      r.drawRect(x, y, batteryWidth, 44);
    }
    // Gallery's filled ▰ battery mark, with no charging/live-state decoration.
    // The 20px system glyph has an 11x6 ink box. Keep the overlay's
    // 10px padding separate from the unboxed bar mark; no heap allocation.
    const int padding = bar ? 0 : 11;
    for (int row = 0; row < 6; ++row) r.fillRect(x + padding + 2 - row * 2 / 5, y + 22 + row, 9, 1, true);
    const int textX = bar ? 18 : 29;
    label(r, Rect{x + textX, y, batteryWidth - textX - (bar ? 0 : 10), 44}, percent);
  }
  return layout.bandHeight;
#else
  (void)r;
  (void)extras;
  (void)paint;
  return 0;
#endif
}
void sleepMissing(const GfxRenderer& r, const char* title, const char* hint) {
#if CROSSINK_APP_CAP_BOOKSYNC_SLEEP
  if (!title) title = tr(STR_BOOKSYNC_SLEEP_COVERS_NOT_READY);
  if (!hint) hint = tr(STR_BOOKSYNC_SLEEP_NEXT_SYNC);
  const int y = r.getScreenHeight() * 350 / 800;
  const int width = r.getScreenWidth();
  r.clearScreen();
  r.drawLine(16, y, width - 17, y);
  label(r, Rect{16, y + 13, width - 32, 29}, title, 24, true);
  label(r, Rect{16, y + 50, width - 32, 24}, hint, 19);
#else
  (void)r;
  (void)title;
  (void)hint;
#endif
}
}  // namespace BookSyncPresentation
