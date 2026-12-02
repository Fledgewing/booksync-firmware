// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "CaptureTextReference.h"
#include "booksync/system/WidgetText.h"
namespace largeTextScenario {
using namespace booksync;
inline void draw(const char* text, int font, EpdFontFamily::Style style, int scale, int baseline, bool black) {
  const auto* cursor = reinterpret_cast<const uint8_t*>(text);
  int x = 12;
  while (const auto cp = utf8NextCodepoint(&cursor))
    x += renderer.drawScaledCodepoint(font, cp, style, x, baseline, scale, black);
}
inline uint64_t signature(int baseline, bool black) {
  uint64_t hash = 1469598103934665603ULL;
  for (int dy = -70; dy < 70; ++dy)
    for (int x = 12; x < 444; ++x) {
      const int y = baseline + dy;
      if (y < 0 || y >= renderer.getScreenHeight() || renderer.isPixelBlack(x, y) != black) continue;
      hash ^= uint64_t((dy + 70) * 432 + x - 12);
      hash *= 1099511628211ULL;
    }
  return hash;
}
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_LARGE_TEXT_CAPTURES");
  if (!output) return false;
  static unsigned frame = 0;
  if (++frame < 8) return true;
  RenderLock lock;
  const auto clips = renderer.widgetTextClips();
  struct Face {
    int font;
    EpdFontFamily::Style style;
  };
  static const Face faces[] = {{UI_10_FONT_ID, EpdFontFamily::REGULAR},
                               {UI_10_FONT_ID, EpdFontFamily::BOLD},
                               {UI_12_FONT_ID, EpdFontFamily::BOLD},
                               {SMALL_FONT_ID, EpdFontFamily::REGULAR},
                               {BOOKSYNC_BODY_FONT_ID, EpdFontFamily::REGULAR},
                               {BOOKSYNC_BODY_FONT_ID, EpdFontFamily::BOLD},
                               {BOOKSYNC_LABEL_FONT_ID, EpdFontFamily::BOLD},
                               {BOOKSYNC_CAPTION_FONT_ID, EpdFontFamily::REGULAR},
                               {BITTER_10_FONT_ID, EpdFontFamily::REGULAR},
                               {BITTER_14_FONT_ID, EpdFontFamily::REGULAR},
                               {BITTER_16_FONT_ID, EpdFontFamily::REGULAR},
                               {BOOKSYNC_VALUE_FONT_ID, EpdFontFamily::REGULAR}};
  unsigned cases = 0, shifted = 0, scaled = 0;
  for (const auto& face : faces)
    for (int requested : {160, 224, 256, 384})
      for (int height : {12, 16, 18, 28})
        for (bool black : {false, true}) {
          const char* sample = "Ågjpqy";
          const auto fit = widgets::fitTextLine(renderer, face.font, sample, face.style, requested, height);
          shifted += fit.baseline != renderer.getFontAscenderSize(face.font) * fit.scale / 256;
          scaled += fit.scale != requested;
          renderer.setWidgetTextAudit(false);
          renderer.clearScreen(black ? 0xff : 0);
          draw(sample, face.font, face.style, fit.scale, 100, black);
          const auto expected = signature(100, black);
          renderer.clearScreen(black ? 0xff : 0);
          renderer.beginTextClip(12, 12, 432, height);
          renderer.setWidgetTextAudit(true);
          draw(sample, face.font, face.style, fit.scale, 12 + fit.baseline, black);
          renderer.endTextClip();
          renderer.setWidgetTextAudit(false);
          if (signature(12 + fit.baseline, black) != expected || renderer.widgetTextClips() != clips) {
            LOG_ERR("BSTX", "Large text mismatch font=%d style=%u scale=%d height=%d", face.font, unsigned(face.style),
                    requested, height);
            std::fflush(nullptr);
            std::_Exit(122);
          }
          if (requested == 256 && height == 18 && black) {
            std::filesystem::create_directories(output);
            char name[40];
            std::snprintf(name, sizeof(name), "face-%u.pgm", unsigned(&face - faces));
            const auto path = std::filesystem::path(output) / name;
            FILE* f = std::fopen(path.c_str(), "wb");
            if (!f) std::_Exit(123);
            std::fprintf(f, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
            for (int y = 0; y < renderer.getScreenHeight(); ++y)
              for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, f);
            std::fclose(f);
          }
          ++cases;
        }
  LOG_INF("BSTX", "Large text PASS: %u cases, %u shifted, %u scaled, complete unclipped ascenders/descenders; class=%s",
          cases, shifted, scaled, Layout::deviceClass());
  std::fflush(nullptr);
  std::_Exit(0);
}
}  // namespace largeTextScenario
