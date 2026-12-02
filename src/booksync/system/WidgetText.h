// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <GfxRenderer.h>

#include <algorithm>
namespace booksync::widgets {
struct TextLine {
  int scale = 256;
  int baseline = 0;  // Offset inside the original cell, never an expanded clip.
};
// Shift the baseline only as far as needed to retain all ascenders/descenders.
// A font's ascender and line advance are not the visible ink height. If the ink
// itself is taller than the cell, fit its scale before positioning the baseline.
inline TextLine fitTextLine(const GfxRenderer& renderer, int font, const char* text, EpdFontFamily::Style style,
                            int scale, int height) {
  TextLine result{std::max(1, scale), 0};
  if (height <= 0) return result;
  auto ink = renderer.getScaledTextInkBounds(font, text, style, result.scale);
  while (ink.bottom - ink.top > height && result.scale > 1) {
    result.scale = std::max(1, std::min(result.scale - 1, result.scale * height / (ink.bottom - ink.top)));
    ink = renderer.getScaledTextInkBounds(font, text, style, result.scale);
  }
  if (ink.bottom - ink.top > height) return {1, -ink.top};
  const int preferred = renderer.getFontAscenderSize(font) * result.scale / 256;
  result.baseline = ink.top == ink.bottom ? preferred : std::clamp(preferred, -ink.top, height - ink.bottom);
  return result;
}
}  // namespace booksync::widgets
