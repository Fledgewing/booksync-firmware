// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "CaptureTextReference.h"
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
#include "booksync/services/Layout.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/ui/widgets/Dust.h"
#include "WidgetActionReference.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace dustWidgetScenario {
using namespace booksync;
struct Fixture final : Library {
  HomePage page{};
  LibraryWindow publication{};
  DustWidget dust{};
  CoverBitmap cover{};
  ClockStatus clock{};
  unsigned batches = 0;
  mutable unsigned reads = 0, dustReads = 0;
  unsigned opens = 0, nexts = 0, other = 0, coverRequests = 0;
  mutable unsigned coverReads = 0;
  bool artwork = true, pendingArtwork = false;
  Capabilities capabilities() const override { return {true, true, false}; }
  Snapshot snapshot() const override { return {Availability::Ready, 1, 1, false, false, false}; }
  ClockStatus clockStatus() const override { return clock; }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {publication.publication, 1, true}; }
  void readWindow(LibraryWindow& out) const override {
    ++reads;
    out = publication;
  }
  void readDust(DustWidget& out) const override {
    ++dustReads;
    out = dust;
  }
  bool requestBatch(WindowBatchRequest batch) override {
    ++batches;
    ++publication.publication;
    publication.availability = Availability::Ready;
    publication.windowCount = batch.count;
    publication.count = 0;
    for (unsigned i = 0; i < batch.count; ++i) {
      auto& span = publication.windows[i];
      span = {};
      span.request = batch.windows[i];
      span.first = publication.count;
      span.bytes = sizeof(WindowSpan);
      span.availability =
          span.request.source == WindowSource::Unknown ? Availability::Unsupported : Availability::Ready;
      if (span.availability == Availability::Ready) {
        span.total = 7;
        span.count = 1;
        span.bytes += sizeof(BookRow);
        auto& row = publication.rows[publication.count++];
        row = {};
        std::snprintf(row.title.data(), row.title.size(), "Synthetic sibling book");
      }
    }
    return true;
  }
  CommandStatus open(BookKey key) override {
    if (!(key == dust.book.key)) return CommandStatus::Unavailable;
    ++opens;
    return CommandStatus::Accepted;
  }
  bool nextDust(uint64_t token) override {
    if (token != dust.nextToken) return false;
    ++nexts;
    ++dust.book.key.ordinal;
    ++dust.nextToken;
    std::snprintf(dust.book.title.data(), dust.book.title.size(), "The Quiet Shore");
    makeCover();
    ++publication.publication;
    return true;
  }
  CommandStatus submit(Intent) override {
    ++other;
    return CommandStatus::Unavailable;
  }
  CommandStatus requestCover(BookKey key) override {
    if (!(key == dust.book.key)) return CommandStatus::Unavailable;
    ++coverRequests;
    return artwork ? CommandStatus::Accepted : CommandStatus::Unsupported;
  }
  CoverReference coverReference(BookKey key) const override {
    return artwork && !pendingArtwork && key == dust.book.key ? CoverReference{dust.book.key.ordinal + 1, 38, 60}
                                                              : CoverReference{};
  }
  bool readCover(CoverReference reference, CoverBitmap& out) const override {
    if (reference.id != dust.book.key.ordinal + 1 || !artwork || pendingArtwork) return false;
    ++coverReads;
    out = cover;
    return true;
  }
  void makeCover() {
    cover.width = 38;
    cover.height = 60;
    cover.pixels.fill(255);
    auto pixel = [&](int x, int y, bool black = true) {
      if (x < 0 || x >= 38 || y < 0 || y >= 60) return;
      const auto bit = static_cast<uint8_t>(0x80 >> (x % 8));
      if (black)
        cover.pixels[y * 5 + x / 8] &= static_cast<uint8_t>(~bit);
      else
        cover.pixels[y * 5 + x / 8] |= bit;
    };
    for (int y = 1; y < 16; ++y)
      for (int x = 1; x < 37; ++x) pixel(x, y);
    auto letter = [&](char c, int x, int y) {
      static constexpr uint8_t glyphs[26][5] = {
          {2, 5, 7, 5, 5}, {6, 5, 6, 5, 6}, {3, 4, 4, 4, 3}, {6, 5, 5, 5, 6}, {7, 4, 6, 4, 7}, {7, 4, 6, 4, 4},
          {3, 4, 5, 5, 3}, {5, 5, 7, 5, 5}, {7, 2, 2, 2, 7}, {1, 1, 1, 5, 2}, {5, 5, 6, 5, 5}, {4, 4, 4, 4, 7},
          {5, 7, 7, 5, 5}, {5, 7, 7, 7, 5}, {2, 5, 5, 5, 2}, {6, 5, 6, 4, 4}, {2, 5, 5, 3, 1}, {6, 5, 6, 5, 5},
          {3, 4, 2, 1, 6}, {7, 2, 2, 2, 2}, {5, 5, 5, 5, 7}, {5, 5, 5, 5, 2}, {5, 5, 5, 7, 5}, {5, 5, 2, 5, 5},
          {5, 5, 2, 2, 2}, {7, 1, 2, 4, 7}};
      if (c < 'A' || c > 'Z') return;
      for (int row = 0; row < 5; ++row)
        for (int col = 0; col < 3; ++col)
          if (glyphs[c - 'A'][row] & (4 >> col)) pixel(x + col, y + row, false);
    };
    const char* top = dust.book.key.ordinal ? "QUIET" : "THE SLOW";
    const char* bottom = dust.book.key.ordinal ? "SHORE" : "ROAD";
    const int topX = (38 - static_cast<int>(std::strlen(top)) * 4 + 1) / 2,
              bottomX = (38 - static_cast<int>(std::strlen(bottom)) * 4 + 1) / 2;
    for (int n = 0; top[n]; ++n) letter(top[n], topX + n * 4, 3);
    for (int n = 0; bottom[n]; ++n) letter(bottom[n], bottomX + n * 4, 9);
    for (int offset : {-40, -20, 0, 20, 40})
      for (int x = 0; x <= 90; ++x) {
        const int y = x + offset;
        if (y < 0 || y > 120) continue;
        const int px = 2 + x * 34 / 90, py = 17 + y * 41 / 120;
        pixel(px, py);
        pixel(px + 1, py);
      }
  }

  void scene(unsigned index) {
    page = {};
    page.revision = 1;
    page.cols = 2;
    page.rows = index == 8 ? 7 : 6;
    page.textOnly = std::strcmp(Layout::deviceClass(), "x3") == 0;
    page.count = page.textOnly ? 1 : 2;
    page.pages = 1;
    if (!page.textOnly) page.widgets[0] = {WidgetKind::Dust, WindowSource::Unknown, 0, 0, 2, 1};
    page.widgets[page.count - 1] = {WidgetKind::Browse, WindowSource::OnDevice, 0, 1, 2, 1};
    dust.clear();
    dust.status.state = TimeCardState::Ready;
    dust.book.key.provenance = {1, 1, 0, 0};
    std::snprintf(dust.book.title.data(), dust.book.title.size(), "The Slow Road");
    dust.files = 12;
    dust.totalBytes = 48ull * 1024 * 1024;
    dust.nextToken = 7;
    dust.fileAgeKnown = true;
    dust.fileAgeDays = 184;
    clock = {ClockEvidence::Synchronized, 1795867200, 0, {2026, 11, 28, 6, 12, 0, 0}};
    artwork = true;
    pendingArtwork = false;
    if (index == 1) dust.status.state = TimeCardState::Empty;
    if (index == 2) dust.status.state = TimeCardState::NotSaved;
    if (index == 3) dust.status.state = TimeCardState::Off;
    if (index == 4) dust.status.state = TimeCardState::Unsupported;
    if (index == 5 || index == 8) dust.status.state = TimeCardState::Oversize;
    if (index == 6) dust.status.state = TimeCardState::Unavailable;
    if (index == 7) {
      dust.status.stale = true;
      dust.status.ageDays = 2;
    }
    if (index == 9) dust.fileAgeDays = 0;
    if (index == 10) dust.fileAgeKnown = false;
    if (index == 11) {
      std::snprintf(dust.book.title.data(), dust.book.title.size(),
                    "An independently saved local title that is much too long for the compact Gathering dust strip");
      dust.book.titleTruncated = true;
    }
    if (index == 12) artwork = false;
    if (index == 13) pendingArtwork = true;
    if (index == 16) {
      clock = {};
      dust.fileAgeKnown = false;
    }
    makeCover();
    batches = reads = dustReads = opens = nexts = other = coverRequests = coverReads = 0;
  }
};
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_DUST_CAPTURES");
  if (!output) return false;
  mappedInputManager.simulatorClearInputFrame();
  static Fixture fixture;
  static unsigned frame = 0;
  static unsigned scene = []() {
    const char* selected = std::getenv("BOOKSYNC_DUST_SCENE_INDEX");
    const auto index = selected ? std::strtoul(selected, nullptr, 10) : 0;
    if (index >= 18) std::_Exit(6);
    return static_cast<unsigned>(index);
  }();
  if (frame++ == 0) {
    fixture.scene(scene);
    showHomeScene(renderer, mappedInputManager, fixture);
  }
#if CROSSINK_APP_CAP_TOUCH
  const bool touch = mappedInputManager.hasTouch();
#else
  const bool touch = false;
#endif
  if (frame == 18 && scene == 15 && !fixture.page.textOnly && !touch)
    mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  if (frame == 20 && !fixture.page.textOnly &&
      (scene == 5 || scene == 8 || scene == 14 || scene == 15 || scene == 17)) {
#if CROSSINK_APP_CAP_TOUCH
    if (touch) {
      const int x = scene == 14   ? 340
                    : scene == 17 ? 30
                                  : 420,
                y = scene == 17                ? 130
                    : scene == 5 || scene == 8 ? 155
                                               : 140;
      mappedInputManager.simulatorInjectTouchDown(x, y);
      mappedInputManager.simulatorInjectTouchRelease(x, y);
    } else
#endif
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  }
  if (frame < 40) return true;
  if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(2);
  {
    RenderLock lock;
    const bool enabled = !fixture.page.textOnly;
    const unsigned expectedBatches = enabled && scene == 5 ? 2 : 1,
                   expectedReads = expectedBatches + (enabled && scene == 15 ? 1 : 0);
    if (fixture.batches != expectedBatches || fixture.reads != expectedReads ||
        fixture.dustReads != (enabled ? expectedReads : 0) ||
        fixture.opens != (enabled && (scene == 14 || scene == 17) ? 1u : 0u) ||
        fixture.nexts != (enabled && scene == 15 ? 1u : 0u) || fixture.other) {
      LOG_ERR("BSDU", "Dust publication/input isolation failed: %u/%u/%u open=%u next=%u", fixture.batches,
              fixture.reads, fixture.dustReads, fixture.opens, fixture.nexts);
      std::_Exit(3);
    }
    const bool ready = enabled && widgets::Dust::dustState(fixture.dust) == TimeCardState::Ready && scene != 8;
    const unsigned expectedCoverRequests = ready ? (scene == 15 ? 2 : 1) : 0;
    const unsigned expectedCoverReads = ready && scene != 12 && scene != 13 ? (scene == 15 ? 2 : 1) : 0;
    if (fixture.coverRequests != expectedCoverRequests || fixture.coverReads != expectedCoverReads) {
      LOG_ERR("BSDU", "Dust cover cache isolation failed: %u/%u", fixture.coverRequests, fixture.coverReads);
      std::_Exit(5);
    }
    std::filesystem::create_directories(output);
    static constexpr const char* names[] = {"known",       "empty",         "not-saved", "off",           "unsupported",
                                            "oversize",    "unavailable",   "stale",     "small",         "zero-age",
                                            "age-unknown", "long-title",    "no-cover",  "cover-pending", "open",
                                            "next",        "clock-unknown", "cover-open"};
    const auto path = std::filesystem::path(output) / (std::string(enabled ? names[scene] : "x3-off") + ".pgm");
    FILE* image = std::fopen(path.c_str(), "wb");
    if (!image) std::_Exit(4);
    std::fprintf(image, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, image);
    std::fclose(image);
    if (enabled && scene == 7)
      captureTextReference(output, "age.reference", "Saved 2 days ago", BookSyncPresentation::sansFace(8).id, 256, false, EpdFontFamily::REGULAR, true);
    if (enabled && (scene == 0 || scene == 7))
      widgetActionReference(output, "open.reference", tr(STR_OPEN));
  }
  if (fixture.page.textOnly || std::getenv("BOOKSYNC_DUST_SCENE_INDEX") || ++scene == 18) {
    LOG_INF("BSDU", "BookSync Gathering dust PASS: scenes=%u paint-io=0",
            fixture.page.textOnly || std::getenv("BOOKSYNC_DUST_SCENE_INDEX") ? 1 : 18);
    std::fflush(nullptr);
    widgetActionReference(output, "book-title.reference", "The Slow Road", BookSyncPresentation::Type::Button, 208, false, false, BOOKSYNC_LABEL_FONT_ID);
    std::_Exit(0);
  }
  frame = 0;
  return true;
}
}  // namespace dustWidgetScenario
