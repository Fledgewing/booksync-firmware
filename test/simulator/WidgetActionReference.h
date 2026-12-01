// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Utf8.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include "activities/RenderLock.h"
#include "components/BookSyncPresentation.h"
extern GfxRenderer renderer;
// Simulator-only independent reference: the shared role, not the consumer's
// compact-caption adapter. Compare normalized ink to catch a 700 override.
inline void widgetActionReference(const char* output, const char* name, const char* label) {
  RenderLock lock;
  renderer.clearScreen();
  const int font = BookSyncPresentation::font(BookSyncPresentation::Type::WidgetAction);
  const auto style = BookSyncPresentation::weight(BookSyncPresentation::Type::WidgetAction);
  int pen = 2;
  const auto* cursor = reinterpret_cast<const uint8_t*>(label);
  while (const uint32_t cp = utf8NextCodepoint(&cursor))
    pen += renderer.drawScaledCodepoint(font, cp, style, pen, 18, 256, true);
  const auto path = std::filesystem::path(output) / name;
  FILE* file = std::fopen(path.c_str(), "wb");
  if (!file) std::_Exit(116);
  std::fputs("P5\n128 24\n255\n", file);
  for (int y = 0; y < 24; ++y)
    for (int x = 0; x < 128; ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, file);
  std::fclose(file);
}
