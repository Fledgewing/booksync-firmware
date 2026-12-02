#pragma once
#include <Utf8.h>

#include "WidgetScenario.h"
namespace smallTextScenario {
inline bool tick() {
  const char* directory = std::getenv("BOOKSYNC_SMALL_TEXT_CAPTURES");
  if (!directory) return false;
  static unsigned frame = 0;
  if (++frame < 8) return true;
  RenderLock lock;
  renderer.clearScreen();
  static constexpr int fonts[] = {SMALL_FONT_ID, UI_10_FONT_ID, BOOKSYNC_CAPTION_FONT_ID};
  static constexpr int sizes[][4] = {{120, 128, 144, 160}, {115, 128, 144, 160}, {192, 224, 240, 256}};
  static constexpr const char* samples[] = {"Finish · Sunday  fjilt  0123456789", "Saved 2 days ago · 4.2 GB free",
                                            "Jan Mar May Jul · › → ✓"};
  unsigned missing = 0, fallback = 0;
  int row = 0;
  for (unsigned face = 0; face < 3; ++face) {
    const auto font = fonts[face];
    const auto found = renderer.getFontMap().find(font);
    if (found == renderer.getFontMap().end()) std::_Exit(116);
    const auto& family = found->second;
    for (const auto cp : {'F', 'i', 'n', 's', 'h'}) {
      const auto data = family.findGlyphData(cp);
      if (!data.glyph) ++missing;
      // These exact ASCII glyphs exist in their primary face: minification,
      // rather than a missing-glyph alias, caused the reported Finish defect.
      if (data.fontData != family.getData()) std::_Exit(117);
    }
    for (const auto cp : {0x00b7u, 0x203au, 0x2192u, 0x2713u}) {
      const auto data = family.findGlyphData(cp);
      if (data.glyph && data.fontData != family.getData()) ++fallback;
    }
    for (const auto scale : sizes[face]) {
      const int y = 12 + row++ * 60;
      const bool captionRole = face < 2 && scale <= 160;
      const int drawFont = captionRole ? BOOKSYNC_CAPTION_FONT_ID : font;
      const int drawScale = captionRole ? (scale <= 128 ? 192 : 224) : scale;
      char label[64];
      std::snprintf(label, sizeof(label), "font %d · %d/256", font, scale);
      renderer.drawText(BOOKSYNC_CAPTION_FONT_ID, 12, y, label);
      renderer.fillRect(240, y + 20, 228, 35, true);
      for (int side = 0; side < 2; ++side) {
        const int start = side ? 246 : 12;
        const char* text = samples[(row - 1) % 3];
        auto* cursor = reinterpret_cast<const uint8_t*>(text);
        int x = start;
        const int baseline = y + 23 + renderer.getFontAscenderSize(drawFont) * drawScale / 256;
        while (*cursor)
          x += renderer.drawScaledCodepoint(drawFont, utf8NextCodepoint(&cursor), EpdFontFamily::REGULAR, x, baseline,
                                            drawScale, !side);
      }
    }
  }
  if (missing) std::_Exit(118);
  std::filesystem::create_directories(directory);
  const auto path = std::filesystem::path(directory) / "small-text-atlas.pgm";
  FILE* output = std::fopen(path.c_str(), "wb");
  if (!output) std::_Exit(119);
  std::fprintf(output, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
  for (int y = 0; y < renderer.getScreenHeight(); ++y)
    for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, output);
  std::fclose(output);
  LOG_INF("BSF", "Small text PASS: all Finish ASCII glyphs primary; fallback examples=%u; 12 scale/face pairs",
          fallback);
  std::fflush(nullptr);
  std::_Exit(0);
}
}  // namespace smallTextScenario
