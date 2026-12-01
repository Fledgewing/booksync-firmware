// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstring>

#include "AppCapabilities.h"
#include "ApprovedWidgetCovers.h"
#include "PanelCapture.h"
#include "WidgetScenario.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/services/widgets/BookList.h"
#include "components/UITheme.h"
namespace smartScopeScenario {
#if BOOKSYNC_WIDGET_SMART_SCOPE
using namespace booksync;
constexpr uint64_t ScopeId = 0x0123456789abcdefULL;
constexpr const char* StateNames[] = {"known", "empty", "off", "unsupported", "stale", "oversize"};
class Fixture final : public Library {
 public:
  HomePage page{};
  LibraryWindow data{};
  BookListProjection preview{};
  unsigned scene = 0, batches = 0, queries = 0, browses = 0, opens = 0, retiredOpens = 0;
  uint64_t sequence = 0;
  mutable unsigned copies = 0, coverCopies = 0;
  unsigned coverIntents = 0;
  WindowSource selected = WindowSource::Unknown;
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override {
    Snapshot out;
    out.accountEpoch = 3;
    return out;
  }
  AccountView accountView() const override {
    AccountView value;
    value.ticket = {17, 3};
    return value;
  }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {data.publication, 1, true}; }
  void readWindow(LibraryWindow& out) const override {
    ++copies;
    out = data;
  }
  CommandStatus submit(Intent) override { return CommandStatus::Unavailable; }
  CommandStatus open(BookKey) override {
    ++opens;
    return CommandStatus::Accepted;
  }
  void retireOpen(BookKey) override { ++retiredOpens; }
  CommandStatus browseCatalog(CatalogRoute route) override {
    if (route.scopeId != ScopeId || route.source != WindowSource::SmartScope ||
        std::strcmp(route.caption.data(), "Quiet paths"))
      std::_Exit(114);
    ++browses;
    return homeLibrary().browseCatalog(route);
  }
  CommandStatus browseSource(WindowSource source) override {
    ++browses;
    selected = source;
    return offlineLibrary().browseSource(source);
  }
  CoverReference coverReference(BookKey key) const override {
    const auto rank = key.ordinal % 100;
    const auto source = static_cast<WindowSource>(key.ordinal / 100);
    const bool rows =
        source == WindowSource::AlsoReading || source == WindowSource::OnDevice || source == WindowSource::SmartScope;
    const bool personal = source == WindowSource::WantToRead || source == WindowSource::UpNext;
    return approvedWidgetCovers::reference((personal ? 5 : 1) + (rank + (rows ? 1 : 0)) % 4, key.ordinal + 1);
  }
  bool readCover(CoverReference reference, CoverBitmap& out) const override {
    ++coverCopies;
    const auto ordinal = reference.id - 1;
    const auto rank = ordinal % 100;
    const auto source = static_cast<WindowSource>(ordinal / 100);
    const bool rows = source == WindowSource::SmartScope;
    const bool personal = source == WindowSource::WantToRead || source == WindowSource::UpNext;
    return approvedWidgetCovers::copy((personal ? 5 : 1) + (rank + (rows ? 1 : 0)) % 4, out);
  }
  CommandStatus requestCover(BookKey) override {
    ++coverIntents;
    return CommandStatus::Unavailable;
  }
  static uint32_t sourceTotal(WindowSource) { return 8; }
  static BookListMeta meta(void* context, WindowSource source) {
    const auto& fixture = *static_cast<Fixture*>(context);
    BookListMeta value;
    value.provenance = {4, 3, 17, 0};
    value.total = value.saved = fixture.scene == 1 ? 0 : sourceTotal(source);
    value.countKnown = value.complete = true;
    value.year = 2026;
    value.stale = fixture.scene == 4;
    value.ageKnown = value.stale;
    value.ageDays = value.stale ? 2 : 0;
    const PersonalState states[] = {PersonalState::Ready, PersonalState::Empty,       PersonalState::NotSaved,
                                    PersonalState::Off,   PersonalState::Unsupported, PersonalState::Unavailable,
                                    PersonalState::Ready, PersonalState::Ready};
    value.state = states[fixture.scene == 2   ? 3
                         : fixture.scene == 3 ? 4
                         : fixture.scene == 4 ? 7
                         : fixture.scene == 5 ? 6
                                              : fixture.scene];
    if (fixture.scene == 5) value.bytes = LibraryBytes + 1;
    value.scopeId = ScopeId;
    std::snprintf(value.scopeCaption.data(), value.scopeCaption.size(), "Quiet paths");
    return value;
  }
  static bool book(void*, WindowSource source, uint32_t rank, BookRow& out) {
    out = {};
    out.key = {{4, 3, 17, 0}, static_cast<uint32_t>(source) * 100 + rank};
    constexpr const char* names[] = {"The Orchard Map", "Paper Horizons", "The Slow Road", "Blue Harbour"};
    const bool reading = source == WindowSource::SmartScope;
    constexpr const char* personal[] = {"Northbound", "The Quiet Lake", "Winter Signal", "Open Water"};
    const auto* title = source == WindowSource::WantToRead || source == WindowSource::UpNext
                            ? personal[rank % 4]
                            : names[(rank + (reading ? 1 : 0)) % 4];
    std::snprintf(out.title.data(), out.title.size(), "%s", title);
    out.readingKnown = true;
    constexpr uint32_t positions[] = {38, 81, 12};
    out.page = positions[rank % 3];
    out.pages = 100;
    return true;
  }
  bool requestBatch(WindowBatchRequest batch) override {
    ++batches;
    data = {};
    data.publication = ++sequence;
    data.windowCount = 1;
    data.provenance = {4, 3, 17, 0};
    projectBookList({this, nullptr, nullptr, nullptr,
                     [](void* p, uint64_t id) {
                       if (id != ScopeId) std::_Exit(111);
                       return meta(p, WindowSource::SmartScope);
                     },
                     [](void* p, uint64_t id, uint32_t rank, BookRow& out) {
                       if (id != ScopeId) std::_Exit(112);
                       return book(p, WindowSource::SmartScope, rank, out);
                     },
                     [](void*, uint64_t, uint32_t rank) {
                       const auto source = WindowSource::SmartScope;
                       if (source == WindowSource::OnDevice) return FileAvailability::OnCard;
                       return source == WindowSource::Recent && rank % 2 == 0 ? FileAvailability::OnCard
                                                                              : FileAvailability::Unknown;
                     }},
                    batch.windows[0], {17, 3}, 2026, preview);
    auto& span = data.windows[0];
    span.request = batch.windows[0];
    span.total = preview.total;
    span.count = preview.count;
    span.bytes = sizeof(WindowSpan) + span.count * sizeof(BookRow);
    span.stale = preview.stale;
    span.ageKnown = preview.ageKnown;
    span.ageDays = preview.ageDays;
    span.year = preview.year;
    span.scopeCaption = preview.scopeCaption;
    span.availability = preview.state == PersonalState::NotSaved      ? Availability::NotSaved
                        : preview.state == PersonalState::Off         ? Availability::Off
                        : preview.state == PersonalState::Unsupported ? Availability::Unsupported
                        : preview.state == PersonalState::Unavailable ? Availability::Unavailable
                                                                      : Availability::Ready;
    if (preview.state == PersonalState::Oversized) span.bytes = span.request.bytes + 1;
    data.count = preview.count;
    for (uint16_t i = 0; i < preview.count; ++i) {
      data.rows[i] = preview.books[i];
      data.fileAvailability[i] = preview.files[i];
    }
    return true;
  }
  bool requestWindow(WindowRequest request) override {
    if (request.scopeId != ScopeId || request.source != WindowSource::SmartScope) std::_Exit(113);
    ++queries;
    data = {};
    data.publication = ++sequence;
    data.windowCount = 1;
    data.provenance = {4, 3, 17, 0};
    auto& span = data.windows[0];
    span.request = request;
    span.total = scene == 1 ? 0 : sourceTotal(request.source);
    span.count = span.total > request.offset ? std::min<uint32_t>(request.limit, span.total - request.offset) : 0;
    span.availability = Availability::Ready;
    span.bytes = sizeof(WindowSpan) + span.count * sizeof(BookRow);
    data.count = span.count;
    for (uint16_t i = 0; i < span.count; ++i) {
      book(this, request.source, request.offset + i, data.rows[i]);
      data.fileAvailability[i] = FileAvailability::OnCard;
    }
    return true;
  }
};
inline void capture(Fixture& fixture, const char* output, const std::string& name) {
  const auto reads = fixture.copies, covers = fixture.coverCopies, intents = fixture.coverIntents;
  if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(101);
  RenderLock lock;
  if (fixture.copies != reads || fixture.coverCopies != covers || fixture.coverIntents != intents) std::_Exit(102);
  std::filesystem::create_directories(output);
  auto path = std::filesystem::path(output) / (name + ".pgm");
  FILE* file = std::fopen(path.c_str(), "wb");
  if (!file) std::_Exit(103);
  panelCapture::write(file, renderer);
  std::fclose(file);
}
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_SMART_SCOPE_CAPTURES");
  if (!output) return false;
  mappedInputManager.simulatorClearInputFrame();
  static Fixture fixtures[2];
  static unsigned scene = 0, frame = 0;
  auto& f = fixtures[scene % 2];
  if (frame++ == 0) {
    approvedWidgetCovers::load(1, 8);
    f.page = {};
    f.page.revision = 1;
    f.page.cols = 2;
    f.page.rows = 6;
    f.page.count = 1;
    f.page.widgets[0] = {WidgetKind::Shelf, WindowSource::SmartScope, 0, 0, 2, 2, 1};
    f.page.widgets[0].scopeId = ScopeId;
    f.scene = scene;
    f.batches = f.queries = f.browses = f.copies = f.opens = f.coverCopies = f.coverIntents = 0;
    showHomeScene(renderer, mappedInputManager, f);
  }
  if (frame == 28) capture(f, output, StateNames[scene]);
  const bool browse = scene == 0 || scene == 1 || scene == 4;
  if (browse && frame == 30) mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  if (browse && frame == 54) capture(f, output, std::string(StateNames[scene]) + "-all");
  if (browse && frame == 56) mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
  if (frame < 80) return true;
  if (browse && (f.queries != 1 || f.browses != 1 || f.batches != 2)) std::_Exit(115);
  if (browse) capture(f, output, std::string(StateNames[scene]) + "-back");
  frame = 0;
  if (++scene == 6) {
    LOG_INF("BSW", "BookSync Smart scope PASS: six states, opaque route identity and Back");
    std::fflush(nullptr);
    std::_Exit(0);
  }
  return true;
}
#else
inline bool tick() { return false; }
#endif
}  // namespace smartScopeScenario
