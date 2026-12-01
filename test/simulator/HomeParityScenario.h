// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "BatteryWidgetScenario.h"
#include "BookListScenario.h"
#include "CalendarWidgetScenario.h"
#include "CollectionCardsScenario.h"
#include "ContinueScenario.h"
#include "DailyWidgetScenario.h"
#include "GoalWidgetScenario.h"
#include "PanelCapture.h"
#include "PersonalCardsScenario.h"
#include "RecordsWidgetScenario.h"
#include "StatsWidgetScenario.h"
#include "SyncWidgetScenario.h"
#include "TimeWidgetScenario.h"
#include "booksync/services/Layout.h"

// Composed approved examples use the same immutable Library boundary as real
// Home. These fixtures never alter the persisted starter layout or use a server.
namespace homeParityScenario {
#if !BOOKSYNC_WIDGET_C3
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
  bool requestHomePage(uint8_t index) override {
    Layout layout;
    return layout.project(layout.defaults("x4"), "x4", index, page);
  }
  ClockStatus clockStatus() const override {
    ClockStatus s;
    s.evidence = ClockEvidence::Synchronized;
    s.utcSeconds = 1795789920;
    s.local = {2026, 11, 27, 5, 14, 32, 0};
    return s;
  }
  DeviceSnapshot deviceStatus() const override {
    DeviceSnapshot s;
    s.battery.supported = s.battery.percentKnown = true;
    s.battery.percent = 72;
    return s;
  }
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
    const auto& bitmap = approvedWidgetCovers::bitmaps[index];
    return {uint64_t(index + 1), bitmap.width, bitmap.height};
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
      if (id == StatsWidget::Week && (batch.statsWidgets & statsWidgetBit(id)) &&
          stats.cards[n].state == StatsCardState::Ready &&
          (stats.cards[n].currentDay != 6 || stats.cards[n].firstWeekday != (clockStatus().local.weekday + 1) % 7))
        std::_Exit(75);  // Composed clock and rolling provider must agree on today.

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
    (void)scene;
    if (!requestHomePage(0)) std::_Exit(75);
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
inline void capture(Fixture& fixture, const char* output, unsigned scene) {
  if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(72);
  {
    RenderLock lock;
    const unsigned expected = 1 + scene;
    if (fixture.page.page != scene || fixture.batches != expected || fixture.reads != expected) {
      LOG_ERR("BSW", "Composed scene %u batch=%u reads=%u", scene, fixture.batches, fixture.reads);
      std::fflush(nullptr);
      std::_Exit(73);
    }
    std::filesystem::create_directories(output);
    const char* names[] = {"overview-home", "overview-library", "overview-stats"};
    const auto path = std::filesystem::path(output) / (std::string(names[scene]) + ".pgm");
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) std::_Exit(74);
    panelCapture::write(file, renderer);
    std::fclose(file);
  }
}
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
  if (!mappedInputManager.hasTouch()) {
    // Reach each real page through the same button focus/page navigation as
    // the device, rather than relabelling a page-zero fixture.
    if (frame >= 12 && fixture.page.page < scene)
      mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
    if (frame < 100) return true;
    capture(fixture, output, scene);
    frame = 0;
    if (++scene == 3) {
      LOG_INF("BSW", "BookSync Home parity PASS: three Classic pages through real button navigation");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    return true;
  }
  const int bottom = renderer.getScreenHeight() - 22;
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, false, false);
  const auto header = UITheme::getHeaderRect(renderer, 64, safe);
  if (mappedInputManager.hasTouch() && scene && (frame == 12 || (scene == 2 && frame == 22))) {
    const int page = frame == 22 ? 2 : 1;
    const int x = header.x + header.width - 49 + page * 16, y = header.y + 37;
#if CROSSINK_APP_CAP_TOUCH
    mappedInputManager.simulatorInjectTouchDown(x, y);
    mappedInputManager.simulatorInjectTouchRelease(x, y);
#endif
  }
  if (frame < 45) return true;
  if (frame == 46 && scene) {
#if CROSSINK_APP_CAP_TOUCH
    mappedInputManager.simulatorInjectTouchDown(renderer.getScreenWidth() - 35, bottom);
    mappedInputManager.simulatorInjectTouchRelease(renderer.getScreenWidth() - 35, bottom);
#endif
    return true;
  }
  if (frame == 50 && scene == 2) {
#if CROSSINK_APP_CAP_TOUCH
    mappedInputManager.simulatorInjectTouchDown(280, bottom);
    mappedInputManager.simulatorInjectTouchRelease(280, bottom);
#endif
    return true;
  }
  if (frame > 45 && frame < 55) return true;
  if (frame == 55) {
    if (fixture.page.page != 0) std::_Exit(76);
  }
  if (frame > 45) {
    frame = 0;
    if (++scene == 3) {
      LOG_INF("BSW", "BookSync Home parity PASS: saved-free defaults, paging and Back");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    return true;
  }
  capture(fixture, output, scene);
  if (!mappedInputManager.hasTouch()) {
    frame = 0;
    if (++scene == 3) {
      LOG_INF("BSW", "BookSync Home parity PASS: three Classic composed pages");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    return true;
  }
  if (scene) return true;
  frame = 0;
  if (++scene == 3) {
    LOG_INF("BSW", "BookSync Home parity PASS: three composed pages, one batch each");
    std::fflush(nullptr);
    std::_Exit(0);
  }
  return true;
}
#else
inline bool tick() { return false; }
#endif
}  // namespace homeParityScenario
