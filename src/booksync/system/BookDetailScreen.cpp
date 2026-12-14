// SPDX-License-Identifier: GPL-3.0-or-later
#include "BookDetailScreen.h"

#include <AppCapabilities.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "activities/reader/ReaderActivity.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/system/NetworkPhase.h"
#include "booksync/system/SeriesScreen.h"
#include "booksync/ui/BookDetail.h"
#include "components/BookSyncPresentation.h"
namespace booksync {
namespace {
namespace P = BookSyncPresentation;
struct Copy {
  StrId title, status, body;
};
static const Copy CopyTable[] = {
    {StrId::STR_DETAIL_LOCAL_TITLE, StrId::STR_DETAIL_UNKNOWN, StrId::STR_DETAIL_NOT_SAVED},
    {StrId::STR_DETAIL_LOCAL_TITLE, StrId::STR_DETAIL_REMOTE_STATE, StrId::STR_DETAIL_NOT_SAVED},
    {StrId::STR_DETAIL_LOCAL_TITLE, StrId::STR_DETAIL_UNKNOWN, StrId::STR_DETAIL_OFFLINE_BODY},
    {StrId::STR_DETAIL_LOCAL_TITLE, StrId::STR_DETAIL_OFFLINE_REMOTE_STATE, StrId::STR_DETAIL_OFFLINE_BODY},
    {StrId::STR_DETAIL_METADATA_TITLE, StrId::STR_DETAIL_METADATA_UNKNOWN, StrId::STR_DETAIL_NOT_SAVED},
    {StrId::STR_DETAIL_MENU_TITLE, StrId::STR_DETAIL_UNKNOWN, StrId::STR_DETAIL_MENU_BODY},
    {StrId::STR_DETAIL_MENU_TITLE, StrId::STR_DETAIL_LIMITED_STATE, StrId::STR_DETAIL_LIMITED_BODY},
    {StrId::STR_DETAIL_CONSENT_TITLE, StrId::STR_DETAIL_CONSENT_STATE, StrId::STR_DETAIL_CONSENT_BODY},
    {StrId::STR_DETAIL_CONNECT_ERROR_TITLE, StrId::STR_DETAIL_CONNECT_ERROR_STATE,
     StrId::STR_DETAIL_CONNECT_ERROR_BODY},
    {StrId::STR_DETAIL_FILES_TITLE, StrId::STR_DETAIL_FILES_STATE, StrId::STR_DETAIL_FILES_BODY},
    {StrId::STR_DETAIL_DOWNLOAD_TITLE, StrId::STR_DETAIL_SERVER_ONLY, StrId::STR_DETAIL_NOT_SAVED},
    {StrId::STR_DETAIL_DOWNLOAD_TITLE, StrId::STR_DETAIL_SERVER_ONLY, StrId::STR_DETAIL_DOWNLOAD_UNKNOWN_BODY},
    {StrId::STR_DETAIL_CANCELING_TITLE, StrId::STR_DETAIL_CANCELING_STATE, StrId::STR_DETAIL_CANCELING_BODY},
    {StrId::STR_DETAIL_CANCELED_TITLE, StrId::STR_DETAIL_REMOTE_STATE, StrId::STR_DETAIL_CANCELED_BODY},
    {StrId::STR_DETAIL_DOWNLOAD_ERROR_TITLE, StrId::STR_DETAIL_SERVER_ONLY, StrId::STR_DETAIL_DOWNLOAD_ERROR_BODY},
    {StrId::STR_DETAIL_AUTH_ERROR_TITLE, StrId::STR_DETAIL_AUTH_ERROR_STATE, StrId::STR_DETAIL_AUTH_ERROR_BODY},
    {StrId::STR_DETAIL_SPACE_ERROR_TITLE, StrId::STR_DETAIL_REMOTE_STATE, StrId::STR_DETAIL_SPACE_ERROR_BODY},
    {StrId::STR_DETAIL_VERIFY_ERROR_TITLE, StrId::STR_DETAIL_REMOTE_STATE, StrId::STR_DETAIL_VERIFY_ERROR_BODY},
    {StrId::STR_DETAIL_LINK_ERROR_TITLE, StrId::STR_DETAIL_LINK_ERROR_STATE, StrId::STR_DETAIL_LINK_ERROR_BODY},
    {StrId::STR_DETAIL_LOCAL_TITLE, StrId::STR_DETAIL_READY_STATE, StrId::STR_DETAIL_READY_BODY},
    {StrId::STR_DETAIL_MISSING_TITLE, StrId::STR_DETAIL_UNKNOWN, StrId::STR_DETAIL_MISSING_BODY},
    {StrId::STR_DETAIL_OPEN_ERROR_TITLE, StrId::STR_DETAIL_UNKNOWN, StrId::STR_DETAIL_OPEN_ERROR_BODY},
    {StrId::STR_DETAIL_STATUS_TITLE, StrId::STR_DETAIL_STATUS_STATE, StrId::STR_DETAIL_STATUS_BODY},
    {StrId::STR_DETAIL_STATUS_ERROR_TITLE, StrId::STR_DETAIL_UNKNOWN, StrId::STR_DETAIL_STATUS_ERROR_BODY},
    {StrId::STR_DETAIL_UNDO_STALE_TITLE, StrId::STR_DETAIL_UNDO_STALE_STATE, StrId::STR_DETAIL_UNDO_STALE_BODY},
    {StrId::STR_DETAIL_REMOVE_TITLE, StrId::STR_DETAIL_UNKNOWN, StrId::STR_DETAIL_REMOVE_BODY},
    {StrId::STR_DETAIL_REMOVE_BLOCKED_TITLE, StrId::STR_DETAIL_REMOVE_BLOCKED_STATE,
     StrId::STR_DETAIL_REMOVE_BLOCKED_BODY},
    {StrId::STR_DETAIL_REMOVE_ERROR_TITLE, StrId::STR_DETAIL_UNKNOWN, StrId::STR_DETAIL_REMOVE_ERROR_BODY},
    {StrId::STR_DETAIL_LOCAL_TITLE, StrId::STR_DETAIL_UNKNOWN, StrId::STR_DETAIL_REMOVED_BODY},
};
const char* controlLabel(DetailControl control) {
  switch (control) {
    case DetailControl::LocalOpen:
      return tr(STR_DETAIL_ACTION_LOCAL_OPEN);
    case DetailControl::Download:
      return tr(STR_DETAIL_ACTION_DOWNLOAD);
    case DetailControl::More:
      return tr(STR_DETAIL_ACTION_MORE);
    case DetailControl::Series:
      return tr(STR_DETAIL_ACTION_SERIES);
    case DetailControl::Previous:
      return tr(STR_DETAIL_ACTION_PREVIOUS);
    case DetailControl::Back:
      return tr(STR_DETAIL_ACTION_BACK);
    case DetailControl::Connect:
      return tr(STR_DETAIL_ACTION_CONNECT);
    case DetailControl::Cancel:
      return tr(STR_DETAIL_ACTION_CANCEL);
    case DetailControl::CancelDownload:
      return tr(STR_DETAIL_ACTION_CANCEL_DOWNLOAD);
    case DetailControl::Retry:
      return tr(STR_DETAIL_ACTION_RETRY);
    case DetailControl::MarkRead:
      return tr(STR_DETAIL_ACTION_MARK_READ);
    case DetailControl::MarkUnread:
      return tr(STR_DETAIL_ACTION_MARK_UNREAD);
    case DetailControl::Undo:
      return tr(STR_DETAIL_ACTION_UNDO);
    case DetailControl::Done:
      return tr(STR_DETAIL_ACTION_DONE);
    case DetailControl::Keep:
      return tr(STR_DETAIL_ACTION_KEEP);
    case DetailControl::Remove:
      return tr(STR_DETAIL_ACTION_REMOVE);
    default:
      return "";
  }
}
#ifdef SIMULATOR
class BookDetailActivity;
BookDetailActivity* scenarioActivity = nullptr;
BookDetailSurface* scenarioController = nullptr;
uint32_t paints = 0;
struct DetailInk {
  Rect box{0, 0, 0, 0};
  std::array<char, 192> label{};
  bool contained = true;
};
std::array<DetailInk, 320> detailInk{};
unsigned detailInkCount = 0;
void recordDetailInk(Rect box, const char* label, bool contained) {
  if (!label[0]) return;
  if (detailInkCount >= detailInk.size()) std::_Exit(94);
  auto& ink = detailInk[detailInkCount++];
  ink.box = box;
  ink.contained = contained;
  std::snprintf(ink.label.data(), ink.label.size(), "%s", label);
}
#endif
class BookDetailActivity final : public Activity {
  Library& library_;
  BookKey key_{};
  std::unique_ptr<BookDetailSurface> surface_;
  std::array<Rect, 5> actions_{{Rect{}, Rect{}, Rect{}, Rect{}, Rect{}}};
  DetailScene paintedScene_ = DetailScene::Offline;
  bool painted_ = false;
  NativeOpenResult nativeOpen_{};
  GfxRenderer::Orientation callerOrientation_ = GfxRenderer::Portrait;
  static void opened(void* context, ReaderOpenResult result) {
    auto& self = *static_cast<BookDetailActivity*>(context);
    self.nativeOpen_.state = result == ReaderOpenResult::Opened    ? NativeOpenState::Opened
                             : result == ReaderOpenResult::Missing ? NativeOpenState::Missing
                                                                   : NativeOpenState::Failed;
    if (result != ReaderOpenResult::Opened) self.renderer.setOrientation(self.callerOrientation_);
    publishIndexedOpenResult(self.nativeOpen_);
  }
  // Rating and a bounded description form one wrapped paragraph. Keep this
  // reusable scratch in the activity allocation, rather than on the render stack.
  std::array<char, 640> metadataBody_{};
  std::array<char, 160> seriesBody_{};
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
  // Fixed cached F25 cover is per foreground owner, never an extra framebuffer.
  CoverBitmap cover_{};
  CoverReference reference_{};
#endif
  P::Frame frame() const {
    return P::screenFrame(renderer, CROSSINK_APP_CAP_TOUCH, CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS);
  }
  const char* label(uint8_t i) const {
    const auto b = surface_->detailButton(i);
    if (b.action == DetailControl::Remove && surface_->scene() != DetailScene::Remove)
      return tr(STR_DETAIL_ACTION_REMOVE_DOWNLOAD);
    return b.action == DetailControl::ChooseFile ? surface_->value().files[b.choice].label.data()
                                                 : controlLabel(b.action);
  }
  void status(char (&text)[128]) const {
    const auto& v = surface_->value();
    const auto scene = surface_->scene();
    if (scene == DetailScene::Status && v.status == QueryShow::Unread) {
      std::snprintf(text, sizeof(text), "%s", tr(STR_DETAIL_UNREAD));
      return;  // The shared body already states that server delivery is pending.
    }
    if ((scene == DetailScene::Limited && v.status == QueryShow::Unknown) || scene == DetailScene::Consent ||
        scene == DetailScene::ConnectError || scene == DetailScene::Files || scene == DetailScene::Canceling ||
        scene == DetailScene::AuthError || scene == DetailScene::LinkError || scene == DetailScene::Status ||
        scene == DetailScene::UndoStale || scene == DetailScene::RemoveBlocked) {
      std::snprintf(text, sizeof(text), "%s", I18N.get(CopyTable[unsigned(scene)].status));
      return;
    }
    if (scene == DetailScene::Metadata) {
      if (v.savedAgeKnown && v.savedAgeDays == 1)
        std::snprintf(text, sizeof(text), tr(STR_DETAIL_METADATA_STATE_FORMAT), unsigned(v.page + 1),
                      unsigned(v.pages));
      else if (v.savedAgeKnown)
        std::snprintf(text, sizeof(text), tr(STR_DETAIL_METADATA_AGE_FORMAT), unsigned(v.savedAgeDays),
                      unsigned(v.page + 1), unsigned(v.pages));
      else
        std::snprintf(text, sizeof(text), "%s", tr(STR_DETAIL_METADATA_UNKNOWN));
      return;
    }
    if (scene == DetailScene::Download || scene == DetailScene::DownloadError) {
      const auto received = v.received / 100000;
      if (scene == DetailScene::Download) {
        const auto total = v.total / 100000;
        std::snprintf(text, sizeof(text), tr(STR_DETAIL_TRANSFER_FORMAT), unsigned(received / 10),
                      unsigned(received % 10), unsigned(total / 10), unsigned(total % 10));
      } else
        std::snprintf(text, sizeof(text), tr(STR_DETAIL_LOST_FORMAT), unsigned(received / 10), unsigned(received % 10));
      return;
    }
    if (scene == DetailScene::DownloadUnknown) {
      char received[64];
      std::snprintf(received, sizeof(received), tr(STR_DETAIL_PROGRESS_FORMAT),
                    static_cast<unsigned long long>(v.received / 1024));
      std::snprintf(text, sizeof(text), tr(STR_DETAIL_STATE_FORMAT), tr(STR_DETAIL_SERVER_ONLY), received);
      return;
    }
    char reading[64]{};
    if (v.status == QueryShow::Reading && v.progressKnown)
      std::snprintf(reading, sizeof(reading), tr(STR_DETAIL_READING_FORMAT), v.percent);
    else if (v.status == QueryShow::Unread || v.status == QueryShow::Finished)
      std::snprintf(reading, sizeof(reading), "%s",
                    I18N.get(v.status == QueryShow::Unread ? StrId::STR_DETAIL_UNREAD : StrId::STR_DETAIL_FINISHED));
    // An unknown reading state is left out of the line, not spelled out.
    if (scene == DetailScene::StatusError) {
      std::snprintf(text, sizeof(text), "%s", reading);
      return;
    }
    char state[96];
    const char* place = I18N.get(v.canOpen ? StrId::STR_DETAIL_ON_DEVICE : StrId::STR_DETAIL_SERVER_ONLY);
    if (reading[0])
      std::snprintf(state, sizeof(state), tr(STR_DETAIL_STATE_FORMAT), place, reading);
    else
      std::snprintf(state, sizeof(state), "%s", place);
    if (scene == DetailScene::Offline || scene == DetailScene::OfflineRemote)
      std::snprintf(text, sizeof(text), tr(STR_DETAIL_OFFLINE_FORMAT), state);
    else
      std::snprintf(text, sizeof(text), "%s", state);
  }

 public:
  BookDetailActivity(GfxRenderer& r, MappedInputManager& input, Library& library, BookKey key)
      : Activity("BookDetail", r, input), library_(library), key_(key) {}
  void onEnter() override {
    Activity::onEnter();
    // Two bounded pages (published/candidate) exceed the small task stack and
    // belong to this activity, so allocate once and release on exit.
    surface_ = makeUniqueNoThrow<BookDetailSurface>(library_);
    if (!surface_ || !surface_->enterDetail(key_)) {
      LOG_ERR("BSD", "Book detail unavailable or allocation failed (%u bytes)", unsigned(sizeof(BookDetailSurface)));
      finish();
      return;
    }
    LOG_INF("BSD", "Detail foreground workspace: %u bytes",
            unsigned(sizeof(BookDetailActivity) + sizeof(BookDetailSurface)));
#ifdef SIMULATOR
    scenarioController = surface_.get();
    scenarioActivity = this;
#endif
    requestUpdate();
  }
  void onExit() override {
#ifdef SIMULATOR
    if (scenarioController == surface_.get()) scenarioController = nullptr;
    if (scenarioActivity == this) scenarioActivity = nullptr;
#endif
    if (surface_) surface_->leaveDetail();
    surface_.reset();
    Activity::onExit();
  }
#ifdef SIMULATOR
  void scenarioChooseDetail(uint8_t index) {
    if (!surface_ || index >= surface_->count()) return;
#if CROSSINK_APP_CAP_TOUCH
    if (mappedInput.hasTouch()) {
      const auto box = actions_[index];
      const int x = box.x + box.width / 2, y = box.y + box.height / 2;
      mappedInput.simulatorInjectTouchDown(x, y);
      mappedInput.simulatorInjectTouchRelease(x, y);
      return;
    }
#endif
    surface_->selectDetail(index);
    mappedInput.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  }
#endif
  void loop() override {
    if (!surface_) return;
    if (!networkAdmission().busy()) {
      RenderLock lock(RenderLock::Mode::Try);
      if (lock.ownsLock()) workLocalLibrary();
    }
    {
      RenderLock lock;
      bool update = false;
      update = surface_->pollDetail();
      if (!surface_->live()) {
        finish();
        return;
      }
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
      if (painted_) {
        painted_ = false;
        library_.requestCover(key_);
      }
      const auto ref = library_.coverReference(key_);
      if (ref.id && !(ref == reference_)) {
        const bool valid = library_.readCover(ref, cover_) && cover_.width && cover_.height &&
                           cover_.width <= CoverWidth && cover_.height <= CoverHeight && cover_.bitsPerPixel == 1 &&
                           ((cover_.width + 7u) / 8u) * cover_.height <= cover_.pixels.size();
        if (!valid) {
          LOG_ERR("BSD", "Cached detail cover unavailable; using placeholder");
          cover_.width = cover_.height = 0;
        }
        reference_ = ref;
        update = true;
      }
#endif
      if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
        surface_->backDetail();
        update = true;
      } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Left))) {
        update = surface_->pageDetail(-1) || update;
      } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Right))) {
        update = surface_->pageDetail(1) || update;
      } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
        surface_->stepDetail(-1);
        update = true;
      } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) {
        surface_->stepDetail(1);
        update = true;
      } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
        surface_->activateDetail();
        update = true;
      }
#if CROSSINK_APP_CAP_TOUCH
      const auto swipe = mappedInput.wasSwipe();
      if (swipe == MappedInputManager::SwipeDir::Left) update = surface_->pageDetail(1) || update;
      if (swipe == MappedInputManager::SwipeDir::Right) update = surface_->pageDetail(-1) || update;
      int x = 0, y = 0;
      if (mappedInput.hasTouch() && mappedInput.wasScreenTapped(x, y)) {
        const auto back = frame().back();
        const auto hitDetail = [x, y](Rect box) {
          return x >= box.x && y >= box.y && x < box.x + box.width && y < box.y + box.height;
        };
        if (hitDetail(Rect{back.x - 3, back.y - 3, back.width + 6, back.height + 6}))
          surface_->backDetail();
        else if (surface_->scene() == paintedScene_)
          for (uint8_t i = 0; i < surface_->count(); ++i)
            if (hitDetail(actions_[i])) {
              surface_->selectDetail(i);
              surface_->activateDetail();
              break;
            }
        update = true;
      }
#endif
      if (!surface_->live()) {
        finish();
        return;
      }
      if (update) requestUpdate();
    }
    std::array<char, 64> seriesKey{};
    if (takeDetailSeriesRequest(seriesKey)) {
      showSeries(renderer, mappedInput, library_, seriesKey.data(), key_, true);
      return;
    }
    // The retained native Open port fills this cold-path string only when a
    // one-shot file resolution is ready; empty polls allocate nothing.
    std::string path;
    if (takeIndexedOpenRequest(path)) {
      nativeOpen_ = library_.nativeOpenResult();
      callerOrientation_ = renderer.getOrientation();
      surface_->suspendDetailLookup();
      // Keep Details alive until the owned native route reports parse success
      // or returns a typed failure. Successful reader entry retains its normal
      // full-stack navigation; failed opens pop back to this exact caller.
      auto reader = makeUniqueNoThrow<ReaderActivity>(renderer, mappedInput, std::move(path), false, false, false,
                                                      false, ReaderOpenObserver{this, opened});
      if (!reader) {
        LOG_ERR("BSD", "Cannot allocate native reader route");
        opened(this, ReaderOpenResult::Failed);
        requestUpdate();
      } else
        startActivityForResult(std::move(reader), [this](const ActivityResult&) { requestUpdate(); });
    }
  }
  void render(RenderLock&&) override {
    if (!surface_ || !surface_->live() || !surface_->count() || !networkDisplayReady()) return;
#ifdef SIMULATOR
    ++paints;
    detailInkCount = 0;
    P::setGeometrySink(recordDetailInk);
#endif
    renderer.clearScreen();
    const auto f = frame();
    const auto c = f.content();
    const auto& v = surface_->value();
    const auto scene = surface_->scene();
    const auto& copy = CopyTable[unsigned(scene)];
    P::header(renderer, f, tr(STR_DETAIL_LOCAL_TITLE));
    // The page title leads; the book follows at reading size. Fields the
    // server has not supplied are left out rather than listed as missing.
    int y = P::paragraph(renderer, f, Rect{c.x, c.y, c.width, f.unit(99)}, I18N.get(copy.title), P::Type::Title) +
            f.unit(16);
    int bookX = c.x, bookHeight = f.unit(84);
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
    const Rect cover{c.x, y, f.unit(100), f.unit(140)};
    if (cover_.width && cover_.height && cover_.bitsPerPixel == 1)
      for (int dy = 0; dy < cover.height; ++dy)
        for (int dx = 0; dx < cover.width; ++dx) {
          const unsigned sx = dx * cover_.width / cover.width, sy = dy * cover_.height / cover.height;
          const unsigned offset = sy * ((cover_.width + 7) / 8) + sx / 8;
          if (!(cover_.pixels[offset] & (0x80 >> (sx % 8)))) renderer.drawPixel(cover.x + dx, cover.y + dy, true);
        }
    else {
      renderer.drawRect(cover.x, cover.y, cover.width, cover.height, 2, true);
      P::detailText(renderer, f, Rect{cover.x + 6, cover.y + 8, cover.width - 12, cover.height - 16},
                    v.book.title.data(), 15, true);
    }
    bookX += f.unit(116);
    bookHeight = f.unit(140);
#endif
    const int lines = 1 + (v.author[0] ? 1 : 0) + (v.series[0] ? 1 : 0);
    int textY = y + std::max(0, (bookHeight - f.unit(34) - (lines - 1) * f.unit(28)) / 2);
    P::detailText(renderer, f, Rect{bookX, textY, c.x + c.width - bookX, f.unit(30)}, v.book.title.data(), 24, false);
    textY += f.unit(36);
    if (v.author[0]) {
      P::text(renderer, f, Rect{bookX, textY, c.x + c.width - bookX, f.unit(26)}, v.author.data(), P::Type::Body);
      textY += f.unit(28);
    }
    if (v.series[0]) {
      const char* series = v.series.data();
      if (v.sequence[0]) {
        std::snprintf(seriesBody_.data(), seriesBody_.size(), tr(STR_DETAIL_SERIES_SEQUENCE_FORMAT), v.series.data(),
                      v.sequence.data());
        series = seriesBody_.data();
      }
      P::text(renderer, f, Rect{bookX, textY, c.x + c.width - bookX, f.unit(26)}, series, P::Type::Body);
    }
    y += bookHeight + f.unit(20);
    char state[128];
    status(state);
    if (state[0]) y = P::paragraph(renderer, f, Rect{c.x, y, c.width, f.unit(78)}, state, P::Type::Label) + f.unit(14);
    const char* body = I18N.get(copy.body);
    if (scene == DetailScene::Local || scene == DetailScene::Remote || scene == DetailScene::Offline ||
        scene == DetailScene::OfflineRemote || scene == DetailScene::Metadata)
      body = v.descriptionKnown ? v.description.data() : nullptr;
    if (scene == DetailScene::Metadata && v.ratingKnown) {
      std::snprintf(metadataBody_.data(), metadataBody_.size(), tr(STR_DETAIL_RATING_BODY_FORMAT), unsigned(v.rating),
                    v.descriptionKnown ? v.description.data() : "");
      body = metadataBody_.data();
    }
    char progress[128];
    if (scene == DetailScene::Download) {
      const unsigned percent = v.total ? std::min<uint64_t>(100, v.received * 100 / v.total) : 0;
      std::snprintf(progress, sizeof(progress), tr(STR_DETAIL_KNOWN_PROGRESS_FORMAT), percent);
      body = progress;
    }
    if (body && *body) y = P::paragraph(renderer, f, Rect{c.x, y, c.width, f.unit(156)}, body) + f.unit(8);
    y += f.unit(14);
    const int height = f.unit(f.textDevice ? 44 : 50), gap = f.unit(12);
    // The common touch helper has four slots. F36b menus have five actions;
    // reuse its single-control painting without truncating the fifth action.
    for (uint8_t i = 0; i < surface_->count(); ++i) {
      actions_[i] = Rect{c.x, y + i * (height + gap), c.width, height};
      TouchActionButtons::Layout action;
      action.count = 1;
      action.container = action.buttons[0] = actions_[i];
      const char* labels[] = {label(i)};
      const auto control = surface_->detailButton(i).action;
      // Per-word measured calibration: these bold labels otherwise fall below
      // the approved ink-density floor. Reuse the kit's existing 1px reinforcement.
      const bool reinforce = control == DetailControl::Retry || control == DetailControl::ChooseFile ||
                             control == DetailControl::CancelDownload || control == DetailControl::Keep;
      P::actionPills(renderer, f, action, labels, i == surface_->focus() ? 0 : -1, i == surface_->focus() ? 0 : -1,
                     P::ActionAlignment::DeviceDefault, 0, false, reinforce, f.unit(23));
    }
    paintedScene_ = scene;
    P::footer(renderer, f, "", f.touch ? tr(STR_DETAIL_TAP) : tr(STR_DETAIL_BUTTON_HINT));
#ifdef SIMULATOR
    P::setGeometrySink(nullptr);
#endif
    renderer.displayBuffer();
    painted_ = true;
  }
};
}  // namespace
std::unique_ptr<Activity> createBookDetailScreen(GfxRenderer& r, MappedInputManager& input, Library& library,
                                                 BookKey key) {
  auto screen = makeUniqueNoThrow<BookDetailActivity>(r, input, library, key);
  if (!screen) LOG_ERR("BSD", "Cannot allocate book detail activity (%u bytes)", unsigned(sizeof(BookDetailActivity)));
  return screen;
}
#ifdef SIMULATOR
BookDetailSurface* detailScenarioController() { return scenarioController; }
uint32_t detailScenarioPaints() { return paints; }
void detailScenarioChoose(uint8_t index) {
  if (scenarioActivity) scenarioActivity->scenarioChooseDetail(index);
}
#endif
#ifdef SIMULATOR
void detailScenarioGeometry(const char* path) {
  FILE* file = std::fopen(path, "wb");
  if (!file) std::_Exit(95);
  std::fputs("[", file);
  for (unsigned i = 0; i < detailInkCount; ++i) {
    const auto& ink = detailInk[i];
    std::fprintf(file, "%s{\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d,\"contained\":%s,\"text\":\"", i ? "," : "",
                 ink.box.x, ink.box.y, ink.box.width, ink.box.height, ink.contained ? "true" : "false");
    for (const unsigned char* c = reinterpret_cast<const unsigned char*>(ink.label.data()); *c; ++c) {
      if (*c == '"' || *c == '\\') std::fputc('\\', file);
      if (*c >= 32) std::fputc(*c, file);
    }
    std::fputs("\"}", file);
  }
  std::fputs("]\n", file);
  if (std::fclose(file)) std::_Exit(96);
}
#endif
}  // namespace booksync
