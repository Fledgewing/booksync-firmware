// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Utf8.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include "activities/RenderLock.h"
#include "components/BookSyncPresentation.h"
#include "fontIds.h"
extern GfxRenderer renderer;
// Simulator-only independent reference: the shared role, not the consumer's
// compact-caption adapter. Compare normalized ink to catch a 700 override.
inline void widgetActionReference(const char* output, const char* name, const char* label,
                                  BookSyncPresentation::Type role = BookSyncPresentation::Type::WidgetAction,
                                  int scale = 256, bool forceBold = false, bool positionedRun = false) {
  renderer.clearScreen();
  // Compact component specimens retain explicit hinted sizes. Native screen
  // roles deliberately grew to 0.11 device sizing and no longer name these
  // small widget fonts. Keep this independent reference at the approved size.
  using Type = BookSyncPresentation::Type;
  const int font = role == Type::Value ? BOOKSYNC_VALUE_FONT_ID
                 : role == Type::Caption ? BOOKSYNC_CAPTION_FONT_ID
                 : role == Type::Body ? BOOKSYNC_BODY_FONT_ID
                 : role == Type::Button ? BOOKSYNC_LABEL_FONT_ID
                 : BookSyncPresentation::font(role);
  const auto style = forceBold ? EpdFontFamily::BOLD : BookSyncPresentation::weight(role);
  if (role == BookSyncPresentation::Type::Clock) {
    renderer.drawTextCss(font, 2, 70 - renderer.getFontAscenderSize(font), label, -87, true, style);
  } else if (positionedRun) {
    renderer.drawTextCss(font, 2, 70 - renderer.getFontAscenderSize(font), label, 0, true, style);
  } else {
    int pen = 2;
    const auto* cursor = reinterpret_cast<const uint8_t*>(label);
    while (const uint32_t cp = utf8NextCodepoint(&cursor))
      pen += renderer.drawScaledCodepoint(font, cp, style, pen, 70, scale, true);
  }
  const auto path = std::filesystem::path(output) / name;
  FILE* file = std::fopen(path.c_str(), "wb");
  if (!file) std::_Exit(116);
  std::fputs("P5\n456 96\n255\n", file);
  for (int y = 0; y < 96; ++y)
    for (int x = 0; x < 456; ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, file);
  std::fclose(file);
}
