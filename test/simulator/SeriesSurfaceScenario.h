// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>
#include <SDL.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "SeriesJackets.h"
#include "activities/Activity.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/system/CatalogScreen.h"
#include "booksync/system/SeriesScreen.h"
#include "booksync/ui/Series.h"
#include "fontIds.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace seriesSurfaceScenario {
using namespace booksync;
inline constexpr const char* Names[] = {"series-ready",
                                        "series-offline",
                                        "series-incomplete",
                                        "series-saved",
                                        "series-unknown",
                                        "series-loading",
                                        "series-not-saved",
                                        "series-empty",
                                        "series-error",
                                        "series-preview",
                                        "series-offline-preview",
                                        "series-gap",
                                        "series-preview-ten",
                                        "series-count",
                                        "series-count-invalid",
                                        "series-files",
                                        "series-review",
                                        "series-connect-failed",
                                        "series-file-unavailable",
                                        "series-preview-error",
                                        "series-incomplete-notice",
                                        "series-unavailable",
                                        "series-no-eligible",
                                        "series-queue",
                                        "series-paused",
                                        "series-auth",
                                        "series-resume",
                                        "series-file-error",
                                        "series-row-canceled",
                                        "series-canceled",
                                        "series-complete"};
struct Fixture : Library {
  bool headerStatusKnown = true;
  ClockStatus clockStatus() const override {
    ++reads;
    if (!headerStatusKnown) return {};
    ClockStatus value;
    value.evidence = ClockEvidence::Retained;
    value.utcSeconds = 1;
    value.local.year = 2026;
    value.local.hour = 22;
    return value;
  }
  DeviceSnapshot deviceStatus() const override {
    ++reads;
    if (!headerStatusKnown) return {};
    DeviceSnapshot value;
    value.battery.supported = value.battery.percentKnown = true;
    value.battery.percent = 100;
    return value;
  }
  uint8_t scene = 0;
  mutable uint32_t reads = 0;
  uint32_t writes = 0, opens = 0;
  uint64_t nextFlow = 0;
  QueryResult members{};
  SeriesPlanView plan{};
  SeriesFlowView value{};
  Capabilities capabilities() const override { return {true, true, true}; }
  Snapshot snapshot() const override {
    ++reads;
    return {Availability::Ready, 2, 3};
  }
  AccountView accountView() const override {
    ++reads;
    AccountView v;
    v.ticket = {7, 3};
    v.available = v.accountSupported = true;
    v.signedIn = scene != 25;
    return v;
  }
  CommandStatus submit(Intent) override {
    ++writes;
    return CommandStatus::Unavailable;
  }
  CommandStatus open(BookKey) override {
    ++opens;
    ++writes;
    return CommandStatus::Accepted;
  }
  bool requestQuery(const QueryRequest& request) override {
    ++writes;
    members.clear();
    members.provenance = {2, 3, 7, 1};
    members.requestId = request.requestId;
    members.publication = request.requestId;
    members.count = 3;
    members.matchedBooks = 8;
    members.hasMore = true;
    members.availability = Availability::Ready;
    static constexpr const char* Titles[] = {"First Light", "River Glass", "Stone Path"};
    for (uint8_t i = 0; i < 3; ++i) {
      auto& row = members.entries[i];
      row.book.key = {members.provenance, i};
      std::strcpy(row.book.title.data(), Titles[i]);
      std::strcpy(row.label.data(), "Example Press");
      row.book.readingKnown = i == 1;
      row.book.page = 42;
      row.book.pages = 100;
      row.seriesPositionKnown = true;
      row.seriesPosition = i == 1 ? 1.5 : i == 2 ? 2 : 1;
      row.onDevice = i < 2 || scene == 3 ? QueryTruth::Yes : QueryTruth::No;
      row.status = i == 0 ? QueryShow::Finished : i == 1 ? QueryShow::Reading : QueryShow::Unread;
    }
    if (scene == 5 || scene == 6) {
      members.count = 0;
      members.availability = Availability::NotSaved;
    }
    if (scene == 7) {
      members.count = 0;
      members.matchedBooks = 0;
    }
    if (scene == 8) {
      members.count = 0;
      members.availability = Availability::Unavailable;
    }
    return true;
  }
  void readQuery(QueryResult& out) const override {
    ++reads;
    out = members;
  }
  // The X3 Library reads its five-row page; a larger page is Unavailable.
  void readCompactQuery(CompactQueryResult& out) const override {
    ++reads;
    out.clear();
    static_cast<QueryResultInfo&>(out) = members;
    if (members.count > out.entries.size()) {
      out.clear();
      out.availability = Availability::Unavailable;
      return;
    }
    for (uint16_t i = 0; i < members.count; ++i) out.entries[i] = members.entries[i];
  }
  bool requestSeries(SeriesRequest request) override {
    ++writes;
    plan.clear();
    plan.requestId = request.requestId;
    plan.provenance = {2, 3, 7, 1};
    plan.total = 8;
    plan.countsKnown = true;
    plan.offline = scene == 1;
    plan.read = 2;
    plan.reading = 1;
    plan.progressCount = 8;
    for (uint8_t i = 0; i < plan.progressCount; ++i) {
      plan.progress[i].status = i == 0 || i == 4 ? QueryShow::Finished
                                : i == 1         ? QueryShow::Reading
                                                 : QueryShow::Unread;
      plan.progress[i].known = i == 1;
      plan.progress[i].percent = i == 1 ? 42 : 0;
    }
    plan.count = 3;
    plan.deviceKnown = true;
    plan.availability = Availability::Ready;
    std::strcpy(plan.title.data(), "The Lantern Cycle");
    std::strcpy(plan.author.data(), "Example Press");
    for (uint8_t i = 0; i < 3; ++i) {
      plan.next[i].book.key = {plan.provenance, uint32_t(i + 2)};
      plan.next[i].positionKnown = true;
      plan.next[i].position = i + 2;
      std::snprintf(plan.next[i].book.title.data(), 96, "%s",
                    i == 0   ? "Stone Path"
                    : i == 1 ? "Far Shore"
                             : "Winter Gate");
    }
    if (scene == 2) {
      plan.membershipIncomplete = true;
      plan.availability = Availability::Unsupported;
    }
    if (scene == 3) {
      plan.remainingSaved = true;
      plan.count = 0;
    }
    if (scene == 4) {
      plan.deviceKnown = false;
      plan.count = 0;
    }
    if (scene == 5) {
      plan.pending = true;
      plan.availability = Availability::NotSaved;
    }
    if (scene == 6) plan.availability = Availability::NotSaved;
    return true;
  }
  void readSeries(SeriesPlanView& out) const override {
    ++reads;
    out = plan;
  }
  CommandStatus requestCover(BookKey) override {
    ++writes;
    return CommandStatus::Accepted;
  }
  CoverReference coverReference(BookKey key) const override {
    ++reads;
    return {key.ordinal + 1, 80, 120};
  }
  bool readCover(CoverReference reference, CoverBitmap& out) const override {
    ++reads;
    out.pixels.fill(0xff);
    out.width = 80;
    out.height = 120;
    out.bitsPerPixel = 2;
    std::copy(Jackets[(reference.id - 1) % Jackets.size()].begin(), Jackets[(reference.id - 1) % Jackets.size()].end(),
              out.pixels.begin());
    return true;
  }
  CommandStatus seriesAction(const SeriesFlowRequest& request) override {
    ++writes;
    if (request.action == SeriesAction::Close) return CommandStatus::Accepted;
    if (request.action != SeriesAction::Begin) {
      if (request.action == SeriesAction::Preview) value.scene = SeriesFlowScene::Preview;
      ++value.revision;
      return CommandStatus::Accepted;
    }
    value.clear();
    value.flow = ++nextFlow;
    value.owner = request.owner;
    value.requestId = request.series.requestId;
    value.revision = 1;
    value.online = scene != 10 && scene != 24;
    value.plan = plan;
    value.plan.token = 42;
    value.plan.requested = scene == 12 ? 10 : 3;
    value.plan.count = scene == 12 ? 10 : 3;
    value.plan.earlierKnown = scene == 11;
    std::strcpy(value.plan.earlier.book.title.data(), "First Light");
    value.plan.earlier.book.key = {plan.provenance, 1};
    for (uint8_t i = 0; i < value.plan.count; ++i) {
      auto& member = value.plan.next[i];
      member.book.key = {plan.provenance, uint32_t(i + 2)};
      static constexpr const char* NextTitles[] = {"Stone Path", "Far Shore", "Winter Gate", "Quiet Tide", "North Wind",
                                                   "Last Ember", "Glass Sea", "Open Sky",    "High Water", "Dawn Road"};
      std::snprintf(member.book.title.data(), 96, "%s", NextTitles[i]);
      member.positionKnown = true;
      member.position = i + 2;
      value.review[i].bytes = i == 2 && scene != 12 ? 838861 : 1258291;
      value.review[i].sizeKnown = scene == 12 ? i % 3 != 0 : i != 1;
      value.review[i].supported = true;
      std::strcpy(value.review[i].label.data(), "EPUB");
      std::strcpy(value.review[i].destination.data(), "Configured Books folder");
    }
    if (scene == 11) {
      value.plan.count = 1;
      value.plan.next[0] = value.plan.next[2];
      value.review[0] = value.review[2];
    }
    value.scene = SeriesFlowScene::Preview;
    if (scene == 15) {
      value.scene = SeriesFlowScene::Files;
      value.fileCount = 2;
      value.fileRow = 0;
      std::strcpy(value.files[0].label.data(), "EPUB · Standard");
      std::strcpy(value.files[1].label.data(), "EPUB · Large print");
      value.files[0].choice = 1;
      value.files[1].choice = 2;
      value.files[0].sizeKnown = true;
      value.files[0].bytes = 1258291;
      value.files[1].sizeKnown = true;
      value.files[1].bytes = 1677722;
    }
    if (scene == 16) {
      value.scene = SeriesFlowScene::Review;
      value.review[2].supported = false;
    }
    if (scene >= 17 && scene <= 22) {
      value.scene = SeriesFlowScene::Notice;
      value.notice = static_cast<SeriesNotice>(scene - 17);
    }
    if (scene >= 23) {
      value.scene = SeriesFlowScene::Queue;
      value.queue.id = 91;
      value.queue.count = 3;
      value.queue.sequence = 1;
      value.queue.availability = Availability::Ready;
      value.queue.paused = scene >= 24 && scene <= 26;
      value.queue.complete = scene >= 29;
      for (uint8_t i = 0; i < 3; ++i) {
        auto& row = value.queue.items[i];
        row.title = value.plan.next[i].book.title;
        row.job = i == 1 ? 1 : 0;
        row.state = i == 0 ? SeriesItemState::Complete : i == 1 ? SeriesItemState::Running : SeriesItemState::Queued;
      }
      value.queue.active = 1;
      value.queue.received = 384 * 1024;
      if (scene >= 24 && scene <= 26) {
        value.queue.items[1].state = SeriesItemState::Paused;
        value.queue.items[2].state = SeriesItemState::Paused;
      }
      if (scene == 27) {
        value.queue.items[1].state = SeriesItemState::Failed;
        value.queue.items[1].error = DownloadError::NoSpace;
      }
      if (scene == 28 || scene == 29) value.queue.items[1].state = SeriesItemState::Canceled;
      if (scene == 29) value.queue.items[2].state = SeriesItemState::Canceled;
      if (scene == 28) {
        value.queue.items[2].state = SeriesItemState::Running;
        value.queue.active = 2;
        value.queue.totalKnown = true;
        value.queue.total = 1536 * 1024;
      }
      if (scene == 30) {
        value.queue.items[1].state = SeriesItemState::Complete;
        value.queue.items[2].state = SeriesItemState::Unsupported;
      }
    }
    for (const auto& row : value.queue.items) {
      if (row.state == SeriesItemState::Complete)
        ++value.queue.saved;
      else if (row.state == SeriesItemState::Canceled)
        ++value.queue.skipped;
      else if (row.state == SeriesItemState::Failed || row.state == SeriesItemState::Unsupported)
        ++value.queue.failed;
    }
    for (auto& row : value.queue.items)
      row.cancelable = row.state != SeriesItemState::Complete && row.state != SeriesItemState::Canceled &&
                       row.state != SeriesItemState::Unsupported && !row.cancelWanted;
    return CommandStatus::Accepted;
  }
  void readSeriesFlow(SeriesFlowView& out) const override {
    ++reads;
    out = value;
  }
};
// Use the production F36a owner for the existing grouped Library context.
struct GroupContextFixture final : Fixture {
  unsigned connects = 0, seriesEntries = 0;
  CommandStatus showCatalogSeries(std::array<char, 64> key) override {
    ++seriesEntries;
    scene = 0;
    showSeries(renderer, mappedInputManager, *this, key.data());
    return CommandStatus::Accepted;
  }
  CommandStatus connectForDownload(BookKey) override {
    ++connects;
    return CommandStatus::Unavailable;
  }
  CatalogSummary catalogSummary() const override {
    ++reads;
    CatalogSummary summary;
    summary.provenance = {2, 3, 7, 1};
    summary.publication = 1;
    summary.online = true;
    summary.books = {14, Availability::Ready};
    summary.authors = {1, Availability::Ready};
    summary.series = {2, Availability::Ready};
    summary.onCard = {2, Availability::Ready};
    return summary;
  }
  bool requestQuery(const QueryRequest& request) override {
    ++writes;
    members.clear();
    members.provenance = {2, 3, 7, 1};
    members.requestId = request.requestId;
    members.publication = request.requestId;
    members.availability = Availability::Ready;
    const bool grouped = request.kind == QueryKind::Groups;
    const unsigned group = !grouped && request.seriesKey[16] == '1';
    static constexpr const char* titles[] = {"First Light", "River Glass",   "Stone Path", "Far Shore",
                                             "Winter Gate", "Quiet Tide",    "North Wind", "Last Ember",
                                             "After Rain",  "Night Crossing"};
    members.matchedBooks = grouped ? 14 : group ? 6 : 8;
    members.count = grouped ? 2 : std::min<uint16_t>(request.limit, members.matchedBooks);
    members.optionTotal = grouped ? 2 : 0;
    members.membershipComplete = true;
    members.bytes = members.count * sizeof(QueryEntry);
    for (uint8_t i = 0; i < members.count; ++i) {
      auto& row = members.entries[i];
      const unsigned ordinal = grouped ? i * 4 : group * 4 + i;
      row.book.key = {members.provenance, ordinal};
      std::snprintf(row.book.title.data(), row.book.title.size(), "%s", titles[ordinal]);
      if (grouped) {
        std::snprintf(row.label.data(), row.label.size(), "%s", i ? "The Tide Cycle" : "The Lantern Cycle");
        std::snprintf(row.groupKey.data(), row.groupKey.size(), "synthetic-group-%u", i);
        row.books = i ? 6 : 8;
      }
      row.status = grouped || group ? QueryShow::Unknown
                   : i == 0         ? QueryShow::Finished
                   : i == 1         ? QueryShow::Reading
                                    : QueryShow::Unread;
      if (!grouped) {
        std::snprintf(row.label.data(), row.label.size(), "Example Press");
        row.seriesPositionKnown = true;
        row.seriesPosition = i == 1 ? 1.5 : i == 0 ? 1 : i;
        row.book.readingKnown = i == 1;
        row.book.page = 42;
        row.book.pages = 100;
      }
      row.onDevice = QueryTruth::Yes;
    }
    return true;
  }
};
inline void rawCapture(const char* directory, const char* name, int width, int height) {
  std::filesystem::create_directories(directory);
  auto path = std::filesystem::path(directory) / (std::string(name) + ".pgm");
  FILE* file = std::fopen(path.c_str(), "wb");
  if (!file) std::_Exit(31);
  std::fprintf(file, "P5\n%d %d\n255\n", width, height);
  display.presentIfNeeded();
  SDL_Renderer* panelOutput = nullptr;
  for (uint32_t id = 1; id < 32; ++id)
    if (auto* window = SDL_GetWindowFromID(id))
      if (auto* candidate = SDL_GetRenderer(window)) panelOutput = candidate;
  int w = 0, h = 0;
  if (!panelOutput || SDL_GetRendererOutputSize(panelOutput, &w, &h) || w != width - 4 || h != height - 4 || w > 1024)
    std::_Exit(61);
  // Host-only scanline scratch; never part of the embedded firmware.
  std::array<uint32_t, 1024> scanline{};
  for (int y = 0; y < height; ++y) {
    if (y >= 2 && y < height - 2) {
      SDL_Rect row{0, y - 2, w, 1};
      if (SDL_RenderReadPixels(panelOutput, &row, SDL_PIXELFORMAT_ARGB8888, scanline.data(), w * 4)) std::_Exit(62);
    }
    for (int x = 0; x < width; ++x)
      std::fputc(x < 2 || x >= width - 2 || y < 2 || y >= height - 2 ? 255 : scanline[x - 2] & 255, file);
  }
  if (std::fclose(file)) std::_Exit(32);
}
inline bool tick() {
  const char* directory = std::getenv("BOOKSYNC_SERIES_SURFACES");
  if (!directory) return false;
  mappedInputManager.simulatorClearInputFrame();
  static Fixture fixture;
  static unsigned frame = 0;
  const auto f = frame++;
  if (f == 0) showHomeScene(renderer, mappedInputManager, fixture);
  if (f >= 8 && f < 8 + 31 * 24) {
    const unsigned scene = (f - 8) / 24, step = (f - 8) % 24;
    if (step == 0) {
      fixture.scene = scene;
      showSeries(renderer, mappedInputManager, fixture, "synthetic-series");
    }
    if (step == 4 && scene >= 9) seriesScenarioBegin(scene == 13 || scene == 14, scene == 14 ? "0" : nullptr);
    if (scene == 23 && step == 6 && std::getenv("BOOKSYNC_SERIES_QUEUE_CONTROL_PROBE")) {
      if (!seriesScenarioQueueBack()) std::_Exit(42);
      LOG_INF("BSS", "Series queue controls PASS: initial Confirm presses Back without canceling a row");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    if (scene == 13 && step == 6 && std::getenv("BOOKSYNC_SERIES_CONTROL_PROBE")) {
      if (!seriesScenarioCountControls()) std::_Exit(41);
      LOG_INF("BSS", "Series count controls PASS: Back default, Left/Right focus, Confirm presses, Back returns");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    if (step == 12) {
      const auto reads = fixture.reads, writes = fixture.writes;
      if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(33);
      RenderLock lock;
      if (reads != fixture.reads || writes != fixture.writes) std::_Exit(34);
      if (!seriesScenarioInvariant()) std::_Exit(36);
      rawCapture(directory, Names[scene], renderer.getScreenWidth(), renderer.getScreenHeight());
      const auto geometry = std::filesystem::path(directory) / (std::string(Names[scene]) + ".geometry.json");
      seriesScenarioGeometry(geometry.c_str());
    }
    if (step == 16 || (step == 20 && scene >= 9) || (step == 22 && scene == 16))
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
    if (step == 19) {
      RenderLock lock;
      const int expected = scene < 9 ? -1 : int(scene == 16 ? SeriesScene::Preview : SeriesScene::Page);
      if (seriesScenarioScene() != expected) std::_Exit(42);
      LOG_INF("BSS", "Series Back PASS: %s", Names[scene]);
    }
    if (step == 23 && seriesScenarioScene() != -1) std::_Exit(43);
  }
  constexpr unsigned contextFrame = 8 + 31 * 24 + 8;
  static GroupContextFixture groups;
  if (f == contextFrame) showCatalogScene(renderer, mappedInputManager, groups);
  if (f == contextFrame + 5) {
    RenderLock lock;
    auto* catalog = catalogSceneController();
    if (!catalog) std::_Exit(37);
    catalog->browseCatalog(CatalogRoot::Series, true);
    catalog->pollCatalog();
  }
  if (f == contextFrame + 18) {
    const auto reads = groups.reads, writes = groups.writes;
    if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(38);
    RenderLock lock;
    if (groups.reads != reads || groups.writes != writes || groups.connects || !catalogSceneController() ||
        catalogSceneController()->catalogPanel() != CatalogSurface::Panel::Groups ||
        catalogSceneController()->catalogVisibleRows() != 2) {
      LOG_ERR("BSS", "Group context assertion: reads=%u/%u writes=%u/%u connects=%u panel=%d rows=%u",
              groups.reads, reads, groups.writes, writes, groups.connects,
              catalogSceneController() ? int(catalogSceneController()->catalogPanel()) : -1,
              catalogSceneController() ? unsigned(catalogSceneController()->catalogVisibleRows()) : 0);
      std::fflush(nullptr);
      std::_Exit(39);
    }
    // The X3 (no PSRAM) Library has no cover window: Series is its plain
    // grouped list, with no book previews under each series. That list is
    // the Library's own renderer, so its text geometry is checked by
    // catalog_surface.py, not by the Series painter's recorder here.
    const uint8_t previews = catalogSceneController()->catalogShelves() ? 4 : 0;
    if (previews) {
      if (!seriesScenarioInvariant()) std::_Exit(36);
      const auto geometry = std::filesystem::path(directory) / "series-group-context.geometry.json";
      seriesScenarioGeometry(geometry.c_str());
    }
    if (catalogSceneController()->catalogSeriesGroups() != (previews != 0) ||
        catalogSceneController()->catalogGroupPreviewCount(0) != previews ||
        catalogSceneController()->catalogGroupPreviewCount(1) != previews) {
      LOG_ERR("BSS", "Group preview counts: %u/%u", unsigned(catalogSceneController()->catalogGroupPreviewCount(0)),
              unsigned(catalogSceneController()->catalogGroupPreviewCount(1)));
      std::fflush(nullptr);
      std::_Exit(39);
    }
    rawCapture(directory, "series-group-context", renderer.getScreenWidth(), renderer.getScreenHeight());
    if (fixture.opens || groups.opens) std::_Exit(35);
  }
  static uint32_t beforeEntryPaints = 0;
  if (f == contextFrame + 20) {
    RenderLock lock;
    beforeEntryPaints = seriesPaints();
    if (catalogSceneController()->catalogSeriesGroups())
      catalogSceneEnterSeries(0);
    else
      catalogSceneController()->catalogSeries(0);  // the plain list's row 0
  }
  if (f == contextFrame + 27 && (groups.seriesEntries != 1 || seriesPaints() <= beforeEntryPaints || groups.opens))
    std::_Exit(40);
  if (f == contextFrame + 28) {
    RenderLock lock;
    seriesScenarioBack();
  }
  if (f == contextFrame + 40) {
    RenderLock lock;
    const auto* parent = catalogSceneController();
    const bool cards = parent && parent->catalogShelves();
    if (!parent || parent->catalogSeriesGroups() != cards || parent->catalogFocus() != 0 ||
        parent->catalogGroupPreviewCount(0) != (cards ? 4 : 0) || fixture.opens || groups.opens || groups.connects)
      std::_Exit(41);
    groups.headerStatusKnown = false;
  }
  if (f == contextFrame + 44) {
    if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(44);
    RenderLock lock;
    const auto unknown = std::filesystem::path(directory) / "status-unknown.json";
    seriesScenarioGeometry(unknown.c_str());
    LOG_INF("BSS",
            "BookSync F36c surfaces PASS: 31 approved Series captures; full Library group context; header entry/Back "
            "PASS; paint reads=0; implicit opens=0");
    std::fflush(nullptr);
    std::_Exit(0);
  }
  return true;
}
}  // namespace seriesSurfaceScenario
