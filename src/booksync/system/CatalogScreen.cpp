// SPDX-License-Identifier: GPL-3.0-or-later
#include "CatalogScreen.h"

#include <AppCapabilities.h>
#include <BitmapHelpers.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <Utf8.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "AccountScreen.h"
#include "BookDetailScreen.h"
#include "SeriesScreen.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "booksync/services/CoverRaster.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/system/NetworkPhase.h"
#include "booksync/ui/Catalog.h"
#include "booksync/ui/HomeGesture.h"
#include "components/BookSyncPresentation.h"
#include "components/UITheme.h"
#include "components/icons/booksyncIcons.h"
#include "fontIds.h"
namespace booksync {
namespace {
#ifdef SIMULATOR
uint32_t paints = 0;
CatalogSurface* sceneController = nullptr;
struct CatalogTextGeometry {
  Rect ink{}, slot{}, container{};
  std::array<char, 160> label{};
  uint8_t layer = 0;
  int baseline = 0;
};
// Host-only diagnostic storage. It is absent from every device build.
std::array<CatalogTextGeometry, 256> catalogGeometry{};
uint8_t geometryLayer = 0;
struct CatalogControlGeometry {
  Rect bounds{};
  uint8_t layer = 0;
  bool focused = false;
  bool rounded = true;
};
std::array<CatalogControlGeometry, 32> catalogControls{};
unsigned catalogControlCount = 0;
struct CatalogFocusGeometry {
  Rect bounds{};
  int width = 0, radius = 0;
  uint8_t layer = 0;
};
std::array<CatalogFocusGeometry, 32> catalogFocuses{};
unsigned catalogFocusCount = 0;
void recordCatalogFocus(Rect bounds, int width, int radius = 0) {
  if (catalogFocusCount < catalogFocuses.size())
    catalogFocuses[catalogFocusCount++] = {bounds, width, radius, geometryLayer};
}

void recordCatalogControl(Rect bounds, bool focused = false, bool rounded = true) {
  if (catalogControlCount < catalogControls.size())
    catalogControls[catalogControlCount++] = {bounds, geometryLayer, focused, rounded};
}
unsigned catalogGeometryCount = 0;
int catalogGeometryWidth = 0, catalogGeometryHeight = 0;
Rect catalogBackLink{};

void recordCatalogText(Rect ink, Rect slot, Rect container, const char* label, uint8_t layer, int baseline = 0) {
  if (catalogGeometryCount >= catalogGeometry.size()) return;
  auto& value = catalogGeometry[catalogGeometryCount++];
  value.ink = ink;
  value.slot = slot;
  value.container = container;
  value.layer = layer;
  value.baseline = baseline;
  std::snprintf(value.label.data(), value.label.size(), "%s", label);
}

class CatalogActivity;
CatalogActivity* sceneActivity = nullptr;
#endif
const char* rootTitle(CatalogRoot root) {
  switch (root) {
    case CatalogRoot::Authors:
      return tr(STR_HOME_AUTHORS);
    case CatalogRoot::Series:
      return tr(STR_HOME_SERIES);
    case CatalogRoot::OnCard:
      return tr(STR_CATALOG_ON_CARD);
    case CatalogRoot::Lists:
      return tr(STR_CATALOG_LISTS);
    case CatalogRoot::Libraries:
      return tr(STR_CATALOG_LIBRARIES);
    case CatalogRoot::Collections:
      return tr(STR_CATALOG_COLLECTIONS);
    case CatalogRoot::Reading:
      return tr(STR_CATALOG_READING);
    case CatalogRoot::Recent:
      return tr(STR_CATALOG_RECENT);
    default:
      return tr(STR_CATALOG_ALL);
  }
}
const char* stateTitle(CatalogSurface::State state, bool sources = false) {
  switch (state) {
    case CatalogSurface::State::Loading:
      return tr(STR_CATALOG_LOADING);
    case CatalogSurface::State::NotSaved:
      return tr(STR_HOME_NOT_SAVED);
    case CatalogSurface::State::Unsupported:
      return tr(STR_HOME_UNAVAILABLE);
    case CatalogSurface::State::Error:
      return tr(STR_LIBRARY_LOAD_ERROR);
    case CatalogSurface::State::Empty:
      return sources ? tr(STR_CATALOG_NO_LISTS) : tr(STR_CATALOG_EMPTY);
    default:
      return "";
  }
}
const char* errorTitle(DownloadError error) {
  switch (error) {
    case DownloadError::Memory:
      return tr(STR_CATALOG_LOW_MEMORY);
    case DownloadError::NoSpace:
      return tr(STR_CATALOG_SPACE);
    case DownloadError::Edition:
    case DownloadError::Digest:
    case DownloadError::Invalid:
      return tr(STR_CATALOG_INVALID_FILE);
    case DownloadError::Unavailable:
      return tr(STR_CATALOG_UNSUPPORTED_FILE);
    default:
      return tr(STR_DOWNLOAD_FAILED);
  }
}
class CatalogActivity final : public Activity {
  Library& library_;
  SeriesHeaderStatus headerStatus_{};
  CatalogRoute entry_{};
  // Separate <=10 KiB blocks preserve the same aggregate storage while
  // avoiding a single 27 KiB allocation in C3's fragmented internal heap.
  std::unique_ptr<QueryResult> queryPage_;
  std::unique_ptr<CompactQueryResult> compactQueryPage_;
  std::unique_ptr<LibraryWindow> coverPage_;
  std::unique_ptr<CatalogSurface> catalog_;
  bool allocateCatalog() {
    // Text-only native Book lists admit five rows and borrow the already
    // published source window only while copying them. No second 7.4 KiB window.
    const bool compact = textOnly_ && entry_.destination == CatalogDestination::BookList;
    if (compact) {
      compactQueryPage_ = makeUniqueNoThrow<CompactQueryResult>();
      if (compactQueryPage_) catalog_ = makeUniqueNoThrow<CatalogSurface>(library_, *compactQueryPage_);
    } else {
      queryPage_ = makeUniqueNoThrow<QueryResult>();
      coverPage_ = makeUniqueNoThrow<LibraryWindow>();
      if (queryPage_ && coverPage_) catalog_ = makeUniqueNoThrow<CatalogSurface>(library_, *queryPage_, *coverPage_);
    }
    if (catalog_) return true;
    LOG_ERR("BSC", "Cannot allocate catalog blocks: controller=%u query=%u covers=%u", unsigned(sizeof(CatalogSurface)),
            unsigned(compact ? sizeof(CompactQueryResult) : sizeof(QueryResult)),
            unsigned(compact ? 0 : sizeof(LibraryWindow)));
    coverPage_.reset();
    queryPage_.reset();
    compactQueryPage_.reset();
    return false;
  }
  CatalogSurface::ReturnState catalogReturn_{};
  // S3-only optional decoded thumbnails: <=24.1 KiB, once per foreground
  // activity, too large for the task stack. X3 never allocates this workspace.
  std::unique_ptr<CoverBitmap[]> bitmaps_;
  std::array<CoverReference, 8> loaded_{};
  std::array<bool, 8> loadedGrayView_{};
  // Reuse eight tiny replay descriptors across gray passes; no extra framebuffer.
  struct GrayTile {
    Rect box{};
    uint8_t index = 0;
  };
  mutable std::array<GrayTile, 8> grayTiles_{};
  mutable uint8_t grayTileCount_ = 0;
  struct Hit {
    Rect box{};
    uint8_t index = 0, action = 0;
  };
  mutable std::array<Hit, 32> hits_{};
  mutable uint8_t hitCount_ = 0;
  struct Placeholder {
    Rect box{};
    unsigned number = 0;
  };
  // Bounded replay metadata in the existing activity allocation; no second framebuffer.
  mutable std::array<Placeholder, 8> placeholders_{};
  mutable uint8_t placeholderCount_ = 0;
  mutable Rect textContainer_{};
  mutable bool paintingDialog_ = false;
  // Reused paint scratch in the existing fallible Activity allocation (304 B).
  // Keeping it off the C3 render-task stack avoids large nested formatting frames.
  mutable char label_[160]{}, detail_[96]{}, count_[24]{}, total_[24]{};
  bool ownsLocal_ = false, textOnly_ = true, longConfirmHandled_ = false, inputFocus_ = false;
  HomeGesture listGesture_;
  MappedInputManager::SwipeDir catalogSwipe() {
    int x = 0, y = 0;
    const bool multiple = gpio.getTouchSnapshot().reportedCount > 1;
    // Preserve the queued down origin before sampling the latest held point.
    if (mappedInput.wasScreenTouchDown(x, y))
      listGesture_.trackHomeContact(true, false, false, multiple, x, y, millis(), renderer.getScreenHeight(),
                                    catalogPixels(44));
    const bool held = mappedInput.isScreenTouchHeld(x, y);
    const auto action = listGesture_.trackHomeContact(false, held, mappedInput.wasScreenTouchReleased(), multiple, x, y,
                                                      millis(), renderer.getScreenHeight(), catalogPixels(44));
    if (action == HomeGesture::Action::Up || action == HomeGesture::Action::Settings)
      return MappedInputManager::SwipeDir::Up;
    if (action == HomeGesture::Action::Down) return MappedInputManager::SwipeDir::Down;
    return mappedInput.wasSwipe();
  }
  uint32_t preparationBucket_ = UINT32_MAX;
  uint64_t timedRequest_ = 0;
  unsigned long listStarted_ = 0, listQueryMs_ = 0, listPaintMs_ = 0;
  bool listTimingPending_ = false, listLoadingShown_ = false;
  bool deferCatalogLoading() const {
    return listTimingPending_ && !listLoadingShown_ && !textOnly_ &&
           catalog_->catalogState() == CatalogSurface::State::Loading && renderer.supportsDirectGrayscale() &&
           !renderer.isDisplayInverted() && millis() - listStarted_ < 250;
  }
  void observeListRequest(unsigned long started) {
    if (catalog_ && catalog_->catalogRequestId() != timedRequest_) {
      timedRequest_ = catalog_->catalogRequestId();
      listStarted_ = started;
      listQueryMs_ = 0;
      listTimingPending_ = true;
      listLoadingShown_ = false;
      LOG_INF("BSLIST", "Request panel=%u root=%u offset=%u", unsigned(catalog_->catalogPanel()),
              unsigned(catalog_->catalogRoot()), unsigned(catalog_->catalogOffset()));
    }
  }
  void finishListTiming(unsigned long displayMs) {
    if (!listTimingPending_ || catalog_->catalogState() == CatalogSurface::State::Loading) return;
    listTimingPending_ = false;
    LOG_INF("BSLIST", "Draw panel=%u root=%u offset=%u rows=%u state=%u ms=%lu queryMs=%lu paintMs=%lu displayMs=%lu",
            unsigned(catalog_->catalogPanel()), unsigned(catalog_->catalogRoot()), unsigned(catalog_->catalogOffset()),
            unsigned(catalog_->catalogVisibleRows()), unsigned(catalog_->catalogState()), millis() - listStarted_,
            listQueryMs_, listPaintMs_, displayMs);
    const auto total = catalog_->catalogTotal();
    LOG_INF("BSLIST", "Meta matched=%u total=%u known=%u more=%u entry=%u source=%u scoped=%u loading=%u",
            unsigned(catalog_->catalogResult().matchedBooks), unsigned(total),
            unsigned(catalog_->catalogResult().membershipComplete &&
                     (catalog_->catalogState() == CatalogSurface::State::Ready ||
                      catalog_->catalogState() == CatalogSurface::State::Empty) &&
                     catalog_->catalogPageCount().availability == Availability::Ready),
            unsigned(catalog_->catalogHasMore()), unsigned(entry_.destination), unsigned(entry_.source),
            unsigned(catalog_->catalogScoped()), unsigned(listLoadingShown_));
  }
  Rect safe() const { return UITheme::getInstance().getScreenSafeArea(renderer, false, false); }
  int catalogPixels(int value) const { return presentation().unit(value); }
  Rect catalogRect(int x, int y, int width, int height) const {
    // Keep controls at the shared logical scale; the wider X3 uses its full
    // content width rather than centering a second, narrower design canvas.
    const int extra = renderer.getScreenWidth() - catalogPixels(480);
    const auto horizontal = [&](int value) {
      return catalogPixels(value) + extra * std::clamp(value - 16, 0, 448) / 448;
    };
    // Logical y is measured from the shared top gap, like every native screen.
    return Rect{horizontal(x), presentation().area.y + catalogPixels(y), horizontal(x + width) - horizontal(x),
                catalogPixels(height)};
  }
  bool catalogSymbol(uint32_t cp) const { return cp == 0x22ef || cp == 0x25cf || cp == 0x25d0 || cp == 0x25cb; }
  int catalogSymbolWidth(uint32_t cp, int pixels) const {
    return cp == 0x22ef ? pixels : (cp == 0x25d0 ? 13 : 8) * pixels / 13;
  }
  int paintCatalogSymbol(uint32_t cp, int x, int baseline, int pixels) const {
    const int advance = catalogSymbolWidth(cp, pixels);
    if (cp == 0x22ef) {
      for (int i = 0; i < 3; ++i) renderer.fillRect(x + pixels * (2 + i * 3) / 10, baseline - pixels / 4, 3, 3, true);
    } else {
      const auto& marker = cp == 0x25cf   ? icon_booksync_read
                           : cp == 0x25d0 ? icon_booksync_reading
                                          : icon_booksync_unread;
      renderer.drawIcon(marker.bits, x + 1, baseline - (cp == 0x25d0 ? 10 : 6), marker.w, marker.h);
    }
    return advance;
  }
  BookSyncPresentation::Frame presentation() const {
    auto f = BookSyncPresentation::screenFrame(renderer, mappedInput.hasTouch(), textOnly_);
    f.surface = true;
    f.footerPixels = 48;
    f.navigationFooter = catalog_ && (catalog_->catalogHasMore() || catalog_->catalogOffset());
    return f;
  }
  int headerBottom() const {
    const auto bounds = presentation().header();
    return bounds.y + presentation().unit(54);
  }
  bool catalogFocused(uint8_t index) const {
    const auto issue = catalog_->catalogSummaryValue().syncIssue;
    const bool errorFocus = catalog_->catalogPanel() == CatalogSurface::Panel::Dashboard &&
                            catalog_->catalogDialog() == CatalogSurface::Dialog::None && (syncRetryAvailable(issue));
    if ((mappedInput.hasTouch() && !errorFocus) || catalog_->catalogFocus() != index) return false;
    // A modal owns focus; its control index must not select a background row.
    if (catalog_->catalogDialog() != CatalogSurface::Dialog::None && !paintingDialog_) return false;
    const auto panel = catalog_->catalogPanel();
    return inputFocus_ || catalog_->catalogVisibleRows() || catalog_->catalogDialog() != CatalogSurface::Dialog::None ||
           panel == CatalogSurface::Panel::Dashboard || panel == CatalogSurface::Panel::Browse;
  }
  void paintCatalogFocus(Rect r, int radius = 0) const {
    const int inset = catalogPixels(textOnly_ ? 4 : 5);
#ifdef SIMULATOR
    recordCatalogFocus(Rect{r.x - inset, r.y - inset, r.width + inset * 2, r.height + inset * 2}, textOnly_ ? 2 : 3,
                       catalogPixels(radius));
#endif
    renderer.drawRoundedRect(r.x - inset, r.y - inset, r.width + inset * 2, r.height + inset * 2, textOnly_ ? 2 : 3,
                             catalogPixels(radius), true);
  }
  // Dialogs centre on the whole panel: cancel the top gap catalogRect adds.
  int catalogDialogTop(int height) const { return (800 - height) / 2 - BookSyncPresentation::kScreenTopGap; }
  mutable bool countingFloorLines_ = false;
  int text(Rect r, const char* label, int size = 18, bool bold = false, int align = 0, int face = UI_10_FONT_ID,
           bool black = true, bool measure = false, bool reinforce = false, bool monochromeMask = false) const {
    if (!label || !*label || r.width <= 0 || r.height <= 0) return 0;
    // Library captions and counts never drop below the shared e-ink floor,
    // unless the larger face would wrap onto more lines than the slot was
    // laid out for (compact two-line row metadata keeps its approved size).
    constexpr int floorSize = BookSyncPresentation::kMinTextPixels;
    bool raised = face == UI_10_FONT_ID && size < floorSize && !countingFloorLines_;
    if (raised) {
      const auto lineFor = [&](int s) { return (catalogPixels(s) * 13 + 9) / 10; };
      const Rect open{r.x, r.y, r.width, 4 * r.height + 4 * lineFor(floorSize)};
      countingFloorLines_ = true;
      const int before = text(open, label, size, bold, align, face, black, true) / lineFor(size);
      const int after = text(open, label, floorSize, bold, align, face, black, true) / lineFor(floorSize);
      countingFloorLines_ = false;
      raised = after <= before;
    }
    if (raised) size = floorSize;
    monochromeMask = monochromeMask || renderer.grayPlanesAreAbsolute();
    const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    // Catalog/list body uses the native UI_10 face on every profile.
    // Dialog copy, cover lettering and compact metadata keep their own sizes.
    const bool nativeBody = !paintingDialog_ && face == UI_10_FONT_ID && size >= 18 && size < 29;
    const int pixels = nativeBody ? 22 : catalogPixels(size);
    const auto sourceFace = BookSyncPresentation::sansFace(pixels, true, bold);
    const int scale = nativeBody ? 256 : pixels * 256 / (face == UI_10_FONT_ID ? sourceFace.sourcePixels : 22);
    if (face == UI_10_FONT_ID && !nativeBody) face = sourceFace.id;
    const int line = nativeBody ? renderer.getLineHeight(face) : (pixels * (size >= 29 ? 11 : 13) + 9) / 10;
    const auto* cursor = reinterpret_cast<const unsigned char*>(label);
    int y = r.y;
    while (*cursor) {
      char part[160];
      unsigned length = 0, lastSpace = 0;
      const auto* start = cursor;
      int width = 0, spaceWidth = 0;
      while (*cursor && *cursor != '\n' && length + 5 < sizeof(part)) {
        const auto* before = cursor;
        const auto cp = utf8NextCodepoint(&cursor);
        int32_t advance = 0;
        int top = 0;
        renderer.getCodepointMetrics(face, cp, style, advance, top);
        const int next = catalogSymbol(cp) ? catalogSymbolWidth(cp, pixels) : (advance * scale / 256 + 8) / 16;
        if (width + next > r.width && length) {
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
      if (*cursor && *cursor != '\n' && lastSpace) {
        cursor = start + lastSpace + 1;
        length = lastSpace;
        width = spaceWidth;
      }
      part[length] = 0;
      const int inkWidth = width + int(reinforce);
      const int x = align == 1 ? r.x + (r.width - inkWidth) / 2 : align == 2 ? r.x + r.width - inkWidth : r.x;
      const auto logicalBounds = renderer.getTextVerticalBounds(face, part, style);
      const int ascender = renderer.getFontAscenderSize(face);
      const int topOffset = (logicalBounds.top - ascender) * scale / 256;
      const int bottomOffset = ((logicalBounds.bottom - ascender) * scale + 255) / 256;
      // Native face leading may exceed a compact single-line slot even when
      // all its ink fits. Place that ink inside the slot rather than dropping
      // titles or letting ascenders escape the declared hit/layout rectangle.
      if (bottomOffset - topOffset > r.y + r.height - y) break;
      // A raised caption fills its compact slot; keep one pixel for the
      // scaled glyph ink, which can round one pixel below the font metrics.
      // Same order as before: below the top bound, then capped at the bottom.
      const int lowest = y - topOffset, highest = r.y + r.height - bottomOffset - int(raised);
      const int natural = y + (line * 10 + pixels * 7 + 10) / 20;
      const int baseline = natural < lowest ? lowest : std::min(natural, highest);
#ifdef SIMULATOR
      // Audit the actual scaled glyphs/custom markers, not the fallback
      // font's logical ellipsis box (the marker is painted as three squares).
      GfxRenderer::TextVerticalBounds bounds;
      const auto* audit = reinterpret_cast<const unsigned char*>(part);
      while (*audit) {
        const auto* first = audit;
        const auto cp = utf8NextCodepoint(&audit);
        if (cp == 0x22ef) {
          bounds.include(-pixels / 4, 3);
        } else if (catalogSymbol(cp)) {
          const auto& marker = cp == 0x25cf   ? icon_booksync_read
                               : cp == 0x25d0 ? icon_booksync_reading
                                              : icon_booksync_unread;
          bounds.include(-(cp == 0x25d0 ? 10 : 6), marker.h);
        } else {
          char glyph[5]{};
          std::memcpy(glyph, first, size_t(audit - first));
          const auto ink = renderer.getScaledTextInkBounds(face, glyph, style, scale);
          bounds.include(ink.top, ink.bottom - ink.top);
        }
      }
      const int inkTop = baseline + bounds.top;
      const int inkBottom = baseline + bounds.bottom;
      if (!measure)
        recordCatalogText(Rect{x, inkTop, inkWidth, inkBottom - inkTop}, r, textContainer_, part, geometryLayer,
                          baseline);
#endif
      const auto* glyph = reinterpret_cast<const unsigned char*>(part);
      int pen = x;
      while (!measure && *glyph) {
        const auto cp = utf8NextCodepoint(&glyph);
        if (catalogSymbol(cp)) {
          pen += paintCatalogSymbol(cp, pen, baseline, pixels);
        } else {
          const int advance =
              renderer.drawScaledCodepoint(face, cp, style, pen, baseline, scale, black, monochromeMask);
          if (reinforce) renderer.drawScaledCodepoint(face, cp, style, pen + 1, baseline, scale, black, monochromeMask);
          pen += advance;
        }
      }
      y += line;
      if (*cursor == '\n') ++cursor;
      while (*cursor == ' ') ++cursor;
    }
    return y - r.y;
  }
  void hit(Rect r, uint8_t index, uint8_t action = 0) const {
    if (hitCount_ < hits_.size()) hits_[hitCount_++] = {r, index, action};
  }
  void button(Rect r, const char* label, uint8_t index, uint8_t action = 0, int size = 16, bool centered = true,
              bool rounded = true) const {
    const bool capsule = rounded && !textOnly_;
    const bool modal = catalog_->catalogDialog() != CatalogSurface::Dialog::None;
    if (modal) {
      renderer.drawRoundedRect(r.x, r.y, r.width, r.height, 1, capsule ? catalogPixels(22) : 0, true);
      if (catalogFocused(index) && !action)
        renderer.drawRoundedRect(r.x - 4, r.y - 4, r.width + 8, r.height + 8, 2, capsule ? catalogPixels(26) : 0, true);
    } else
      BookSyncPresentation::outline(renderer, presentation(), r, catalogFocused(index) && !action, capsule);
#ifdef SIMULATOR
    recordCatalogControl(r, catalogFocused(index) && !action && !mappedInput.hasTouch(), capsule);
#endif
    const int inset = catalogPixels(centered ? 16 : 12);
    text(Rect{r.x + inset, r.y + catalogPixels(14), r.width - inset * 2, r.height - catalogPixels(18)}, label, size,
         false, centered ? 1 : 0);
    hit(r, index, action);
  }
  void formatCatalogCount(char* value, size_t capacity, uint32_t number, bool commas = false) const {
    char digits[16];
    const int length = std::snprintf(digits, sizeof(digits), "%u", unsigned(number));
    size_t out = 0;
    for (int i = 0; i < length && out + 1 < capacity; ++i) {
      if (commas && i && (length - i) % 3 == 0 && out + 1 < capacity) value[out++] = ',';
      if (out + 1 < capacity) value[out++] = digits[i];
    }
    if (capacity) value[out] = 0;
  }
  void allLink(Rect bounds, const char* label) const {
    text(bounds, label, 14, true, 2, UI_10_FONT_ID, true, false, true);
  }
  void number(Rect r, CatalogCount count, bool all = false) const {
    char value[48];
    if (count.availability == Availability::Ready)
      std::snprintf(value, sizeof(value), all ? tr(STR_CATALOG_ALL_FORMAT) : "%u", unsigned(count.value));
    else
      std::snprintf(value, sizeof(value), "%s", all ? tr(STR_CATALOG_ALL_UNKNOWN) : "—");
    if (all)
      allLink(r, value);
    else
      text(r, value, textOnly_ ? 29 : 31, true);
  }
  void paintPlaceholder(Rect r, unsigned number, bool gray) const {
    char value[16];
    std::snprintf(value, sizeof(value), "%u", number);
    const int pixels = catalogPixels(16);
    const auto face = BookSyncPresentation::sansFace(pixels, true, false);
    const int scale = pixels * 256 / face.sourcePixels;
    const int width = renderer.getTextWidth(face.id, value) * scale / 256;
    const Rect label{r.x + 1, r.y + (r.height - catalogPixels(24)) / 2, r.width - 2, catalogPixels(24)};
    const Rect halo{r.x + (r.width - width) / 2 - 2, label.y, width + 4, label.height};
    // Under a veil the light cover fill quantizes to white; keep the digit
    // mask so dimming does not turn both the fill and digit into the same gray.
    if (gray && catalog_->catalogDialog() != CatalogSurface::Dialog::None)
      renderer.fillRect(r.x + 1, r.y + 1, r.width - 2, r.height - 2, false);
    else
      BookSyncPresentation::coverPlaceholder(renderer, r, halo, gray);
    // The digit is a black mask in every presented gray plane. Its explicit
    // 16px face must not be promoted to the 22px native list-body role.
    text(label, value, 16, false, 1, face.id, true, false, false, true);
  }
  const char* bookTitle(const BookRow& book) const {
    auto title = std::string_view(book.title.data());
    while (!title.empty() && (title.front() == ' ' || title.front() == '\t' || title.front() == '\n'))
      title.remove_prefix(1);
    while (!title.empty() && (title.back() == ' ' || title.back() == '\t' || title.back() == '\n'))
      title.remove_suffix(1);
    auto opaqueToken = [](std::string_view token) {
      unsigned hex = 0, separators = 0;
      for (const unsigned char c : token) {
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))
          ++hex;
        else if (c == '-')
          ++separators;
      }
      return (token.size() >= 16 && hex == token.size()) || (token.size() == 36 && hex == 32 && separators == 4);
    };
    for (size_t start = 0; start < title.size();) {
      const auto end = title.find_first_of(" \t\n", start);
      if (opaqueToken(title.substr(start, end == title.npos ? end : end - start))) return tr(STR_CATALOG_UNTITLED);
      if (end == title.npos) break;
      start = end + 1;
    }
    return !title.empty() ? book.title.data() : tr(STR_CATALOG_UNTITLED);
  }
  void catalogHeader(const char* title) const {
    const auto f = presentation();
    const auto h = f.header();
#ifdef SIMULATOR
    if (const char* path = std::getenv("BOOKSYNC_KIT_GEOMETRY")) {
      if (FILE* trace = std::fopen(path, "a")) {
        std::fprintf(trace, "frame %d %d %d %d\n", f.area.x, f.area.y, f.area.width, f.area.height);
        std::fclose(trace);
      }
    }
#endif
    char back[64];
    std::snprintf(back, sizeof(back), tr(STR_BOOKSYNC_BACK_FORMAT), tr(STR_BACK));
    // The bold native-size link shares the title row; the title starts after
    // the measured link so translated Back labels never overlap it.
    const auto link = f.backLink();
    const int linkWidth = std::min(link.width, renderer.getTextWidth(UI_10_FONT_ID, back, EpdFontFamily::BOLD));
    text(Rect{link.x, h.y + f.unit(12), link.width, f.unit(38)}, back, 19, true);
    const int titleX = link.x + linkWidth + f.unit(BookSyncPresentation::kActionGap);
    text(Rect{titleX, h.y + f.unit(12), h.x + h.width - f.unit(12) - titleX, f.unit(38)}, title, 23, true);
    renderer.drawLine(h.x, h.y + f.unit(54), h.x + h.width - 1, h.y + f.unit(54));
  }
  void paintCatalogCover(Rect r, const BookRow& book, uint8_t index, unsigned placeholder = 0) const {
    if (r.width <= 2 || r.height <= 2) return;
    if (textOnly_) {
      text(r, bookTitle(book));
      return;
    }
    renderer.drawRect(r.x, r.y, r.width, r.height);
    const CoverBitmap* bitmap = bitmaps_ && index < loaded_.size() && loaded_[index].id ? &bitmaps_[index] : nullptr;
    if (placeholder || !bitmap || !cover::valid(*bitmap)) {
      const unsigned pattern = index % 4;
      if (pattern == 1 && !placeholder) {
        for (int y = r.y + 1; y + 1 < r.y + r.height; ++y)
          for (int x = r.x + 1; x + 1 < r.x + r.width; ++x)
            if ((x + y) % catalogPixels(18) == 0) renderer.drawPixel(x, y);
      } else if (pattern == 2 && !placeholder)
        renderer.fillRect(r.x + 1, r.y + 1, r.width - 2, r.height - 2, true);
      else if (pattern == 3 && !placeholder)
        renderer.drawRect(r.x + 4, r.y + 4, r.width - 8, r.height - 8);
      if (placeholder) {
        const bool gray = placeholderCount_ < placeholders_.size() && renderer.supportsTextGrayscale();
        if (gray) placeholders_[placeholderCount_++] = {r, placeholder};
        paintPlaceholder(r, placeholder, gray);
      } else {
        const char* title = bookTitle(book);
        Rect titleBox{r.x + catalogPixels(8), r.y + catalogPixels(8), r.width - catalogPixels(16),
                      r.height - catalogPixels(16)};
        const int height = text(titleBox, title, 16, true, 1, BITTER_10_FONT_ID, pattern != 2, true);
        titleBox.y += (titleBox.height - height) / 2;
        text(titleBox, title, 16, true, 1, BITTER_10_FONT_ID, pattern != 2);
      }
      return;
    }
    if (bitmap->bitsPerPixel == 2 && grayAllowed() && grayTileCount_ < grayTiles_.size())
      grayTiles_[grayTileCount_++] = {r, index};
    paintCachedImage(r, index);
  }
  bool grayAllowed() const { return !textOnly_ && renderer.supportsTextGrayscale(); }
  void paintCachedImage(Rect r, uint8_t index) const {
    const auto& bitmap = bitmaps_[index];
    const auto size = cover::fit(bitmap.width, bitmap.height, r.width - 2, r.height - 2);
    const int left = r.x + (r.width - size.width) / 2, top = r.y + (r.height - size.height) / 2;
    const auto mode = renderer.getRenderMode();
    for (unsigned y = 0; y < size.height; ++y)
      for (unsigned x = 0; x < size.width; ++x) {
        const auto gray = cover::gray(bitmap, x, y, size);
        if (bitmap.bitsPerPixel != 2 || !grayAllowed()) {
          if ((mode == GfxRenderer::BW || renderer.grayPlanesAreAbsolute()) && cover::ditherBlack(gray, x, y))
            renderer.drawPixel(left + x, top + y);
          continue;
        }
        const auto level =
            bitmap.width == size.width && bitmap.height == size.height ? uint8_t(gray / 85) : cover::four(gray, x, y);
        if (mode == GfxRenderer::BW) {
          if (level < (catalog_->catalogDialog() == CatalogSurface::Dialog::None ? 3 : 2))
            renderer.drawPixel(left + x, top + y);
        } else {
          const auto pixel =
              grayPlanePixel(level, mode == GfxRenderer::GRAYSCALE_MSB, renderer.grayPlanesAreAbsolute());
          if (pixel.write) renderer.drawPixel(left + x, top + y, pixel.black);
        }
      }
#ifdef SIMULATOR
    if (mode == GfxRenderer::BW)
      if (const char* path = std::getenv("BOOKSYNC_KIT_GEOMETRY"))
        if (FILE* trace = std::fopen(path, "a")) {
          std::fprintf(trace, "cover-image %llu %u %u %d %d %u %u\ncover-format %llu %u\n",
                       static_cast<unsigned long long>(loaded_[index].id), bitmap.width, bitmap.height, left, top,
                       size.width, size.height, static_cast<unsigned long long>(loaded_[index].id),
                       bitmap.bitsPerPixel);
          std::fclose(trace);
        }
#endif
  }

  void icon(Rect r, uint8_t kind) const {
    const freeink::Icon* icons[] = {&icon_booksync_catalog_22, &icon_booksync_author_22, &icon_booksync_series_22,
                                    &icon_booksync_card_22};
    renderer.drawIcon(icons[kind]->bits, r.x + r.width - catalogPixels(33), r.y + catalogPixels(9), 22);
  }
  void dashboard() const {
    const auto& window = catalog_->catalogCovers();
    auto& label = label_;
    auto& count = count_;
    const auto& summary = catalog_->catalogSummaryValue();
    const bool retry = syncRetryAvailable(summary.syncIssue);
    const char* message = summary.syncIssue == SyncIssue::ConnectingTunnel           ? tr(STR_SYNC_TUNNEL_CONNECTING)
                          : summary.signInRequired                                   ? tr(STR_ACCOUNT_SIGN_IN_AGAIN)
                          : summary.syncIssue == SyncIssue::Unreachable              ? tr(STR_SYNC_CANNOT_REACH_SERVER)
                          : summary.syncIssue == SyncIssue::TunnelUnreachable        ? tr(STR_SYNC_TAILNET_UNREACHABLE)
                          : summary.syncIssue == SyncIssue::WifiFailed               ? tr(STR_SYNC_WIFI_FAILED)
                          : summary.syncIssue == SyncIssue::Interrupted              ? tr(STR_SYNC_INTERRUPTED)
                          : summary.syncIssue == SyncIssue::Memory                   ? tr(STR_CATALOG_LOW_MEMORY)
                          : summary.syncIssue == SyncIssue::Quarantined              ? tr(STR_REFRESH_QUARANTINED)
                          : summary.syncIssue == SyncIssue::ServerBusy               ? tr(STR_SYNC_SERVER_NOT_READY)
                          : catalog_->catalogState() == CatalogSurface::State::Error ? tr(STR_CATALOG_LOAD_ERROR)
                          : catalog_->catalogState() == CatalogSurface::State::Loading ? tr(STR_CATALOG_LOADING_SAVED)
                          : summary.books.availability != Availability::Ready          ? tr(STR_CATALOG_NOT_SAVED)
                          : !summary.online                                            ? tr(STR_CATALOG_OFFLINE)
                                                                                       : nullptr;
    if (!message || retry) {
      formatCatalogCount(count, sizeof(count), summary.books.value, true);
      std::snprintf(
          label, sizeof(label),
          (summary.books.value == 1 ? tr(STR_CATALOG_SAVED_COUNT_ONE_FORMAT) : tr(STR_CATALOG_SAVED_COUNT_FORMAT)),
          count);
    }
    if (retry) {
      auto& age = count_;  // The book count has already been formatted into label_.
      const auto minutes = summary.checkedAgeMinutes;
      if (minutes == UINT32_MAX)
        std::snprintf(age, sizeof(age), "%s", tr(STR_CATALOG_AGE_UNKNOWN));
      else
        std::snprintf(age, sizeof(age),
                      minutes >= 1440 ? tr(STR_HOME_SYNC_DAYS_FORMAT)
                      : minutes >= 60 ? tr(STR_HOME_SYNC_HOURS_FORMAT)
                                      : tr(STR_HOME_SYNC_MINUTES_FORMAT),
                      static_cast<unsigned long>(minutes >= 1440 ? minutes / 1440
                                                 : minutes >= 60 ? minutes / 60
                                                                 : minutes));
      std::snprintf(detail_, sizeof(detail_), tr(STR_SERIES_PAIR_FORMAT), label, age);
      text(catalogRect(16, 64, 448, 20), detail_, 14);
      text(catalogRect(16, 90, 340, 50), message, 18);
      const auto action = catalogRect(374, 88, 90, 50);
      renderer.drawRoundedRect(action.x, action.y, action.width, action.height, BookSyncStyle::surfaceActionBorder,
                               catalogPixels(BookSyncStyle::surfaceActionRadius), true);
#ifdef SIMULATOR
      recordCatalogControl(action, catalogFocused(14), true);
#endif
      if (catalogFocused(14)) {
        TouchActionButtons::drawFocus(renderer, action, BookSyncStyle::FocusKind::SurfaceAction,
                                      catalogPixels(BookSyncStyle::surfaceActionRadius), textOnly_);
#ifdef SIMULATOR
        const auto focus = BookSyncStyle::focus(BookSyncStyle::FocusKind::SurfaceAction,
                                                catalogPixels(BookSyncStyle::surfaceActionRadius), textOnly_);
        recordCatalogFocus(Rect{action.x - focus.outset, action.y - focus.outset, action.width + 2 * focus.outset,
                                action.height + 2 * focus.outset},
                           focus.width, focus.radius);
#endif
      }
      text(catalogRect(386, 103, 66, 24), tr(STR_RETRY), 16, true);
      hit(action, 14);
    } else
      text(catalogRect(16, 68, 448, 18), message ? message : label, 13);
    const int shelfHeight = textOnly_ ? 172 : retry ? 182 : 194;
    for (uint8_t n = 0; n < 2; ++n) {
      const int top = 97 + (retry ? 49 : 0) + n * (shelfHeight + 12);
      const auto shelf = catalogRect(16, top, 448, shelfHeight);
      textContainer_ = shelf;
      if (textOnly_)
        renderer.drawRect(shelf.x, shelf.y, shelf.width, shelf.height);
      else
        renderer.drawRoundedRect(shelf.x, shelf.y, shelf.width, shelf.height, 1, catalogPixels(12), true);
      text(catalogRect(27, top + 20, 270, 28), n ? tr(STR_CATALOG_RECENT) : tr(STR_CATALOG_DISCOVER), 20, true);
      const auto* span = n < window.windowCount ? &window.windows[n] : nullptr;
      number(catalogRect(310, top + 23, 109, 20), span ? CatalogCount{span->total, span->availability} : CatalogCount{},
             true);
      // Shelf icon belongs to the content header, independently of shared chrome.
      const auto r = catalogRect(428, top + 25, 22, 22);
      renderer.drawIcon(n ? icon_booksync_clock_22.bits : icon_booksync_shuffle_22.bits, r.x, r.y, 22);
      const uint8_t control = n ? 5 : 0;
      const auto all = catalogRect(307, top + 9, 115, 50);
      hit(all, control);
      if (catalogFocused(control)) paintCatalogFocus(all);
      if (!span || span->availability != Availability::Ready) {
        text(catalogRect(27, top + 76, 420, 28),
             span ? stateTitle(CatalogSurface::catalogAvailabilityState(span->availability, span->count))
                  : stateTitle(catalog_->catalogState()),
             18);
        text(catalogRect(27, top + 112, 200, 24), tr(STR_RETRY), 16, true);
        hit(catalogRect(25, top + 105, 180, 50), control);
        continue;
      }
      // Ready with no rows is a complete empty shelf, not missing data.
      if (!span->count) text(catalogRect(27, top + 76, 420, 28), tr(STR_CATALOG_EMPTY), 18);
      for (uint8_t i = 0; i < span->count && i < 4 && span->first + i < window.count; ++i) {
        const auto& book = window.rows[span->first + i];
        const auto item =
            textOnly_ ? catalogRect(27, top + 58 + i * 29, 420, 24) : catalogRect(27 + i * 107, top + 58, 98, 130);
        hit(item, (n ? 6 : 1) + i);
        if (textOnly_)
          text(item, bookTitle(book), 17);
        else {
          paintCatalogCover(
              catalogRect(27 + i * 107 + (retry ? 9 : 0), top + (retry ? 68 : 58), retry ? 80 : 98, retry ? 90 : 110),
              book, span->first + i);
          text(catalogRect(27 + i * 107, top + (retry ? 163 : 173), 98, 17), bookTitle(book), 12);
        }
      }
    }
    const CatalogCount counts[] = {summary.books, summary.authors, summary.series, summary.onCard};
    const StrId titles[] = {StrId::STR_CATALOG_CATALOG, StrId::STR_HOME_AUTHORS, StrId::STR_HOME_SERIES,
                            StrId::STR_CATALOG_ON_CARD};
    const int top = 98 + (retry ? 48 : 0) + 2 * (shelfHeight + 12);
    for (uint8_t n = 0; n < 4; ++n) {
      const int x = 16 + (n % 2) * 230, y = top + (n / 2) * 112;
      const auto tile = catalogRect(x, y, 218, 100);
      textContainer_ = tile;
      if (textOnly_)
        renderer.drawRect(tile.x, tile.y, tile.width, tile.height);
      else
        renderer.drawRoundedRect(tile.x, tile.y, tile.width, tile.height, 1, catalogPixels(12), true);
      if (catalogFocused(n + 10)) paintCatalogFocus(tile, textOnly_ ? 0 : 12);
      text(catalogRect(x + 11, y + 7, 164, 26), I18n::getInstance().get(titles[n]), 20, true);
      icon(tile, n);
      number(catalogRect(x + 11, y + 34, 190, 36), counts[n]);
      const char* subtitle = n == 0 || n == 3 ? (counts[n].availability == Availability::Ready && counts[n].value == 1
                                                     ? tr(STR_CATALOG_BOOK_UNIT)
                                                     : tr(STR_CATALOG_BOOKS_UNIT))
                                              : tr(STR_HOME_BROWSE);
      if (!n && summary.collections.availability == Availability::Ready) {
        std::snprintf(label, sizeof(label),
                      summary.books.value == 1
                          ? (summary.collections.value == 1 ? tr(STR_CATALOG_COLLECTION_BOOK_ONE_FORMAT)
                                                            : tr(STR_CATALOG_COLLECTIONS_BOOK_ONE_FORMAT))
                          : (summary.collections.value == 1 ? tr(STR_CATALOG_COLLECTION_ONE_FORMAT)
                                                            : tr(STR_CATALOG_COLLECTIONS_FORMAT)),
                      unsigned(summary.collections.value));
        subtitle = label;
      } else if (n == 3 && summary.linked.availability == Availability::Ready && summary.sourceLabel[0]) {
        std::snprintf(
            label, sizeof(label),
            (summary.onCard.value == 1 ? tr(STR_CATALOG_SOURCE_BOOK_ONE_FORMAT) : tr(STR_CATALOG_SOURCE_FORMAT)),
            unsigned(summary.linked.value), summary.sourceLabel.data());
        subtitle = label;
      }
      text(catalogRect(x + 11, y + (textOnly_ ? 73 : 75), 196, 19), subtitle, 14);
      hit(tile, n + 10);
    }
    textContainer_ = safe();
  }
  void catalogRowMetadata(char (&value)[96], const QueryEntry& entry, const char* fileText,
                          bool transferText = false) const {
    const char* reading = entry.status == QueryShow::Finished    ? tr(STR_CATALOG_FINISHED)
                          : entry.status == QueryShow::Unread    ? tr(STR_CATALOG_UNREAD)
                          : entry.status == QueryShow::Reading   ? tr(STR_HOME_PAGE_READING)
                          : entry.status == QueryShow::Rereading ? tr(STR_CATALOG_REREADING)
                          : entry.status == QueryShow::OnHold    ? tr(STR_CATALOG_ON_HOLD)
                          : entry.status == QueryShow::Abandoned ? tr(STR_CATALOG_ABANDONED)
                                                                 : nullptr;
    char progress[48];
    if (!transferText && reading) {
      if ((entry.status == QueryShow::Reading || entry.status == QueryShow::Rereading) &&
          (entry.book.progressKnown || (entry.book.readingKnown && entry.book.pages))) {
        const auto percent =
            entry.book.progressKnown ? entry.book.progressPercent : uint64_t(entry.book.page) * 100 / entry.book.pages;
        std::snprintf(progress, sizeof(progress), tr(STR_CATALOG_STATUS_PERCENT_FORMAT), reading,
                      unsigned(percent > 100 ? 100 : percent));
        reading = progress;
      }
      std::snprintf(value, sizeof(value), "%s · %s", fileText, reading);
    } else {
      std::snprintf(value, sizeof(value), "%s", fileText);
    }
  }
  void seriesGroups() const {
    namespace kit = BookSyncPresentation;
    auto f = kit::surfaceFrame(renderer, CROSSINK_APP_CAP_TOUCH, textOnly_);
    const Rect bounds{0, 0, renderer.getScreenWidth(), renderer.getScreenHeight()};
    const auto back = f.back();
#ifdef SIMULATOR
    catalogBackLink = Rect{bounds.x + f.unit(12), back.y, f.unit(76), back.height};
    if (const char* path = std::getenv("BOOKSYNC_KIT_GEOMETRY")) {
      if (FILE* trace = std::fopen(path, "a")) {
        std::fprintf(trace, "frame %d %d %d %d\n", bounds.x, bounds.y, bounds.width, bounds.height);
        std::fclose(trace);
      }
    }
#endif
    drawSeriesHeaderStatus(renderer, bounds.x, bounds.y, bounds.width, headerStatus_);
    const int backX = bounds.x + f.unit(16), backY = back.y + back.height / 2;
    renderer.drawIcon(icon_booksync_back_25.bits, backX, backY - 12, 25);
    const int backWidth = renderer.getTextWidth(kit::font(kit::Type::Back), tr(STR_BACK), EpdFontFamily::BOLD);
    const int titleX = backX + f.unit(28) + backWidth + f.unit(16);
    kit::text(renderer, f, Rect{backX + f.unit(28), back.y, backWidth, back.height}, tr(STR_BACK), kit::Type::Back);
    hit(f.back(), 0, 8);
    // Keep the approved bold role; reinforce only this grouped heading's
    // one-bit ink, whose measured density was below the calibrated floor.
    kit::text(renderer, f, Rect{titleX, f.header().y, f.icon().x - titleX - f.unit(12), f.header().height},
              tr(STR_CATALOG_TITLE), kit::Type::SurfaceTitle, false, true, true);
    const auto search = f.icon();
    kit::headerAction(renderer, f, nullptr, true,
                      catalog_->catalogFocus() == catalog_->catalogVisibleRows() && !f.touch);
    hit(search, 0, 9);
    renderer.drawLine(bounds.x, bounds.y + f.unit(82), bounds.x + bounds.width, bounds.y + f.unit(82));
    kit::text(renderer, f, Rect{bounds.x + f.unit(16), bounds.y + f.unit(96), bounds.width - f.unit(32), f.unit(34)},
              tr(STR_CATALOG_TITLE), kit::Type::SurfaceTitle);
    // Captions use the native UI face on surfaces; its line needs the taller box.
    kit::text(renderer, f, Rect{bounds.x + f.unit(16), bounds.y + f.unit(132), bounds.width - f.unit(32), f.unit(24)},
              tr(STR_CATALOG_GROUPED_SERIES), kit::Type::Caption);
    const auto& result = catalog_->catalogResult();
    int top = bounds.y + f.unit(160);
    if (!result.count)
      kit::text(renderer, f, Rect{bounds.x + f.unit(16), top, bounds.width - f.unit(32), f.unit(48)},
                result.membershipComplete ? tr(STR_CATALOG_EMPTY) : tr(STR_CATALOG_PARTIAL_SAVED), kit::Type::Value);
    const int cardWidth = bounds.width - f.unit(32), inner = cardWidth - f.unit(24), gap = f.unit(10);
    const int coverWidth = (inner - 3 * gap) / 4, coverHeight = coverWidth * 3 / 2;
    for (uint8_t group = 0; group < result.count && group < 2; ++group) {
      const auto& entry = result.entries[group];
      bool progressKnown = false;
      for (uint8_t i = 0; i < catalog_->catalogGroupProgressCount(group); ++i)
        progressKnown = progressKnown || catalog_->catalogGroupProgress(group, i) != QueryShow::Unknown;
      const int cardHeight = f.textDevice ? f.unit(232) : f.unit(progressKnown ? 119 : 95) + coverHeight;
      const Rect card{bounds.x + f.unit(16), top, cardWidth, cardHeight};
      renderer.drawRoundedRect(card.x, card.y, card.width, card.height, 1, f.textDevice ? 0 : f.unit(12), true);
      const Rect header{card.x + f.unit(12), card.y + f.unit(11), inner, f.unit(50)};
      char all[48];
      if (result.membershipComplete)
        std::snprintf(all, sizeof(all), tr(STR_CATALOG_ALL_FORMAT), unsigned(entry.books));
      else
        std::snprintf(all, sizeof(all), tr(STR_CATALOG_PARTIAL_BOOKS_FORMAT), unsigned(entry.books));
#ifdef SIMULATOR
      // Record the actual draw wording alongside the kit's measured ink boxes.
      if (!result.membershipComplete) {
        if (const char* path = std::getenv("BOOKSYNC_KIT_GEOMETRY")) {
          if (FILE* trace = std::fopen(path, "a")) {
            std::fprintf(trace, "partial-count %s\npartial-state %s\n", all, tr(STR_CATALOG_PARTIAL_SAVED));
            std::fclose(trace);
          }
        }
      }
#endif
      const int labelWidth = renderer.getTextWidth(kit::font(kit::Type::Label), all, EpdFontFamily::BOLD) + 1;
      const int allWidth = std::max(f.unit(82), labelWidth);
      const Rect title{header.x, header.y, header.width - allWidth - f.unit(8), header.height};
      const Rect allBox{header.x + header.width - allWidth, header.y, allWidth, header.height};
      if (!f.touch && catalog_->catalogFocus() == group)
        renderer.drawRoundedRect(header.x - f.unit(4), header.y - f.unit(4), header.width + f.unit(8),
                                 header.height + f.unit(8), 2, 0, true);
      if (!f.touch && catalog_->catalogFocus() == catalog_->catalogVisibleRows() + 3 + group)
        renderer.drawRoundedRect(allBox.x - f.unit(4), allBox.y - f.unit(4), allBox.width + f.unit(8),
                                 allBox.height + f.unit(8), 2, f.textDevice ? 0 : f.unit(8), true);
      kit::text(renderer, f, title, entry.missing ? tr(STR_CATALOG_NO_SERIES) : entry.label.data(), kit::Type::Label);
      kit::text(renderer, f, Rect{allBox.x + allBox.width - labelWidth, allBox.y, labelWidth, allBox.height}, all,
                kit::Type::Label, false, true, true);
      hit(title, group, 2);
      hit(allBox, group, 4);
      int previewTop = header.y + header.height + f.unit(4);
      if (!f.textDevice && progressKnown) {
        const uint8_t segments = uint8_t(std::min<uint32_t>(entry.books, LibraryRows));
        const int dotGap = f.unit(4), barY = previewTop + f.unit(9);
        for (uint8_t i = 0; i < segments; ++i) {
          const int x = header.x + i * (inner + dotGap) / segments, w = (inner + dotGap) / segments - dotGap;
          renderer.drawRoundedRect(x, barY, w, f.unit(6), 1, f.unit(3), true);
          const auto state = catalog_->catalogGroupProgress(group, i);
          if (state == QueryShow::Finished)
            renderer.fillRect(x, barY, w, f.unit(6));
          else if (state == QueryShow::Reading || state == QueryShow::Rereading)
            renderer.fillRect(x, barY, w / 2, f.unit(6));
        }
        previewTop = barY + f.unit(18);
      }
      for (uint8_t item = 0; item < catalog_->catalogGroupPreviewCount(group); ++item) {
        const auto& book = catalog_->catalogGroupPreview(group, item);
        if (f.textDevice) {
          const Rect row{header.x, previewTop + item * f.unit(39), inner, f.unit(39)};
          kit::text(renderer, f, row, bookTitle(book), kit::Type::CoverCaption);
          renderer.drawLine(row.x, row.y + row.height - 1, row.x + row.width, row.y + row.height - 1);
          hit(row, group * 4 + item, 7);
        } else {
          const Rect cover{header.x + item * (coverWidth + gap), previewTop, coverWidth, coverHeight};
          paintCatalogCover(cover, book, group * 4 + item);
          kit::text(renderer, f, Rect{cover.x, cover.y + cover.height + f.unit(4), cover.width, f.unit(16)},
                    bookTitle(book), kit::Type::CoverCaption);
          hit(Rect{cover.x, cover.y, cover.width, cover.height + f.unit(24)}, group * 4 + item, 7);
        }
      }
      if (!catalog_->catalogGroupPreviewCount(group))
        kit::text(renderer, f, Rect{header.x, previewTop, inner, f.unit(24)}, tr(STR_CATALOG_PARTIAL_SAVED),
                  kit::Type::Caption);
      top += cardHeight + f.unit(12);
    }
    const bool paged = catalog_->catalogHasMore() || catalog_->catalogOffset();
    kit::footer(renderer, f, tr(STR_SERIES_TITLE),
                paged     ? ""
                : f.touch ? tr(STR_SERIES_TAP_CHOOSE)
                          : tr(STR_SERIES_BUTTON_HINT),
                tr(STR_SERIES_CONTEXT));
    if (paged) {
      TouchActionButtons::Layout layout;
      layout.container = Rect{bounds.x + f.unit(18), f.footer().y + f.unit(5), f.unit(118), f.unit(40)};
      layout.count = 2;
      layout.buttons[0] = Rect{layout.container.x, layout.container.y, f.unit(50), layout.container.height};
      layout.buttons[1] =
          Rect{layout.container.x + f.unit(64), layout.container.y, f.unit(50), layout.container.height};
      const char* labels[] = {"‹", "›"};
      const int focused = catalog_->catalogFocus() == catalog_->catalogVisibleRows() + 1   ? 0
                          : catalog_->catalogFocus() == catalog_->catalogVisibleRows() + 2 ? 1
                                                                                           : -1;
      kit::actionPills(renderer, f, layout, labels, -1, focused);
      for (uint8_t i = 0; i < 2; ++i) hit(layout.buttons[i], catalog_->catalogVisibleRows() + 1 + i);
    }
  }
  void list() const {
    using Panel = CatalogSurface::Panel;
    using State = CatalogSurface::State;
    const auto panel = catalog_->catalogPanel();
    const auto state = catalog_->catalogState();
    const auto count = catalog_->catalogVisibleRows();
    auto& label = label_;
    auto& numberValue = count_;
    auto& detail = detail_;
    if (panel == Panel::Browse) {
      text(catalogRect(16, 68, 448, 20), tr(STR_CATALOG_INDEXES), 14);
      for (uint8_t i = 0; i < catalog_->catalogBrowseCount(); ++i) {
        const int x = 16 + (i % 2) * 230, y = 98 + (i / 2) * 103;
        const auto tile = catalogRect(x, y, 218, 91);
        textContainer_ = tile;
        renderer.drawRoundedRect(tile.x, tile.y, tile.width, tile.height, 1, catalogPixels(8), true);
        if (catalogFocused(i)) paintCatalogFocus(tile, 8);
        const auto root = catalog_->catalogBrowseRootAt(i);
        text(catalogRect(x + 13, y + 13, 192, 25), rootTitle(root), 17, true);
        const auto value = catalog_->catalogRootCount(root);
        if (value.availability == Availability::Ready)
          formatCatalogCount(numberValue, sizeof(numberValue), value.value, true);
        else
          std::snprintf(numberValue, sizeof(numberValue), "—");
        std::snprintf(label, sizeof(label), "%s ›", numberValue);
        text(catalogRect(x + 13, y + 59, 192, 23), label, 15);
        hit(tile, i);
      }
      textContainer_ = safe();
      return;
    }
    const bool groups = panel == Panel::Groups, sources = panel == Panel::Sources;
    if (!sources) {
      const char* filterLabel = groups ? tr(STR_CATALOG_FILTER_ACTIVE) : tr(STR_CATALOG_FILTER);
      auto filter = catalogRect(16, 70, groups ? 73 : 59, 46);
      filter.y = std::max(filter.y, headerBottom() + 2);
      filter.width = BookSyncPresentation::pillWidth(renderer, presentation(), filterLabel, filter.width);
      BookSyncPresentation::pill(renderer, presentation(), filter, filterLabel, catalogFocused(count));
#ifdef SIMULATOR
      recordCatalogControl(filter, catalogFocused(count) && !mappedInput.hasTouch());
#endif
      hit(filter, count, 5);
      if (groups) {
        const char* chipLabel = catalog_->catalogRoot() == CatalogRoot::Authors ? tr(STR_CATALOG_BY_AUTHOR_REMOVE)
                                                                                : tr(STR_CATALOG_BY_SERIES_REMOVE);
        auto chip = catalogRect(99, 70, 103, 46);
        chip.y = filter.y;
        chip.x = std::max(chip.x, filter.x + filter.width + catalogPixels(10));
        chip.width = BookSyncPresentation::pillWidth(renderer, presentation(), chipLabel, chip.width);
        BookSyncPresentation::pill(renderer, presentation(), chip, chipLabel, catalogFocused(count * 2 + 3));
#ifdef SIMULATOR
        recordCatalogControl(chip, catalogFocused(count * 2 + 3) && !mappedInput.hasTouch());
#endif
        hit(chip, count * 2 + 3);
      }
    }
    const bool inlineSelection = catalog_->catalogPreparing() || catalog_->catalogInlineError() != DownloadError::None;
    const bool completed = catalog_->catalogTransferValue().state == DownloadState::Complete &&
                           catalog_->catalogSelectedBook().key.provenance.accountEpoch;
    if (state == State::NotSaved)
      std::snprintf(label, sizeof(label), "%s", tr(STR_HOME_NOT_SAVED));
    else if (state == State::Error)
      std::snprintf(label, sizeof(label), "%s", tr(STR_CATALOG_LIST_ERROR));
    else if (state == State::Unsupported)
      std::snprintf(label, sizeof(label), "%s", tr(STR_CATALOG_UNAVAILABLE_SOURCE));
    else if (state == State::Loading) {
      const auto preparation = library_.catalogPreparation();
      if (preparation.preparingCatalog)
        std::snprintf(label, sizeof(label), "%s %u/%u", tr(STR_INDEXING), unsigned(preparation.preparedBooks),
                      unsigned(preparation.preparationBooks));
      else
        std::snprintf(label, sizeof(label), "%s", tr(STR_HOME_LOADING));
    } else if (inlineSelection)
      std::snprintf(label, sizeof(label), "%s", bookTitle(catalog_->catalogSelectedBook()));
    else if (completed)
      std::snprintf(label, sizeof(label), "%s", tr(STR_CATALOG_COMPLETE_RETAINED));
    else if (!sources && !catalog_->catalogResult().membershipComplete)
      std::snprintf(label, sizeof(label), "%s", tr(STR_CATALOG_INCOMPLETE));
    else {
      formatCatalogCount(numberValue, sizeof(numberValue), catalog_->catalogTotal(), true);
      std::snprintf(
          label, sizeof(label),
          sources ? tr(STR_CATALOG_LISTS_COUNT_FORMAT)
          : catalog_->catalogRoot() == CatalogRoot::OnCard
              ? (catalog_->catalogTotal() == 1 ? tr(STR_CATALOG_VERIFIED_ONE_FORMAT) : tr(STR_CATALOG_VERIFIED_FORMAT))
          : groups                    ? (catalog_->catalogRoot() == CatalogRoot::Authors
                                             ? (catalog_->catalogTotal() == 1 ? tr(STR_CATALOG_AUTHOR_COUNT_ONE_FORMAT)
                                                                              : tr(STR_CATALOG_AUTHOR_COUNT_FORMAT))
                                             : (catalog_->catalogTotal() == 1 ? tr(STR_CATALOG_SERIES_COUNT_ONE_FORMAT)
                                                                              : tr(STR_CATALOG_SERIES_COUNT_FORMAT)))
          : state == State::Empty     ? (catalog_->catalogTotal() == 1 ? tr(STR_CATALOG_EMPTY_COUNT_ONE_FORMAT)
                                                                       : tr(STR_CATALOG_EMPTY_COUNT_FORMAT))
          : catalog_->catalogScoped() ? (catalog_->catalogTotal() == 1 ? tr(STR_CATALOG_SCOPE_COUNT_ONE_FORMAT)
                                                                       : tr(STR_CATALOG_SCOPE_COUNT_FORMAT))
          : catalog_->catalogDialog() != CatalogSurface::Dialog::None
              ? tr(STR_CATALOG_ALL_COUNT_FORMAT)
              : (catalog_->catalogTotal() == 1 ? tr(STR_CATALOG_ORDER_COUNT_ONE_FORMAT)
                                               : tr(STR_CATALOG_ORDER_COUNT_FORMAT)),
          numberValue);
    }
    text(catalogRect(16, sources ? 68 : 130, 448, 22), label, 14);
    if ((state == State::NotSaved || state == State::Error || state == State::Unsupported || state == State::Empty) &&
        !count) {
      const char* message = state == State::NotSaved      ? tr(STR_CATALOG_LIST_NOT_SAVED)
                            : state == State::Error       ? tr(STR_CATALOG_LIST_ERROR_HELP)
                            : state == State::Unsupported ? tr(STR_CATALOG_LISTS_UNSUPPORTED_HELP)
                            : sources                     ? tr(STR_CATALOG_NO_LISTS)
                                                          : tr(STR_CATALOG_EMPTY);
      text(catalogRect(16, sources ? 104 : 176, 448, 60), message, sources ? 18 : 20);
      if (state != State::Unsupported && !(sources && state == State::Empty))
        button(catalogRect(16, 237, state == State::Empty ? 66 : 70, 50),
               state == State::Empty ? tr(STR_CATALOG_FILTER) : tr(STR_RETRY), count + 3, 0, 18, false, false);
    }
    for (uint8_t i = 0; i < count && (catalog_->catalogDialog() == CatalogSurface::Dialog::None || i < 3); ++i) {
      if (sources) {
        const int y = 98 + i * 72;
        const auto row = catalogRect(16, y, 448, 60);
        textContainer_ = row;
        renderer.drawRoundedRect(row.x, row.y, row.width, row.height, 1, catalogPixels(8), true);
        if (catalogFocused(i)) paintCatalogFocus(row, 8);
        const auto& source = catalog_->catalogSourcesValue().rows[i];
        text(catalogRect(29, y + 20, 255, 28), source.title.data(), 18, true);
        if (source.books.availability == Availability::Ready)
          std::snprintf(
              label, sizeof(label),
              (source.books.value == 1 ? tr(STR_CATALOG_SOURCE_BOOKS_ONE_FORMAT) : tr(STR_CATALOG_SOURCE_BOOKS_FORMAT)),
              unsigned(source.books.value));
        else
          std::snprintf(label, sizeof(label), "— ›");
        text(catalogRect(290, y + 22, 161, 22), label, 15, false, 2);
        hit(row, i);
        continue;
      }
      const auto& entry = catalog_->catalogResult().entries[i];
      const int y = 160 + i * (groups ? (textOnly_ ? 154 : 159) : textOnly_ ? 83 : 91);
      if (groups) {
        const auto group = catalogRect(16, y, 448, 146);
        textContainer_ = group;
        text(catalogRect(16, y + 9, 290, 28),
             entry.missing ? (catalog_->catalogRoot() == CatalogRoot::Series ? tr(STR_CATALOG_NO_SERIES)
                                                                             : tr(STR_CATALOG_UNKNOWN_AUTHOR))
                           : entry.label.data(),
             19, true);
        if (!catalog_->catalogResult().membershipComplete)
          std::snprintf(label, sizeof(label), "%s", tr(STR_CATALOG_COUNT_UNKNOWN));
        else if (entry.books == 1)
          std::snprintf(label, sizeof(label), "%s", tr(STR_CATALOG_ONE_BOOK));
        else
          std::snprintf(label, sizeof(label), tr(STR_CATALOG_ALL_FORMAT), unsigned(entry.books));
        if (entry.books > 1 && catalog_->catalogResult().membershipComplete)
          allLink(catalogRect(311, y + 13, 153, 22), label);
        else
          text(catalogRect(311, y + 13, 153, 22), label, entry.books > 1 ? 14 : 13, entry.books > 1, 2);
        text(catalogRect(16, y + 43, 448, 20),
             catalog_->catalogRoot() == CatalogRoot::Authors ? tr(STR_CATALOG_TITLE_ORDER)
                                                             : tr(STR_CATALOG_SERIES_ORDER),
             13);
        if (entry.books > 1 && catalog_->catalogResult().membershipComplete) {
          const auto all = catalogRect(308, y, 156, 42);
          hit(all, i, 4);
          if (catalogFocused(count + 3 + i)) paintCatalogFocus(all);
        }
        if (catalog_->catalogRoot() == CatalogRoot::Series && !entry.missing) hit(catalogRect(16, y, 290, 42), i, 2);
      }
      const int rowY = y + (groups ? 64 : 0), rowH = textOnly_ ? 75 : groups ? 80 : 83;
      const auto row = catalogRect(16, rowY, 448, rowH);
      textContainer_ = row;
      BookSyncPresentation::row(renderer, presentation(), row, "", nullptr);
      if (catalogFocused(i)) paintCatalogFocus(row);
      hit(row, i);
      const int inset = textOnly_ ? 4 + (catalogFocused(i) ? 22 : 0) : 59;
      if (!textOnly_) {
        const auto cover = catalogRect(20, rowY + (groups ? 8 : 9), 43, 65);
        paintCatalogCover(cover, entry.book, i, groups ? 1 : unsigned(i + 1));
      } else if (catalogFocused(i))
        text(catalogRect(20, rowY + 25, 16, 25), ">", 19, true);
      const int titleInset = textOnly_ ? 13 : groups ? 15 : 17;
      text(catalogRect(16 + inset, rowY + titleInset, 448 - inset - 44, 28), bookTitle(entry.book), 19, true);
      const bool selected = entry.book.key == catalog_->catalogSelectedBook().key &&
                            catalog_->catalogSelectedBook().key.provenance.accountEpoch;
      const char* file = entry.onDevice == QueryTruth::Yes  ? tr(STR_CATALOG_ON_CARD)
                         : entry.onDevice == QueryTruth::No ? tr(STR_CATALOG_SERVER_ONLY)
                                                            : tr(STR_HOME_NOT_SAVED);
      const bool transfer =
          selected && (catalog_->catalogPreparing() || catalog_->catalogInlineError() != DownloadError::None ||
                       catalog_->catalogAvailabilityUnknown());
      if (transfer)
        file = catalog_->catalogPreparing()             ? tr(STR_CATALOG_PREPARING)
               : catalog_->catalogAvailabilityUnknown() ? tr(STR_HOME_NOT_SAVED)
               : catalog_->catalogChoices().availability == Availability::Unavailable
                   ? tr(STR_CATALOG_ACCESS)
                   : errorTitle(catalog_->catalogInlineError());
      catalogRowMetadata(detail, entry, file, transfer);
      if (selected && completed)
        std::snprintf(label, sizeof(label), "%s · %s", bookTitle(entry.book), tr(STR_CATALOG_ON_CARD));
      else if (!groups && entry.label[0] && !transfer)
        std::snprintf(label, sizeof(label), "%s · %s", entry.label.data(), detail);
      else
        std::snprintf(label, sizeof(label), "%s", detail);
      text(catalogRect(16 + inset, rowY + titleInset + 32, 448 - inset - 44, 36), label, 14);
      text(catalogRect(425, rowY + 18, 32, 36), "⋯", 26, false, 1);
      hit(catalogRect(415, rowY, 49, rowH), i, 1);
    }
    textContainer_ = safe();
    if (catalog_->catalogInlineError() == DownloadError::NoSpace)
      button(catalogRect(16, textOnly_ ? 582 : 622, 70, 50), tr(STR_RETRY), count + 3, 0, 18, false, false);
  }
  void formatCatalogBytes(char* out, size_t capacity, uint64_t value) const {
    if (value >= 1000000)
      std::snprintf(out, capacity, tr(STR_CATALOG_MB_FORMAT), (unsigned long long)(value / 1000000),
                    (unsigned long long)(value % 1000000 / 100000));
    else if (value >= 1000)
      std::snprintf(out, capacity, tr(STR_CATALOG_KB_FORMAT), (unsigned long long)(value / 1000));
    else
      std::snprintf(out, capacity, tr(STR_CATALOG_FILE_BYTES_FORMAT), (unsigned long long)value);
  }
  const char* catalogDialogText() const {
    using Dialog = CatalogSurface::Dialog;
    const auto dialog = catalog_->catalogDialog();
    const auto& job = catalog_->catalogTransferValue();
    const bool choices = dialog == Dialog::Choices;
    auto& label = label_;
    auto& received = count_;
    auto& total = total_;
    if (choices) {
      std::snprintf(label, sizeof(label), tr(STR_CATALOG_DESTINATION_FORMAT),
                    catalog_->catalogChoices().destination[0] ? catalog_->catalogChoices().destination.data()
                                                              : tr(STR_CATALOG_DESTINATION));
    } else if (dialog == Dialog::Login)
      std::snprintf(label, sizeof(label), "%s", tr(STR_CATALOG_NO_LOGIN));
    else if (job.state == DownloadState::Canceled)
      std::snprintf(label, sizeof(label), "%s", tr(STR_CATALOG_CANCELED_HELP));
    else if (job.state == DownloadState::Failed)
      std::snprintf(label, sizeof(label), "%s",
                    job.error == DownloadError::Unavailable ? tr(STR_CATALOG_CONNECTION_LOST) : errorTitle(job.error));
    else {
      formatCatalogBytes(received, sizeof(received), job.received);
      formatCatalogBytes(total, sizeof(total), job.total);
      if (job.totalKnown && job.total)
        std::snprintf(label, sizeof(label), tr(STR_CATALOG_HUMAN_PROGRESS_FORMAT), received, total,
                      unsigned(job.received >= job.total ? 100 : double(job.received) * 100 / job.total));
      else
        std::snprintf(label, sizeof(label), tr(STR_CATALOG_HUMAN_RECEIVED_FORMAT), received);
    }
    return label_;
  }
  int catalogDialogButtonY() const {
    if (catalog_->catalogDialog() == CatalogSurface::Dialog::Offline) return 141;
    const auto box = catalogRect(0, 0, 388, 200);
    const int lines = text(box, catalogDialogText(), 18, false, 0, UI_10_FONT_ID, true, true);
    return std::max(150, 109 + lines / std::max(1, catalogPixels(1)) + 14);
  }
  int catalogDialogHeight() const {
    using Dialog = CatalogSurface::Dialog;
    if (catalog_->catalogDialog() == Dialog::Choices) return 229 + catalog_->catalogChoices().count * 64;
    if (catalog_->catalogDialog() == Dialog::Offline) return 231;
    const auto state = catalog_->catalogTransferValue().state;
    const int contentHeight = 225 + catalogDialogButtonY() - 150;
    return catalog_->catalogDialog() == Dialog::TransferInfo &&
                   (state == DownloadState::Failed || state == DownloadState::Canceled)
               ? std::max(248, contentHeight)
               : contentHeight;
  }
  void paintCatalogDialog() const {
    paintingDialog_ = true;
    using Dialog = CatalogSurface::Dialog;
    const auto dialog = catalog_->catalogDialog();
    const auto& job = catalog_->catalogTransferValue();
    const bool choices = dialog == Dialog::Choices, offline = dialog == Dialog::Offline;
    const int height = catalogDialogHeight();
    const int top = catalogDialogTop(height);
    BookSyncPresentation::dimBackdrop(renderer, safe());
    const auto modal = catalogRect(24, top, 432, height);
    // CSS uses a 5px offset #999 shadow. Reuse the cover kit's ordered 1-bit
    // gray treatment, without a second framebuffer or private image buffer.
    const int shadow = catalogPixels(5);
    for (int y = modal.y + shadow; y < modal.y + modal.height + shadow; ++y)
      for (int x = modal.x + modal.width; x < modal.x + modal.width + shadow; ++x)
        renderer.drawPixel(x, y, cover::ditherBlack(153, x, y + ((x >> 2) & 3)));
    for (int y = modal.y + modal.height; y < modal.y + modal.height + shadow; ++y)
      for (int x = modal.x + shadow; x < modal.x + modal.width; ++x)
        renderer.drawPixel(x, y, cover::ditherBlack(153, x, y + ((x >> 2) & 3)));
    renderer.fillRect(modal.x, modal.y, modal.width, modal.height, false);
    renderer.drawRect(modal.x, modal.y, modal.width, modal.height, 2, true);
    textContainer_ = modal;
#ifdef SIMULATOR
    geometryLayer = 1;
    if (const char* path = std::getenv("BOOKSYNC_KIT_GEOMETRY")) {
      if (FILE* trace = std::fopen(path, "a")) {
        std::fprintf(trace, "owner 1 %d %d %d %d\n", modal.x, modal.y, modal.width, modal.height);
        std::fclose(trace);
      }
    }
#endif
    const char* title = choices                                ? tr(STR_DOWNLOAD)
                        : offline                              ? tr(STR_CATALOG_OFFLINE_PROMPT)
                        : dialog == Dialog::Login              ? tr(STR_CATALOG_DOWNLOAD_UNAVAILABLE)
                        : job.state == DownloadState::Canceled ? tr(STR_CATALOG_CANCELED)
                        : job.state == DownloadState::Failed   ? tr(STR_CATALOG_STOPPED)
                                                               : tr(STR_CATALOG_DOWNLOADING);
    text(catalogRect(46, top + 22, 388, offline ? 62 : 32), title, 23, true);
    text(catalogRect(46, top + (offline ? 99 : 70), 388, 26), bookTitle(catalog_->catalogSelectedBook()), 18);
    (void)catalogDialogText();
    auto& label = label_;
    if (!offline)
      text(catalogRect(46, top + 109, 388, std::max(50, catalogDialogButtonY() - 109 - 14)), label,
           job.state == DownloadState::Failed && job.error == DownloadError::Unavailable ? 17 : 18);
    hitCount_ = 0;
    if (choices) {
      for (uint8_t i = 0; i < catalog_->catalogChoices().count; ++i) {
        const int y = top + 148 + i * 64;
        const auto action = catalogRect(46, y, 388, 52);
        renderer.drawRoundedRect(action.x, action.y, action.width, action.height, 1, catalogPixels(22), true);
        if (catalogFocused(i))
          renderer.drawRoundedRect(action.x - 4, action.y - 4, action.width + 8, action.height + 8, 2,
                                   catalogPixels(26), true);
#ifdef SIMULATOR
        recordCatalogControl(action, catalogFocused(i) && !mappedInput.hasTouch());
#endif
        text(catalogRect(59, y + 16, 255, 24), catalog_->catalogChoices().rows[i].label.data(), 16, true);
        const auto& choice = catalog_->catalogChoices().rows[i];
        if (choice.bytesKnown)
          formatCatalogBytes(label, sizeof(label), choice.bytes);
        else
          std::snprintf(label, sizeof(label), "%s", tr(STR_CATALOG_SIZE_UNKNOWN));
        text(catalogRect(320, y + 18, 101, 20), label, 14, true, 2);
        hit(action, i);
      }
      button(catalogRect(46, top + 154 + catalog_->catalogChoices().count * 64, 388, 52), tr(STR_CANCEL),
             catalog_->catalogChoices().count);
    } else {
      const int y = top + catalogDialogButtonY(), h = offline ? 68 : 52;
      const bool resume = job.state == DownloadState::Failed || job.state == DownloadState::Canceled ||
                          job.state == DownloadState::Paused;
      button(catalogRect(46, y, 188, h),
             offline                   ? tr(STR_CATALOG_CONNECT)
             : dialog == Dialog::Login ? tr(STR_CATALOG_KEEP_BROWSING)
             : resume                  ? tr(STR_CATALOG_RESUME)
                                       : tr(STR_CANCEL),
             0);
      button(catalogRect(246, y, 188, h),
             offline                   ? tr(STR_CANCEL)
             : dialog == Dialog::Login ? tr(STR_CATALOG_SETUP)
                                       : tr(STR_BACK),
             1);
    }
    textContainer_ = safe();
  }
  void paintCatalogFooter() const {
    char label[48];
    const auto panel = catalog_->catalogPanel();
    std::snprintf(label, sizeof(label), "%s", tr(STR_CATALOG_SAVED_VIEW));
    if (panel == CatalogSurface::Panel::Dashboard)
      std::snprintf(label, sizeof(label), "‹ %s ›", tr(STR_CATALOG_TITLE));
    else if (catalog_->catalogDialog() == CatalogSurface::Dialog::None && !catalog_->catalogPreparing() &&
             !catalog_->catalogAvailabilityUnknown() && catalog_->catalogInlineError() == DownloadError::None &&
             catalog_->catalogTransferValue().state != DownloadState::Complete &&
             (catalog_->catalogHasMore() || catalog_->catalogOffset()) &&
             catalog_->catalogResult().membershipComplete) {
      const auto pages = catalog_->catalogPageCount();
      const auto page = unsigned(catalog_->catalogOffset() / catalog_->catalogPageRows() + 1);
      if (pages.availability != Availability::Ready)
        std::snprintf(label, sizeof(label), "‹ %u / ? ›", page);
      else
        std::snprintf(label, sizeof(label), "‹ %u / %u ›", page, unsigned(pages.value));
#ifdef SIMULATOR
      if (const char* path = std::getenv("BOOKSYNC_KIT_GEOMETRY")) {
        if (FILE* trace = std::fopen(path, "a")) {
          std::fprintf(trace, "pagination %u %u %u\n", page, unsigned(pages.value),
                       pages.availability == Availability::Ready);
          std::fclose(trace);
        }
      }
#endif
    }
    const auto frame = presentation();
    const auto footer = frame.footer();
    BookSyncPresentation::footer(renderer, frame, tr(STR_CATALOG_TITLE),
                                 mappedInput.hasTouch() ? tr(STR_BACK) : tr(STR_CATALOG_BACK_SELECT), label);
    const int navigationWidth = (footer.width - 3 * frame.unit(18)) / 2;
    const int navigationX = footer.x + footer.width - frame.unit(18) - navigationWidth;
    if (frame.touch && (catalog_->catalogHasMore() || catalog_->catalogOffset()))
      BookSyncPresentation::text(renderer, frame, Rect{navigationX, footer.y, navigationWidth, footer.height}, label,
                                 BookSyncPresentation::Type::Caption, true);
    if (panel != CatalogSurface::Panel::Dashboard && panel != CatalogSurface::Panel::Browse) {
      const auto count = catalog_->catalogVisibleRows();
      if (catalog_->catalogOffset()) hit(Rect{navigationX, footer.y, navigationWidth / 2, footer.height}, count + 1);
      if (catalog_->catalogHasMore())
        hit(Rect{navigationX + navigationWidth / 2, footer.y, navigationWidth - navigationWidth / 2, footer.height},
            count + 2);
    }
  }

 public:
  // Loading is foreground work: idle polling both delays each batch and drops
  // the CPU clock during a long scan. Index preparation is too: a reader
  // browsing a ready page while it runs will next open a group list that waits
  // for it (Home applies the same policy). Restore ordinary idle policy after.
  bool skipLoopDelay() override {
    return catalog_ && (catalog_->catalogState() == CatalogSurface::State::Loading ||
                        library_.catalogPreparation().preparingCatalog);
  }
  bool allowGlobalHomeSwipeGesture() const override { return false; }
  CatalogActivity(GfxRenderer& renderer, MappedInputManager& input, Library& library, CatalogRoute entry)
      : Activity("Library", renderer, input), library_(library), entry_(entry) {}
  void onEnter() override {
    Activity::onEnter();
    headerStatus_ = readSeriesHeaderStatus(library_);
    ownsLocal_ = !localLibraryActive();
    enterLocalLibrary();
#if CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
    textOnly_ = true;
#else
    textOnly_ = false;
#endif
    // <=32 KiB reused projection/filter/cursor workspace exceeds the small task
    // stack and is per-owner, so static shared storage would leak between screens.
    if (!allocateCatalog()) {
      finish();
      return;
    }
    if (!textOnly_) {
      bitmaps_ = makeUniqueNoThrow<CoverBitmap[]>(8);
      if (!bitmaps_)
        LOG_ERR("BSC", "Cannot allocate thumbnails (%u bytes); using placeholders", unsigned(8 * sizeof(CoverBitmap)));
    }
    LOG_INF("BSC", "Catalog bounded allocation: controller=%u thumbnails=%u",
            unsigned(compactQueryPage_ ? sizeof(CatalogSurface) + sizeof(CompactQueryResult)
                                       : CatalogSurface::allocationBytes()),
            unsigned(bitmaps_ ? 8 * sizeof(CoverBitmap) : 0));
    const auto entered = millis();
    catalog_->enterCatalog(textOnly_, entry_);
    LOG_INF("BSLIST", "Scene panel=%u root=%u", unsigned(catalog_->catalogPanel()), unsigned(catalog_->catalogRoot()));
    observeListRequest(entered);
#ifdef SIMULATOR
    sceneController = catalog_.get();
    sceneActivity = this;
#endif
    requestUpdate();
  }
  void onExit() override {
#ifdef SIMULATOR
    if (sceneController == catalog_.get()) sceneController = nullptr;
    if (sceneActivity == this) sceneActivity = nullptr;
#endif
    if (catalog_) catalog_->retireCatalog();
    bitmaps_.reset();
    catalog_.reset();
    coverPage_.reset();
    queryPage_.reset();
    compactQueryPage_.reset();
    if (ownsLocal_) leaveLocalLibrary();
    Activity::onExit();
  }
#ifdef SIMULATOR
  uint8_t scenarioGrayCovers() const { return grayTileCount_; }
  bool scenarioPageTarget(bool next, int& x, int& y) const {
    if (!catalog_) return false;
    const unsigned index = catalog_->catalogVisibleRows() + (next ? 2 : 1);
    for (uint8_t i = 0; i < hitCount_; ++i) {
      const auto& h = hits_[i];
      if (h.action || h.index != index || h.box.height < 44) continue;
      x = h.box.x + h.box.width / 2;
      y = h.box.y + h.box.height / 2;
      return true;
    }
    return false;
  }
  bool scenarioTapRetry() {
#if CROSSINK_APP_CAP_TOUCH
    RenderLock lock;  // Hit boxes are published by the render task.
    if (!mappedInput.hasTouch()) return false;
    for (uint8_t i = 0; i < hitCount_; ++i) {
      if (hits_[i].index != 14 || hits_[i].action) continue;
      const auto& r = hits_[i].box;
      mappedInput.simulatorInjectTouchDown(r.x + r.width / 2, r.y + r.height / 2);
      mappedInput.simulatorInjectTouchRelease(r.x + r.width / 2, r.y + r.height / 2);
      return true;
    }
#endif
    return false;
  }
  void scenarioEnterSeries(uint8_t group) {
    if (!catalog_ || !catalog_->catalogSeriesGroups()) return;
#if CROSSINK_APP_CAP_TOUCH
    if (mappedInput.hasTouch()) {
      for (uint8_t i = 0; i < hitCount_; ++i)
        if (hits_[i].action == 2 && hits_[i].index == group) {
          const auto b = hits_[i].box;
          const int x = b.x + b.width / 2, y = b.y + b.height / 2;
          mappedInput.simulatorInjectTouchDown(x, y);
          mappedInput.simulatorInjectTouchRelease(x, y);
          return;
        }
    }
#endif
    catalog_->selectCatalogControl(group);
    mappedInput.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  }
#endif
  void loop() override {
    if (!catalog_ || !networkDisplayReady()) return;
    {
      RenderLock lock;
      // Settle the admitted window before polling it under the same lock. A
      // failed try-lock must not turn a previous owner's window into an error.
      if (!networkAdmission().busy()) workLocalLibrary();
      bool update = catalog_->pollCatalog();
      const auto preparation = library_.catalogPreparation();
      const auto bucket = preparation.preparingCatalog ? preparation.preparedBooks / 2048 : UINT32_MAX;
      if (bucket != preparationBucket_) {
        preparationBucket_ = bucket;
        // Only a Loading page paints "Indexing n/m". Repainting a ready page
        // changes no pixels but holds the render lock for a whole e-ink
        // refresh, and touch is sampled only by this loop: a swipe started in
        // that window lost its origin and was dropped.
        update = catalog_->catalogState() == CatalogSurface::State::Loading || update;
      }
      if (listTimingPending_ && !listQueryMs_ && catalog_->catalogState() != CatalogSurface::State::Loading)
        listQueryMs_ = millis() - listStarted_;
      if (catalog_->catalogSeriesGroups()) {
        const auto status = readSeriesHeaderStatus(library_);
        update = (status != headerStatus_) || update;
        headerStatus_ = status;
      }
      if (!catalog_->catalogLive()) {
        finish();
        return;
      }
      for (uint8_t i = 0; bitmaps_ && i < catalog_->catalogCoverCount(); ++i) {
        const auto ref = catalog_->catalogCover(i);
        const bool grayView =
            catalog_->catalogPanel() == CatalogSurface::Panel::Dashboard || catalog_->catalogSeriesGroups();
        if (!(ref == loaded_[i]) || grayView != loadedGrayView_[i]) {
          loaded_[i] = ref;
          loadedGrayView_[i] = grayView;
          bitmaps_[i].width = bitmaps_[i].height = 0;
          // The reference is immutable, but panel changes request a different
          // pixel packing. Do not retain a legacy view when Back returns here.
          if (ref.id) {
            if (grayView)
              library_.readGrayscaleCover(ref, bitmaps_[i]);
            else
              library_.readCover(ref, bitmaps_[i]);
          }
          update = true;
        }
      }
      const auto inputStarted = millis();
      if (!mappedInput.isPhysicalPressed(MappedInputManager::Button::Confirm)) longConfirmHandled_ = false;
      const auto issue = catalog_->catalogSummaryValue().syncIssue;
      const bool errorActions =
          catalog_->catalogPanel() == CatalogSurface::Panel::Dashboard && (syncRetryAvailable(issue));
      if (!longConfirmHandled_ && catalog_->catalogDialog() == CatalogSurface::Dialog::None &&
          mappedInput.isPressed(MappedInputManager::Button::Confirm) && mappedInput.getHeldTime() >= 1000) {
        longConfirmHandled_ = true;
        mappedInput.suppressNextConfirmRelease();
        if (catalog_->catalogPanel() == CatalogSurface::Panel::Dashboard && catalog_->catalogFocus() == 14)
          catalog_->activateCatalog(true);
        else if (catalog_->catalogPanel() == CatalogSurface::Panel::Groups &&
                 catalog_->catalogRoot() == CatalogRoot::Series)
          catalog_->catalogSeries(catalog_->catalogFocus());
        else
          catalog_->catalogDetails(catalog_->catalogFocus());
        // Consume this navigation below in the same loop, before its caller
        // can be retired by a later Back/account change.
        update = true;
      } else if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
        catalog_->backCatalog();
        update = true;
      } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down)) ||
                 (errorActions && mappedInput.wasReleased(MappedInputManager::Button::Right))) {
        inputFocus_ = true;
        catalog_->stepCatalog(1);
        update = true;
      } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up)) ||
                 (errorActions && mappedInput.wasReleased(MappedInputManager::Button::Left))) {
        inputFocus_ = true;
        catalog_->stepCatalog(-1);
        update = true;
      } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
        inputFocus_ = true;
        catalog_->activateCatalog();
        update = true;
      } else if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
        catalog_->catalogDetails(catalog_->catalogFocus());
        update = true;
      } else if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
        catalog_->catalogSeries(catalog_->catalogFocus());
        update = true;
      }
      const auto swipe = catalogSwipe();
      if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
        inputFocus_ = false;
        update = catalog_->pageCatalog(swipe == MappedInputManager::SwipeDir::Up ? 1 : -1) || update;
      }
      int x = 0, y = 0;
      unsigned long heldMs = 0;
      if (mappedInput.wasScreenTapped(x, y, heldMs)) {
        const auto bounds = presentation().backLink();
        if (x >= bounds.x && x < bounds.x + bounds.width && y >= bounds.y && y < bounds.y + bounds.height)
          catalog_->backCatalog();
        else
          for (uint8_t n = hitCount_; n > 0; --n) {
            const auto& h = hits_[n - 1];
            if (x >= h.box.x && x < h.box.x + h.box.width && y >= h.box.y && y < h.box.y + h.box.height) {
              if (h.action == 8)
                catalog_->backCatalog();
              else if (h.action == 9)
                catalog_->catalogFilter();
              else if (h.action == 7)
                catalog_->activateCatalogGroupPreview(h.index / 4, h.index % 4);
              else if (h.action == 5)
                catalog_->catalogFilter();
              else if (h.action == 1)
                catalog_->catalogDetails(h.index);
              else if (h.action == 2)
                catalog_->catalogSeries(h.index);
              else if (heldMs >= 1000 && (((catalog_->catalogPanel() == CatalogSurface::Panel::Books ||
                                            catalog_->catalogPanel() == CatalogSurface::Panel::Groups) &&
                                           h.index < catalog_->catalogVisibleRows()) ||
                                          (catalog_->catalogPanel() == CatalogSurface::Panel::Dashboard &&
                                           h.index > 0 && h.index < 10 && h.index != 5)))
                catalog_->catalogDetails(h.index);
              else {
                catalog_->selectCatalogControl(h.action == 4 ? catalog_->catalogVisibleRows() + 3 + h.index : h.index);
                catalog_->activateCatalog(heldMs >= 1000);
              }
              break;
            }
          }
        update = true;
      }
      if (!catalog_->catalogLive()) {
        finish();
        return;
      }
      observeListRequest(inputStarted);
      if (listTimingPending_ && !listLoadingShown_ && catalog_->catalogState() == CatalogSurface::State::Loading &&
          millis() - listStarted_ >= 250)
        update = true;
      if (update) requestUpdate();
    }
    if (takeCatalogAccountRequest()) {
      showServiceChoice(renderer, mappedInput, library_);
      return;
    }
    BookKey detailKey;
    if (takeBookDetailRequest(detailKey)) {
      auto screen = createBookDetailScreen(renderer, mappedInput, library_, detailKey);
      if (screen) {
        // Covered activities retain their object: discard regenerable rows
        // before the child allocates its detail workspace, keeping navigation.
        {
          RenderLock lock;
          catalog_->saveCatalogReturn(catalogReturn_);
          catalog_.reset();
          coverPage_.reset();
          queryPage_.reset();
          compactQueryPage_.reset();
          bitmaps_.reset();
          loaded_.fill({});
#ifdef SIMULATOR
          sceneController = nullptr;
#endif
        }
        startActivityForResult(std::move(screen), [this](const ActivityResult&) {
          RenderLock lock;
          allocateCatalog();
          if (!catalog_) {
            LOG_ERR("BSC", "Cannot restore catalog surface (%u bytes)", unsigned(sizeof(CatalogSurface)));
            finish();
            return;
          }
          if (!catalog_->restoreCatalogReturn(catalogReturn_)) {
            finish();
            return;
          }
          if (!textOnly_) {
            bitmaps_ = makeUniqueNoThrow<CoverBitmap[]>(8);
            if (!bitmaps_) LOG_ERR("BSC", "Cannot restore catalog thumbnails");
          }
#ifdef SIMULATOR
          sceneController = catalog_.get();
#endif
          requestUpdate();
        });
      }
      return;
    }
    std::array<char, 64> detailSeriesKey{};
    if (takeDetailSeriesRequest(detailSeriesKey)) {
      showSeries(renderer, mappedInput, library_, detailSeriesKey.data());
      return;
    }
    std::string path;
    if (takeIndexedOpenRequest(path)) activityManager.goToReader(path);
  }
  void paintFrame() {
    if (!catalog_ || !catalog_->catalogLive()) return;
    paintingDialog_ = false;
    hitCount_ = grayTileCount_ = 0;
    placeholderCount_ = 0;
    renderer.clearScreen();
    const auto s = safe();
    textContainer_ = s;
#ifdef SIMULATOR
    catalogGeometryCount = 0;
    catalogControlCount = 0;
    catalogFocusCount = 0;
    catalogGeometryWidth = renderer.getScreenWidth();
    catalogGeometryHeight = renderer.getScreenHeight();
    geometryLayer = 0;
    if (const char* path = std::getenv("BOOKSYNC_KIT_GEOMETRY")) {
      if (FILE* trace = std::fopen(path, "w")) std::fclose(trace);
    }
#endif
    if (catalog_->catalogSeriesGroups()) {
#ifdef SIMULATOR
      const bool capture = std::getenv("BOOKSYNC_SERIES_SURFACES");
      if (capture) seriesScenarioBeginGeometry();
#endif
      seriesGroups();
#ifdef SIMULATOR
      BookSyncPresentation::setGeometrySink(nullptr);
#endif
      return;
    }
    catalogHeader(catalog_->catalogPanel() == CatalogSurface::Panel::Dashboard ? tr(STR_CATALOG_TITLE)
                  : catalog_->catalogPanel() == CatalogSurface::Panel::Browse  ? tr(STR_CATALOG_BROWSE_TITLE)
                  : catalog_->catalogEntryTitle()[0]                           ? catalog_->catalogEntryTitle()
                  : catalog_->catalogScopeTitle()[0]                           ? catalog_->catalogScopeTitle()
                                                                               : rootTitle(catalog_->catalogRoot()));
#ifdef SIMULATOR
    catalogBackLink = presentation().backLink();
#endif
    if (catalog_->catalogPanel() == CatalogSurface::Panel::Dashboard)
      dashboard();
    else
      list();
    paintCatalogFooter();
    if (catalog_->catalogDialog() != CatalogSurface::Dialog::None) paintCatalogDialog();
  }
  void paintGrayRegions() const {
    for (uint8_t i = 0; i < placeholderCount_; ++i)
      paintPlaceholder(placeholders_[i].box, placeholders_[i].number, true);
    for (uint8_t i = 0; i < grayTileCount_; ++i) paintCachedImage(grayTiles_[i].box, grayTiles_[i].index);
  }
  void render(RenderLock&&) override {
    if (!catalog_ || !catalog_->catalogLive() || deferCatalogLoading()) return;
    if (catalog_->catalogState() == CatalogSurface::State::Loading) listLoadingShown_ = true;
#ifdef SIMULATOR
    ++paints;
#endif
    const auto frameStarted = millis();
    renderer.setRenderMode(GfxRenderer::BW);
    paintFrame();
    listPaintMs_ = millis() - frameStarted;
    const auto displayStarted = millis();
    const bool modalGray =
        catalog_->catalogDialog() != CatalogSurface::Dialog::None && renderer.supportsTextGrayscale();
    if (!grayTileCount_ && !placeholderCount_ && !modalGray) {
      renderer.displayBuffer(HalDisplay::FAST_REFRESH);
      finishListTiming(millis() - displayStarted);
      return;
    }
    // Direct explicitly combines the base and gray activation. The initial BW
    // frame already encodes both absolute planes outside the gray rectangles;
    // replace only those rectangles in-place, then restore their BW masks.
    if (!modalGray && !renderer.isDisplayInverted() && renderer.supportsDirectGrayscale() &&
        renderer.displayDirectGrayscaleBase(HalDisplay::HALF_REFRESH)) {
      for (const auto mode : {GfxRenderer::GRAYSCALE_LSB, GfxRenderer::GRAYSCALE_MSB}) {
        renderer.setRenderMode(mode);
        paintGrayRegions();
        if (mode == GfxRenderer::GRAYSCALE_LSB)
          renderer.copyGrayscaleLsbBuffers();
        else
          renderer.copyGrayscaleMsbBuffers();
      }
      renderer.displayGrayBuffer();
      renderer.setRenderMode(GfxRenderer::BW);
      paintGrayRegions();
      renderer.cleanupGrayscaleWithFrameBuffer();
      finishListTiming(millis() - displayStarted);
      return;
    }
    // Same base + LSB/MSB overlay contract as reader images. Repaint the cheap
    // cached BW scene afterwards instead of allocating a full-screen backup.
    renderer.displayGrayscaleBase(HalDisplay::HALF_REFRESH);
    for (const auto mode : {GfxRenderer::GRAYSCALE_LSB, GfxRenderer::GRAYSCALE_MSB}) {
      if (modalGray) {
        renderer.setRenderMode(GfxRenderer::BW);
        paintFrame();
        const int height = catalogDialogHeight();
        const auto modal = catalogRect(24, catalogDialogTop(height), 432, height);
        const int offset = catalogPixels(5);
        BookSyncPresentation::encodePlane(renderer, safe(), modal, mode == GfxRenderer::GRAYSCALE_MSB,
                                          Rect{modal.x + offset, modal.y + offset, modal.width, modal.height});
        renderer.setRenderMode(mode);
      } else {
        renderer.clearScreen(0x00);
        renderer.setRenderMode(mode);
        for (uint8_t i = 0; i < placeholderCount_; ++i)
          paintPlaceholder(placeholders_[i].box, placeholders_[i].number, true);
        for (uint8_t i = 0; i < grayTileCount_; ++i) paintCachedImage(grayTiles_[i].box, grayTiles_[i].index);
      }
      if (mode == GfxRenderer::GRAYSCALE_LSB)
        renderer.copyGrayscaleLsbBuffers();
      else
        renderer.copyGrayscaleMsbBuffers();
    }
    renderer.displayGrayBuffer();
    renderer.setRenderMode(GfxRenderer::BW);
    paintFrame();
    renderer.cleanupGrayscaleWithFrameBuffer();
    finishListTiming(millis() - displayStarted);
  }
};
}  // namespace
std::unique_ptr<Activity> createCatalogScreen(GfxRenderer& renderer, MappedInputManager& input, Library& library,
                                              CatalogRoute entry) {
  auto screen = makeUniqueNoThrow<CatalogActivity>(renderer, input, library, entry);
  if (!screen) LOG_ERR("BSC", "Cannot allocate catalog activity");
  return screen;
}
#ifdef SIMULATOR
void showCatalogScene(GfxRenderer& renderer, MappedInputManager& input, Library& library) {
  auto screen = createCatalogScreen(renderer, input, library);
  if (screen) activityManager.replaceActivity(std::move(screen));
}
uint32_t catalogScenePaints() { return paints; }
uint8_t catalogSceneGrayCovers() { return sceneActivity ? sceneActivity->scenarioGrayCovers() : 0; }
bool writeCatalogGeometry(const char* path) {
  const char* kitPath = std::getenv("BOOKSYNC_KIT_GEOMETRY");
  FILE* trace = kitPath ? std::fopen(kitPath, "r") : nullptr;
  if (!trace) return false;
  char line[128];
  Rect owner{};
  unsigned layer = 0, kitTexts = 0;
  while (std::fgets(line, sizeof(line), trace)) {
    Rect box{}, ink{};
    if (std::sscanf(line, "frame %d %d %d %d", &owner.x, &owner.y, &owner.width, &owner.height) == 4) {
      layer = 0;
    } else if (std::sscanf(line, "owner %u %d %d %d %d", &layer, &owner.x, &owner.y, &owner.width, &owner.height) ==
               5) {
      // The Library supplies the owning panel/layer; the kit supplies actual ink.
    } else if (std::sscanf(line, "text %d %d %d %d %d %d %d %d", &box.x, &box.y, &box.width, &box.height, &ink.x,
                           &ink.y, &ink.width, &ink.height) == 8 &&
               ink.width && ink.height) {
      recordCatalogText(ink, box, owner, "FK measured text", uint8_t(layer));
      ++kitTexts;
    }
  }
  std::fclose(trace);
  // Touch screens can draw their entire catalog with the native catalog path:
  // a hidden physical footer is no longer guaranteed to contribute kit text.
  if (!kitTexts && !catalogGeometryCount) return false;
  FILE* file = std::fopen(path, "w");
  if (!file) return false;
  std::fprintf(file, "{\"screen\":[0,0,%d,%d],\"back_link\":[%d,%d,%d,%d],\"capacity_exhausted\":%s,\"texts\":[",
               catalogGeometryWidth, catalogGeometryHeight, catalogBackLink.x, catalogBackLink.y, catalogBackLink.width,
               catalogBackLink.height, catalogGeometryCount >= catalogGeometry.size() ? "true" : "false");
  for (unsigned n = 0; n < catalogGeometryCount; ++n) {
    const auto& value = catalogGeometry[n];
    std::fprintf(file, "%s{\"label\":\"", n ? "," : "");
    for (unsigned char c : value.label) {
      if (!c) break;
      if (c == '"' || c == '\\') std::fputc('\\', file);
      if (c >= 32) std::fputc(c, file);
    }
    std::fprintf(file, "\",\"layer\":%u,\"baseline\":%d", unsigned(value.layer), value.baseline);
    const Rect values[] = {value.ink, value.slot, value.container};
    const char* keys[] = {"ink", "slot", "container"};
    for (unsigned i = 0; i < 3; ++i) {
      const auto r = values[i];
      std::fprintf(file, ",\"%s\":[%d,%d,%d,%d]", keys[i], r.x, r.y, r.width, r.height);
    }
    std::fputc('}', file);
  }
  std::fprintf(file, "],\"controls_exhausted\":%s,\"controls\":[",
               catalogControlCount >= catalogControls.size() ? "true" : "false");
  for (unsigned i = 0; i < catalogControlCount; ++i) {
    const auto& c = catalogControls[i];
    std::fprintf(file, "%s{\"bounds\":[%d,%d,%d,%d],\"layer\":%u,\"focused\":%s,\"rounded\":%s}", i ? "," : "",
                 c.bounds.x, c.bounds.y, c.bounds.width, c.bounds.height, unsigned(c.layer),
                 c.focused ? "true" : "false", c.rounded ? "true" : "false");
  }
  std::fprintf(file, "],\"focuses_exhausted\":%s,\"focuses\":[",
               catalogFocusCount >= catalogFocuses.size() ? "true" : "false");
  for (unsigned i = 0; i < catalogFocusCount; ++i) {
    const auto& f = catalogFocuses[i];
    std::fprintf(file, "%s{\"bounds\":[%d,%d,%d,%d],\"layer\":%u,\"width\":%d,\"radius\":%d}", i ? "," : "", f.bounds.x,
                 f.bounds.y, f.bounds.width, f.bounds.height, unsigned(f.layer), f.width, f.radius);
  }
  std::fprintf(file, "]}\n");
  return std::fclose(file) == 0;
}

CatalogSurface* catalogSceneController() { return sceneController; }
void catalogSceneEnterSeries(uint8_t group) {
  if (sceneActivity) sceneActivity->scenarioEnterSeries(group);
}
#endif
}  // namespace booksync

#ifdef SIMULATOR
namespace booksync {
bool catalogScenarioPageTarget(bool next, int& x, int& y) {
  return sceneActivity && sceneActivity->scenarioPageTarget(next, x, y);
}
bool catalogScenarioTapRetry() { return sceneActivity && sceneActivity->scenarioTapRetry(); }
}  // namespace booksync
#endif
