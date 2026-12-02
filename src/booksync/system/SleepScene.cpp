// SPDX-License-Identifier: GPL-3.0-or-later
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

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
int labelWidth(const GfxRenderer& r, const char* text) {
  const auto face = sansFace(TextPixels);
  const int scale = TextPixels * 256 / face.sourcePixels;
  int width = 0;
  const auto* next = reinterpret_cast<const unsigned char*>(text);
  while (*next) {
    int32_t advance = 0;
    int top = 0;
    r.getCodepointMetrics(face.id, nextScalar(next), EpdFontFamily::REGULAR, advance, top);
    // Same per-glyph rounding as drawScaledCodepoint; aggregate width scaling
    // rounds differently and can clip the final percent sign or word.
    width += (advance * scale / 256 + 8) / 16;
  }
  return width;
}
void label(const GfxRenderer& r, Rect box, const char* value, int pixels = TextPixels, bool bold = false) {
  const auto face = sansFace(pixels, false, bold);
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const int scale = pixels * 256 / face.sourcePixels;
  const auto ink = r.getScaledTextInkBounds(face.id, value, style, scale);
  const int baseline = box.y + (box.height - (ink.bottom - ink.top)) / 2 - ink.top;
  int x = box.x;
  r.beginTextClip(box.x, box.y, box.width, box.height);
  const auto* next = reinterpret_cast<const unsigned char*>(value);
  while (*next) {
    const auto cp = nextScalar(next);
    x += r.drawScaledCodepoint(face.id, cp, style, x, baseline, scale, true, true);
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
  const int batteryWidth = battery ? labelWidth(r, percent) + 36 : 0;
  const int textWidth = std::min(width * 71 / 100, width - 34 - batteryWidth);
  const bool twoLines = text[0] && labelWidth(r, text.data()) > textWidth;
  const auto layout = booksync::sleepExtraLayout(extras.style, height, twoLines);
  if (!paint) return layout.bandHeight;
  const int inset = std::min(width, height) * 2 / 100;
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
    const bool bar = extras.style == SleepExtraStyle::Bar;
    const int x = bar || layout.batteryRight ? width - (bar ? 12 : inset) - batteryWidth : inset;
    const int y = bar ? height - (layout.bandHeight + 44) / 2 : layout.batteryTop ? inset : height - inset - 44;
    if (!bar) {
      r.fillRect(x, y, batteryWidth, 44, false);
      r.drawRect(x, y, batteryWidth, 44);
    }
    // Gallery's filled ▰ battery mark, with no charging/live-state decoration.
    // Fixed scanlines avoid fillPolygon's temporary heap allocation.
    for (int row = 0; row < 11; ++row) r.fillRect(x + 13 - row * 3 / 10, y + 16 + row, 17, 1, true);
    label(r, Rect{x + 36, y, batteryWidth - 36, 44}, percent);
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
