// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "BatteryWidgetScenario.h"
#include "BookListScenario.h"
#include "CalendarWidgetScenario.h"
#include "CollectionCardsScenario.h"
#include "ContinueScenario.h"
#include "DailyWidgetScenario.h"
#include "GoalWidgetScenario.h"
#include "PersonalCardsScenario.h"
#include "RecordsWidgetScenario.h"
#include "StatsWidgetScenario.h"
#include "SyncWidgetScenario.h"
#include "TimeWidgetScenario.h"

// Composed approved examples use the same immutable Library boundary as real
// Home. These fixtures never alter the persisted starter layout or use a server.
namespace homeParityScenario {
using namespace booksync;
class Fixture final : public Library {
 public:
  HomePage page{};
  LibraryWindow window{};
  StatsWidgetBatch stats{};
  unsigned batches = 0;
  mutable unsigned reads = 0;
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  CommandStatus submit(Intent) override { return CommandStatus::Unavailable; }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {window.publication, 1, true}; }
  void readWindow(LibraryWindow& out) const override {
    ++reads;
    out = window;
  }
  void readStatsWidgets(StatsWidgetBatch& out) const override { out = stats; }
  void readPersonalWidgets(PersonalWidgetBatch& out) const override { out.clear(); }
  void readBatteryWidget(BatteryWidgetValue& out) const override { battery.readBatteryWidget(out); }
  void readTimeWidgets(TimeWidgetBatch& out) const override { clock.readTimeWidgets(out); }
  SyncWidget syncWidget() const override { return sync.sync; }
  AccountView accountView() const override { return sync.account; }
  static uint8_t coverIndex(BookKey key) {
    if (key.provenance.generation == 9) return 5 + key.ordinal % 4;
    if (key.provenance.generation == 4) {
      const auto source = static_cast<WindowSource>(key.ordinal / 100);
      const bool rows = source == WindowSource::AlsoReading || source == WindowSource::OnDevice;
      return 1 + (key.ordinal % 100 + (rows ? 1 : 0)) % 4;
    }
    return 0;
  }
  CoverReference coverReference(BookKey key) const override {
    const auto index = coverIndex(key);
    return {uint64_t(index + 1), CoverWidth, uint16_t(index ? 180 : 192)};
  }
  bool readCover(CoverReference ref, CoverBitmap& out) const override {
    return approvedWidgetCovers::copy(ref.id - 1, out);
  }
  bool requestBatch(WindowBatchRequest batch) override {
    ++batches;
    window = {};
    window.publication = ++nextPublication;
    window.windowCount = batch.count;
    stats = {};
    stats.requested = batch.statsWidgets;
    week.requestBatch(batch);
    calendar.requestBatch(batch);
    daily.requestBatch(batch);
    records.requestBatch(batch);
    goal.requestBatch(batch);
    for (unsigned n = 0; n < StatsWidgetCount; ++n) {
      const auto id = static_cast<StatsWidget>(n);
      const auto& source = id == StatsWidget::Week || id == StatsWidget::Streak    ? week.stats
                           : id == StatsWidget::Year || id == StatsWidget::Monthly ? calendar.stats
                           : id == StatsWidget::Today || id == StatsWidget::Pages  ? daily.stats
                           : id == StatsWidget::When || id == StatsWidget::Records ? records.stats
                                                                                   : goal.stats;
      stats.cards[n] = source.cards[n];
      if (stats.cards[n].source == StatsCardSource::Account || stats.cards[n].accountLinked) {
        stats.cards[n].provenance.owner = 7;
        stats.cards[n].provenance.accountEpoch = 9;
      }
    }
    stats.year = calendar.stats.year;
    stats.months = calendar.stats.months;
    stats.hours = records.stats.hours;
    stats.records = records.stats.records;
    stats.goal = goal.stats.goal;
    stats.forecast = goal.stats.forecast;
    battery.scene(0);
    clock.scene(0);
    clock.time.requested = batch.timeWidgets;
    sync.scene(0);
    WindowBatchRequest personalBatch{};
    personalBatch.count = 1;
    personalBatch.windows[0] = {0, 4, LibraryBytes, WindowSource::Random};
    personal.requestBatch(personalBatch);
    for (uint8_t i = 0; i < batch.count; ++i) {
      auto& span = window.windows[i];
      span.request = batch.windows[i];
      span.first = window.count;
      span.availability = Availability::Ready;
      span.bytes = sizeof(WindowSpan);
      WindowBatchRequest single{};
      single.count = 1;
      single.windows[0] = batch.windows[i];
      const LibraryWindow* source = nullptr;
      if (span.request.source == WindowSource::Continue) {
        reading.requestBatch(single);
        source = &reading.data;
        window.resume = reading.data.resume;
      } else if (span.request.source == WindowSource::LibrarySummary ||
                 span.request.source == WindowSource::ListsPreview) {
        collections.requestBatch(single);
        source = &collections.data;
        if (span.request.source == WindowSource::LibrarySummary)
          window.librarySummary = collections.data.librarySummary;
        else {
          window.savedLists = collections.data.savedLists;
          window.expandedLists = collections.data.expandedLists;
        }
      } else if (span.request.source == WindowSource::Random) {
        source = &personal.data;
      } else if (span.request.source != WindowSource::Unknown) {
        books.requestBatch(single);
        source = &books.data;
      }
      if (!source) continue;
      const auto sourceSpan = source->windows[0];
      span = sourceSpan;
      span.request = batch.windows[i];
      span.first = window.count;
      for (unsigned n = 0; n < span.count; ++n) {
        if (window.count >= LibraryRows) std::_Exit(71);
        window.rows[window.count] = source->rows[sourceSpan.first + n];
        window.fileAvailability[window.count++] = source->fileAvailability[sourceSpan.first + n];
      }
    }
    return true;
  }
  void configure(unsigned scene) {
    sync.scene(0);  // Freeze the account before the host admits its first batch.
    page = {};
    page.revision = 1;
    page.cols = 2;
    page.rows = 6;
    page.pages = 3;
    page.page = 0;
    std::snprintf(page.title.data(), page.title.size(), "%s", scene == 0 ? "Home" : scene == 1 ? "Library" : "Stats");
    auto add = [&](WidgetKind kind, WindowSource source, uint8_t x, uint8_t y, uint8_t w, uint8_t h,
                   uint8_t style = 0) { page.widgets[page.count++] = {kind, source, x, y, w, h, style}; };
    if (scene == 0) {
      add(WidgetKind::Continue, WindowSource::Continue, 0, 0, 2, 2);
      add(WidgetKind::Streak, WindowSource::Unknown, 0, 2, 1, 1);
      add(WidgetKind::Week, WindowSource::Unknown, 1, 2, 1, 1);
      add(WidgetKind::Goal, WindowSource::Unknown, 0, 3, 1, 1);
      add(WidgetKind::Sync, WindowSource::Unknown, 1, 3, 1, 1);
      add(WidgetKind::Shelf, WindowSource::AlsoReading, 0, 4, 2, 2, 1);
    } else if (scene == 1) {
      add(WidgetKind::Discover, WindowSource::Random, 0, 0, 2, 2);
      add(WidgetKind::Shelf, WindowSource::Recent, 0, 2, 2, 2);
      add(WidgetKind::Library, WindowSource::LibrarySummary, 0, 4, 1, 1);
      add(WidgetKind::Lists, WindowSource::ListsPreview, 1, 4, 1, 1);
      add(WidgetKind::Battery, WindowSource::Unknown, 0, 5, 1, 1);
      add(WidgetKind::Clock, WindowSource::Unknown, 1, 5, 1, 1);
    } else {
      add(WidgetKind::Year, WindowSource::Unknown, 0, 0, 2, 1);
      add(WidgetKind::Records, WindowSource::Unknown, 0, 1, 2, 1);
      add(WidgetKind::When, WindowSource::Unknown, 0, 2, 1, 1);
      add(WidgetKind::Week, WindowSource::Unknown, 1, 2, 1, 1);
      add(WidgetKind::Monthly, WindowSource::Unknown, 0, 3, 2, 1);
      add(WidgetKind::Forecast, WindowSource::Unknown, 0, 4, 1, 1);
      add(WidgetKind::Streak, WindowSource::Unknown, 1, 4, 1, 1);
      add(WidgetKind::Pages, WindowSource::Unknown, 0, 5, 1, 1);
      add(WidgetKind::Today, WindowSource::Unknown, 1, 5, 1, 1);
    }
  }

 private:
  inline static uint64_t nextPublication = 0;  // Never reuse a publication across a replaced activity.
  // Simulator-only fixture ownership; no firmware allocation or device linkage.
  inline static continueScenario::Fixture reading;
  inline static bookListScenario::Fixture books;
  inline static collectionCardsScenario::Fixture collections;
  inline static personalCardsScenario::Fixture personal;
  inline static statsWidgetScenario::Fixture week;
  inline static calendarWidgetScenario::Fixture calendar;
  inline static dailyWidgetScenario::Fixture daily;
  inline static recordsWidgetScenario::Fixture records;
  inline static goalWidgetScenario::Fixture goal;
  inline static batteryWidgetScenario::Fixture battery;
  inline static timeWidgetScenario::Fixture clock;
  inline static syncWidgetScenario::Fixture sync;
};
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_HOME_PARITY_CAPTURES");
  if (!output) return false;
  mappedInputManager.simulatorClearInputFrame();
  static Fixture fixtures[2];
  static unsigned scene = 0, frame = 0;
  auto& fixture = fixtures[scene % 2];
  if (frame++ == 0) {
    approvedWidgetCovers::load(0, 1);
    approvedWidgetCovers::load(1, 8);
    fixture.configure(scene);
    fixture.batches = fixture.reads = 0;
    showHomeScene(renderer, mappedInputManager, fixture);
  }
  if (frame < 35) return true;
  if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(72);
  {
    RenderLock lock;
    if (fixture.batches != 1 || fixture.reads != 1) {
      LOG_ERR("BSW", "Composed scene %u batch=%u reads=%u", scene, fixture.batches, fixture.reads);
      std::fflush(nullptr);
      std::_Exit(73);
    }
    std::filesystem::create_directories(output);
    const char* names[] = {"overview-home", "overview-library", "overview-stats"};
    const auto path = std::filesystem::path(output) / (std::string(names[scene]) + ".pgm");
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) std::_Exit(74);
    std::fprintf(file, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, file);
    std::fclose(file);
  }
  frame = 0;
  if (++scene == 3) {
    LOG_INF("BSW", "BookSync Home parity PASS: three composed pages, one batch each");
    std::fflush(nullptr);
    std::_Exit(0);
  }
  return true;
}
}  // namespace homeParityScenario
