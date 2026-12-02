// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Utf8.h>
#include "fontIds.h"

#include "WidgetScenario.h"
// Caller owns RenderLock. A complete, unclipped glyph specimen independently
// checks the production cell's ink; it is never linked into device firmware.
inline void captureTextReference(const char* directory, const char* name, const char* text, int font, int scale,
                                 bool kern, EpdFontFamily::Style style = EpdFontFamily::REGULAR, bool positionedRun = false) {
  renderer.clearScreen();
  if (positionedRun) {
    renderer.drawTextCss(font, 2, 0, text, 0, true, style);
  } else {
    int pen = 2;
    const int baseline = renderer.getFontAscenderSize(font) * scale / 256;
    auto* cursor = reinterpret_cast<const uint8_t*>(text);
    uint32_t prior = 0;
    while (const auto cp = utf8NextCodepoint(&cursor)) {
      if (kern && prior) pen += renderer.getKerning(font, prior, cp, style) * scale / 256;
      pen += renderer.drawScaledCodepoint(font, cp, style, pen, baseline, scale, true);
      prior = cp;
    }
  }
  const auto path = std::filesystem::path(directory) / name;
  FILE* file = std::fopen(path.c_str(), "wb");
  if (!file) std::_Exit(121);
  std::fputs("P5\n240 64\n255\n", file);
  for (int y = 0; y < 64; ++y)
    for (int x = 0; x < 240; ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, file);
  std::fclose(file);
}
