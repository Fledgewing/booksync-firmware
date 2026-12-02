// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>
#include <Memory.h>
#include <SDL.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "DetailJacket.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "activities/reader/ReaderActivity.h"
#include "booksync/system/BookDetailScreen.h"
#include "booksync/system/CatalogScreen.h"
#include "booksync/ui/BookDetail.h"
#include "components/BookSyncPresentation.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace detailSurfaceScenario {
using namespace booksync;
static constexpr const char* Names[] = {
    "detail-local",         "detail-remote",       "detail-offline",        "detail-offline-remote",
    "detail-metadata",      "detail-menu",         "detail-limited",        "detail-consent",
    "detail-connect-error", "detail-files",        "detail-download",       "detail-download-unknown",
    "detail-canceling",     "detail-canceled",     "detail-download-error", "detail-auth-error",
    "detail-space-error",   "detail-verify-error", "detail-link-error",     "detail-ready",
    "detail-missing",       "detail-open-error",   "detail-status",         "detail-status-error",
    "detail-undo-stale",    "detail-remove",       "detail-remove-blocked", "detail-remove-error",
    "detail-removed",
};
struct Fixture : Library {
  BookDetail value{};
  DetailRequest request{};
  mutable uint32_t reads = 0;
  uint32_t writes = 0, opens = 0;
  uint8_t scene = 0;
  QueryResult query{};
  uint64_t publication = 0;
  bool detailRequested = false;
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override {
    ++reads;
    return {Availability::Ready, 2, 3};
  }
  AccountView accountView() const override {
    ++reads;
    AccountView a;
    a.ticket = {7, 3};
    return a;
  }
  CommandStatus submit(Intent) override {
    ++writes;
    return CommandStatus::Unsupported;
  }
  CommandStatus open(BookKey) override {
    ++writes;
    ++opens;
    return CommandStatus::Accepted;
  }
  CommandStatus showBookDetails(BookKey) override {
    ++writes;
    detailRequested = true;
    return CommandStatus::Accepted;
  }
  CommandStatus detailAction(DetailRequest in) override {
    ++writes;
    request = in;
    if (in.action == DetailAction::Begin) publish(DetailScene::Local);
    if (request.action == DetailAction::Metadata) {
      publish(request.page ? DetailScene::Metadata : DetailScene::Local);
      value.page = request.page;
      value.pages = 2;
    }
    return CommandStatus::Accepted;
  }
  CommandStatus requestCover(BookKey) override {
    ++writes;
    return CommandStatus::Accepted;
  }
  CoverReference coverReference(BookKey) const override {
    ++reads;
    return {1, 78, 108};
  }
  bool readCover(CoverReference, CoverBitmap& out) const override {
    ++reads;
    out = {};
    out.width = 78;
    out.height = 108;
    std::memcpy(out.pixels.data(), DetailJacket, sizeof(DetailJacket));
    return true;
  }
  void publish(DetailScene selected) {
    value = {};
    value.book.key = request.book;
    value.owner = request.owner;
    value.request = request.request;
    value.operation = request.operation;
    value.revision = ++publication;
    value.availability = Availability::Ready;
    value.scene = selected;
    value.canOpen = !(selected == DetailScene::Remote || selected == DetailScene::OfflineRemote ||
                      (selected >= DetailScene::Consent && selected <= DetailScene::LinkError) ||
                      selected == DetailScene::Removed || selected == DetailScene::Missing);
    value.canUndo = true;
    value.canDownload = value.canStatus = value.canRemove = selected != DetailScene::Limited;
    value.canRemove = value.canRemove && value.canOpen;
    value.online =
        selected != DetailScene::Offline && selected != DetailScene::OfflineRemote && selected != DetailScene::Consent;
    value.status = value.canOpen || selected == DetailScene::Removed || selected == DetailScene::Missing
                       ? QueryShow::Reading
                       : QueryShow::Unread;
    if (selected == DetailScene::Ready) value.status = QueryShow::Unread;
    if (selected == DetailScene::Limited) value.status = QueryShow::Unknown;
    if (selected == DetailScene::Metadata) {
      value.page = 1;
      value.pages = 2;
      value.savedAgeDays = 1;
      value.savedAgeKnown = true;
    }
    value.progressKnown = true;
    value.percent = 42;
    value.received = selected == DetailScene::DownloadUnknown ? 655360 : 1200000;
    value.total = 2400000;
    std::snprintf(value.book.title.data(), value.book.title.size(), "The Lantern Room");
    std::snprintf(value.author.data(), value.author.size(), "Synthetic author");
    std::snprintf(value.series.data(), value.series.size(), "Lantern series · Book 2");
    if (selected == DetailScene::Local || selected == DetailScene::Remote || selected == DetailScene::Menu ||
        selected == DetailScene::Metadata)
      std::snprintf(value.seriesKey.data(), value.seriesKey.size(), "lantern-series");
    value.descriptionKnown = true;
    value.ratingKnown = selected == DetailScene::Metadata;
    value.rating = 4;
    const char* description =
        selected == DetailScene::Remote ? "EPUB · 2.4 MB. Description saved yesterday."
        : selected == DetailScene::Metadata
            ? "Description continues in a bounded text page. EPUB · 2.4 MB."
            : "Description saved yesterday. A quiet room holds a collection of unfinished stories.";
    std::snprintf(value.description.data(), value.description.size(), "%s", description);
    value.fileCount = selected == DetailScene::Files ? 2 : 0;
    std::snprintf(value.files[0].label.data(), value.files[0].label.size(), "EPUB · Standard · 2.4 MB");
    std::snprintf(value.files[1].label.data(), value.files[1].label.size(), "EPUB · Illustrated · 4.8 MB");
    value.files[0].choice = 11;
    value.files[1].choice = 12;
    value.token = 51;
  }
  DetailCore detailCore() const override {
    ++reads;
    return value;
  }
  BookRow detailBookRow() const override {
    ++reads;
    return value.book;
  }
  DetailFile detailFile(uint8_t i) const override {
    ++reads;
    return i < 4 ? value.files[i] : DetailFile{};
  }
  DetailTextSlice detailText(DetailTextField field, uint8_t part) const override {
    DetailTextSlice out;
    ++reads;
    const auto& v = *(&value);
    const char* data = nullptr;
    unsigned size = 0;
    switch (field) {
      case DetailTextField::Author:
        data = v.author.data();
        size = v.author.size();
        break;
      case DetailTextField::Series:
        data = v.series.data();
        size = v.series.size();
        break;
      case DetailTextField::SeriesKey:
        data = v.seriesKey.data();
        size = v.seriesKey.size();
        break;
      case DetailTextField::Sequence:
        data = v.sequence.data();
        size = v.sequence.size();
        break;
      case DetailTextField::Description:
        data = v.description.data();
        size = v.description.size();
        break;
    }
    for (unsigned i = 0; i < out.text.size() && part * 128u + i < size; ++i) out.text[i] = data[part * 128u + i];
    return out;
  }

  bool requestQuery(const QueryRequest& in) override {
    ++writes;
    query.clear();
    query.requestId = in.requestId;
    query.publication = ++publication;
    query.provenance.accountEpoch = 3;
    query.provenance.owner = 7;
    query.provenance.generation = 2;
    query.availability = Availability::Ready;
    query.count = 5;
    query.bytes = query.count * sizeof(QueryEntry);
    query.matchedBooks = 15;
    query.hasMore = in.offset + query.count < query.matchedBooks;
    static constexpr const char* titles[] = {"The Glass Garden", "The Lantern Room", "Winter Letters", "A Quiet Map",
                                             "Night Windows"};
    for (unsigned i = 0; i < query.count; ++i) {
      auto& b = query.entries[i];
      b.book.key = {query.provenance, in.offset + i};
      std::snprintf(b.book.title.data(), b.book.title.size(), "%s", titles[i]);
      b.book.page = 42;
      b.book.pages = 100;
      b.book.readingKnown = true;
      b.onDevice = QueryTruth::Yes;
      b.status = QueryShow::Reading;
    }
    return true;
  }
  void readQuery(QueryResult& out) const override {
    ++reads;
    out = query;
  }
};
inline void capture(const char* directory, const char* name) {
  std::filesystem::create_directories(directory);
  auto path = std::filesystem::path(directory) / (std::string(name) + ".pgm");
  FILE* file = std::fopen(path.c_str(), "wb");
  if (!file) std::_Exit(71);
  const int width = renderer.getScreenWidth(), height = renderer.getScreenHeight();
  std::fprintf(file, "P5\n%d %d\n255\n", width, height);
  // Read the presented panel through SDL, including orientation/bezel handling.
  display.presentIfNeeded();
  SDL_Renderer* output = nullptr;
  for (uint32_t id = 1; id < 32; ++id)
    if (auto* w = SDL_GetWindowFromID(id))
      if (auto* o = SDL_GetRenderer(w)) output = o;
  int w = 0, h = 0;
  if (!output || SDL_GetRendererOutputSize(output, &w, &h) || w != width - 4 || h != height - 4 || w > 1024)
    std::_Exit(72);
  std::array<uint32_t, 1024> row{};
  for (int y = 0; y < height; ++y) {
    if (y >= 2 && y < height - 2) {
      SDL_Rect rect{0, y - 2, w, 1};
      if (SDL_RenderReadPixels(output, &rect, SDL_PIXELFORMAT_ARGB8888, row.data(), w * 4)) std::_Exit(73);
    }
    for (int x = 0; x < width; ++x)
      std::fputc(x < 2 || x >= width - 2 || y < 2 || y >= height - 2 ? 255 : row[x - 2] & 255, file);
  }
  if (std::fclose(file)) std::_Exit(74);
}
inline void injectDetailBack() {
#if CROSSINK_APP_CAP_TOUCH
  if (mappedInputManager.hasTouch()) {
    const auto back = BookSyncPresentation::frame(renderer, true, false).back();
    const int x = back.x + back.width / 2, y = back.y + back.height / 2;
    mappedInputManager.simulatorInjectTouchDown(x, y);
    mappedInputManager.simulatorInjectTouchRelease(x, y);
    return;
  }
#endif
  mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
}
inline ReaderOpenResult nativeOutcome = ReaderOpenResult::Opened;
inline unsigned nativeReports = 0;
inline void observedNativeOpen(void*, ReaderOpenResult result) {
  nativeOutcome = result;
  ++nativeReports;
}
inline bool tick() {
  const char* directory = std::getenv("BOOKSYNC_DETAIL_SURFACES");
  if (!directory) return false;
  mappedInputManager.simulatorClearInputFrame();
  static Fixture fixture;
  static unsigned frame = 0;
  const auto f = frame++;
  if (f < 29 * 24) {
    const unsigned scene = f / 24, step = f % 24;
    if (step == 0) {
      auto activity = createBookDetailScreen(renderer, mappedInputManager, fixture, BookKey{});
      if (!activity) std::_Exit(75);
      activityManager.pushActivity(std::move(activity));
    }
    if (step == 4) {
      RenderLock lock;
      auto* c = detailScenarioController();
      if (!c) std::_Exit(76);
      fixture.publish(DetailScene(scene));
      c->pollDetail();
      activityManager.requestUpdate();
    }
    if (step == 12) {
      const auto reads = fixture.reads, writes = fixture.writes;
      if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(77);
      RenderLock lock;
      if (reads != fixture.reads || writes != fixture.writes || fixture.opens) std::_Exit(78);
      capture(directory, Names[scene]);
      char geometryPath[640];
      std::snprintf(geometryPath, sizeof(geometryPath), "%s/%s.geometry.json", directory, Names[scene]);
      detailScenarioGeometry(geometryPath);
      const auto* c = detailScenarioController();
      if (!c || unsigned(c->scene()) != scene) std::_Exit(79);
      const unsigned expectedFocus = scene == 7 || scene == 16 || scene == 17 || scene == 21 ? 1 : 0;
      if (c->focus() != expectedFocus) std::_Exit(86);
      LOG_INF("BSD", "Detail capture PASS: %s focus=%u", Names[scene], c->focus());
    }
    if (step == 16) injectDetailBack();
    if (step == 20) {
      RenderLock lock;
      auto* c = detailScenarioController();
      const bool root = scene < 4 || scene == 19 || scene == 28;
      if (root && c && c->live()) std::_Exit(80);
      if (!root && (!c || !c->live())) std::_Exit(81);
      if (c) c->leaveDetail();
    }
  }
  constexpr unsigned caller = 29 * 24;
  if (f == caller) {
    CatalogRoute route;
    route.destination = CatalogDestination::BookList;
    // Query-backed normal All books caller with retained page/focus.
    route.destination = CatalogDestination::Library;
    activityManager.pushActivity(createCatalogScreen(renderer, mappedInputManager, fixture, route));
  }
  if (f == caller + 4) {
    RenderLock lock;
    auto* c = catalogSceneController();
    if (!c) std::_Exit(82);
    c->browseCatalog(CatalogRoot::All);
    c->pollCatalog();
    c->pageCatalog(1);
    c->pollCatalog();
    c->selectCatalogControl(0);
    mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  }
  if (f == caller + 6) mappedInputManager.simulatorInjectPress(MappedInputManager::Button::Confirm);
  if (f == caller + 40) mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  if (f == caller + 42) {
    if (!fixture.detailRequested) std::_Exit(83);
    activityManager.pushActivity(
        createBookDetailScreen(renderer, mappedInputManager, fixture, fixture.query.entries[1].book.key));
  }
  if (f == caller + 46) {
    RenderLock lock;
    detailScenarioChoose(1);
  }
  if (f == caller + 48) {
    RenderLock lock;
    auto* c = detailScenarioController();
    if (!c || c->scene() != DetailScene::Menu) std::_Exit(87);
    injectDetailBack();
  }
  if (f == caller + 50) injectDetailBack();
  if (f == caller + 60) {
    if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(84);
    RenderLock lock;
    auto* c = catalogSceneController();
    if (!c || c->catalogOffset() != 5 || c->catalogFocus() != 1 || fixture.opens) std::_Exit(85);
    capture(directory, "detail-back");
    LOG_INF("BSD", "Detail caller page/focus and paint I/O PASS; 30 captures");
  }
  if (f == caller + 64)
    activityManager.pushActivity(createBookDetailScreen(renderer, mappedInputManager, fixture, BookKey{}));
  if (f == caller + 68) {
    RenderLock lock;
    fixture.publish(DetailScene::Local);
    fixture.value.pages = 2;
    auto* c = detailScenarioController();
    if (!c || !c->pollDetail()) std::_Exit(88);
    // Real mapped page input and a coherent worker reply, without a new menu.
    mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Right));
  }
  if (f == caller + 72) {
    auto* c = detailScenarioController();
    if (!c || c->scene() != DetailScene::Metadata || c->value().page != 1) std::_Exit(89);
    mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Left));
  }
  if (f == caller + 76) {
    auto* c = detailScenarioController();
    if (!c || c->value().page != 0) std::_Exit(90);
    activityManager.pushActivity(makeUniqueNoThrow<ReaderActivity>(renderer, mappedInputManager, "/detail-missing.epub",
                                                                   false, false, false, false,
                                                                   ReaderOpenObserver{nullptr, observedNativeOpen}));
    if (!activityManager.hasOpenBookPath("/detail-missing.epub") ||
        activityManager.hasOpenBookPath("/detail-unrelated.epub"))
      std::_Exit(94);
  }
  if (f == caller + 84) {
    if (nativeReports != 1 || nativeOutcome != ReaderOpenResult::Missing || !detailScenarioController()) std::_Exit(91);
    if (activityManager.hasOpenBookPath("/detail-missing.epub")) std::_Exit(95);
    auto file = Storage.open("/detail-invalid.epub", O_WRONLY | O_CREAT | O_TRUNC);
    if (!file) std::_Exit(92);
    const bool written = file.write("invalid epub", 12) == 12;
    const bool closed = file.close();
    if (!written || !closed) std::_Exit(92);
    activityManager.pushActivity(makeUniqueNoThrow<ReaderActivity>(renderer, mappedInputManager, "/detail-invalid.epub",
                                                                   false, false, false, false,
                                                                   ReaderOpenObserver{nullptr, observedNativeOpen}));
  }
  if (f == caller + 104) {
    if (nativeReports != 2 || nativeOutcome != ReaderOpenResult::Failed || !detailScenarioController()) std::_Exit(93);
    LOG_INF("BSD", "Detail page navigation and real native missing/parse results PASS");
    RenderLock lock;
    fixture.publish(DetailScene::Status);
    fixture.value.status = QueryShow::Unread;
    detailScenarioController()->pollDetail();
    activityManager.requestUpdate();
  }
  if (f == caller + 112) {
    if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(96);
    RenderLock lock;
    capture(directory, "status-unread");
    char geometryPath[640];
    std::snprintf(geometryPath, sizeof(geometryPath), "%s/status-unread.geometry.json", directory);
    detailScenarioGeometry(geometryPath);
    LOG_INF("BSD", "Detail unread status confirmation PASS");
    std::_Exit(0);
  }
  return true;
}
}  // namespace detailSurfaceScenario
