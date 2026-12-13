// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/WidgetHost.h"

#include <cstddef>

#include "booksync/ui/widgets/Achievements.h"
#include "booksync/ui/widgets/Battery.h"
#include "booksync/ui/widgets/Browse.h"
#include "booksync/ui/widgets/Buddy.h"
#include "booksync/ui/widgets/Continue.h"
#include "booksync/ui/widgets/Discover.h"
#include "booksync/ui/widgets/Dust.h"
#include "booksync/ui/widgets/Highlight.h"
#include "booksync/ui/widgets/Library.h"
#include "booksync/ui/widgets/Light.h"
#include "booksync/ui/widgets/Lists.h"
#include "booksync/ui/widgets/NextStop.h"
#include "booksync/ui/widgets/QuickControls.h"
#include "booksync/ui/widgets/Recommended.h"
#include "booksync/ui/widgets/Shelf.h"
#include "booksync/ui/widgets/Sync.h"
#include "booksync/ui/widgets/TimeDrawing.h"
#include "booksync/ui/widgets/Word.h"
#include "booksync/ui/widgets/YearAgo.h"
namespace booksync {
void WidgetHost::enter(uint8_t page) {
  wanted_ = page;
  pending_ = true;
  accepted_ = false;
#if BOOKSYNC_WIDGET_DUST
  dust_.clear();
#endif
  data_.publication = 0;
  data_.windowCount = 0;
#if BOOKSYNC_WIDGET_YEAR_AGO || BOOKSYNC_WIDGET_HIGHLIGHT
  personal_.clear();
#endif
#if BOOKSYNC_WIDGET_SYNC
  sync_ = {};
  syncPublished_ = false;
#endif
#if BOOKSYNC_WIDGET_QUICK_CONTROLS || BOOKSYNC_WIDGET_LIGHT
  deviceCards_ = {};
#endif
  library_.requestHomePage(page);
}
bool WidgetHost::pollWidgets() {
  const auto pageLayout = library_.homePage();
  if (!pageLayout.revision || pageLayout.page != wanted_ || pageLayout.count > HomeWidgets || !pageLayout.cols ||
      !pageLayout.rows || pageLayout.cols > 12 || pageLayout.rows > 12 || pageLayout.title.back())
    return false;
#if BOOKSYNC_WIDGET_STATS || BOOKSYNC_WIDGET_ACHIEVEMENTS || BOOKSYNC_WIDGET_YEAR_AGO
  const auto accountTicket = library_.accountView().ticket;
#endif
#if BOOKSYNC_WIDGET_STATS || BOOKSYNC_WIDGET_ACHIEVEMENTS
  if ((batch_.statsWidgets || batch_.achievements) &&
      (accountTicket.owner != statsAccount_.owner || accountTicket.epoch != statsAccount_.epoch)) {
    pending_ = true;
#if BOOKSYNC_WIDGET_STATS
    stats_.requested = 0;
#endif
#if BOOKSYNC_WIDGET_ACHIEVEMENTS
    achievements_.clear();
#endif
  }
#endif
#if BOOKSYNC_WIDGET_YEAR_AGO
  if (personal_.yearAgo.status.owner && (personal_.yearAgo.status.owner != accountTicket.owner ||
                                         personal_.yearAgo.status.accountEpoch != accountTicket.epoch)) {
    personal_.yearAgo.clear();
    personal_.yearAgo.status.bytes = sizeof(YearAgoWidget);
    pending_ = true;
  }
#endif
  bool changed = false;
#if BOOKSYNC_WIDGET_YEAR_AGO || BOOKSYNC_WIDGET_HIGHLIGHT
  const auto current = library_.accountView().ticket;
  if (current.owner != personalScope_.owner || current.epoch != personalScope_.epoch) {
    personalScope_ = current;
#if BOOKSYNC_WIDGET_HIGHLIGHT
    if (personal_.highlight.status.owner && (personal_.highlight.status.owner != current.owner ||
                                             personal_.highlight.status.accountEpoch != current.epoch)) {
      personal_.highlight.clear();
      personal_.highlight.status.bytes = sizeof(HighlightWidget);
    }
#endif
    changed = true;
  }
#endif
  if (pending_ || pageLayout.revision != page_.revision || pageLayout.page != page_.page) {
    page_ = pageLayout;
    uint8_t retained = 0;
    for (uint8_t i = 0; i < page_.count; ++i) {
      const auto kind = page_.widgets[i].kind;
      if (widgetBuilt(kind) &&
          (!page_.textOnly || kind == WidgetKind::Continue || kind == WidgetKind::Shelf || kind == WidgetKind::Browse))
        page_.widgets[retained++] = page_.widgets[i];
    }
    page_.count = retained;
#if BOOKSYNC_WIDGET_NAMED_LIST
    for (uint8_t i = 0; i < page_.count; ++i)
      if (page_.widgets[i].source == WindowSource::NamedList) page_.widgets[i].style = 1;
#endif
#if BOOKSYNC_WIDGET_STATS || BOOKSYNC_WIDGET_ACHIEVEMENTS || BOOKSYNC_WIDGET_YEAR_AGO
    statsAccount_ = accountTicket;
#endif
    batch_ = {};
#if BOOKSYNC_WIDGET_YEAR_AGO || BOOKSYNC_WIDGET_HIGHLIGHT
    personal_.clear();
#endif
#if BOOKSYNC_WIDGET_NEXT_STOP
    route_.clear();
#endif
#if BOOKSYNC_WIDGET_STATS
    stats_.requested = 0;
#endif
#if BOOKSYNC_WIDGET_BATTERY
    battery_.clear();
#endif
#if BOOKSYNC_WIDGET_WORD
    word_.clear();
#endif
#if BOOKSYNC_WIDGET_BUDDY
    buddy_.clear();
#endif
#if BOOKSYNC_WIDGET_STATS
    for (auto& statsValue : stats_.cards) statsValue.clear();
#endif
#if BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_MOON || BOOKSYNC_WIDGET_GLYPH
    time_ = {};
#endif
#if BOOKSYNC_WIDGET_QUICK_CONTROLS || BOOKSYNC_WIDGET_LIGHT
    deviceCards_ = {};
#endif
#if BOOKSYNC_WIDGET_SYNC
    sync_ = {};
    syncPublished_ = false;
#endif
#if BOOKSYNC_WIDGET_YEAR_AGO || BOOKSYNC_WIDGET_HIGHLIGHT
    personal_.clear();
#endif
#if BOOKSYNC_WIDGET_ACHIEVEMENTS
    achievements_.clear();
#endif
#if BOOKSYNC_WIDGET_ACHIEVEMENTS
    achievementAccount_ = accountTicket;
#endif
    for (uint8_t i = 0; i < page_.count; ++i) {
      const auto& p = page_.widgets[i];
      if ((widgetBuilt(WidgetKind::Achievements) && p.kind == WidgetKind::Achievements) && !page_.textOnly) {
        batch_.achievements = true;
        batch_.windows[i] = {0, 1, LibraryBytes, WindowSource::Unknown};
        continue;
      }
      if ((widgetBuilt(WidgetKind::Dust) && p.kind == WidgetKind::Dust)) {
        batch_.dust = batch_.dust || !page_.textOnly;
        batch_.windows[i] = {0, 1, LibraryBytes, WindowSource::Unknown};
        continue;
      }
      if ((widgetBuilt(WidgetKind::Word) && p.kind == WidgetKind::Word) && !page_.textOnly) {
        batch_.word = true;
        batch_.windows[i] = {0, 1, LibraryBytes, WindowSource::Unknown};
        continue;
      }
      if ((widgetBuilt(WidgetKind::Buddy) && p.kind == WidgetKind::Buddy) && !page_.textOnly) {
        batch_.buddy = true;
        batch_.windows[i] = {0, 1, LibraryBytes, WindowSource::Unknown};
        continue;
      }
      if ((widgetBuilt(WidgetKind::Highlight) && p.kind == WidgetKind::Highlight) && !page_.textOnly) {
        batch_.personalWidgets |= personalWidgetBit(PersonalWidget::Highlight);
        batch_.windows[i] = {0, 1, LibraryBytes, WindowSource::Unknown};
        continue;
      }
      if ((widgetBuilt(WidgetKind::Sync) && p.kind == WidgetKind::Sync) && !page_.textOnly) {
        batch_.syncWidget = true;
        batch_.windows[i] = {0, 1, LibraryBytes, WindowSource::Unknown};
        continue;
      }
      if (((widgetBuilt(WidgetKind::Light) && p.kind == WidgetKind::Light) ||
           (widgetBuilt(WidgetKind::QuickControls) && p.kind == WidgetKind::QuickControls)) &&
          !page_.textOnly) {
        batch_.deviceWidgets |= deviceWidgetBit((widgetBuilt(WidgetKind::Light) && p.kind == WidgetKind::Light)
                                                    ? DeviceWidget::Light
                                                    : DeviceWidget::QuickControls);
        batch_.windows[i] = {0, 1, LibraryBytes, WindowSource::Unknown};
        continue;
      }
      if ((widgetBuilt(WidgetKind::NextStop) && p.kind == WidgetKind::NextStop) && !page_.textOnly) {
        batch_.nextStop = true;
        batch_.windows[i] = {0, 1, LibraryBytes, WindowSource::Unknown};
        continue;
      }
      if ((BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_MOON || BOOKSYNC_WIDGET_GLYPH) && isTimeWidget(p.kind) &&
          !page_.textOnly) {
        batch_.timeWidgets |=
            timeWidgetBit((widgetBuilt(WidgetKind::Clock) && p.kind == WidgetKind::Clock) ? TimeWidget::Clock
                          : (widgetBuilt(WidgetKind::Moon) && p.kind == WidgetKind::Moon) ? TimeWidget::Moon
                                                                                          : TimeWidget::Glyph);
        batch_.windows[i] = {0, 1, LibraryBytes, WindowSource::Unknown};
        continue;
      }
      if ((widgetBuilt(WidgetKind::Battery) && p.kind == WidgetKind::Battery) && !page_.textOnly) {
        batch_.battery = true;
        batch_.windows[i] = {0, 1, LibraryBytes, WindowSource::Unknown};
        continue;
      }
      if ((widgetBuilt(WidgetKind::YearAgo) && p.kind == WidgetKind::YearAgo) && !page_.textOnly) {
        batch_.personalWidgets |= personalWidgetBit(PersonalWidget::YearAgo);
        batch_.windows[i] = {0, 1, LibraryBytes, WindowSource::Unknown};
        continue;
      }
      if (BOOKSYNC_WIDGET_STATS && isStatsWidget(p.kind) && !page_.textOnly) {
        batch_.statsWidgets |= statsWidgetBit(statsWidgetKind(p.kind));
        batch_.windows[i] = {0, 1, LibraryBytes, WindowSource::Unknown};
        continue;
      }
      batch_.windows[i] =
          (widgetBuilt(WidgetKind::Discover) && p.kind == WidgetKind::Discover) ? widgets::Discover::request()
          : (widgetBuilt(WidgetKind::Recommended) && p.kind == WidgetKind::Recommended)
              ? widgets::Recommended::request()
          : (widgetBuilt(WidgetKind::Continue) && p.kind == WidgetKind::Continue) ? widgets::Continue::request()
          : (widgetBuilt(WidgetKind::Shelf) && p.kind == WidgetKind::Shelf)
              ? widgets::Shelf::request(p.source, page_.textOnly)
              : widgets::Browse::request();
#if BOOKSYNC_WIDGET_NAMED_LIST
      if (p.source == WindowSource::NamedList && p.kind == WidgetKind::Shelf) batch_.windows[i].scopeId = p.scopeId;
#else
      if (p.source == WindowSource::NamedList) batch_.windows[i].source = WindowSource::Unknown;
#endif
      if ((widgetBuilt(WidgetKind::Library) && p.kind == WidgetKind::Library))
        batch_.windows[i] = {0, 2, LibraryBytes, WindowSource::LibrarySummary};
      if ((widgetBuilt(WidgetKind::Lists) && p.kind == WidgetKind::Lists))
        batch_.windows[i] = {0, static_cast<uint16_t>(p.w >= 2 && p.h >= 2 ? 3 : 1), LibraryBytes,
                             WindowSource::ListsPreview};
    }
    // Unsupported/summary placeholders reserve one descriptor row, but do not
    // count as book consumers when sharing the remaining C3 publication budget.
    uint8_t bookConsumers = 0, placeholderRows = 0;
    for (uint8_t i = 0; i < page_.count; ++i) {
      if (batch_.windows[i].source == WindowSource::Unknown) {
        batch_.windows[i].limit = 1;
        ++placeholderRows;
      } else
        ++bookConsumers;
    }
    const uint16_t share = bookConsumers ? (LibraryRows - placeholderRows) / bookConsumers : 0;
    for (uint8_t i = 0; i < page_.count; ++i)
      if (batch_.windows[i].source != WindowSource::Unknown && batch_.windows[i].limit > share)
        batch_.windows[i].limit = share;
    batch_.count = page_.count;
    data_.publication = library_.subscribe().sequence;
    accepted_ = batch_.count && library_.requestBatch(batch_);
    data_.windowCount = 0;
    pending_ = false;
    changed = true;
  }
  // The public subscription is cheap and never reads storage. A single copied
  // batch serves every visible widget, including publications with sibling errors.
  const auto publication = library_.subscribe().sequence;
  if (accepted_ && publication != data_.publication) {
    library_.readWindow(data_);
#if BOOKSYNC_WIDGET_BATTERY
    if (batch_.battery) library_.readBatteryWidget(battery_);
#endif
#if BOOKSYNC_WIDGET_WORD
    if (batch_.word) library_.readWordWidget(word_);
#endif
#if BOOKSYNC_WIDGET_BUDDY
    if (batch_.buddy) library_.readBuddyWidget(buddy_);
#endif
#if BOOKSYNC_WIDGET_NEXT_STOP
    if (batch_.nextStop) library_.readNextStopWidget(route_);
#endif
#if BOOKSYNC_WIDGET_STATS
    if (batch_.statsWidgets) {
      library_.readStatsWidgets(stats_);
      for (auto& statsValue : stats_.cards) {
        if ((statsValue.source == StatsCardSource::Account || statsValue.accountLinked) &&
            (statsValue.provenance.owner != statsAccount_.owner ||
             statsValue.provenance.accountEpoch != statsAccount_.epoch))
          statsValue.clear();
      }
    }
#endif
#if BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_MOON || BOOKSYNC_WIDGET_GLYPH
    if (batch_.timeWidgets) library_.readTimeWidgets(time_);
#endif
#if BOOKSYNC_WIDGET_ACHIEVEMENTS
    if (batch_.achievements) library_.readAchievements(achievements_);
#endif
#if BOOKSYNC_WIDGET_DUST
    if (batch_.dust) library_.readDust(dust_);
#endif
#if BOOKSYNC_WIDGET_YEAR_AGO || BOOKSYNC_WIDGET_HIGHLIGHT
    if (batch_.personalWidgets) library_.readPersonalWidgets(personal_);
#endif
#if BOOKSYNC_WIDGET_SYNC
    if (batch_.syncWidget) {
      sync_ = library_.syncWidget();
      syncPublished_ = true;
    }
#endif
#if BOOKSYNC_WIDGET_QUICK_CONTROLS || BOOKSYNC_WIDGET_LIGHT
    if (batch_.deviceWidgets) library_.readDeviceWidgets(deviceCards_);
#endif
    return true;
  }
  return changed;
}
WidgetView boundedWidget(const LibraryWindow& batchValue, const WindowSpan& span, WindowRequest request) {
  if (!(span.request == request)) return {};
  if (span.bytes > request.bytes || span.bytes > LibraryBytes) return {WidgetState::Oversize};
  if (span.count > request.limit || span.first > LibraryRows || span.count > LibraryRows - span.first ||
      span.first > batchValue.count || span.count > batchValue.count - span.first ||
      span.bytes < sizeof(WindowSpan) + span.count * sizeof(BookRow))
    return {WidgetState::Error};
  if (span.availability == Availability::Unavailable) return {WidgetState::Error};
  if (span.availability == Availability::Unsupported) return {WidgetState::Unsupported};
  if (span.availability == Availability::Off) return {WidgetState::Off};
  if (span.availability == Availability::NotSaved) return {WidgetState::NotSaved};
  for (uint16_t i = 0; i < span.count; ++i) {
    bool terminated = false;
    for (char c : batchValue.rows[span.first + i].title)
      if (!c) {
        terminated = true;
        break;
      }
    if (!terminated) return {WidgetState::Error};
  }
  return {span.count ? WidgetState::Known : WidgetState::Empty,
          span.count ? &batchValue.rows[span.first] : nullptr,
          span.total,
          span.count,
          batchValue.stale || span.stale,
          span.ageDays,
          span.ageKnown,
          span.count ? &batchValue.fileAvailability[span.first] : nullptr,
          span.year};
}
WidgetView WidgetHost::view(uint8_t widget) const {
  if (widget >= page_.count) return {WidgetState::Error};
  if (!accepted_) return {WidgetState::Error};
  if (data_.windowCount > LibraryBatchRequests) return {WidgetState::Error};
  if ((widgetBuilt(WidgetKind::Battery) && page_.widgets[widget].kind == WidgetKind::Battery)) {
    const auto* batteryValue = batteryCard(widget);
    if (!batteryValue) return {};
    const auto state = batteryValue ? widgets::Battery::batteryCardState(*batteryValue) : StatsCardState::NotSaved;
    const auto mapped = state == StatsCardState::Ready         ? WidgetState::Known
                        : state == StatsCardState::Empty       ? WidgetState::Empty
                        : state == StatsCardState::Off         ? WidgetState::Off
                        : state == StatsCardState::Unsupported ? WidgetState::Unsupported
                        : state == StatsCardState::Oversize    ? WidgetState::Oversize
                        : state == StatsCardState::Unavailable ? WidgetState::Error
                                                               : WidgetState::NotSaved;
    return {mapped, nullptr, 0, 0, batteryValue->stale};
  }
  if ((widgetBuilt(WidgetKind::YearAgo) && page_.widgets[widget].kind == WidgetKind::YearAgo)) {
    const auto* value = yearAgoCard(widget);
    if (!value) return {WidgetState::NotSaved};
    const auto state = widgets::YearAgo::datedState(*value);
    const auto mapped = state == PersonalCardState::Ready         ? WidgetState::Known
                        : state == PersonalCardState::Empty       ? WidgetState::Empty
                        : state == PersonalCardState::Off         ? WidgetState::Off
                        : state == PersonalCardState::Unsupported ? WidgetState::Unsupported
                        : state == PersonalCardState::Oversize    ? WidgetState::Oversize
                        : state == PersonalCardState::Unavailable ? WidgetState::Error
                                                                  : WidgetState::NotSaved;
    return {mapped, nullptr, value->status.total, 0, value->status.stale};
  }
  if ((widgetBuilt(WidgetKind::Achievements) && page_.widgets[widget].kind == WidgetKind::Achievements)) {
    const auto* value = achievementCard(widget);
    if (!value) return {};
    const auto state = widgets::Achievements::awardState(*value);
    const auto mapped = state == TimeCardState::Ready         ? WidgetState::Known
                        : state == TimeCardState::Empty       ? WidgetState::Empty
                        : state == TimeCardState::Off         ? WidgetState::Off
                        : state == TimeCardState::Unsupported ? WidgetState::Unsupported
                        : state == TimeCardState::Oversize    ? WidgetState::Oversize
                        : state == TimeCardState::Unavailable ? WidgetState::Error
                                                              : WidgetState::NotSaved;
    return {mapped, nullptr, 0, 0, value->status.stale};
  }
  if ((widgetBuilt(WidgetKind::Dust) && page_.widgets[widget].kind == WidgetKind::Dust)) {
    const auto* value = dustCard(widget);
    if (!value) return {page_.textOnly ? WidgetState::Unsupported : WidgetState::Loading};
    const auto state = widgets::Dust::dustState(*value);
    const auto mapped = state == TimeCardState::Ready         ? WidgetState::Known
                        : state == TimeCardState::Empty       ? WidgetState::Empty
                        : state == TimeCardState::Off         ? WidgetState::Off
                        : state == TimeCardState::Unsupported ? WidgetState::Unsupported
                        : state == TimeCardState::Oversize    ? WidgetState::Oversize
                        : state == TimeCardState::Unavailable ? WidgetState::Error
                                                              : WidgetState::NotSaved;
    return {mapped, state == TimeCardState::Ready ? &value->book : nullptr, value->files,
            static_cast<uint16_t>(state == TimeCardState::Ready ? 1 : 0), value->status.stale};
  }
  if ((widgetBuilt(WidgetKind::Word) && page_.widgets[widget].kind == WidgetKind::Word)) {
    const auto* wordValue = wordCard(widget);
    if (!wordValue) return {};
    const auto state = wordValue ? widgets::Word::wordCardState(*wordValue) : StatsCardState::NotSaved;
    const auto mapped = state == StatsCardState::Ready         ? WidgetState::Known
                        : state == StatsCardState::Empty       ? WidgetState::Empty
                        : state == StatsCardState::Off         ? WidgetState::Off
                        : state == StatsCardState::Unsupported ? WidgetState::Unsupported
                        : state == StatsCardState::Oversize    ? WidgetState::Oversize
                        : state == StatsCardState::Unavailable ? WidgetState::Error
                                                               : WidgetState::NotSaved;
    return {mapped, nullptr, 0, 0, wordValue->stale};
  }
  if ((widgetBuilt(WidgetKind::Buddy) && page_.widgets[widget].kind == WidgetKind::Buddy)) {
    const auto* buddyValue = buddyCard(widget);
    if (!buddyValue) return {};
    const auto state = buddyValue ? widgets::Buddy::buddyState(*buddyValue) : StatsCardState::Unavailable;
    const auto mapped = state == StatsCardState::Ready         ? WidgetState::Known
                        : state == StatsCardState::Empty       ? WidgetState::Empty
                        : state == StatsCardState::Off         ? WidgetState::Off
                        : state == StatsCardState::Unsupported ? WidgetState::Unsupported
                        : state == StatsCardState::Oversize    ? WidgetState::Oversize
                        : state == StatsCardState::Unavailable ? WidgetState::Error
                                                               : WidgetState::NotSaved;
    return {mapped, nullptr, 0, 0, buddyValue->stale};
  }
  if ((widgetBuilt(WidgetKind::Highlight) && page_.widgets[widget].kind == WidgetKind::Highlight)) {
    const auto* highlightValue = highlightCard(widget);
    if (!highlightValue) return {WidgetState::NotSaved};
    const auto state = widgets::Highlight::highlightState(*highlightValue);
    const auto mapped = state == PersonalCardState::Ready         ? WidgetState::Known
                        : state == PersonalCardState::Empty       ? WidgetState::Empty
                        : state == PersonalCardState::Off         ? WidgetState::Off
                        : state == PersonalCardState::Unsupported ? WidgetState::Unsupported
                        : state == PersonalCardState::Oversize    ? WidgetState::Oversize
                        : state == PersonalCardState::Unavailable ? WidgetState::Error
                                                                  : WidgetState::NotSaved;
    return {mapped, state == PersonalCardState::Ready ? &highlightValue->book : nullptr, highlightValue->status.total,
            uint16_t(state == PersonalCardState::Ready ? 1 : 0), highlightValue->status.stale};
  }
  if ((widgetBuilt(WidgetKind::Sync) && page_.widgets[widget].kind == WidgetKind::Sync)) {
    const auto* sync = syncCard(widget);
    if (!sync) return {};
    const auto state = widgets::Sync::syncState(*sync);
    const auto mapped = state == TimeCardState::Ready         ? WidgetState::Known
                        : state == TimeCardState::Empty       ? WidgetState::Empty
                        : state == TimeCardState::Off         ? WidgetState::Off
                        : state == TimeCardState::Unsupported ? WidgetState::Unsupported
                        : state == TimeCardState::Oversize    ? WidgetState::Oversize
                        : state == TimeCardState::Unavailable ? WidgetState::Error
                                                              : WidgetState::NotSaved;
    return {mapped, nullptr, 0, 0, sync->status.stale};
  }
  if ((widgetBuilt(WidgetKind::Light) && page_.widgets[widget].kind == WidgetKind::Light) ||
      (widgetBuilt(WidgetKind::QuickControls) && page_.widgets[widget].kind == WidgetKind::QuickControls)) {
    const auto* light = lightCard(widget);
    const auto* controls = controlsCard(widget);
    if (!light && !controls) return {};
    const auto status = light ? light->status : controls->status;
    const auto state = light ? widgets::Light::lightState(*light) : widgets::QuickControls::controlsState(*controls);
    const auto mapped = state == TimeCardState::Ready         ? WidgetState::Known
                        : state == TimeCardState::Off         ? WidgetState::Off
                        : state == TimeCardState::Empty       ? WidgetState::Empty
                        : state == TimeCardState::NotSaved    ? WidgetState::NotSaved
                        : state == TimeCardState::Unsupported ? WidgetState::Unsupported
                        : state == TimeCardState::Oversize    ? WidgetState::Oversize
                                                              : WidgetState::Error;
    return {mapped, nullptr, 0, 0, status.stale};
  }
  if ((widgetBuilt(WidgetKind::NextStop) && page_.widgets[widget].kind == WidgetKind::NextStop)) {
    const auto* routeValue = nextStopCard(widget);
    if (!routeValue) return {};
    const auto state = widgets::NextStop::routeState(*routeValue);
    const auto mapped = state == RouteCardState::Ready         ? WidgetState::Known
                        : state == RouteCardState::Empty       ? WidgetState::Empty
                        : state == RouteCardState::Off         ? WidgetState::Off
                        : state == RouteCardState::Unsupported ? WidgetState::Unsupported
                        : state == RouteCardState::Oversize    ? WidgetState::Oversize
                        : state == RouteCardState::Unavailable ? WidgetState::Error
                                                               : WidgetState::NotSaved;
    return {mapped, nullptr, 0, 0, routeValue->stale};
  }
  if (BOOKSYNC_WIDGET_STATS && isStatsWidget(page_.widgets[widget].kind)) {
    const auto* statsValue = statsCard(widget);
    if (!statsValue) return {};
    const auto state = statsValue->bytes > sizeof(StatsCard)    ? StatsCardState::Oversize
                       : statsValue->bytes != sizeof(StatsCard) ? StatsCardState::Unavailable
                                                                : statsValue->state;
    const auto mapped = state == StatsCardState::Ready         ? WidgetState::Known
                        : state == StatsCardState::Empty       ? WidgetState::Empty
                        : state == StatsCardState::Off         ? WidgetState::Off
                        : state == StatsCardState::Unsupported ? WidgetState::Unsupported
                        : state == StatsCardState::Oversize    ? WidgetState::Oversize
                        : state == StatsCardState::Unavailable ? WidgetState::Error
                                                               : WidgetState::NotSaved;
    return {mapped, nullptr, 0, 0, statsValue->stale};
  }
  if ((BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_MOON || BOOKSYNC_WIDGET_GLYPH) &&
      isTimeWidget(page_.widgets[widget].kind)) {
    const auto* clock = BOOKSYNC_WIDGET_CLOCK ? clockCard(widget) : nullptr;
    const auto* moon = BOOKSYNC_WIDGET_MOON ? moonCard(widget) : nullptr;
    const auto* glyph = BOOKSYNC_WIDGET_GLYPH ? glyphCard(widget) : nullptr;
    if (!clock && !moon && !glyph) return {};
    const auto status = clock ? clock->status : moon ? moon->status : glyph->status;
    const auto state = clock  ? widgets::boundedClockCard(*clock)
                       : moon ? widgets::boundedMoonCard(*moon)
                              : widgets::boundedGlyphCard(*glyph);
    const auto mapped = state == TimeCardState::Ready         ? WidgetState::Known
                        : state == TimeCardState::Empty       ? WidgetState::Empty
                        : state == TimeCardState::Off         ? WidgetState::Off
                        : state == TimeCardState::Unsupported ? WidgetState::Unsupported
                        : state == TimeCardState::Oversize    ? WidgetState::Oversize
                        : state == TimeCardState::Unavailable ? WidgetState::Error
                                                              : WidgetState::NotSaved;
    return {mapped, nullptr, 0, 0, status.stale};
  }
  if (widget >= data_.windowCount) return {};
  auto viewValue = boundedWidget(data_, data_.windows[widget], batch_.windows[widget]);
#if BOOKSYNC_WIDGET_NAMED_LIST
  if (batch_.windows[widget].source == WindowSource::NamedList)
    viewValue.scopeCaption = data_.windows[widget].scopeCaption.data();
#endif
  if ((widgetBuilt(WidgetKind::Library) && page_.widgets[widget].kind == WidgetKind::Library) ||
      (widgetBuilt(WidgetKind::Lists) && page_.widgets[widget].kind == WidgetKind::Lists)) {
    const bool isLibrary = (widgetBuilt(WidgetKind::Library) && page_.widgets[widget].kind == WidgetKind::Library);
    const auto& span = data_.windows[widget];
    if (viewValue.viewState == WidgetState::Error || viewValue.viewState == WidgetState::Oversize) return viewValue;
    const auto state = isLibrary ? data_.librarySummary.state : listsValues(widget).state;
    const auto payloadBytes = isLibrary ? data_.librarySummary.bytes : listsValues(widget).bytes;
    const auto materializedRows = isLibrary ? data_.librarySummary.rows : listsValues(widget).count;
    if (span.materializedRows > batch_.windows[widget].limit || span.materializedRows != materializedRows ||
        span.bytes < sizeof(WindowSpan) + payloadBytes)
      return {WidgetState::Error};
    if (!isLibrary) {
      if (listsValues(widget).count > ListsWidgetValues::MaxRows ||
          listsValues(widget).count > batch_.windows[widget].limit)
        return {WidgetState::Error};
      for (uint8_t i = 0; i < listsValues(widget).count; ++i)
        if (!listsValues(widget).entries[i].name[0] || listsValues(widget).entries[i].name.back())
          return {WidgetState::Error};
    }
    if (isLibrary && data_.librarySummary.storageUsedPercent > 100) return {WidgetState::Error};
    switch (state) {
      case CollectionWidgetState::Ready:
        viewValue.viewState = WidgetState::Known;
        break;
      case CollectionWidgetState::Empty:
        viewValue.viewState = WidgetState::Empty;
        break;
      case CollectionWidgetState::Off:
        return {WidgetState::Off};
      case CollectionWidgetState::Unsupported:
        return {WidgetState::Unsupported};
      case CollectionWidgetState::Error:
        return {WidgetState::Error};
      case CollectionWidgetState::Oversize:
        return {WidgetState::Oversize};
      default:
        return {WidgetState::NotSaved};
    }
    return viewValue;
  }
  if ((widgetBuilt(WidgetKind::Continue) && page_.widgets[widget].kind == WidgetKind::Continue) &&
      data_.resume.supplied && widget < data_.windowCount &&
      data_.windows[widget].bytes <
          sizeof(WindowSpan) + data_.windows[widget].count * sizeof(BookRow) + sizeof(ContinueValues))
    return {WidgetState::Error};
  if ((widgetBuilt(WidgetKind::Continue) && page_.widgets[widget].kind == WidgetKind::Continue) &&
      data_.resume.supplied &&
      (viewValue.viewState == WidgetState::Known || viewValue.viewState == WidgetState::Empty)) {
    if ((data_.resume.progressKnown && data_.resume.progressPercent > 100) ||
        (data_.resume.finishDayKnown && data_.resume.finishWeekday > 6) ||
        (data_.resume.timeLeftKnown && data_.resume.timeLeftUnit > ContinueTimeUnit::Hours))
      return {WidgetState::Error};
    if (data_.resume.seriesLabel.back() || data_.resume.chapterLabel.back()) return {WidgetState::Error};
    switch (data_.resume.state) {
      case ContinueState::Ready:
        break;
      case ContinueState::Empty:
        viewValue = {WidgetState::Empty};
        break;
      case ContinueState::Unsupported:
        viewValue = {WidgetState::Unsupported};
        break;
      case ContinueState::Error:
        viewValue = {WidgetState::Error};
        break;
      case ContinueState::Oversize:
        viewValue = {WidgetState::Oversize};
        break;
      case ContinueState::Off:
        viewValue = {WidgetState::Off};
        break;
      default:
        viewValue = {WidgetState::NotSaved};
        break;
    }
  }
  const auto kind = page_.widgets[widget].kind;
  return kind == WidgetKind::Continue ? widgets::Continue::view(viewValue)
         : kind == WidgetKind::Shelf  ? widgets::Shelf::view(viewValue)
                                      : widgets::Browse::view(viewValue);
}
const BatteryWidgetValue* WidgetHost::batteryCard(uint8_t widget) const {
#if BOOKSYNC_WIDGET_BATTERY
  return widget < page_.count && !page_.textOnly &&
                 (widgetBuilt(WidgetKind::Battery) && page_.widgets[widget].kind == WidgetKind::Battery) &&
                 batch_.battery
             ? &battery_
             : nullptr;
#else
  (void)widget;
  return nullptr;
#endif
}
const YearAgoWidget* WidgetHost::yearAgoCard(uint8_t widget) const {
#if BOOKSYNC_WIDGET_YEAR_AGO
  if (widget >= page_.count || page_.textOnly || page_.widgets[widget].kind != WidgetKind::YearAgo ||
      !(personal_.requested & personalWidgetBit(PersonalWidget::YearAgo)))
    return nullptr;
  if (personal_.yearAgo.status.owner && (personal_.yearAgo.status.owner != statsAccount_.owner ||
                                         personal_.yearAgo.status.accountEpoch != statsAccount_.epoch))
    return nullptr;
  return &personal_.yearAgo;
#else
  (void)widget;
  return nullptr;
#endif
}
const AchievementWidget* WidgetHost::achievementCard(uint8_t widget) const {
#if BOOKSYNC_WIDGET_ACHIEVEMENTS
  const auto current = library_.accountView().ticket;
  if (widget >= page_.count || page_.textOnly || page_.widgets[widget].kind != WidgetKind::Achievements ||
      !batch_.achievements || current.owner != achievementAccount_.owner || current.epoch != achievementAccount_.epoch)
    return nullptr;
  if (achievements_.status.state == TimeCardState::Ready &&
      (achievements_.account.owner != current.owner || achievements_.account.epoch != current.epoch))
    return nullptr;
  return &achievements_;
#else
  (void)widget;
  return nullptr;
#endif
}
const WordWidget* WidgetHost::wordCard(uint8_t widget) const {
#if BOOKSYNC_WIDGET_WORD
  return widget < page_.count && !page_.textOnly &&
                 (widgetBuilt(WidgetKind::Word) && page_.widgets[widget].kind == WidgetKind::Word) && batch_.word
             ? &word_
             : nullptr;
#else
  (void)widget;
  return nullptr;
#endif
}
const BuddyWidget* WidgetHost::buddyCard(uint8_t widget) const {
#if BOOKSYNC_WIDGET_BUDDY
  return widget < page_.count && !page_.textOnly &&
                 (widgetBuilt(WidgetKind::Buddy) && page_.widgets[widget].kind == WidgetKind::Buddy) && batch_.buddy
             ? &buddy_
             : nullptr;
#else
  (void)widget;
  return nullptr;
#endif
}
const HighlightWidget* WidgetHost::highlightCard(uint8_t widget) const {
#if BOOKSYNC_WIDGET_HIGHLIGHT
  if (widget >= page_.count || page_.textOnly || page_.widgets[widget].kind != WidgetKind::Highlight ||
      !(personal_.requested & personalWidgetBit(PersonalWidget::Highlight)))
    return nullptr;
  return &personal_.highlight;
#else
  (void)widget;
  return nullptr;
#endif
}
const SyncWidget* WidgetHost::syncCard(uint8_t widget) const {
#if BOOKSYNC_WIDGET_SYNC
  if (widget >= page_.count || page_.textOnly || page_.widgets[widget].kind != WidgetKind::Sync || !syncPublished_)
    return nullptr;
  return &sync_;
#else
  (void)widget;
  return nullptr;
#endif
}
const QuickControlsWidget* WidgetHost::controlsCard(uint8_t widget) const {
#if BOOKSYNC_WIDGET_QUICK_CONTROLS
  if (widget >= page_.count || page_.textOnly || page_.widgets[widget].kind != WidgetKind::QuickControls ||
      !(deviceCards_.requested & deviceWidgetBit(DeviceWidget::QuickControls)))
    return nullptr;
  return &deviceCards_.controls;
#else
  (void)widget;
  return nullptr;
#endif
}
const LightWidget* WidgetHost::lightCard(uint8_t widget) const {
#if BOOKSYNC_WIDGET_LIGHT
  if (widget >= page_.count || page_.textOnly || page_.widgets[widget].kind != WidgetKind::Light ||
      !(deviceCards_.requested & deviceWidgetBit(DeviceWidget::Light)))
    return nullptr;
  return &deviceCards_.light;
#else
  (void)widget;
  return nullptr;
#endif
}
const NextStopWidget* WidgetHost::nextStopCard(uint8_t widget) const {
#if BOOKSYNC_WIDGET_NEXT_STOP
  return widget < page_.count && !page_.textOnly &&
                 (widgetBuilt(WidgetKind::NextStop) && page_.widgets[widget].kind == WidgetKind::NextStop) &&
                 batch_.nextStop
             ? &route_
             : nullptr;
#else
  (void)widget;
  return nullptr;
#endif
}
const StatsCard* WidgetHost::statsCard(uint8_t widget) const {
#if BOOKSYNC_WIDGET_STATS
  if (widget >= page_.count || page_.textOnly || !isStatsWidget(page_.widgets[widget].kind)) return nullptr;
  const auto id = statsWidgetKind(page_.widgets[widget].kind);
  if (!(stats_.requested & statsWidgetBit(id))) return nullptr;
  return &stats_.cards[unsigned(id)];
#else
  (void)widget;
  return nullptr;
#endif
}
const DustWidget* WidgetHost::dustCard(uint8_t widget) const {
#if BOOKSYNC_WIDGET_DUST
  if (widget >= page_.count || page_.textOnly || page_.widgets[widget].kind != WidgetKind::Dust || !batch_.dust ||
      page_.widgets[widget].w != 2 || page_.widgets[widget].h != 1)
    return nullptr;
  return &dust_;
#else
  (void)widget;
  return nullptr;
#endif
}
const ClockWidget* WidgetHost::clockCard(uint8_t widget) const {
#if BOOKSYNC_WIDGET_CLOCK
  if (widget >= page_.count || page_.textOnly || page_.widgets[widget].kind != WidgetKind::Clock ||
      !(time_.requested & timeWidgetBit(TimeWidget::Clock)))
    return nullptr;
  return &time_.clock;
#else
  (void)widget;
  return nullptr;
#endif
}
const MoonWidget* WidgetHost::moonCard(uint8_t widget) const {
#if BOOKSYNC_WIDGET_MOON
  if (widget >= page_.count || page_.textOnly || page_.widgets[widget].kind != WidgetKind::Moon ||
      !(time_.requested & timeWidgetBit(TimeWidget::Moon)))
    return nullptr;
  return &time_.moon;
#else
  (void)widget;
  return nullptr;
#endif
}
const GlyphWidget* WidgetHost::glyphCard(uint8_t widget) const {
#if BOOKSYNC_WIDGET_GLYPH
  if (widget >= page_.count || page_.textOnly || page_.widgets[widget].kind != WidgetKind::Glyph ||
      !(time_.requested & timeWidgetBit(TimeWidget::Glyph)))
    return nullptr;
  return &time_.glyph;
#else
  (void)widget;
  return nullptr;
#endif
}
bool WidgetHost::widgetCell(uint8_t widget, WidgetBox itemBox, uint8_t itemIndex, WidgetCell& itemCell) const {
  if (widget >= page_.count ||
      (page_.widgets[widget].kind != WidgetKind::Shelf && page_.widgets[widget].kind != WidgetKind::Discover))
    return false;
  itemBox.textOnly = page_.textOnly;
  return widgets::Shelf::shelfCell(view(widget), page_.widgets[widget].style, itemBox, itemIndex, itemCell);
}
uint8_t WidgetHost::widgetRows(uint8_t widget, WidgetBox itemBox) const {
  if (widget >= page_.count) return 0;
  if ((widgetBuilt(WidgetKind::Dust) && page_.widgets[widget].kind == WidgetKind::Dust)) {
    const auto* value = dustCard(widget);
    widgets::DustDrawing drawing;
    return value && widgets::Dust::layoutDust(*value, itemBox, drawing) &&
                   widgets::Dust::dustState(*value) == TimeCardState::Ready
               ? 2
               : 0;
  }
  if ((widgetBuilt(WidgetKind::Highlight) && page_.widgets[widget].kind == WidgetKind::Highlight)) {
    const auto* highlightValue = highlightCard(widget);
    widgets::HighlightDrawing drawing;
    return highlightValue && widgets::Highlight::layoutHighlight(*highlightValue, itemBox, drawing) &&
                   view(widget).viewState == WidgetState::Known && highlightValue->canOpen
               ? 1
               : 0;
  }
  if ((widgetBuilt(WidgetKind::Sync) && page_.widgets[widget].kind == WidgetKind::Sync)) {
    const auto* sync = syncCard(widget);
    widgets::SyncDrawing drawing;
    if (!sync || !widgets::Sync::layoutSync(*sync, itemBox, drawing) || !drawing.action.width) return 0;
    return sync->canSync &&
                   (view(widget).viewState == WidgetState::Known || view(widget).viewState == WidgetState::Empty)
               ? 1
               : 0;
  }
  const auto* controls = controlsCard(widget);
  if (BOOKSYNC_WIDGET_QUICK_CONTROLS && controls) {
    widgets::ControlsDrawing drawing;
    if (!widgets::QuickControls::layoutControls(*controls, itemBox, drawing)) return 0;
    return view(widget).viewState == WidgetState::Known ? 4 : 0;
  }
  const auto* light = lightCard(widget);
  if (BOOKSYNC_WIDGET_LIGHT && light) {
    widgets::LightDrawing drawing;
    if (!widgets::Light::layoutLight(*light, itemBox, drawing)) return 0;
    return view(widget).viewState == WidgetState::Known || view(widget).viewState == WidgetState::Off ? 2 : 0;
  }
  if ((BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_MOON || BOOKSYNC_WIDGET_GLYPH) &&
      isTimeWidget(page_.widgets[widget].kind))
    return 0;
  if ((widgetBuilt(WidgetKind::Battery) && page_.widgets[widget].kind == WidgetKind::Battery)) return 0;
  if ((widgetBuilt(WidgetKind::YearAgo) && page_.widgets[widget].kind == WidgetKind::YearAgo)) return 0;
  if (widgetBuilt(WidgetKind::Achievements) && page_.widgets[widget].kind == WidgetKind::Achievements) return 0;
#if BOOKSYNC_WIDGET_WORD
  if ((widgetBuilt(WidgetKind::Word) && page_.widgets[widget].kind == WidgetKind::Word))
    return wordCard(widget) && word_.canLookup && view(widget).viewState == WidgetState::Known &&
                   widgets::Word::wordBoxFits(itemBox)
               ? 1
               : 0;
#endif
  if ((widgetBuilt(WidgetKind::Buddy) && page_.widgets[widget].kind == WidgetKind::Buddy)) return 0;
  if (widgetBuilt(WidgetKind::NextStop) && page_.widgets[widget].kind == WidgetKind::NextStop) return 0;
  const auto viewValue = view(widget);
  if ((widgetBuilt(WidgetKind::Library) && page_.widgets[widget].kind == WidgetKind::Library))
    return viewValue.viewState == WidgetState::Known || viewValue.viewState == WidgetState::Empty
               ? (page_.widgets[widget].w >= 2 && page_.widgets[widget].h >= 2 ? 4 : 1)
               : 1;
  if ((widgetBuilt(WidgetKind::Lists) && page_.widgets[widget].kind == WidgetKind::Lists))
    return viewValue.viewState == WidgetState::Known || viewValue.viewState == WidgetState::Empty
               ? 1 + listsValues(widget).count
               : 1;
  if (page_.widgets[widget].kind != WidgetKind::Shelf && page_.widgets[widget].kind != WidgetKind::Discover) return 1;
  if (!page_.textOnly && viewValue.viewState == WidgetState::Empty) return 1;
  if (viewValue.viewState != WidgetState::Known) return 1;
  WidgetCell itemCell;
  uint8_t rows = 0;
  while (rows < viewValue.count && widgetCell(widget, itemBox, rows, itemCell)) ++rows;
  return rows + (page_.textOnly                                                                              ? 0
                 : (widgetBuilt(WidgetKind::Discover) && page_.widgets[widget].kind == WidgetKind::Discover) ? 2
                                                                                                             : 1);
}
uint8_t WidgetHost::hitWidgetRow(uint8_t widget, WidgetBox itemBox, int x, int y) const {
  if (widget >= page_.count) return 255;
  if ((widgetBuilt(WidgetKind::Achievements) && page_.widgets[widget].kind == WidgetKind::Achievements)) {
    const auto* value = achievementCard(widget);
    widgets::AchievementDrawing drawing;
    if (!value || !widgets::Achievements::layoutAwards(*value, itemBox, drawing)) return 255;
    const auto cell = drawing.retryTarget;
    return cell.width && x >= cell.x && x < cell.x + cell.width && y >= cell.y && y < cell.y + cell.height ? 0 : 255;
  }
  if ((widgetBuilt(WidgetKind::Dust) && page_.widgets[widget].kind == WidgetKind::Dust)) {
    const auto* value = dustCard(widget);
    widgets::DustDrawing drawing;
    if (!value || !widgets::Dust::layoutDust(*value, itemBox, drawing)) return 255;
    const auto dustContains = [&](WidgetCell cell) {
      return cell.width && x >= cell.x && x < cell.x + cell.width && y >= cell.y && y < cell.y + cell.height;
    };
    if (dustContains(drawing.retryTarget)) return 0;
    if (widgets::Dust::dustState(*value) != TimeCardState::Ready) return 255;
    if (dustContains(drawing.open) || dustContains({drawing.cover.x - 2, drawing.cover.y - 2, 50, 64})) return 0;
    return dustContains(drawing.next) ? 1 : 255;
  }
  if ((widgetBuilt(WidgetKind::Highlight) && page_.widgets[widget].kind == WidgetKind::Highlight)) {
    const auto* highlightValue = highlightCard(widget);
    widgets::HighlightDrawing drawing;
    if (!highlightValue || !widgets::Highlight::layoutHighlight(*highlightValue, itemBox, drawing)) return 255;
    const auto& hitCell = drawing.retryTarget.width ? drawing.retryTarget : drawing.openTarget;
    return hitCell.width && x >= hitCell.x && x < hitCell.x + hitCell.width && y >= hitCell.y &&
                   y < hitCell.y + hitCell.height
               ? 0
               : 255;
  }
  if ((widgetBuilt(WidgetKind::NextStop) && page_.widgets[widget].kind == WidgetKind::NextStop)) {
    const auto* routeValue = nextStopCard(widget);
    if (!routeValue) return 255;
    const auto state = widgets::NextStop::routeState(*routeValue);
    if (state != RouteCardState::Unavailable && state != RouteCardState::Oversize) return 255;
    const auto hitCell = widgets::NextStop::routeRetryCell(itemBox);
    return hitCell.width && x >= hitCell.x && x < hitCell.x + hitCell.width && y >= hitCell.y &&
                   y < hitCell.y + hitCell.height
               ? 0
               : 255;
  }
  if ((widgetBuilt(WidgetKind::Sync) && page_.widgets[widget].kind == WidgetKind::Sync)) {
    const auto* sync = syncCard(widget);
    widgets::SyncDrawing drawing;
    if (!sync || !widgets::Sync::layoutSync(*sync, itemBox, drawing) || !drawing.action.width) return 255;
    const auto& c = drawing.action;
    return x >= c.x && x < c.x + c.width && y >= c.y && y < c.y + c.height ? 0 : 255;
  }
  if (const auto* light = lightCard(widget); BOOKSYNC_WIDGET_LIGHT && light) {
    widgets::LightDrawing drawing;
    if (!widgets::Light::layoutLight(*light, itemBox, drawing)) return 255;
    if (drawing.retryTarget.width) {
      const auto& c = drawing.retryTarget;
      return x >= c.x && x < c.x + c.width && y >= c.y && y < c.y + c.height ? 0 : 255;
    }
    for (uint8_t i = 0; i < 2; ++i) {
      const auto& c = drawing.actions[i];
      if (c.width && x >= c.x && x < c.x + c.width && y >= c.y && y < c.y + c.height) return i;
    }
    return 255;
  }
  if (const auto* controls = controlsCard(widget); BOOKSYNC_WIDGET_QUICK_CONTROLS && controls) {
    widgets::ControlsDrawing drawing;
    if (!widgets::QuickControls::layoutControls(*controls, itemBox, drawing)) return 255;
    if (drawing.retryTarget.width) {
      const auto& c = drawing.retryTarget;
      return x >= c.x && x < c.x + c.width && y >= c.y && y < c.y + c.height ? 0 : 255;
    }
    for (uint8_t i = 0; i < 4; ++i) {
      const auto& c = drawing.actions[i];
      if (c.width && x >= c.x && x < c.x + c.width && y >= c.y && y < c.y + c.height) return i;
    }
    return 255;
  }
  if ((BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_MOON || BOOKSYNC_WIDGET_GLYPH) &&
      isTimeWidget(page_.widgets[widget].kind)) {
    if (!widgets::timeBoxFits(itemBox)) return 255;
    const auto state = view(widget).viewState;
    return widgets::timeBoxFits(itemBox) && (state == WidgetState::Error || state == WidgetState::Oversize) &&
                   x >= itemBox.width - 70 && x < itemBox.width - 10 && y >= itemBox.height - 50 && y < itemBox.height
               ? 0
               : 255;
  }
  if ((widgetBuilt(WidgetKind::Battery) && page_.widgets[widget].kind == WidgetKind::Battery)) {
    const auto state = view(widget).viewState;
    if (state != WidgetState::Error && state != WidgetState::Oversize) return 255;
    const auto hitCell = widgets::Battery::batteryRetryCell(itemBox);
    return hitCell.width && x >= hitCell.x && x < hitCell.x + hitCell.width && y >= hitCell.y &&
                   y < hitCell.y + hitCell.height
               ? 0
               : 255;
  }
  if ((widgetBuilt(WidgetKind::YearAgo) && page_.widgets[widget].kind == WidgetKind::YearAgo)) {
    const auto* value = yearAgoCard(widget);
    widgets::YearAgoDrawing drawing;
    if (!value || !widgets::YearAgo::layoutDated(*value, itemBox, drawing)) return 255;
    const auto c = drawing.retryTarget;
    return c.width && x >= c.x && x < c.x + c.width && y >= c.y && y < c.y + c.height ? 0 : 255;
  }
#if BOOKSYNC_WIDGET_WORD
  if ((widgetBuilt(WidgetKind::Word) && page_.widgets[widget].kind == WidgetKind::Word)) {
    const auto state = view(widget).viewState;
    const bool lookup = state == WidgetState::Known && word_.canLookup;
    if (!lookup && state != WidgetState::Error && state != WidgetState::Oversize) return 255;
    const auto hitCell = lookup ? widgets::Word::wordLookupCell(itemBox, word_) : widgets::Word::wordRetryCell(itemBox);
    return hitCell.width && x >= hitCell.x && x < hitCell.x + hitCell.width && y >= hitCell.y &&
                   y < hitCell.y + hitCell.height
               ? 0
               : 255;
  }
#endif
  if ((widgetBuilt(WidgetKind::Buddy) && page_.widgets[widget].kind == WidgetKind::Buddy)) {
    const auto state = view(widget).viewState;
    if (state != WidgetState::Error && state != WidgetState::Oversize) return 255;
    const auto hitCell = widgets::Buddy::buddyRetryCell(itemBox);
    return hitCell.width && x >= hitCell.x && x < hitCell.x + hitCell.width && y >= hitCell.y &&
                   y < hitCell.y + hitCell.height
               ? 0
               : 255;
  }

  if ((widgetBuilt(WidgetKind::Library) && page_.widgets[widget].kind == WidgetKind::Library))
    return widgets::LibraryCard{}.hitLibrary(itemBox, x, y);
  if ((widgetBuilt(WidgetKind::Lists) && page_.widgets[widget].kind == WidgetKind::Lists))
    return widgets::ListsCard{}.hitLists(itemBox, x, y);
  if (page_.widgets[widget].kind != WidgetKind::Shelf && page_.widgets[widget].kind != WidgetKind::Discover) return 0;
  const auto viewValue = view(widget);
  const auto all = widgets::allHeaderBox(itemBox.width);
  if (!page_.textOnly && (viewValue.viewState == WidgetState::Known || viewValue.viewState == WidgetState::Empty) &&
      x >= all.x && x < all.x + all.w && y >= all.y && y < all.y + all.h)
    return 0;
  const auto another = widgets::anotherHeaderBox(itemBox.width);
  if ((widgetBuilt(WidgetKind::Discover) && page_.widgets[widget].kind == WidgetKind::Discover) &&
      viewValue.viewState == WidgetState::Known && x >= another.x && x < another.x + another.w && y >= another.y &&
      y < another.y + another.h)
    return 1;
  WidgetCell itemCell;
  for (uint8_t itemIndex = 0; itemIndex < viewValue.count && widgetCell(widget, itemBox, itemIndex, itemCell);
       ++itemIndex)
    if (x >= itemCell.x && x < itemCell.x + itemCell.width && y >= itemCell.y && y < itemCell.y + itemCell.height)
      return itemIndex + (page_.textOnly ? 0
                          : (widgetBuilt(WidgetKind::Discover) && page_.widgets[widget].kind == WidgetKind::Discover)
                              ? 2
                              : 1);
  return 255;
}
bool WidgetHost::retryWidget(uint8_t widget) {
  if (pending_ || widget >= page_.count) return false;
  const auto widgetState = view(widget);
  if (widgetState.viewState != WidgetState::Error && widgetState.viewState != WidgetState::Oversize) return false;
  return library_.requestBatch(batch_);
}
CommandStatus WidgetHost::dispatchWidget(uint8_t widget, uint8_t itemIndex, bool fullRefresh) {
  if (widget < page_.count && (widgetBuilt(WidgetKind::YearAgo) && page_.widgets[widget].kind == WidgetKind::YearAgo))
    return CommandStatus::Unavailable;
  if (pending_ || widget >= page_.count) return CommandStatus::Unavailable;
  if ((widgetBuilt(WidgetKind::Dust) && page_.widgets[widget].kind == WidgetKind::Dust)) {
    const auto* value = dustCard(widget);
    if (!value || widgets::Dust::dustState(*value) != TimeCardState::Ready) return CommandStatus::Unavailable;
    if (itemIndex == 0) return library_.open(value->book.key);
    if (itemIndex == 1)
      return library_.nextDust(value->nextToken) ? CommandStatus::Accepted : CommandStatus::Unavailable;
    return CommandStatus::Unavailable;
  }
  const auto viewValue = view(widget);
  const auto kind = page_.widgets[widget].kind;
  // A list that has never synced still opens its destination, which shows its
  // own state (on-card books are browsable before the first server sync).
  // Before 0.12d these tiles were dead until a sync succeeded.
  const bool saved = viewValue.viewState == WidgetState::Known || viewValue.viewState == WidgetState::Empty ||
                     viewValue.viewState == WidgetState::NotSaved;
  if (kind == WidgetKind::Browse && saved)
    return page_.textOnly ? library_.submit(Intent::BrowseOnDevice) : library_.browseSource(WindowSource::OnDevice);
  if (kind == WidgetKind::Library && saved) {
    // Every Library card offers all four destinations (the card Home shows a
    // 2x2 menu at any placement size).
    if (itemIndex > 3) return CommandStatus::Unavailable;
    constexpr CatalogDestination destinations[] = {CatalogDestination::Library, CatalogDestination::Authors,
                                                   CatalogDestination::Series, CatalogDestination::Collections};
    return library_.browseCatalog({destinations[itemIndex]});
  }
  if (kind == WidgetKind::Lists && saved) {
    if (!itemIndex) return library_.browseCatalog({CatalogDestination::Lists});
    const auto& lists = listsValues(widget);
    if (itemIndex > lists.count) return CommandStatus::Unavailable;
    CatalogRoute catalogRoute{CatalogDestination::SavedList, lists.entries[itemIndex - 1].key};
    catalogRoute.caption = lists.entries[itemIndex - 1].name;
    return library_.browseCatalog(catalogRoute);
  }
  if (kind == WidgetKind::Browse && saved)
    return page_.textOnly ? library_.submit(Intent::BrowseOnDevice) : library_.browseSource(WindowSource::OnDevice);
  if (kind == WidgetKind::Discover && !page_.textOnly && saved) {
    if (!itemIndex) return library_.browseSource(WindowSource::Random);
    if (itemIndex == 1)
      return viewValue.viewState == WidgetState::Known ? library_.anotherDiscover() : CommandStatus::Unavailable;
    itemIndex -= 2;
  }
  if (kind == WidgetKind::Shelf && !page_.textOnly && saved) {
    if (!itemIndex) {
#if BOOKSYNC_WIDGET_NAMED_LIST
      if (page_.widgets[widget].source == WindowSource::NamedList) {
        CatalogRoute catalogEntry{CatalogDestination::BookList};
        catalogEntry.source = WindowSource::NamedList;
        catalogEntry.scopeId = page_.widgets[widget].scopeId;
        if (viewValue.scopeCaption)
          for (std::size_t i = 0; i + 1 < catalogEntry.caption.size() && viewValue.scopeCaption[i]; ++i)
            catalogEntry.caption[i] = viewValue.scopeCaption[i];
        return library_.browseCatalog(catalogEntry);
      }
#endif
      return library_.browseSource(page_.widgets[widget].source);
    }
    --itemIndex;
    if (page_.widgets[widget].style == 1 && itemIndex >= 3) return CommandStatus::Unavailable;
  }
#if BOOKSYNC_WIDGET_WORD
  if ((widgetBuilt(WidgetKind::Word) && page_.widgets[widget].kind == WidgetKind::Word))
    return itemIndex == 0 && viewValue.viewState == WidgetState::Known && word_.canLookup
               ? library_.lookupWord(word_.revision)
               : CommandStatus::Unavailable;
#endif
  if ((widgetBuilt(WidgetKind::Sync) && page_.widgets[widget].kind == WidgetKind::Sync)) {
    const auto* sync = syncCard(widget);
    const auto account = library_.accountView();
    if (itemIndex || !sync || !sync->canSync || !account.available || !account.selectedService || !account.syncReady ||
        sync->scope.owner != account.ticket.owner || sync->scope.epoch != account.ticket.epoch ||
        (viewValue.viewState != WidgetState::Known && viewValue.viewState != WidgetState::Empty))
      return CommandStatus::Unavailable;
    return library_.submit(refreshIntent(fullRefresh));
  }
  if (const auto* light = lightCard(widget); BOOKSYNC_WIDGET_LIGHT && light) {
    if ((viewValue.viewState != WidgetState::Known && viewValue.viewState != WidgetState::Off) || itemIndex >= 2 ||
        !(light->enabled & (1u << itemIndex)))
      return CommandStatus::Unavailable;
    return library_.deviceCommand({light->revision, DeviceAction::LightLevel, light->targets[itemIndex]});
  }
  if (const auto* controls = controlsCard(widget); BOOKSYNC_WIDGET_QUICK_CONTROLS && controls) {
    if (viewValue.viewState != WidgetState::Known || itemIndex >= 4 || !(controls->enabled & (1u << itemIndex)))
      return CommandStatus::Unavailable;
    if (itemIndex == 3) {
      const auto account = library_.accountView();
      if (!account.available || !account.syncReady || account.ticket.owner != controls->syncScope.owner ||
          account.ticket.epoch != controls->syncScope.epoch)
        return CommandStatus::Unavailable;
      return library_.submit(refreshIntent(fullRefresh));
    }
    static constexpr DeviceAction actions[] = {DeviceAction::Wifi, DeviceAction::Night, DeviceAction::Orientation};
    return library_.deviceCommand({controls->revision, actions[itemIndex], controls->targets[itemIndex]});
  }
  if (viewValue.viewState != WidgetState::Known || itemIndex >= viewValue.count) return CommandStatus::Unavailable;
  if ((widgetBuilt(WidgetKind::Highlight) && page_.widgets[widget].kind == WidgetKind::Highlight)) {
    const auto* highlightValue = highlightCard(widget);
    if (!highlightValue || !highlightValue->canOpen || itemIndex) return CommandStatus::Unavailable;
    return library_.open(highlightValue->book.key);
  }
  if ((widgetBuilt(WidgetKind::Continue) && page_.widgets[widget].kind == WidgetKind::Continue))
    return library_.submit(Intent::OpenLastBook);
  if (kind == WidgetKind::Shelf || kind == WidgetKind::Discover || kind == WidgetKind::Recommended)
    return library_.open(viewValue.rows[itemIndex].key);
  return library_.submit(Intent::BrowseLibrary);
}
}  // namespace booksync

namespace booksync {
const StatsYear* WidgetHost::statsYear(uint8_t widget) const {
#if BOOKSYNC_WIDGET_STATS
  return widget < page_.count && (widgetBuilt(WidgetKind::Year) && page_.widgets[widget].kind == WidgetKind::Year) &&
                 statsCard(widget)
             ? &stats_.year
             : nullptr;
#else
  (void)widget;
  return nullptr;
#endif
}
const StatsMonths* WidgetHost::statsMonths(uint8_t widget) const {
#if BOOKSYNC_WIDGET_STATS
  return widget < page_.count &&
                 (widgetBuilt(WidgetKind::Monthly) && page_.widgets[widget].kind == WidgetKind::Monthly) &&
                 statsCard(widget)
             ? &stats_.months
             : nullptr;
#else
  (void)widget;
  return nullptr;
#endif
}
}  // namespace booksync

namespace booksync {
const StatsHours* WidgetHost::statsHours(uint8_t widget) const {
#if BOOKSYNC_WIDGET_STATS
  return widget < page_.count && (widgetBuilt(WidgetKind::When) && page_.widgets[widget].kind == WidgetKind::When) &&
                 statsCard(widget)
             ? &stats_.hours
             : nullptr;
#else
  (void)widget;
  return nullptr;
#endif
}
const StatsRecords* WidgetHost::statsRecords(uint8_t widget) const {
#if BOOKSYNC_WIDGET_STATS
  return widget < page_.count &&
                 (widgetBuilt(WidgetKind::Records) && page_.widgets[widget].kind == WidgetKind::Records) &&
                 statsCard(widget)
             ? &stats_.records
             : nullptr;
#else
  (void)widget;
  return nullptr;
#endif
}
}  // namespace booksync

namespace booksync {
const StatsGoal* WidgetHost::statsGoal(uint8_t widget) const {
#if BOOKSYNC_WIDGET_STATS
  return widget < page_.count && (widgetBuilt(WidgetKind::Goal) && page_.widgets[widget].kind == WidgetKind::Goal) &&
                 statsCard(widget)
             ? &stats_.goal
             : nullptr;
#else
  (void)widget;
  return nullptr;
#endif
}
const StatsForecast* WidgetHost::statsForecast(uint8_t widget) const {
#if BOOKSYNC_WIDGET_STATS
  return widget < page_.count &&
                 (widgetBuilt(WidgetKind::Forecast) && page_.widgets[widget].kind == WidgetKind::Forecast) &&
                 statsCard(widget)
             ? &stats_.forecast
             : nullptr;
#else
  (void)widget;
  return nullptr;
#endif
}
}  // namespace booksync
