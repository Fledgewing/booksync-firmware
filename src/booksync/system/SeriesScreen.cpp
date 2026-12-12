// SPDX-License-Identifier: GPL-3.0-or-later
#include "SeriesScreen.h"

#include <AppCapabilities.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#ifdef SIMULATOR
#include <cstdlib>
#endif

#include <BitmapHelpers.h>

#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "booksync/services/CoverRaster.h"
#include "booksync/ui/Series.h"
#include "components/BookSyncPresentation.h"
#include "components/UITheme.h"
#include "components/icons/booksyncIcons.h"
#include "fontIds.h"
namespace booksync {
namespace {
#ifdef SIMULATOR
uint32_t paints = 0;
class SeriesActivity;
SeriesActivity* scenarioActivity = nullptr;
struct TextBox {
  Rect bounds{0, 0, 0, 0};
  uint8_t layer = 0;
  char label[96]{};
};
std::array<TextBox, 256> textBoxes_{};
unsigned textBoxCount_ = 0;
uint8_t textLayer_ = 0;
bool geometryOverflow_ = false;
#endif
#ifdef SIMULATOR
void recordSeriesGeometry(Rect bounds, const char* label, bool contained) {
  if (!contained) geometryOverflow_ = true;
  // Retain clipped boxes too: their overlap remains useful diagnostic evidence.
  // Acceptance still rejects the clipping flag after checking all bounded boxes.
  if (textBoxCount_ == textBoxes_.size()) {
    geometryOverflow_ = true;
    return;
  }
  if (bounds.width <= 0 || bounds.height <= 0) return;
  auto& box = textBoxes_[textBoxCount_++];
  box.bounds = bounds;
  box.layer = textLayer_;
  std::snprintf(box.label, sizeof(box.label), "%s", label);
}
bool textGeometryInvariant() {
  for (unsigned i = 0; i < textBoxCount_; ++i)
    for (unsigned j = i + 1; j < textBoxCount_; ++j) {
      const auto& a = textBoxes_[i];
      const auto& b = textBoxes_[j];
      if (a.layer == b.layer && a.bounds.x < b.bounds.x + b.bounds.width && b.bounds.x < a.bounds.x + a.bounds.width &&
          a.bounds.y < b.bounds.y + b.bounds.height && b.bounds.y < a.bounds.y + a.bounds.height) {
        LOG_ERR("BSS", "Overlapping text geometry: %s / %s", a.label, b.label);
        return false;
      }
    }
  if (geometryOverflow_) {
    LOG_ERR("BSS", "Series text geometry clipped or capacity exceeded");
    return false;
  }
  LOG_INF("BSS", "Series text geometry PASS: %u boxes", textBoxCount_);
  return true;
}
#endif
class SeriesActivity final : public Activity {
  Library& library_;
  SeriesHeaderStatus headerStatus_{};
  Series series_;
  SeriesRequest initial_{};
  uint8_t focus_ = 0, scroll_ = 0;
  // Keep the selected member's context outline when a modal owns input focus.
  uint8_t memberFocus_ = 1;
  uint32_t lastPoll_ = 0;
  bool painted_ = false;
  uint32_t firstPageStarted_ = 0, firstSetupMs_ = 0;
  int textLine_ = 0, smallLine_ = 0, titleLine_ = 0, captionLine_ = 0, memberLine_ = 0;
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
  // Three 48x72 two-bit covers (+1296 B in this existing activity allocation),
  // preserving panel tones without a second framebuffer or paint-time allocation.
  std::array<std::array<uint8_t, 864>, 3> covers_{};
  mutable std::array<Rect, 3> coverRects_{{ Rect{}, Rect{}, Rect {} }};
  std::array<CoverReference, 3> references_{};
  std::array<BookKey, 3> keys_{};
  CoverBitmap bitmap_{};
#endif
  Rect seriesCanvas() const { return Rect{0, 0, renderer.getScreenWidth(), renderer.getScreenHeight()}; }
  // Use the same panel origin and logical scale as the shared surface chrome.
  int seriesScale(int value) const { return chrome().unit(value); }
  int textFont() const { return UI_10_FONT_ID; }
  int memberFont() const { return BOOKSYNC_LABEL_FONT_ID; }
  int titleFont() const { return UI_12_FONT_ID; }
  int seriesTextLine() const { return textLine_; }
  int seriesTop() const { return chrome().header().y + chrome().header().height + seriesScale(6); }
  BookSyncPresentation::Frame chrome() const {
    return BookSyncPresentation::surfaceFrame(renderer, CROSSINK_APP_CAP_TOUCH, CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS);
  }
  int bottom() const { return chrome().footer().y; }
  void text(Rect r, const char* value, bool bold = false, int font = 0) const {
    if (r.width < 1 || r.height < 1) return;
#ifdef SIMULATOR
    const int selectedFont = font ? font : textFont();
    const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const auto ink = renderer.getTextVerticalBounds(selectedFont, value, style);
    if (value[0] && ink.bottom > ink.top) {
      if (textBoxCount_ == textBoxes_.size())
        geometryOverflow_ = true;
      else {
        auto& box = textBoxes_[textBoxCount_++];
        box.bounds = Rect{r.x, r.y, std::min(r.width, renderer.getTextWidth(selectedFont, value, style)),
                          std::max(renderer.getLineHeight(selectedFont), ink.bottom)};
        box.layer = textLayer_;
        std::snprintf(box.label, sizeof(box.label), "%s", value);
        if (ink.top < 0 || ink.bottom > r.height) {
          LOG_ERR("BSS", "Clipped text geometry: %s ink=%d..%d box=%d", value, ink.top, ink.bottom, r.height);
          geometryOverflow_ = true;
        }
      }
    }
#endif
    renderer.beginTextClip(r.x, r.y, r.width, r.height);
    renderer.drawText(font ? font : textFont(), r.x, r.y, value, true,
                      bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
    renderer.endTextClip();
  }
  void action(Rect area, const char* label, bool focused = false, bool disabled = false, bool primary = false) const {
    TouchActionButtons::Layout layout;
    layout.container = area;
    layout.count = 1;
    layout.buttons[0] = area;
    const char* labels[] = {label};
    const bool raisedLabel =
        (series_.scene() == SeriesScene::Page && series_.members().availability == Availability::Ready &&
         series_.members().count) ||
        (series_.scene() == SeriesScene::Notice &&
         (series_.flow().notice == SeriesNotice::FileUnavailable || series_.flow().notice == SeriesNotice::Incomplete));
    const int labelOffset = !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS && raisedLabel ? -seriesScale(6) : 0;
    BookSyncPresentation::actionPills(renderer, chrome(), layout, labels, primary && !disabled ? 0 : -1,
                                      focused && !disabled ? 0 : -1, BookSyncPresentation::ActionAlignment::Centered,
                                      labelOffset);
    if (disabled) {
      for (int y = area.y; y < area.y + area.height; ++y)
        for (int x = area.x; x < area.x + area.width; ++x)
          if ((x < area.x + 2 || x >= area.x + area.width - 2 || y < area.y + 2 || y >= area.y + area.height - 2) &&
              (x + y) % 8 >= 4)
            renderer.drawPixel(x, y, false);
    }
  }
  void wrapped(Rect area, const char* value, uint8_t maxLines, bool bold = false, int font = 0) const {
    const int selectedFont = font ? font : textFont();
    const int height = selectedFont == titleFont()                ? titleLine_
                       : selectedFont == BOOKSYNC_LABEL_FONT_ID   ? smallLine()
                       : selectedFont == BOOKSYNC_CAPTION_FONT_ID ? captionLine_
                                                                  : seriesTextLine();
    char chunk[96]{};
    for (uint8_t row = 0; row < maxLines && *value && (row + 1) * height <= area.height; ++row) {
      uint8_t n = 0, lastSpace = 0;
      while (value[n] && value[n] != '\n') {
        const auto lead = static_cast<uint8_t>(value[n]);
        const uint8_t bytes = lead < 0x80 ? 1 : (lead & 0xe0) == 0xc0 ? 2 : (lead & 0xf0) == 0xe0 ? 3 : 4;
        if (n + bytes >= sizeof(chunk)) break;
        uint8_t copied = 0;
        while (copied < bytes && value[n + copied]) {
          chunk[n + copied] = value[n + copied];
          ++copied;
        }
        chunk[n + copied] = 0;
        if (renderer.getTextWidth(selectedFont, chunk, bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR) >
            area.width) {
          chunk[n] = 0;
          break;
        }
        if (value[n] == ' ') lastSpace = n;
        n += copied;
      }
      if (!n) break;
      uint8_t consumed = n + (value[n] == '\n');
      if (value[n] && value[n] != '\n' && lastSpace) {
        chunk[lastSpace] = 0;
        consumed = lastSpace + 1;
      }
      text(Rect{area.x, area.y + row * height, area.width, height}, chunk, bold, selectedFont);
      value += consumed;
      while (*value == ' ') ++value;
    }
  }
  void outline(Rect r, int thick = 1) const {
    renderer.drawRoundedRect(r.x, r.y, r.width, r.height, thick,
                             CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS ? 0 : seriesScale(10), true);
  }
  int smallLine() const { return smallLine_; }
  int cardTop() const { return totalsBarY(seriesTop() + seriesScale(72)) + seriesScale(19); }
  int cardListTop() const { return cardTop() + seriesTextLine() + smallLine() + seriesScale(47); }
  int cardTitleStep() const {
#ifdef SIMULATOR
    // Force adjacent rows to overlap regardless of the current native font size.
    // This oracle probe is never built into hardware images.
    if (std::getenv("BOOKSYNC_SERIES_GEOMETRY_NEGATIVE")) return 1;
#endif
    return smallLine() + seriesScale(2);
  }
  int cardButtonY() const {
    const auto count = std::min<uint8_t>(series_.plan().count, 3);
    return count ? cardListTop() + count * (smallLine() + seriesScale(2)) + seriesScale(5)
                 : cardListTop() + seriesScale(25);
  }
  int membersY() const { return cardButtonY() + seriesScale(50) + seriesScale(22); }
  int memberTextHeight(bool reading) const {
    return memberLine_ + 2 * seriesScale(4) + renderer.getLineHeight(BOOKSYNC_CAPTION_FONT_ID) + captionLine_ +
           (reading ? 6 + std::max(3, seriesScale(4)) : 0);
  }
  int memberHeight() const {
    const int minimum = memberTextHeight(true) + 4;
    const int preferred = std::max(CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS ? 72 : 91, minimum);
    const int count = std::max<int>(1, std::min<uint16_t>(3, series_.members().count));
    const int available = (bottom() - membersY() - memberLine_ - seriesScale(5)) / count;
    return std::min(preferred, std::max(minimum, available));
  }
  Rect pageRow(uint8_t i) const {
    const auto s = seriesCanvas();
    return Rect{s.x + seriesScale(16), membersY() + memberLine_ + seriesScale(5) + i * memberHeight(),
                s.width - seriesScale(32), memberHeight()};
  }
  Rect retryButton() const {
    const auto s = seriesCanvas();
    return Rect{s.x + seriesScale(16), seriesTop() + seriesScale(76), seriesScale(150), seriesScale(50)};
  }
  Rect downloadButton() const {
    const auto s = seriesCanvas();
    return Rect{s.x + seriesScale(28), cardButtonY(), s.width - seriesScale(56), seriesScale(50)};
  }
  Rect seriesPanel() const {
    const auto s = seriesCanvas();
    if (series_.scene() == SeriesScene::Notice) {
      char label[160];
      const char* value = notice();
      const auto& f = series_.flow();
      if (f.notice == SeriesNotice::FileUnavailable && f.plan.next[f.fileRow].book.title[0]) {
        std::snprintf(label, sizeof(label), tr(STR_SERIES_PAIR_FORMAT), f.plan.next[f.fileRow].book.title.data(),
                      value);
        value = label;
      }
      return BookSyncPresentation::dialogBounds(renderer, chrome(), value);
    }
    const int panelTop = chrome().header().y + chrome().header().height;
    const int available = bottom() - panelTop - seriesScale(20);
    int needed = sheetListTop() +
                 std::min(seriesScale(326), tableHeight(0, std::min<int>(rowCount(), maxTableRows()))) +
                 (series_.scene() == SeriesScene::Review ? rowHeight() : 0) +
                 (series_.scene() == SeriesScene::Review ? 1 : actionCount()) * seriesScale(59) + seriesScale(23);
    if (series_.scene() == SeriesScene::Count) return Rect{s.x, panelTop, s.width, bottom() - panelTop};
    const int height = std::min(available, needed);
    const int y = series_.scene() == SeriesScene::Count && CROSSINK_APP_CAP_TOUCH
                      ? bottom() - seriesScale(10) - height
                      : panelTop + seriesScale(10) + (available - height) / 2;
    return Rect{s.x + seriesScale(16), y, s.width - seriesScale(32), height};
  }
  Rect keyboard() const {
    const auto s = seriesCanvas();
    return Rect{s.x + seriesScale(94), bottom() - seriesScale(222), s.width - seriesScale(188), seriesScale(216)};
  }
  Rect keyRect(uint8_t i) const {
    const auto k = keyboard();
    return Rect{k.x + (i % 3) * (k.width + seriesScale(6)) / 3, k.y + (i / 3) * seriesScale(54),
                (k.width - seriesScale(12)) / 3, seriesScale(48)};
  }
  uint8_t rowCount() const {
    switch (series_.scene()) {
      case SeriesScene::Preview:
      case SeriesScene::Review:
        return series_.flow().plan.count;
      case SeriesScene::Files:
        return series_.flow().fileCount;
      case SeriesScene::Queue:
        return series_.flow().queue.count;
      default:
        return 0;
    }
  }
  uint8_t actionCount() const {
    switch (series_.scene()) {
      case SeriesScene::Preview:
        return series_.flow().plan.earlierKnown ? 4 : 3;
      case SeriesScene::Files:
      case SeriesScene::Notice:
        return 1;
      case SeriesScene::Review:
        return 2;
      case SeriesScene::Count:
        return CROSSINK_APP_CAP_TOUCH ? 2 : 4;
      case SeriesScene::Queue:
        return 1 + !series_.flow().queue.complete + series_.flow().queue.paused;
      default:
        return 0;
    }
  }
  int rowHeight() const {
    const int content = std::max(seriesScale(49), seriesTextLine() + seriesScale(22));
    return (series_.scene() == SeriesScene::Files || series_.scene() == SeriesScene::Queue)
               ? std::max(content, seriesScale(50)) + seriesScale(6)
               : content;
  }
  int maxTableRows() const { return std::max(1, (seriesScale(326) + rowHeight() - 1) / rowHeight()); }
  int rowSpan(uint8_t i) const {
    if (series_.scene() != SeriesScene::Queue) return rowHeight();
    const auto state = series_.flow().queue.items[i].state;
    return rowHeight() - ((state == SeriesItemState::Complete || state == SeriesItemState::Unsupported ||
                           state == SeriesItemState::Canceled)
                              ? seriesScale(7)
                              : 0);
  }
  int tableHeight(uint8_t first, uint8_t count) const {
    int height = 0;
    for (uint8_t i = first; i < first + count; ++i) height += rowSpan(i);
    return height;
  }
  int sheetListTop() const {
    return series_.scene() == SeriesScene::Queue ? seriesScale(151 + (series_.flow().queue.paused ? 26 : 0))
                                                 : seriesScale(58);
  }
  int visibleRows() const {
    const auto r = seriesPanel();
    const int end = actionRect(0).y - r.y - seriesScale(6) - (series_.scene() == SeriesScene::Review ? rowHeight() : 0);
    const int available = std::min(seriesScale(326), end - sheetListTop());
    int count = 0, height = 0;
    // The approved fixed-height table retains the final title in a partial
    // row. Keep enough room for its complete native ink and six-pixel gap.
    while (scroll_ + count < rowCount() && count < maxTableRows() && available - height >= smallLine() + seriesScale(6))
      height += rowSpan(scroll_ + count++);
    return std::max(1, count);
  }
  Rect sheetRow(uint8_t i) const {
    const auto r = seriesPanel();
    return Rect{r.x + seriesScale(18), r.y + sheetListTop() + tableHeight(scroll_, i - scroll_),
                r.width - seriesScale(36), std::min(rowSpan(i), seriesScale(326) - tableHeight(scroll_, i - scroll_))};
  }
  Rect actionRect(uint8_t i) const {
    const auto r = seriesPanel();
    if (series_.scene() == SeriesScene::Notice) return BookSyncPresentation::dialogAction(chrome(), r);
    if (series_.scene() == SeriesScene::Count) {
      if (i >= 2)
        return Rect{r.x + seriesScale(22) + (i - 2) * (r.width - seriesScale(35)) / 2, r.y + seriesScale(166),
                    (r.width - seriesScale(53)) / 2, seriesScale(50)};
      return Rect{r.x + seriesScale(22) + i * (r.width - seriesScale(35)) / 2,
                  r.y + seriesScale(CROSSINK_APP_CAP_TOUCH ? 168 : 226), (r.width - seriesScale(53)) / 2,
                  seriesScale(50)};
    }
    if (series_.scene() == SeriesScene::Review) {
      const int y = r.y + r.height - seriesScale(68);
      const int gap = seriesScale(9), available = r.width - seriesScale(36) - gap;
      int firstWidth = available / 2;
      if (!CROSSINK_APP_CAP_TOUCH) {
        // The native button face and focus prefix can exceed half the row on
        // Classic. Preserve both complete action labels before splitting it.
        const int face = BookSyncPresentation::font(BookSyncPresentation::Type::SurfaceButton);
        const auto style = BookSyncPresentation::weight(BookSyncPresentation::Type::SurfaceButton);
        char focused[128];
        std::snprintf(focused, sizeof(focused), "› %s", tr(STR_SERIES_START));
        const int startWidth = renderer.getTextWidth(face, focused, style) + seriesScale(26);
        std::snprintf(focused, sizeof(focused), "› %s", tr(STR_BACK));
        const int backWidth = renderer.getTextWidth(face, focused, style) + seriesScale(26);
        firstWidth = std::min(std::max(firstWidth, startWidth), available - backWidth);
      }
      return Rect{r.x + seriesScale(18) + (i ? firstWidth + gap : 0), y, i ? available - firstWidth : firstWidth,
                  seriesScale(50)};
    }
    return Rect{r.x + seriesScale(18), r.y + r.height - seriesScale(9) - (actionCount() - i) * seriesScale(59),
                r.width - seriesScale(36), seriesScale(50)};
  }
  static bool inside(Rect r, int x, int y) { return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height; }
  const char* notice() const {
    switch (series_.flow().notice) {
      case SeriesNotice::ConnectFailed:
        return tr(STR_SERIES_CONNECT_FAILED);
      case SeriesNotice::FileUnavailable:
        return tr(STR_SERIES_FILE_UNAVAILABLE);
      case SeriesNotice::PreviewError:
        return tr(STR_SERIES_PREVIEW_ERROR);
      case SeriesNotice::Incomplete:
        return tr(STR_SERIES_INCOMPLETE_NOTICE);
      case SeriesNotice::NoEligible:
        return tr(STR_SERIES_NO_ELIGIBLE);
      default:
        return tr(STR_SERIES_UNAVAILABLE);
    }
  }
  const char* stateLabel(SeriesItemState state) const {
    switch (state) {
      case SeriesItemState::Queued:
        return tr(STR_SERIES_QUEUED);
      case SeriesItemState::Running:
        return tr(STR_SERIES_RUNNING);
      case SeriesItemState::Paused:
        return tr(STR_SERIES_PAUSED);
      case SeriesItemState::Complete:
        return tr(STR_SERIES_COMPLETE);
      case SeriesItemState::Canceled:
        return tr(STR_SERIES_CANCELED);
      case SeriesItemState::Unsupported:
        return tr(STR_SERIES_UNSUPPORTED);
      default:
        return tr(STR_SERIES_FAILED_STATUS);
    }
  }
  void sizeText(char* out, size_t capacity, uint64_t bytes, bool known, bool fileSize = true) const {
    if (!known) {
      std::snprintf(out, capacity, "%s", tr(STR_SERIES_SIZE_UNKNOWN));
      return;
    }
    const uint64_t unit = bytes >= 1073741824                                   ? 1073741824
                          : (bytes >= 1048576 || (fileSize && bytes >= 104858)) ? 1048576
                          : bytes >= 1024                                       ? 1024
                                                                                : 1;
    const char* suffix = unit == 1073741824 ? tr(STR_SERIES_GB)
                         : unit == 1048576  ? tr(STR_SERIES_MB)
                         : unit == 1024     ? tr(STR_SERIES_KB)
                                            : tr(STR_SERIES_B);
    if (bytes == unit && unit > 1)
      std::snprintf(out, capacity, tr(STR_SERIES_SIZE_DECIMAL_FORMAT), double(bytes) / unit, suffix);
    else if (bytes % unit == 0)
      std::snprintf(out, capacity, tr(STR_SERIES_SIZE_WHOLE_FORMAT), static_cast<unsigned long long>(bytes / unit),
                    suffix);
    else
      std::snprintf(out, capacity, tr(STR_SERIES_SIZE_DECIMAL_FORMAT), double(bytes) / unit, suffix);
  }
  Rect headerSearchTarget() const { return chrome().icon(); }
  void header() const {
    auto s = seriesCanvas();
    drawSeriesHeaderStatus(renderer, s.x, s.y, s.width, headerStatus_);
    s.y += seriesScale(24);
    const auto target = headerSearchTarget();
    const int cy = target.y + target.height / 2;
    const auto back = chrome().back();
    const int backX = s.x + seriesScale(16);
    renderer.drawIcon(icon_booksync_back_25.bits, backX, cy - 12, 25);
    const int backWidth = renderer.getTextWidth(BookSyncPresentation::font(BookSyncPresentation::Type::Back),
                                                tr(STR_BACK), EpdFontFamily::BOLD);
    const int titleX = s.x + seriesScale(44) + backWidth + seriesScale(16);
    BookSyncPresentation::text(renderer, chrome(), Rect{s.x + seriesScale(44), back.y, backWidth, back.height},
                               tr(STR_BACK), BookSyncPresentation::Type::Back);
    const auto titleInk = renderer.getTextVerticalBounds(titleFont(), tr(STR_SERIES_TITLE), EpdFontFamily::BOLD);
    text(Rect{titleX, cy - (titleInk.top + titleInk.bottom) / 2, target.x - titleX - seriesScale(12),
              std::max(titleLine_, titleInk.bottom)},
         tr(STR_SERIES_TITLE), true, titleFont());
    const bool focused =
        !CROSSINK_APP_CAP_TOUCH && series_.scene() == SeriesScene::Page && focus_ == series_.members().count + 1;
    BookSyncPresentation::headerAction(renderer, chrome(), nullptr, true, focused);
    renderer.drawLine(s.x, s.y + seriesScale(58), s.x + s.width, s.y + seriesScale(58));
  }
  int totalsBarY(int y) const {
    return y + std::max(renderer.getLineHeight(SERIES_NUMBER_FONT_ID), smallLine() + seriesScale(8)) + seriesScale(3);
  }
  void totals(int y) const {
    const auto s = seriesCanvas();
    const auto& plan = series_.plan();
    const uint32_t values[] = {plan.total, plan.read, plan.reading};
    const char* labels[] = {(plan.total == 1 ? tr(STR_SERIES_BOOK) : tr(STR_SERIES_BOOKS)), tr(STR_SERIES_READ),
                            tr(STR_SERIES_READING)};
    for (uint8_t i = 0; i < 3; ++i) {
      // The compact Pro/Classic stats place the reading column at logical x188.
      // Retain the existing X3 reflow and inactive sheet backdrops.
      const int readingInset = i == 2 && !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS && series_.scene() == SeriesScene::Page
                                   ? seriesScale(90) - seriesScale(82)
                                   : 0;
      const int x = s.x + seriesScale(16) + i * seriesScale(90) - readingInset;
      char n[16];
      std::snprintf(n, sizeof(n), "%lu", static_cast<unsigned long>(values[i]));
      const int width = seriesScale(90);
      int valueFont = SERIES_NUMBER_FONT_ID;
      if (renderer.getTextWidth(valueFont, n, EpdFontFamily::BOLD) > width) valueFont = UI_10_FONT_ID;
      const int valueWidth = renderer.getTextWidth(valueFont, n, EpdFontFamily::BOLD);
      const bool stacked =
          valueWidth + seriesScale(6) + renderer.getTextWidth(BOOKSYNC_CAPTION_FONT_ID, labels[i]) > width;
      text(Rect{x, y, width, seriesScale(42)}, n, true, valueFont);
      text(Rect{x + (stacked ? 0 : valueWidth + seriesScale(6)),
                y + (stacked ? renderer.getLineHeight(valueFont)
                             : renderer.getFontAscenderSize(valueFont) -
                                   renderer.getFontAscenderSize(BOOKSYNC_CAPTION_FONT_ID)),
                width - (stacked ? 0 : valueWidth + seriesScale(6)), seriesScale(24)},
           labels[i], false, BOOKSYNC_CAPTION_FONT_ID);
    }
    if (plan.progressCount && plan.total) {
      const int barY = totalsBarY(y);
      const unsigned count = std::min<uint8_t>(plan.progressCount, SeriesProgressMax);
      if (!count) return;
      const int width = (s.width - seriesScale(32)) / count;
      for (unsigned i = 0; i < count; ++i) {
        const int x = s.x + seriesScale(16) + i * width, height = seriesScale(7);
        renderer.drawRoundedRect(x, barY, width - seriesScale(3), height, 1, seriesScale(3), true);
        const auto& segment = plan.progress[i];
        const bool reading = segment.status == QueryShow::Reading || segment.status == QueryShow::Rereading;
        const int fill = segment.status == QueryShow::Finished ? width - seriesScale(3) - 2
                         : reading ? (width - seriesScale(3) - 2) * (segment.known ? segment.percent : 50) / 100
                                   : 0;
        if (fill > 0 && height > 2) renderer.fillRect(x + 1, barY + 1, fill, height - 2);
      }
    }
  }
  void page() const {
    const auto s = seriesCanvas();
    const auto& plan = series_.plan();
    const auto& members = series_.members();
    if (members.availability != Availability::Ready || !members.count) {
      const char* message = series_.loading()                                ? tr(STR_SERIES_LOADING)
                            : members.availability == Availability::NotSaved ? tr(STR_SERIES_NOT_SAVED)
                            : members.availability == Availability::Ready    ? tr(STR_SERIES_EMPTY)
                                                                             : tr(STR_SERIES_PAGE_ERROR);
      text(Rect{s.x + seriesScale(16), seriesTop() + seriesScale(36), s.width - seriesScale(32), seriesScale(40)},
           message);
      if (series_.retryEnabled()) {
        const auto retry = retryButton();
        action(retry, tr(STR_RETRY), !CROSSINK_APP_CAP_TOUCH && focus_ == 0);
      }
      return;
    }
    text(Rect{s.x + seriesScale(16), seriesTop() + seriesScale(8), s.width - seriesScale(32), seriesScale(36)},
         plan.title[0] ? plan.title.data() : tr(STR_SERIES_TITLE), true, titleFont());
    const char* subtitle = plan.membershipIncomplete ? tr(STR_SERIES_MEMBERSHIP_INCOMPLETE)
                           : plan.offline            ? tr(STR_SERIES_OFFLINE_CACHED)
                           : plan.remainingSaved     ? tr(STR_SERIES_REMAINING_SAVED)
                           : !plan.deviceKnown       ? tr(STR_SERIES_DEVICE_UNKNOWN)
                                                     : plan.author.data();
    text(Rect{s.x + seriesScale(16), seriesTop() + seriesScale(44), s.width - seriesScale(32), seriesScale(24)},
         subtitle, false, BOOKSYNC_CAPTION_FONT_ID);
    if (plan.countsKnown || plan.availability == Availability::Ready) totals(seriesTop() + seriesScale(72));
    const Rect card{s.x + seriesScale(16), cardTop(), s.width - seriesScale(32),
                    cardButtonY() + seriesScale(60) - cardTop()};
    outline(card);
    char title[96];
    if (plan.count)
      std::snprintf(title, sizeof(title), tr(STR_SERIES_NEXT_TITLE_FORMAT), unsigned(plan.count));
    else
      std::snprintf(title, sizeof(title), "%s", tr(STR_SERIES_QUEUE));
    text(Rect{card.x + seriesScale(12), card.y + seriesScale(23), card.width - seriesScale(60), seriesTextLine()},
         title, true);
    // The approved card's download icon stays at its top right.
    renderer.drawIcon(icon_booksync_download_23.bits, card.x + card.width - seriesScale(38), card.y + seriesScale(24),
                      23);
    const char* summary = plan.count                  ? tr(STR_SERIES_KEEP_READY)
                          : plan.membershipIncomplete ? tr(STR_SERIES_MEMBERSHIP_INCOMPLETE)
                          : !plan.deviceKnown         ? tr(STR_SERIES_DEVICE_UNKNOWN)
                          : plan.count                ? tr(STR_SERIES_KEEP_READY)
                          : plan.earlierKnown         ? tr(STR_SERIES_EARLIER_PENDING)
                          : plan.remainingSaved       ? tr(STR_SERIES_REMAINING_SAVED)
                                                      : tr(STR_SERIES_NO_REMAINING);
    // Saved/unknown cards use body copy; the next-book card uses a small caption.
    const bool bodySummary = !plan.count && (plan.remainingSaved || !plan.deviceKnown);
    text(Rect{card.x + seriesScale(12), card.y + seriesTextLine() + seriesScale(bodySummary ? 54 : 43),
              card.width - seriesScale(24), seriesScale(28)},
         summary, false, bodySummary ? BOOKSYNC_BODY_FONT_ID : BOOKSYNC_CAPTION_FONT_ID);
    for (uint8_t i = 0; i < std::min<uint8_t>(plan.count, 3); ++i) {
      if (plan.next[i].positionKnown) {
        char number[24];
        std::snprintf(number, sizeof(number), "%.6g", plan.next[i].position);
        std::snprintf(title, sizeof(title), tr(STR_SERIES_PAIR_FORMAT), number, plan.next[i].book.title.data());
      } else
        std::snprintf(title, sizeof(title), "%s", plan.next[i].book.title.data());
      text(Rect{card.x + seriesScale(12), cardListTop() + i * cardTitleStep(), card.width - seriesScale(24),
                smallLine()},
           title, true, BOOKSYNC_LABEL_FONT_ID);
    }
    const auto d = downloadButton();
    action(d,
           plan.membershipIncomplete    ? tr(STR_SERIES_MEMBERSHIP_INCOMPLETE)
           : !series_.downloadEnabled() ? tr(STR_SERIES_UNAVAILABLE_SOURCE)
           : plan.count                 ? tr(STR_SERIES_DOWNLOAD_NEXT)
                                        : tr(STR_SERIES_DOWNLOADS_MORE),
           !CROSSINK_APP_CAP_TOUCH && series_.scene() == SeriesScene::Page && focus_ == 0, !series_.downloadEnabled());
    text(Rect{s.x + seriesScale(16), membersY(), seriesScale(130), memberLine_}, tr(STR_SERIES_MEMBERS), true,
         memberFont());
    char range[72];
    std::snprintf(range, sizeof(range), tr(STR_SERIES_RANGE_FORMAT), static_cast<unsigned long>(series_.offset() + 1),
                  static_cast<unsigned long>(series_.offset() + members.count),
                  static_cast<unsigned long>(members.matchedBooks));
    const int rangeWidth = renderer.getTextWidth(BOOKSYNC_CAPTION_FONT_ID, range);
    text(Rect{s.x + s.width - seriesScale(16) - rangeWidth,
              membersY() + renderer.getFontAscenderSize(memberFont()) -
                  renderer.getFontAscenderSize(BOOKSYNC_CAPTION_FONT_ID),
              rangeWidth, smallLine()},
         range, false, BOOKSYNC_CAPTION_FONT_ID);
    int numberWidth = 25;
    for (uint8_t i = 0; i < std::min<uint16_t>(members.count, 3); ++i) {
      char number[24];
      if (members.entries[i].seriesPositionKnown)
        std::snprintf(number, sizeof(number), "%.6g", members.entries[i].seriesPosition);
      else
        std::snprintf(number, sizeof(number), "–");
      numberWidth = std::max(numberWidth, renderer.getTextWidth(memberFont(), number, EpdFontFamily::BOLD));
    }
    for (uint8_t i = 0; i < std::min<uint16_t>(members.count, 3); ++i) {
      const auto r = pageRow(i);
      const auto& row = members.entries[i];
      if (!CROSSINK_APP_CAP_TOUCH && memberFocus_ == i + 1) outline(r, 2);
      renderer.drawLine(r.x, r.y + r.height, r.x + r.width, r.y + r.height);
      char number[24];
      if (row.seriesPositionKnown)
        std::snprintf(number, sizeof(number), "%.6g", row.seriesPosition);
      else
        std::snprintf(number, sizeof(number), "–");
      const auto numberInk = renderer.getTextVerticalBounds(memberFont(), number, EpdFontFamily::BOLD);
      text(
          Rect{r.x + seriesScale(4), r.y + (r.height - numberInk.bottom - numberInk.top) / 2, numberWidth, memberLine_},
          number, true, memberFont());
      int left = r.x + seriesScale(4) + numberWidth + 10;
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
      const Rect c{left, r.y + (r.height - seriesScale(72)) / 2, seriesScale(48), seriesScale(72)};
      coverRects_[i] = c;
      if (references_[i].id)
        paintMemberCover(c, i, GfxRenderer::BW);
      else
        renderer.drawRect(c.x, c.y, c.width, c.height);
      left += c.width + 10;
#endif
      const int width = r.x + r.width - left - seriesScale(6);
      const bool reading = row.status == QueryShow::Reading || row.status == QueryShow::Rereading;
      const int titleY = r.y + (r.height - memberTextHeight(reading)) / 2;
      const int publisherY = titleY + memberLine_ + seriesScale(4);
      const int stateY = publisherY + renderer.getLineHeight(BOOKSYNC_CAPTION_FONT_ID) + seriesScale(4);
      text(Rect{left, titleY, width, memberLine_}, row.book.title.data(), true, memberFont());
      text(Rect{left, publisherY, width, captionLine_}, row.label.data(), false, BOOKSYNC_CAPTION_FONT_ID);
      const char* status = row.status == QueryShow::Finished ? tr(STR_SERIES_READ_STATUS)
                           : (row.status == QueryShow::Reading || row.status == QueryShow::Rereading)
                               ? tr(STR_SERIES_READING)
                           : row.onDevice == QueryTruth::Yes ? tr(STR_SERIES_ON_DEVICE)
                           : row.onDevice == QueryTruth::No  ? tr(STR_SERIES_ON_SERVER)
                                                             : tr(STR_SERIES_UNKNOWN);
      const bool progressKnown = reading && (row.book.progressKnown || (row.book.readingKnown && row.book.pages));
      const auto percentage =
          progressKnown ? (row.book.progressKnown
                               ? row.book.progressPercent
                               : uint8_t(uint64_t(row.book.page < row.book.pages ? row.book.page : row.book.pages) *
                                         100 / (row.book.pages ? row.book.pages : 1)))
                        : 0;
      if (progressKnown) {
        std::snprintf(title, sizeof(title), tr(STR_SERIES_PROGRESS_FORMAT), unsigned(percentage),
                      tr(STR_SERIES_READING));
        status = title;
      }
      text(Rect{left, stateY, width, captionLine_}, status, false, BOOKSYNC_CAPTION_FONT_ID);
      if (reading) {
        const int bar = std::min(width, seriesScale(110)), height = std::max(3, seriesScale(4));
        const int y = stateY + captionLine_ + 6;
        renderer.drawRect(left, y, bar, height);
        if (percentage && bar > 2 && height > 2)
          renderer.fillRect(left + 1, y + 1, (bar - 2) * percentage / 100, height - 2);
      }
    }
  }
  const char* actionLabel(uint8_t i, char* buffer, size_t capacity) const {
    switch (series_.scene()) {
      case SeriesScene::Preview:
        if (i == 0) {
          if (series_.flow().online) return tr(STR_SERIES_REVIEW_FILES);
          std::snprintf(buffer, capacity, tr(STR_SERIES_CONNECT_FORMAT), unsigned(series_.flow().plan.count));
          return buffer;
        }
        if (i == 1) return tr(STR_SERIES_CHANGE_NUMBER);
        if (i == 2 && series_.flow().plan.earlierKnown) {
          std::snprintf(buffer, capacity, tr(STR_SERIES_EARLIER_FORMAT), series_.flow().plan.earlier.book.title.data());
          return buffer;
        }
        return tr(STR_CANCEL);
      case SeriesScene::Review:
        return i == 0 ? tr(STR_SERIES_START) : tr(STR_BACK);
      case SeriesScene::Count:
        return i == 0 ? tr(STR_BACK) : i == 1 ? tr(STR_SERIES_REVIEW) : i == 2 ? tr(STR_SERIES_FEWER) : tr(STR_MORE);
      case SeriesScene::Files:
        return tr(STR_CANCEL);
      case SeriesScene::Queue:
        if (series_.flow().queue.paused && i == 0)
          return series_.flow().online ? tr(STR_SERIES_RESUME) : tr(STR_SERIES_CONNECT_RESUME);
        if (!series_.flow().queue.complete && i == unsigned(series_.flow().queue.paused))
          return tr(STR_SERIES_CANCEL_REMAINING);
        return tr(STR_BACK);
      default:
        return tr(STR_BACK);
    }
  }
  unsigned controlCount() const {
    if (series_.scene() == SeriesScene::Count) return actionCount();
    return series_.scene() == SeriesScene::Page ? series_.members().count + 2 : rowCount() + actionCount();
  }
  // Read-only rows remain navigable so button users can scroll every item.
  // activate() and the controller independently reject disabled row actions.
  bool focusable(uint8_t control) const { return control < controlCount(); }
  uint8_t firstFocus() const {
    if (series_.scene() == SeriesScene::Count) return 0;
    if (series_.scene() == SeriesScene::Page)
      return series_.members().count && !series_.plan().remainingSaved && series_.plan().deviceKnown ? 1 : 0;
    if (series_.scene() == SeriesScene::Preview || series_.scene() == SeriesScene::Review) return rowCount();
    // Canceling pending work is destructive: keep the initial choice on Back.
    if (series_.scene() == SeriesScene::Queue) return controlCount() - 1;
    return 0;
  }
  void alignFocusScroll() {
    if (focus_ < rowCount()) {
      if (focus_ < scroll_) scroll_ = focus_;
      if (focus_ >= scroll_ + visibleRows()) scroll_ = focus_ - visibleRows() + 1;
    }
  }
  void moveFocus(int direction) {
    const int next = int(focus_) + direction;
    if (next >= 0 && unsigned(next) < controlCount()) focus_ = next;
    alignFocusScroll();
  }
  void activate(uint8_t control) {
    const auto count = rowCount();
    if (series_.scene() == SeriesScene::Page) {
      if (control == 0) {
        if (series_.retryEnabled())
          series_.retrySeriesPage();
        else if (!series_.members().count)
          series_.backSeries();
        else
          series_.downloadSeries();
      } else if (control <= series_.members().count)
        series_.openSeriesBook(control - 1);
      else
        series_.searchSeries();
      return;
    }
    if (series_.scene() == SeriesScene::Count) {
      if (control == 0)
        series_.backSeries();
      else if (control == 1)
        series_.submitSeriesCount();
      else
        series_.stepSeriesCount(control == 2 ? -1 : 1);
      return;
    }
    if (control < count) {
      if (series_.scene() == SeriesScene::Files) series_.chooseSeriesFile(control);
      if (series_.scene() == SeriesScene::Queue) series_.cancelSeriesRow(control);
      return;
    }
    const uint8_t action = control - count;
    switch (series_.scene()) {
      case SeriesScene::Preview:
        if (action == 0)
          series_.reviewSeries();
        else if (action == 1)
          series_.changeSeriesCount();
        else if (action == 2 && series_.flow().plan.earlierKnown)
          series_.earlierSeriesGap();
        else
          series_.backSeries();
        break;
      case SeriesScene::Review:
        if (action == 0)
          series_.startSeriesFiles();
        else
          series_.backSeries();
        break;
      case SeriesScene::Queue:
        if (series_.flow().queue.paused && action == 0)
          series_.resumeSeriesQueue();
        else if (!series_.flow().queue.complete && action == unsigned(series_.flow().queue.paused))
          series_.cancelSeriesRemaining();
        else
          series_.backSeries();
        break;
      default:
        series_.backSeries();
        break;
    }
  }
  void sheet() const {
    const auto r = seriesPanel();
    const bool panelShadow = series_.scene() != SeriesScene::Count;
    const int radius = CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS ? 0 : seriesScale(13);
    if (panelShadow) {
      // F36c's shared dialog has a 0px / 3px / #0003 shadow. Use the same
      // ordered gray raster as cover tiles; preserve it in both gray planes.
      const int offset = seriesScale(3);
      const Rect shadow{r.x, r.y + offset, r.width, r.height};
      for (int y = r.y + r.height - radius; y < r.y + r.height + offset; ++y)
        for (int x = r.x; x < r.x + r.width; ++x)
          if (BookSyncPresentation::containsRoundedPixel(shadow, radius, x, y) &&
              !BookSyncPresentation::containsRoundedPixel(r, radius, x, y))
            renderer.drawPixel(x, y, cover::ditherBlack(204, x, y + ((x >> 2) & 3)));
      renderer.fillRoundedRect(r.x, r.y, r.width, r.height, radius, Color::White);
    } else {
      renderer.fillRect(r.x, r.y, r.width, r.height, false);
    }
    if (series_.scene() == SeriesScene::Notice)
      renderer.drawRoundedRect(r.x, r.y, r.width, r.height, 1,
                               CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS ? 0 : seriesScale(13), true);
    else if (series_.scene() != SeriesScene::Count)
      renderer.drawRoundedRect(r.x, r.y, r.width, r.height, 2, radius, true);
    char buffer[160];
    const auto& f = series_.flow();
    const char* title = tr(STR_SERIES_QUEUE);
    switch (series_.scene()) {
      case SeriesScene::Queue:
        std::snprintf(buffer, sizeof(buffer), tr(STR_SERIES_QUEUE_TITLE_FORMAT), f.queue.saved, f.queue.skipped,
                      f.queue.failed, f.queue.count);
        title = buffer;
        break;
      case SeriesScene::Preview:
        std::snprintf(buffer, sizeof(buffer), tr(STR_SERIES_PREVIEW_FORMAT), unsigned(f.plan.requested),
                      unsigned(f.plan.count));
        title = buffer;
        break;
      case SeriesScene::Files:
        std::snprintf(buffer, sizeof(buffer), tr(STR_SERIES_CHOOSE_FORMAT), f.plan.next[f.fileRow].book.title.data());
        title = buffer;
        break;
      case SeriesScene::Review:
        std::snprintf(buffer, sizeof(buffer),
                      (f.plan.count == 1 ? tr(STR_SERIES_REVIEW_ONE_FORMAT) : tr(STR_SERIES_REVIEW_FORMAT)),
                      unsigned(f.plan.count));
        title = buffer;
        break;
      case SeriesScene::Count:
        title = tr(STR_SERIES_COUNT);
        break;
      case SeriesScene::Notice:
        if (f.notice == SeriesNotice::FileUnavailable && f.plan.next[f.fileRow].book.title[0]) {
          std::snprintf(buffer, sizeof(buffer), tr(STR_SERIES_PAIR_FORMAT), f.plan.next[f.fileRow].book.title.data(),
                        notice());
          title = buffer;
        } else
          title = notice();
        break;
      default:
        break;
    }
    if (series_.scene() == SeriesScene::Notice)
      BookSyncPresentation::paragraph(renderer, chrome(), BookSyncPresentation::dialogTitle(chrome(), r), title,
                                      BookSyncPresentation::Type::Dialog);
    else if (series_.scene() == SeriesScene::Count)
      wrapped(Rect{r.x + seriesScale(22), r.y + seriesScale(30), r.width - seriesScale(70), seriesScale(68)}, title, 2,
              true, titleFont());
    else
      wrapped(Rect{r.x + seriesScale(18), r.y + seriesScale(18), r.width - seriesScale(56),
                   series_.scene() == SeriesScene::Notice ? r.height - seriesScale(90) : seriesScale(68)},
              title, series_.scene() == SeriesScene::Notice ? 8 : 2, true, titleFont());
    renderer.drawIcon(
        series_.scene() == SeriesScene::Notice ? icon_booksync_warning_23.bits : icon_booksync_download_23.bits,
        r.x + r.width - seriesScale(43), r.y + seriesScale(series_.scene() == SeriesScene::Count ? 30 : 18), 23);
    if (series_.scene() == SeriesScene::Count) {
      const Rect field{r.x + seriesScale(22), r.y + seriesScale(80), r.width - seriesScale(44), seriesScale(74)};
      renderer.drawRect(field.x, field.y, field.width, field.height, 1, true);
#if !CROSSINK_APP_CAP_TOUCH
      renderer.drawRect(field.x - seriesScale(5), field.y - seriesScale(5), field.width + seriesScale(10),
                        field.height + seriesScale(10), 2, true);
#endif
      const int numberWidth = renderer.getTextWidth(SERIES_NUMBER_FONT_ID, series_.countText());
      const auto numberInk = renderer.getTextVerticalBounds(SERIES_NUMBER_FONT_ID, series_.countText());
      text(Rect{field.x + (field.width - numberWidth) / 2,
                field.y + (field.height - numberInk.top - numberInk.bottom) / 2, numberWidth,
                renderer.getLineHeight(SERIES_NUMBER_FONT_ID)},
           series_.countText(), false, SERIES_NUMBER_FONT_ID);
#if CROSSINK_APP_CAP_TOUCH
      renderer.drawLine(r.x, bottom() - seriesScale(231), r.x + r.width - 1, bottom() - seriesScale(231));
      static const char* digits[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", nullptr, "0", nullptr};
      for (uint8_t i = 0; i < 12; ++i) {
        const auto k = keyRect(i);
        renderer.drawRoundedRect(k.x, k.y, k.width, k.height, 1, seriesScale(5), true);
        if (i == 9) {
          const int x = k.x + k.width / 2 - seriesScale(10), y = k.y + k.height / 2;
          renderer.drawLine(x - seriesScale(8), y, x, y - seriesScale(9));
          renderer.drawLine(x - seriesScale(8), y, x, y + seriesScale(9));
          renderer.drawLine(x, y - seriesScale(9), x + seriesScale(22), y - seriesScale(9));
          renderer.drawLine(x, y + seriesScale(9), x + seriesScale(22), y + seriesScale(9));
          renderer.drawLine(x + seriesScale(22), y - seriesScale(9), x + seriesScale(22), y + seriesScale(9));
          renderer.drawLine(x + seriesScale(5), y - seriesScale(5), x + seriesScale(15), y + seriesScale(5));
          renderer.drawLine(x + seriesScale(15), y - seriesScale(5), x + seriesScale(5), y + seriesScale(5));
        } else if (i == 11) {
          const int x = k.x + k.width / 2, y = k.y + k.height / 2;
          renderer.drawLine(x - seriesScale(8), y, x - seriesScale(2), y + seriesScale(6), 2);
          renderer.drawLine(x - seriesScale(2), y + seriesScale(6), x + seriesScale(9), y - seriesScale(8), 2);
        } else {
          // Numeric action keys use the retained bold face; Value has only regular.
          const int width = renderer.getTextWidth(BOOKSYNC_BACK_FONT_ID, digits[i], EpdFontFamily::BOLD);
          const auto ink = renderer.getTextVerticalBounds(BOOKSYNC_BACK_FONT_ID, digits[i], EpdFontFamily::BOLD);
          text(Rect{k.x + (k.width - width) / 2, k.y + (k.height - ink.top - ink.bottom) / 2, width, memberLine_},
               digits[i], true, BOOKSYNC_BACK_FONT_ID);
        }
      }
#endif
    }
    if (series_.scene() == SeriesScene::Queue) {
      const uint8_t counts[] = {f.queue.saved, f.queue.skipped, f.queue.failed};

      const char* labels[] = {tr(STR_SERIES_SAVED), tr(STR_SERIES_SKIPPED), tr(STR_SERIES_FAILED),
                              tr(STR_SERIES_REQUESTED)};
      for (uint8_t i = 0; i < 4; ++i) {
        const int width = (r.width - seriesScale(36)) / 4;
        const int x = r.x + seriesScale(18) + i * width;
        char number[8];
        std::snprintf(number, sizeof(number), "%u", i == 3 ? f.queue.count : counts[i]);
        text(Rect{x, r.y + seriesScale(85), width, renderer.getLineHeight(SERIES_NUMBER_FONT_ID)}, number, true,
             SERIES_NUMBER_FONT_ID);
        text(Rect{x, r.y + seriesScale(CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS ? 131 : 125), width, smallLine()},
             labels[i], false, BOOKSYNC_CAPTION_FONT_ID);
      }
    }
    if (series_.scene() == SeriesScene::Queue && f.queue.paused) {
      text(Rect{r.x + seriesScale(18), r.y + seriesScale(148), r.width - seriesScale(36), smallLine()},
           !f.online                ? tr(STR_SERIES_QUEUE_OFFLINE)
           : series_.signInNeeded() ? tr(STR_SERIES_QUEUE_AUTH)
                                    : tr(STR_SERIES_QUEUE_RETAINED),
           false, BOOKSYNC_CAPTION_FONT_ID);
    }
    const auto rows = rowCount();
    for (uint8_t i = scroll_; i < rows && i < scroll_ + visibleRows(); ++i) {
      const auto row = sheetRow(i);
      const char* titleText = f.plan.next[i].book.title.data();
      if (series_.scene() == SeriesScene::Files)
        titleText = f.files[i].label.data();
      else if (series_.scene() == SeriesScene::Queue)
        titleText = f.queue.items[i].title.data();
      if (series_.scene() == SeriesScene::Preview && f.plan.next[i].positionKnown) {
        char number[24];
        std::snprintf(number, sizeof(number), "%.6g", f.plan.next[i].position);
        std::snprintf(buffer, sizeof(buffer), tr(STR_SERIES_PAIR_FORMAT), number, titleText);
        titleText = buffer;
      }
      const bool choice =
          series_.scene() == SeriesScene::Files ||
          (series_.scene() == SeriesScene::Queue && f.queue.items[i].state != SeriesItemState::Complete &&
           f.queue.items[i].state != SeriesItemState::Unsupported &&
           f.queue.items[i].state != SeriesItemState::Canceled);
      const int contentHeight = row.height - (choice ? seriesScale(6) : 0);
      if (!choice && !CROSSINK_APP_CAP_TOUCH && focus_ == i)
        renderer.drawRoundedRect(row.x, row.y, row.width, contentHeight, 2,
                                 CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS ? 0 : seriesScale(6), true);
      char itemTitle[160];
      std::snprintf(itemTitle, sizeof(itemTitle), "%s", titleText);
      if (series_.scene() == SeriesScene::Review && f.review[i].supported)
        std::snprintf(itemTitle, sizeof(itemTitle), tr(STR_SERIES_PAIR_FORMAT), titleText, f.review[i].label.data());
      if (series_.scene() == SeriesScene::Preview)
        sizeText(buffer, sizeof(buffer), f.review[i].bytes, f.review[i].sizeKnown);
      else if (series_.scene() == SeriesScene::Files)
        sizeText(buffer, sizeof(buffer), f.files[i].bytes, f.files[i].sizeKnown);
      else if (series_.scene() == SeriesScene::Review) {
        if (!f.review[i].supported)
          std::snprintf(buffer, sizeof(buffer), "%s", tr(STR_SERIES_NO_FILE));
        else
          sizeText(buffer, sizeof(buffer), f.review[i].bytes, f.review[i].sizeKnown);
      } else {
        const auto& item = f.queue.items[i];
        char progress[64];
        const auto* state = item.error == DownloadError::NoSpace ? tr(STR_SERIES_CARD_FULL) : stateLabel(item.state);
        if (item.state == SeriesItemState::Running && i == f.queue.active) {
          if (f.queue.totalKnown && f.queue.total)
            std::snprintf(progress, sizeof(progress), tr(STR_SERIES_PERCENT_FORMAT),
                          unsigned(std::min<uint64_t>(100, f.queue.received * 100 / f.queue.total)));
          else {
            char received[40];
            sizeText(received, sizeof(received), f.queue.received, true, false);
            std::snprintf(progress, sizeof(progress), tr(STR_SERIES_RECEIVED_FORMAT), received);
          }
          state = progress;
        }
        // Android retains the Cancel label on canceled rows; activation stays disabled.
        if (item.cancelable || item.state == SeriesItemState::Canceled)
          std::snprintf(buffer, sizeof(buffer), tr(STR_SERIES_CANCEL_SUFFIX_FORMAT), state);
        else
          std::snprintf(buffer, sizeof(buffer), "%s", state);
      }
      if (choice) {
        // File/queue choices are compact table rows in F36c, not action pills.
        renderer.drawRoundedRect(row.x, row.y, row.width, contentHeight, !CROSSINK_APP_CAP_TOUCH && focus_ == i ? 2 : 1,
                                 CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS ? 0 : seriesScale(6), true);
      }
      const int detailWidth = std::min(row.width * 55 / 100, renderer.getTextWidth(BOOKSYNC_CAPTION_FONT_ID, buffer));
      // CSS clips the last row without re-centering its contents in the
      // remaining viewport slice. Keep full-row alignment for long previews.
      const bool clippedPreview =
          !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS && series_.scene() == SeriesScene::Preview && rowCount() > 3;
      const int textY = row.y + ((clippedPreview ? rowSpan(i) : contentHeight) - smallLine()) / 2;
      text(Rect{row.x + seriesScale(5), textY, row.width - detailWidth - seriesScale(22), smallLine()}, itemTitle, true,
           BOOKSYNC_LABEL_FONT_ID);
      text(Rect{row.x + row.width - seriesScale(5) - detailWidth,
                textY + renderer.getFontAscenderSize(BOOKSYNC_LABEL_FONT_ID) -
                    renderer.getFontAscenderSize(BOOKSYNC_CAPTION_FONT_ID),
                detailWidth, smallLine()},
           buffer, false, BOOKSYNC_CAPTION_FONT_ID);
      // A partial CSS row has its border below the table viewport; do not
      // move that border upward to the clipped slice's bottom edge.
      if (!choice && !(clippedPreview && row.height < rowSpan(i)))
        renderer.drawLine(row.x, row.y + row.height - seriesScale(2), row.x + row.width,
                          row.y + row.height - seriesScale(2));
    }
    if (series_.scene() == SeriesScene::Review) {
      const auto a = actionRect(0);
      const int y = a.y - rowHeight() - seriesScale(14) + (rowHeight() - memberLine_) / 2;
      text(Rect{r.x + seriesScale(18), y, r.width / 3, memberLine_}, tr(STR_SERIES_DESTINATION), true, memberFont());
      const char* destination = f.review[0].destination.data();
      const int valueWidth = std::min(r.width * 55 / 100, renderer.getTextWidth(BOOKSYNC_CAPTION_FONT_ID, destination));
      text(Rect{r.x + r.width - seriesScale(23) - valueWidth,
                y + renderer.getFontAscenderSize(memberFont()) - renderer.getFontAscenderSize(BOOKSYNC_CAPTION_FONT_ID),
                valueWidth, captionLine_},
           destination, false, BOOKSYNC_CAPTION_FONT_ID);
      renderer.drawLine(r.x + seriesScale(18), a.y - seriesScale(16), r.x + r.width - seriesScale(18),
                        a.y - seriesScale(16));
    }
    for (uint8_t i = 0; i < actionCount(); ++i) {
      const auto a = actionRect(i);
      action(a, actionLabel(i, buffer, sizeof(buffer)), !CROSSINK_APP_CAP_TOUCH && focus_ == rows + i);
    }
  }
  void paintMemberCover(Rect c, unsigned i, GfxRenderer::RenderMode mode) const {
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
    for (int y = 0; y < c.height; ++y)
      for (int x = 0; x < c.width; ++x) {
        const unsigned sx = x * 48 / c.width, sy = y * 72 / c.height;
        const uint8_t level = (covers_[i][sy * 12 + sx / 4] >> (6 - 2 * (sx % 4))) & 3;
        if (mode == GfxRenderer::BW) {
          if (level < (series_.scene() == SeriesScene::Page ? 3 : 2)) renderer.drawPixel(c.x + x, c.y + y);
        } else {
          const auto pixel =
              grayPlanePixel(level, mode == GfxRenderer::GRAYSCALE_MSB, renderer.grayPlanesAreAbsolute());
          renderer.drawPixel(c.x + x, c.y + y, pixel.write ? pixel.black : true);
        }
      }
#endif
  }
  bool prepareCovers() {
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
    if (!painted_ || series_.scene() != SeriesScene::Page) return false;
    bool changed = false;
    for (uint8_t i = 0; i < std::min<uint16_t>(series_.members().count, 3); ++i) {
      const auto key = series_.members().entries[i].book.key;
      if (!(keys_[i] == key)) {
        keys_[i] = key;
        references_[i] = {};
        covers_[i].fill(0xff);
      }
      library_.requestCover(key);
      const auto reference = library_.coverReference(key);
      if (reference.id && !(reference == references_[i]) && library_.readGrayscaleCover(reference, bitmap_) &&
          bitmap_.width && bitmap_.height && bitmap_.width <= CoverWidth && bitmap_.height <= CoverHeight) {
        covers_[i].fill(0xff);
        for (unsigned y = 0; y < 72; ++y)
          for (unsigned x = 0; x < 48; ++x) {
            const auto gray = cover::gray(bitmap_, x, y, cover::Size{48, 72});
            const uint8_t level = gray < 128 ? 0 : gray < 245 ? 2 : 3;
            auto& byte = covers_[i][y * 12 + x / 4];
            const unsigned shift = 6 - 2 * (x % 4);
            byte = (byte & ~(3 << shift)) | (level << shift);
          }
        references_[i] = reference;
        changed = true;
      }
    }
    return changed;
#else
    return false;
#endif
  }

 public:
  SeriesActivity(GfxRenderer& renderer, MappedInputManager& input, Library& library, const char* key, BookKey current,
                 bool known)
      : Activity("BookSyncSeries", renderer, input), library_(library), series_(library) {
    if (key && std::strlen(key) < initial_.key.size()) std::strcpy(initial_.key.data(), key);
    initial_.current = current;
    initial_.currentKnown = known;
  }
  void onEnter() override {
#ifdef SIMULATOR
    scenarioActivity = this;
#endif
    firstPageStarted_ = millis();
    Activity::onEnter();
    const auto baseDone = millis();
    headerStatus_ = readSeriesHeaderStatus(library_);
    // Nominal advance can omit a descender pixel; reserve the measured glyph band.
    const auto measuredLine = [&](int font) {
      GfxRenderer::TextVerticalBounds body, extent;
      const bool measured = renderer.getLatinBodyBounds(font, body, extent);
      return std::max(renderer.getLineHeight(font), measured ? extent.bottom : 0);
    };
    textLine_ = measuredLine(textFont());
    smallLine_ = measuredLine(BOOKSYNC_LABEL_FONT_ID);
    captionLine_ = measuredLine(BOOKSYNC_CAPTION_FONT_ID);
    memberLine_ = std::max(measuredLine(memberFont()),
                           renderer.getTextVerticalBounds(memberFont(), "Hg", EpdFontFamily::BOLD).bottom);
    titleLine_ = measuredLine(titleFont());
    const auto metricsDone = millis();
    LOG_INF("BSS", "Series screen workspace=%u bytes", unsigned(sizeof(SeriesActivity)));
    series_.enterSeries(initial_.key.data(), initial_.current, initial_.currentKnown);
    series_.pollSeries();
    focus_ = firstFocus();
    firstSetupMs_ = millis() - firstPageStarted_;
    LOG_INF("BSLIST", "SeriesSetup baseMs=%u metricsMs=%u queryMs=%u", unsigned(baseDone - firstPageStarted_),
            unsigned(metricsDone - baseDone), unsigned(millis() - metricsDone));
    requestUpdate();
  }
  void onExit() override {
#ifdef SIMULATOR
    if (scenarioActivity == this) scenarioActivity = nullptr;
#endif
    series_.leaveSeries();
    Activity::onExit();
  }
  void loop() override {
    RenderLock lock;
    const auto status = readSeriesHeaderStatus(library_);
    bool changed = status != headerStatus_;
    headerStatus_ = status;
    const auto previous = series_.scene();
    const auto previousFile = series_.flow().fileRow;
    const auto previousMembers = series_.members().count;
    const auto now = millis();
    if (now - lastPoll_ >= 1000 || series_.pending() || series_.loading()) {
      lastPoll_ = now;
      changed = series_.pollSeries() || changed;
    }
    changed = prepareCovers() || changed;
    int x = 0, y = 0;
    const bool tapped = mappedInput.wasScreenTapped(x, y);
    const auto s = seriesCanvas();
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
        (tapped && inside(Rect{s.x, s.y + seriesScale(16), seriesScale(100), seriesScale(58)}, x, y))) {
      series_.backSeries();
      changed = true;
    } else if (series_.scene() == SeriesScene::Count) {
      if (mappedInput.wasReleased(MappedInputManager::Button::Left) ||
          mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
        moveFocus(-1);
        changed = true;
      }
      if (mappedInput.wasReleased(MappedInputManager::Button::Right) ||
          mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) {
        moveFocus(1);
        changed = true;
      }
      if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
        activate(focus_);
        changed = true;
      }
      if (tapped) {
        for (uint8_t i = 0; i < actionCount(); ++i)
          if (inside(actionRect(i), x, y)) {
            activate(i);
            changed = true;
          }
#if CROSSINK_APP_CAP_TOUCH
        for (uint8_t i = 0; i < 12; ++i)
          if (inside(keyRect(i), x, y)) {
            if (i == 9)
              series_.eraseSeriesCount();
            else if (i == 11)
              series_.submitSeriesCount();
            else
              series_.appendSeriesCount(i == 10 ? '0' : char('1' + i));
            changed = true;
          }
#endif
      }
    } else {
      if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) {
        moveFocus(1);
        changed = true;
      }
      if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
        moveFocus(-1);
        changed = true;
      }
      if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
        activate(focus_);
        changed = true;
      }
      if (series_.scene() == SeriesScene::Page) {
        if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
          series_.nextSeriesPage(-1);
          changed = true;
        }
        if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
          series_.nextSeriesPage(1);
          changed = true;
        }
        if (tapped) {
          if (inside(headerSearchTarget(), x, y)) series_.searchSeries();
          if (inside(downloadButton(), x, y)) activate(0);
          if (inside(Rect{s.x, bottom(), seriesScale(80), seriesScale(50)}, x, y)) series_.nextSeriesPage(-1);
          char range[72];
          std::snprintf(range, sizeof(range), tr(STR_SERIES_RANGE_FORMAT),
                        static_cast<unsigned long>(series_.offset() + 1),
                        static_cast<unsigned long>(series_.offset() + series_.members().count),
                        static_cast<unsigned long>(series_.members().matchedBooks));
          const int nextX =
              s.x + seriesScale(16) + renderer.getTextWidth(BOOKSYNC_CAPTION_FONT_ID, range) + seriesScale(12);
          if (inside(Rect{nextX, bottom(), seriesScale(50), seriesScale(37)}, x, y)) series_.nextSeriesPage(1);
          if (series_.retryEnabled() && inside(retryButton(), x, y)) series_.retrySeriesPage();
          for (uint8_t i = 0; i < std::min<uint16_t>(series_.members().count, 3); ++i)
            if (inside(pageRow(i), x, y)) activate(i + 1);
          changed = true;
        }
      } else if (tapped) {
        for (uint8_t i = scroll_; i < rowCount() && i < scroll_ + visibleRows(); ++i)
          if (inside(sheetRow(i), x, y)) {
            activate(i);
            changed = true;
          }
        for (uint8_t i = 0; i < actionCount(); ++i)
          if (inside(actionRect(i), x, y)) {
            activate(rowCount() + i);
            changed = true;
          }
      }
    }
#if CROSSINK_APP_CAP_TOUCH
    if (series_.scene() != SeriesScene::Page && series_.scene() != SeriesScene::Count) {
      const auto swipe = mappedInput.wasSwipe();
      if (swipe == MappedInputManager::SwipeDir::Up && scroll_ + visibleRows() < rowCount()) {
        ++scroll_;
        changed = true;
      }
      if (swipe == MappedInputManager::SwipeDir::Down && scroll_) {
        --scroll_;
        changed = true;
      }
    }
#endif
    if (previous != series_.scene() || !focusable(focus_) ||
        (series_.scene() == SeriesScene::Page && !previousMembers && series_.members().count) ||
        (series_.scene() == SeriesScene::Files && previousFile != series_.flow().fileRow)) {
      focus_ = firstFocus();
      scroll_ = 0;
      alignFocusScroll();
      changed = true;
    }
    if (series_.scene() == SeriesScene::Page && focus_ > 0 && focus_ <= series_.members().count) memberFocus_ = focus_;
    if (!series_.live())
      activityManager.popActivity();
    else if (changed)
      requestUpdate();
  }
#ifdef SIMULATOR
  int scenarioScene() const { return static_cast<int>(series_.scene()); }
  bool scenarioInvariant() {
    if (!focusable(focus_) || !textGeometryInvariant()) return false;
    if (series_.scene() == SeriesScene::Page && series_.members().count) {
      const auto last = pageRow(std::min<uint16_t>(3, series_.members().count) - 1);
      if (last.y + last.height > bottom()) {
        LOG_ERR("BSS", "Series members overlap footer");
        return false;
      }
    }
    if (rowCount() && series_.scene() != SeriesScene::Page) {
      const uint8_t last = std::min<unsigned>(rowCount(), scroll_ + visibleRows()) - 1;
      if (sheetRow(last).y + sheetRow(last).height + seriesScale(6) > actionRect(0).y) {
        LOG_ERR("BSS", "Series list window overlaps action area");
        return false;
      }
      for (uint8_t i = scroll_; i < rowCount() && i < scroll_ + visibleRows(); ++i) {
        const auto state = series_.flow().queue.items[i].state;
        const bool choice = series_.scene() == SeriesScene::Files ||
                            (series_.scene() == SeriesScene::Queue && state != SeriesItemState::Complete &&
                             state != SeriesItemState::Unsupported && state != SeriesItemState::Canceled);
        if (choice) {
          const auto row = sheetRow(i);
          // A six-pixel table corner reaches the top edge here; a capsule does not.
          if (!renderer.isPixelBlack(row.x + seriesScale(8), row.y)) {
            LOG_ERR("BSS", "Series table row has action-pill geometry");
            return false;
          }
        }
      }
    }

    if (series_.scene() == SeriesScene::Page && focus_ != firstFocus()) return false;
    if (series_.scene() == SeriesScene::Files && focus_ != 0) return false;
    if (series_.scene() == SeriesScene::Count && focus_ != 0) return false;
    if (series_.scene() == SeriesScene::Count) {
      // Invalid input keeps the same ordinary Review action; submitting is a no-op.
      const auto review = actionRect(1);
      for (int x = review.x + review.width / 2 - seriesScale(10); x <= review.x + review.width / 2 + seriesScale(10);
           ++x)
        if (!renderer.isPixelBlack(x, review.y)) return false;
    }
    if ((series_.scene() == SeriesScene::Preview || series_.scene() == SeriesScene::Review) &&
        rowCount() > visibleRows()) {
      const auto savedFocus = focus_, savedScroll = scroll_;
      focus_ = rowCount();
      moveFocus(-1);
      bool reached = focus_ == rowCount() - 1 && focus_ >= scroll_ && focus_ < scroll_ + visibleRows();
      while (focus_) moveFocus(-1);
      reached = reached && scroll_ == 0;
      focus_ = savedFocus;
      scroll_ = savedScroll;
      if (!reached) return false;
    }
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
    if (series_.scene() == SeriesScene::Page && series_.members().count) {
      for (uint8_t i = 0; i < std::min<uint16_t>(series_.members().count, 3); ++i)
        if (references_[i].id) {
          const auto r = pageRow(i);
          const int x = r.x + seriesScale(4) + 25 + 10 + seriesScale(48) - 1,
                    y = r.y + (r.height - seriesScale(72)) / 2, height = seriesScale(72);
          unsigned edge = 0;
          for (int yy = y; yy < y + height; ++yy)
            if (renderer.isPixelBlack(x, yy)) ++edge;
          if (edge < unsigned(height / 2)) return false;
        }
    }
#endif
    return true;
  }
  bool scenarioQueueBack() {
    if (series_.scene() != SeriesScene::Queue || focus_ != controlCount() - 1) return false;
    mappedInput.simulatorClearInputFrame();
    mappedInput.simulatorInjectRelease(MappedInputManager::Button::Confirm);
    loop();
    mappedInput.simulatorClearInputFrame();
    return series_.scene() == SeriesScene::Page;
  }
  bool scenarioCountControls() {
    if (series_.scene() != SeriesScene::Count || focus_ != 0) return false;
    const auto key = [this](MappedInputManager::Button button) {
      mappedInput.simulatorClearInputFrame();
      mappedInput.simulatorInjectRelease(button);
      loop();
      mappedInput.simulatorClearInputFrame();
    };
    key(MappedInputManager::Button::Right);
    if (series_.scene() != SeriesScene::Count || focus_ != 1) return false;
    key(MappedInputManager::Button::Left);
    if (focus_ != 0) return false;
    key(MappedInputManager::Button::Confirm);
    if (series_.scene() != SeriesScene::Page) return false;
    scenarioBegin(true, "3");
#if !CROSSINK_APP_CAP_TOUCH
    for (unsigned i = 0; i < 3; ++i) key(MappedInputManager::Button::Right);
    if (focus_ != 3 || std::strcmp(series_.countText(), "3")) return false;
    key(MappedInputManager::Button::Confirm);
    if (std::strcmp(series_.countText(), "4")) return false;
    key(MappedInputManager::Button::Left);
    key(MappedInputManager::Button::Confirm);
    if (std::strcmp(series_.countText(), "3")) return false;
#endif
    key(MappedInputManager::Button::Back);
    return series_.scene() == SeriesScene::Page;
  }
  void scenarioBack() {
#if CROSSINK_APP_CAP_TOUCH
    if (mappedInput.hasTouch()) {
      const auto b = chrome().back();
      const int x = b.x + b.width / 2, y = b.y + b.height / 2;
      mappedInput.simulatorInjectTouchDown(x, y);
      mappedInput.simulatorInjectTouchRelease(x, y);
      return;
    }
#endif
    mappedInput.simulatorInjectRelease(MappedInputManager::Button::Back);
  }
  void scenarioBegin(bool count, const char* typed) {
    series_.downloadSeries();
    if (count) {
      series_.changeSeriesCount();
      if (typed) {
        while (*series_.countText()) series_.eraseSeriesCount();
        for (const char* byte = typed; *byte; ++byte) series_.appendSeriesCount(*byte);
      }
    }
    focus_ = firstFocus();
    scroll_ = 0;
    alignFocusScroll();
    requestUpdate();
  }
#endif
  void paintFrame() {
    if (!series_.live()) return;
#ifdef SIMULATOR
    ++paints;
    seriesScenarioBeginGeometry();
#endif
    renderer.clearScreen();
    header();
    page();
    if (series_.scene() != SeriesScene::Page) {
      BookSyncPresentation::dimBackdrop(
          renderer, Rect{0, chrome().header().y + chrome().header().height, renderer.getScreenWidth(),
                         bottom() - chrome().header().y - chrome().header().height});
#ifdef SIMULATOR
      textLayer_ = 1;
#endif
      sheet();
    }
#ifdef SIMULATOR
    textLayer_ = 0;
#endif
    char buffer[72], leading[96];
    const auto first = series_.members().count ? series_.offset() + 1 : 0;
    std::snprintf(buffer, sizeof(buffer), tr(STR_SERIES_RANGE_FORMAT), static_cast<unsigned long>(first),
                  static_cast<unsigned long>(series_.offset() + series_.members().count),
                  static_cast<unsigned long>(series_.members().matchedBooks));
    if (series_.scene() == SeriesScene::Page && series_.members().count)
      std::snprintf(leading, sizeof(leading), tr(STR_SERIES_PAGE_RANGE_FORMAT), buffer);
    else
      std::snprintf(leading, sizeof(leading), "%s",
                    CROSSINK_APP_CAP_TOUCH ? tr(STR_SERIES_TAP_CHOOSE) : tr(STR_SERIES_BUTTON_HINT));
    BookSyncPresentation::footer(renderer, chrome(), tr(STR_SERIES_TITLE), leading, tr(STR_SERIES_CONTEXT));
#ifdef SIMULATOR
    BookSyncPresentation::setGeometrySink(nullptr);
#endif
  }
  void render(RenderLock&&) override {
    if (!series_.live()) return;
    const auto started = millis();
    renderer.setRenderMode(GfxRenderer::BW);
    paintFrame();
    const auto painted = millis();
    bool gray = renderer.supportsTextGrayscale() && series_.scene() != SeriesScene::Count;
#if CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
    gray = gray && series_.scene() != SeriesScene::Page;
#endif
    if (gray) {
      // A list page has no modal backdrop. Combine its base and gray planes
      // into the same activation, as Catalog does, instead of two waveforms.
      const bool direct = series_.scene() == SeriesScene::Page && !renderer.isDisplayInverted() &&
                          renderer.supportsDirectGrayscale() &&
                          renderer.displayDirectGrayscaleBase(HalDisplay::HALF_REFRESH);
      if (!direct) renderer.displayGrayscaleBase(HalDisplay::HALF_REFRESH);
      for (const auto mode : {GfxRenderer::GRAYSCALE_LSB, GfxRenderer::GRAYSCALE_MSB}) {
        const bool modal = series_.scene() != SeriesScene::Page;
        if (!direct) {
          renderer.setRenderMode(GfxRenderer::BW);
          paintFrame();
          const int top = chrome().header().y + chrome().header().height;
          const auto panel = modal ? seriesPanel() : Rect{};
          const int radius = modal && !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS ? seriesScale(13) : 0;
          const Rect shadow = modal ? Rect{panel.x, panel.y + seriesScale(3), panel.width, panel.height} : Rect{};
          BookSyncPresentation::encodePlane(renderer,
                                            modal ? Rect{0, top, renderer.getScreenWidth(), bottom() - top} : Rect{},
                                            panel, mode == GfxRenderer::GRAYSCALE_MSB, shadow, radius, radius);
        }
        // Direct already supplied the complete BW base. Switching back to BW
        // here would cancel that transaction; replace only the cover regions.
        renderer.setRenderMode(mode);
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
        if (!modal)
          for (unsigned i = 0; i < std::min<unsigned>(3, series_.members().count); ++i)
            if (references_[i].id) paintMemberCover(coverRects_[i], i, mode);
#endif
        if (mode == GfxRenderer::GRAYSCALE_LSB)
          renderer.copyGrayscaleLsbBuffers();
        else
          renderer.copyGrayscaleMsbBuffers();
      }
      renderer.displayGrayBuffer();
      renderer.setRenderMode(GfxRenderer::BW);
      paintFrame();
      renderer.cleanupGrayscaleWithFrameBuffer();
    } else
      renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    if (!painted_) {
      LOG_INF("BSLIST", "SeriesWork setupMs=%u waitMs=%u paintMs=%u displayMs=%u", unsigned(firstSetupMs_),
              unsigned(started - firstPageStarted_ - firstSetupMs_), unsigned(painted - started),
              unsigned(millis() - painted));
      LOG_INF("BSLIST", "Series scene=%u state=%u rows=%u offset=%u ms=%u", unsigned(series_.scene()),
              unsigned(series_.members().availability), unsigned(series_.members().count), unsigned(series_.offset()),
              unsigned(millis() - firstPageStarted_));
    }
    painted_ = true;
  }
};
static_assert(sizeof(SeriesActivity) <= 56 * 1024);
}  // namespace
SeriesHeaderStatus readSeriesHeaderStatus(const Library& library) {
  SeriesHeaderStatus value;
  const auto clock = library.clockStatus();
  if (clock.hasDateTime() && clock.local.hour < 24 && clock.local.minute < 60) {
    value.timeKnown = true;
    value.hour = clock.local.hour;
    value.minute = clock.local.minute;
  }
  const auto battery = library.deviceStatus().battery;
  if (battery.supported && battery.percentKnown && battery.percent <= 100) {
    value.batteryKnown = true;
    value.percent = uint8_t(battery.percent);
  }
  return value;
}
void drawSeriesHeaderStatus(GfxRenderer& renderer, int x, int y, int width, const SeriesHeaderStatus& status) {
  namespace kit = BookSyncPresentation;
  kit::Frame frame{Rect{x, y, width, 16}, false, false};
  frame.surface = true;
  char label[12];
  // The 16 px status strip keeps the compact cover-caption face; surface
  // captions elsewhere now use the native UI face, which would not fit here.
  if (status.timeKnown) {
    std::snprintf(label, sizeof(label), tr(STR_HOME_CLOCK_TIME_FORMAT), unsigned(status.hour), unsigned(status.minute));
    kit::text(renderer, frame, Rect{x + frame.unit(14), y, frame.unit(60), frame.unit(16)}, label,
              kit::Type::CoverCaption);
  }
  if (status.batteryKnown) {
    std::snprintf(label, sizeof(label), tr(STR_SERIES_PERCENT_FORMAT), unsigned(status.percent));
    const int gx = x + width - frame.unit(22), gy = y + frame.unit(7);
    const int labelWidth = renderer.getTextWidth(kit::widgetFont(kit::Type::CoverCaption), label);
    kit::text(renderer, frame, Rect{gx - frame.unit(4) - labelWidth, y, labelWidth, frame.unit(16)}, label,
              kit::Type::CoverCaption);
    for (int row = 0; row < frame.unit(5); ++row)
      renderer.drawLine(gx + 2 - row / 2, gy + row, gx + frame.unit(8) - row / 2, gy + row);
  }
}
void showSeries(GfxRenderer& renderer, MappedInputManager& input, Library& library, const char* key, BookKey current,
                bool known) {
  // The bounded cached windows/flow/cover workspace is too large for a task
  // stack. Allocate once for this foreground lifetime and free on pop.
  auto screen = makeUniqueNoThrow<SeriesActivity>(renderer, input, library, key, current, known);
  if (!screen) {
    LOG_ERR("BSS", "Cannot allocate Series screen");
    return;
  }
  activityManager.pushActivity(std::move(screen));
}
void drawSeriesGroupHeader(GfxRenderer& renderer, int x, int y, int width, const char* title, uint32_t total) {
  namespace kit = BookSyncPresentation;
  const auto f = kit::frame(renderer, CROSSINK_APP_CAP_TOUCH, CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS);
  char label[48];
  std::snprintf(label, sizeof(label), tr(STR_SERIES_ALL_FORMAT), static_cast<unsigned long>(total));
  const int labelWidth = renderer.getTextWidth(kit::font(kit::Type::Label), label, EpdFontFamily::BOLD);
  const int target = std::min(width / 2, labelWidth + 16);
  kit::text(renderer, f, Rect{x, y, width - target, 50}, title, kit::Type::Label);
  kit::text(renderer, f, Rect{x + width - labelWidth, y, labelWidth, 50}, label, kit::Type::Label);
}
#ifdef SIMULATOR
void seriesScenarioBeginGeometry() {
  textBoxCount_ = 0;
  textLayer_ = 0;
  geometryOverflow_ = false;
  BookSyncPresentation::setGeometrySink(recordSeriesGeometry);
}
bool seriesScenarioInvariant() {
  return scenarioActivity ? scenarioActivity->scenarioInvariant() : textGeometryInvariant();
}
int seriesScenarioScene() { return scenarioActivity ? scenarioActivity->scenarioScene() : -1; }
void seriesScenarioGeometry(const char* path) {
  FILE* file = std::fopen(path, "wb");
  if (!file) {
    LOG_ERR("BSS", "Cannot retain Series geometry");
    return;
  }
  std::fputs("[", file);
  for (unsigned i = 0; i < textBoxCount_; ++i) {
    const auto& box = textBoxes_[i];
    std::fprintf(file, "%s{\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d,\"layer\":%u,\"text\":\"", i ? "," : "",
                 box.bounds.x, box.bounds.y, box.bounds.width, box.bounds.height, box.layer);
    for (const unsigned char* byte = reinterpret_cast<const unsigned char*>(box.label); *byte; ++byte) {
      if (*byte == '"' || *byte == '\\') std::fputc('\\', file);
      if (*byte < 32)
        std::fprintf(file, "\\u%04x", *byte);
      else
        std::fputc(*byte, file);
    }
    std::fputs("\"}", file);
  }
  std::fputs("]\n", file);
  if (std::fclose(file)) LOG_ERR("BSS", "Cannot close Series geometry evidence");
}

void seriesScenarioBack() {
  if (scenarioActivity) scenarioActivity->scenarioBack();
}
void seriesScenarioBegin(bool count, const char* typed) {
  RenderLock lock;
  if (scenarioActivity) scenarioActivity->scenarioBegin(count, typed);
}
uint32_t seriesPaints() {
  RenderLock lock;
  return paints;
}
#endif
}  // namespace booksync

extern "C" void booksync_series_screen_link(GfxRenderer& renderer, MappedInputManager& input,
                                            booksync::Library& library, const char* key) {
  booksync::showSeries(renderer, input, library, key);
}

#ifdef SIMULATOR
namespace booksync {
bool seriesScenarioCountControls() { return scenarioActivity && scenarioActivity->scenarioCountControls(); }
bool seriesScenarioQueueBack() { return scenarioActivity && scenarioActivity->scenarioQueueBack(); }
}  // namespace booksync
#endif
