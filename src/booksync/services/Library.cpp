// SPDX-License-Identifier: GPL-3.0-or-later
#include <AppCapabilities.h>
#include <BitmapHelpers.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstring>

#include "AccountSignIn.h"
#include "BatteryWorker.h"
#include "BookFileAccess.h"
#include "BookRemoval.h"
#include "BookStatus.h"
#include "Clock.h"
#include "Connections.h"
#include "CoverRaster.h"
#include "DeviceBridge.h"
#include "DustWorker.h"
#include "LayoutGeometry.h"
#include "LocalLibrary.h"
#include "NativeHistory.h"
#include "NativeYearAgo.h"
#include "OfflineLibrary.h"
#include "PersonalWorker.h"
#include "ProgressView.h"
#include "Queries.h"
#include "QueryDirectory.h"
#include "Recovery.h"
#include "RemindersFacade.h"
#include "SavedChanges.h"
#include "SavedLookupPoolSource.h"
#include "SdIndexSource.h"
#include "UpdateBinding.h"
#include "WordWorker.h"
#include "booksync/storage/BrowseIndex.h"
#include "booksync/storage/LayoutStore.h"
#include "widgets/AchievementsWorker.h"
#include "widgets/Buddy.h"
#include "widgets/Clock.h"
#include "widgets/Glyph.h"
#include "widgets/Light.h"
#include "widgets/Moon.h"
#include "widgets/NextStop.h"
#include "widgets/QuickControls.h"
#include "widgets/StatsWorker.h"
#include "widgets/Sync.h"
namespace booksync {
namespace {
SavedChanges* savedChangeService = nullptr;
struct LocalQueryState {
  StoredQuerySource source;
  Queries worker;
  explicit LocalQueryState(storage::Index& index) : source(index), worker(source.source()) {}
  explicit LocalQueryState(storage::ProjectionStore& store) : source(store), worker(source.source()) {}
};
static_assert(sizeof(LocalQueryState) <= 48 * 1024);
// The Library hub's two saved-catalog shelves (Discover, Recently added): at
// most four rows each. Only those rows are kept; readWindow() expands them into
// the caller's LibraryWindow. The Recently added request is built in the scan
// worker's own storage and its result is a compact page, so the dashboard never
// holds a full 24-row window, a full result page or a second request (which
// made this one ~24 KiB block, beside the scan workspace, on the no-PSRAM X3).
struct CatalogShelves {
  static constexpr uint16_t ShelfRows = 4;
  std::array<BookRow, 2 * ShelfRows> rows{};
  std::array<FileAvailability, 2 * ShelfRows> fileAvailability{};
  std::array<WindowSpan, 2> windows{};
  CompactQueryResult recent{};
  Provenance provenance{};
  uint64_t publication = 0;
  uint32_t total = 0, bytes = 0;
  uint16_t count = 0;
  Availability availability = Availability::NotSaved;
  bool stale = false;
  uint8_t stage = 0;
  void copyTo(LibraryWindow& out) const {
    out = {};
    if (stage != 2) return;
    out.publication = publication;
    out.provenance = provenance;
    out.total = total;
    out.bytes = bytes;
    out.count = count;
    out.availability = availability;
    out.stale = stale;
    out.windowCount = uint8_t(windows.size());
    for (uint16_t i = 0; i < count; ++i) {
      out.rows[i] = rows[i];
      out.fileAvailability[i] = fileAvailability[i];
    }
    for (uint8_t i = 0; i < windows.size(); ++i) out.windows[i] = windows[i];
  }
};
// Numeric settle evidence for the emulator gate (tools/emu012 library-after-sync).
void logShelvesSettled([[maybe_unused]] const CatalogShelves& shelves) {
  LOG_INF("BSC", "Library shelves discover=%u/%u recent=%u/%u", unsigned(shelves.windows[0].count),
          unsigned(shelves.windows[0].availability), unsigned(shelves.windows[1].count),
          unsigned(shelves.windows[1].availability));
}
static_assert(2 * CatalogShelves::ShelfRows <= LibraryRows);
static_assert(sizeof(CatalogShelves) <= 8 * 1024);
// Native cached BMPs only. No network, image generation or paint-time file work.
struct CachedCovers {
  struct Entry {
    BookKey key{};
    CoverBitmap bitmap{};
    uint64_t id = 0;
    uint32_t retryAt = 0;
    bool used = false, pending = false;
  };
  std::array<Entry, 8> entries{};
  std::array<uint8_t, 2048> row{};
  std::array<uint8_t, 256> palette{};
  std::array<uint32_t, CoverWidth> sums{};
  std::array<char, 640> path{};
  uint32_t offset = 0, stride = 0, width = 0, height = 0, tick = 0;
  uint16_t line = 0, sampleLine = 0;
  uint8_t bpp = 0, active = 0, victim = 0;
  bool decoding = false, topDown = false, legacyTone = false;
};
static_assert(sizeof(CachedCovers) <= 56 * 1024);
uint64_t nextCachedCover = 0;
NativeCoverRoot nativeCoverRoot = nullptr;
uint64_t nextNativeOpen = 0;
uint32_t coverNumber(const uint8_t* p, unsigned bytes) {
  uint32_t value = 0;
  for (unsigned i = 0; i < bytes; ++i) value |= uint32_t(p[i]) << (i * 8);
  return value;
}
struct LocalWordState {
  SavedLookupPoolSource source;
  WordWorker worker;
};
static_assert(sizeof(LocalWordState) <= 4096);
// Allocated once on first explicit file-choice request; the saved catalog row
// exceeds the worker stack and is reused for every selection until Home exits.
struct AcquisitionWorkspace {
  CatalogRow row{};
  DownloadChoices choices{};
  AcquisitionRequest request{};
  bool pending = false;
};
static_assert(sizeof(AcquisitionWorkspace) <= 12 * 1024);
struct LocalStatusState {
  BookStatus engine;
  BookStatusRequest request{};
  BookStatusResult published{};
  bool pending = false;
  explicit LocalStatusState(BookStatusSource& source) : engine(source) {}
};
static_assert(sizeof(LocalStatusState) <= 21 * 1024);
struct LocalRemovalState {
  BookRemoval engine;
  BookRemovalRequest request{};
  BookRemovalResult published{};
  bool pending = false, retiring = false;
};
// Foreground workspace allocated once while detail is open. Worker scratch is
// reused; the multi-KiB catalog record cannot live on the 4 KiB task stack.
struct DetailWorkspace {
  BookStatusAction statusAction = BookStatusAction::Set;
  ReadingStatus desired = ReadingStatus::Unknown;
  BookDetail published{};
  DetailRequest pending{};
  CatalogRow catalog{};
  bool requested = false;
};
static_assert(sizeof(DetailWorkspace) <= 16 * 1024);
struct LocalState {
  std::unique_ptr<QueryDirectory> directory;
#if FREEINK_FB_PSRAM && !defined(SIMULATOR)
  HeapObject<ProgressView> progress;
#else
  std::unique_ptr<ProgressView> progress;
#endif
  std::unique_ptr<LocalRemovalState> removal;
  std::unique_ptr<LocalStatusState> status;
  std::unique_ptr<AcquisitionWorkspace> acquisition;

  std::unique_ptr<DetailWorkspace> detail;
  NativeOpenResult openResult{};

  storage::Index index{{"/.booksync/device.index", "/.booksync/device.index.tmp", "/.booksync/device.index.bak"},
                       "/.booksync/device.a",
                       "/.booksync/device.b"};
  storage::LayoutStore layout{
      {"/.booksync/home-layout.json", "/.booksync/home-layout.json.tmp", "/.booksync/home-layout.json.bak"},
      Layout::deviceClass(),
      nullptr,
      nullptr,
      true};
  std::unique_ptr<LayoutEditor> editor;
  LayoutEdit edit{};
  LayoutEditResult editResult{};
  bool layoutPending = true;
  HomePage page{};
  uint8_t wantedPage = 0;
  ReadModel model{index};
  DeviceIndex worker{index, model};
  // Directory handles/path buffers are cold scan state, not a warm Home cache.
#if defined(ARDUINO_ARCH_ESP32) && FREEINK_FB_PSRAM && !defined(SIMULATOR)
  HeapObject<SdIndexSource> source;
#else
  std::unique_ptr<SdIndexSource> source;
#endif
  NativeHistory history;
  WindowBatchRequest pending{};
#if BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_MOON || BOOKSYNC_WIDGET_GLYPH
  TimeWidgetBatch time{};
#endif
  SyncWidget sync{};
  DeviceWidgetBatch deviceCards{};
  uint64_t deviceRevision = 0;
  DeviceOutcome deviceOutcome = DeviceOutcome::None;
  AccountView deviceAccount{};
#if BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_MOON || BOOKSYNC_WIDGET_GLYPH
  int64_t timeMinute = -1;
  ClockEvidence timeEvidence = ClockEvidence::Unknown;
  int32_t timeOffset = 0;
  bool twelveHour = false;
#endif
  // Warm path scratch has its own small allocation so Home does not need
  // one contiguous 16-KiB extent after the framebuffer returns.
#if defined(ARDUINO_ARCH_ESP32) && FREEINK_FB_PSRAM && !defined(SIMULATOR)
  HeapObject<storage::IndexRecord> openRecord;
#else
  std::unique_ptr<storage::IndexRecord> openRecord;
#endif
  BookKey openKey{};
  std::unique_ptr<BookListProjection> bookListScratch;  // <=1 KiB, allocated once for an X4 preview only.
  std::unique_ptr<LocalQueryState> query;
  std::unique_ptr<CatalogShelves> shelves;
  HeapObject<CachedCovers> covers;
  std::unique_ptr<SavedListsPage> listPage;  // <=1.5 KiB, only while the Lists destination is used.
  CatalogSourceRequest pendingCatalogSources{};
  CatalogSources catalogSources{};
  bool catalogSourcesPending = false;

  std::unique_ptr<storage::ProjectionStore> remote;
  uint32_t linkedOrdinal = 0, linkedCount = 0;
  bool linkedReady = false, linkedFailed = false;
  std::unique_ptr<StatsWorker> stats;
  std::unique_ptr<BatteryWorker> battery;
  BatteryWidgetValue batteryValue{};
  uint64_t batteryDeviceRevision = UINT64_MAX;
  int64_t batteryMinute = -2;
  bool batteryPending = false;
  std::unique_ptr<LocalWordState> word;
  uint64_t wordLookup = 0;
  BuddyWidget buddy{};
  ServerAdapter* savedStatsSource = nullptr;  // Borrowed Home-lifetime provider; Bootstrap owns it.
  std::unique_ptr<AchievementsWorker> achievements;
  std::unique_ptr<PersonalWorker> personal;
  std::unique_ptr<DustWorker> dust;
  bool dustPending = false;
  bool personalPending = false;
  NextStopWidget route;
  uint64_t routeRevision = UINT64_MAX;
  bool routeWanted = false;
  PersonalHomeSources homePersonal{};
  bool queryChanged = false;
  uint64_t queryRequestId = 0;
  bool requested = false, rescan = false, resolveOpen = false, openReady = false;
};
static_assert(sizeof(LocalState) <= 30 * 1024);
#if BOOKSYNC_WIDGET_C3
// The 32-bit C3 owner must fit an existing 12-KiB allocator class after the
// framebuffer returns, rather than splitting the remaining large free extent.
static_assert(sizeof(void*) != 4 || sizeof(LocalState) <= 12 * 1024 - 16);
#endif
bool startLocalScan(LocalState& state, Provenance provenance) {
  if (state.worker.busy()) return true;
  // ~1.5 KiB of directory handles/path scratch exceed the task-frame budget.
  // Allocate once per requested scan, reuse across ticks, release at completion.
  if (!state.source) {
#if defined(ARDUINO_ARCH_ESP32) && FREEINK_FB_PSRAM && !defined(SIMULATOR)
    state.source.init(MemoryPool::Psram);
#else
    state.source = makeUniqueNoThrow<SdIndexSource>();
#endif
  }
  if (!state.source) {
    LOG_ERR("BSI", "Cannot allocate directory scan workspace (%u bytes)", unsigned(sizeof(SdIndexSource)));
    return false;
  }
  if (state.source->start() && state.worker.start(state.source->source(), provenance)) return true;
  state.source->close();
  state.source.reset();
  return false;
}
// One fallible allocation per Home lifetime, <=30 KiB. These codec/window/history
// buffers and the <=4 KiB editor splice workspace exceed the task stack; releasing them before reader entry keeps C3
// buffers out of the reader lifetime. HAL owns its bounded directory-handle allocations.
std::unique_ptr<LocalState> local;
bool localParked = false;
ServerAdapter* parkedStatsSource = nullptr;
uint8_t parkedPage = 0;
SleepView currentSleep{};
Connections* connections = nullptr;
DeviceBridge* devices = nullptr;
Recovery* recoveryService = nullptr;
StorageStatus currentStorage{};
StorageStatus (*readStorage)() = nullptr;
bool deviceWanted = false;
DustCapture* (*dustSource)() = nullptr;
void (*dustChanged)() = nullptr;
RemindersFacade* reminders = nullptr;
void (*reminderConnectHook)() = nullptr;
void (*reminderActivityHook)(ReminderActivity) = nullptr;
ClockStatus currentClock{};
std::array<char, 128> batteryDirectory{};
HistoricDay personalHistoricDay{};
bool personalHistoricDayKnown = false;
bool wordLookupEnabled = false;
AccountView accountPresentation{};
LibrarySyncPorts syncPorts{};
bool resumeAfterHome = false;
SettingsControlAccess settingsControls{};
SettingsSecurityAccess settingsSecurity{};
CardControlAccess cardControls{};
FontAssetAccess fontAssets{};
ReaderToolAccess readerTools{};
bool (*settingsAuthorization)() = nullptr;
bool settingsMutationAllowed() { return !settingsAuthorization || settingsAuthorization(); }
UpdateBinding updatePorts{};
Acquisition* acquisition = nullptr;
std::array<char, 129> savedServer{}, savedAccount{};
DeliveryTicket savedCatalogOwner{}, syncProblemOwner{};
bool savedCatalogOnline = false, savedSyncSignInRequired = false;
SyncIssue savedSyncIssue = SyncIssue::NoIssue;
uint64_t savedLastCheckUtc = 0;
bool selectedRemote() {
  return local && local->remote && accountPresentation.selectedService &&
         local->remote->matches(accountPresentation.ticket);
}
void recoverRemote() {
  if (!local) return;
  const bool eligible = accountPresentation.selectedService && savedServer[0] && savedAccount[0] &&
                        accountPresentation.ticket.owner == savedCatalogOwner.owner &&
                        accountPresentation.ticket.epoch == savedCatalogOwner.epoch;
  if (!eligible && !local->remote) return;
  local->linkedOrdinal = local->linkedCount = 0;
  local->linkedReady = local->linkedFailed = false;
  local->status.reset();
  local->shelves.reset();
  local->covers.reset();
  local->query.reset();
  local->queryChanged = true;
  local->directory.reset();
  local->remote.reset();
  if (!accountPresentation.selectedService || !savedServer[0] || !savedAccount[0] ||
      accountPresentation.ticket.owner != savedCatalogOwner.owner ||
      accountPresentation.ticket.epoch != savedCatalogOwner.epoch)
    return;
  local->remote = makeUniqueNoThrow<storage::ProjectionStore>(
      savedCatalogOwner.owner, savedCatalogOwner.epoch, storage::ScopeView{savedServer.data(), savedAccount.data()});
  if (!local->remote || !local->remote->recover()) {
    local->remote.reset();
    LOG_ERR("BSC", "Saved scoped Library projection unavailable");
  }
#if (!defined(ARDUINO) || FREEINK_FB_PSRAM || defined(SIMULATOR)) && !BOOKSYNC_WIDGET_C3
  else {
    // Remote author/series browsing is excluded by the constrained X3 profile.
    // Its exposed On-card list uses the existing native device index directly.
    // Preparation is sliced in workLocalLibrary; never perform a full scan
    // while Home entry holds the render lock. The UI stays navigable.
    if (local->remote->index().compact() && local->remote->index().hasFingerprints() &&
        local->remote->index().count() <= QueryDirectory::MaximumBooks) {
      local->directory = makeUniqueNoThrow<QueryDirectory>(*local->remote);
      if (!local->directory) LOG_ERR("BSQI", "Directory owner allocation failed");
    }
  }
#endif
  local->model.notifyQueryPublication();
}
// One fixed <=368-byte cached form plus an 8-byte monotonic counter: avoids
// a heap allocation for the offline capability view and never holds credentials.
AccountSignIn* accountSignIn = nullptr;
uint32_t (*accountTime)() = nullptr;
AccountFormView formPresentation{};
uint64_t nextAccountForm = 0;
bool catalogRequested = false, catalogAccountRequested = false;
bool noticeDismissalPending = false;
// Presentation retirement spans Home instances, independently of SD checkpoint
// success. A failed write must not reopen a dismissed notice during this boot.
bool noticePresentationRetired = false;
bool noticePending = false, upgradeRecovery = false;
bool (*noticeCheckpoint)() = nullptr;
void updateBatteryPublication(LocalState& state, bool changed) {
  if constexpr (!BOOKSYNC_WIDGET_BATTERY) return;
  if (!(BOOKSYNC_WIDGET_BATTERY && state.pending.battery) || state.page.textOnly) return;
  const auto live = devices ? devices->snapshot() : DeviceSnapshot{};
  const int64_t minute = currentClock.hasDateTime() ? currentClock.utcSeconds / 60 : -1;
  if (!changed && live.revision == state.batteryDeviceRevision && minute == state.batteryMinute) return;
  state.batteryDeviceRevision = live.revision;
  state.batteryMinute = minute;
  if (!state.battery) {
    state.batteryValue.clear();
    state.batteryValue.state = StatsCardState::Unavailable;
  } else {
    state.battery->refreshClock(currentClock);
    BatteryProjection options;
    options.availability = state.battery->availability() == StatsCardState::NotSaved ? StatsCardState::Ready
                                                                                     : state.battery->availability();
    options.supported = live.battery.supported;
    options.percentageKnown = live.battery.percentKnown;
    options.percentage = static_cast<uint8_t>(live.battery.percent);
    if (live.battery.percentKnown && live.battery.percent > 100) options.availability = StatsCardState::Unavailable;
    options.charging = live.battery.externalPowerKnown ? live.battery.externalPower
                                                       : live.battery.chargingKnown && live.battery.charging;
    options.powerKnown = live.battery.externalPowerKnown;
    options.clockKnown = currentClock.hasDateTime();
    options.now = options.clockKnown ? static_cast<uint64_t>(currentClock.utcSeconds) : 0;
    const auto& evidence = state.battery->evidence();
    if (options.clockKnown && evidence.measuredTimeKnown && options.now >= evidence.measuredAt) {
      options.ageDays = static_cast<uint32_t>((options.now - evidence.measuredAt) / 86400);
      options.stale = options.ageDays > 0;
      options.ageKnown = options.stale;
    }
    projectBatteryWidget(evidence, options, state.batteryValue);
  }
  state.model.notifyQueryPublication();
}
void publishBuddy(LocalState& state) {
  if constexpr (!BOOKSYNC_WIDGET_BUDDY) return;
  state.buddy.clear();
  if (!(BOOKSYNC_WIDGET_BUDDY && state.pending.buddy) || state.page.textOnly) return;
  const auto clock = projectClock(currentClock.evidence, currentClock.utcSeconds, currentClock.local);
  if (!clock.hasDateTime()) return;
  if (!state.stats) {
    state.buddy.state = StatsCardState::Unavailable;
    return;
  }
  const auto* snapshotValue = state.stats->statsSnapshotValue();
  if (!snapshotValue) {
    state.buddy.state = state.stats->statsSnapshotState();
    return;
  }
  BuddyProjection options;
  options.dateKnown = true;
  options.localDay = (clock.utcSeconds + clock.utcOffsetSeconds) / 86400;
  projectBuddyWidget(*snapshotValue, options, state.buddy);
}
class OfflineLibrary final : public Library {
 public:
  uint64_t connectionsRevision() const override { return connections ? connections->revision() : 0; }
  uint64_t openConnections(bool privateConnection) override {
    return connections ? connections->open(privateConnection) : 0;
  }
  void readConnections(ConnectionView& out) const override {
    if (connections)
      connections->read(out);
    else
      out.clear();
  }
  CommandStatus connectionCommand(ConnectionCommand command, ConnectionEntry& entry) override {
    if (connections) return connections->submit(command, entry);
    entry.clear();
    return CommandStatus::Unavailable;
  }
  void retireConnections(uint64_t epoch) override {
    if (connections) connections->retire(epoch);
  }
  void connectionsPainted(uint64_t epoch, uint64_t revision) override {
    if (connections) connections->painted(epoch, revision);
  }
  SavedChangesView savedChanges() const override {
    return savedChangeService ? savedChangeService->savedChanges() : SavedChangesView{};
  }
  CommandStatus savedChangesAction(SavedChangesRequest request) override {
    return savedChangeService ? savedChangeService->request(request) : CommandStatus::Unavailable;
  }
  bool recoveryNoticePending() const override {
    return recoveryService && (recoveryService->firstRunPending() || recoveryService->newsPending());
  }
  RecoveryScene recoveryNotice() const override {
    return recoveryService && recoveryService->firstRunPending() ? RecoveryScene::FirstRun : RecoveryScene::News;
  }
  RecoveryView recoveryView() const override {
    return recoveryService ? recoveryService->recoveryView() : RecoveryView{};
  }
  RecoveryView openRecovery(RecoveryScene scene) override {
    return recoveryService ? recoveryService->open(scene) : RecoveryView{};
  }
  CommandStatus recoveryAction(RecoveryRequest request) override {
    return recoveryService && recoveryService->submit(request) ? CommandStatus::Accepted : CommandStatus::Unavailable;
  }
  void retireRecovery(uint32_t owner) override {
    if (recoveryService) recoveryService->retire(owner);
  }

  bool available = false;
  bool openRequested = false;
  BookRow lastBook{};
  std::string_view lastPath;  // Borrowed from the owning Home activity; retired on exit.
  SleepView sleepView() const override { return currentSleep; }
  void readDust(DustWidget& out) const override {
    if constexpr (!BOOKSYNC_WIDGET_DUST) {
      out.clear();
      return;
    }
    if (local && local->dust)
      local->dust->copyDustPublication(currentClock, out);
    else
      out.clear();
  }
  bool nextDust(uint64_t token) override {
    if constexpr (!BOOKSYNC_WIDGET_DUST) return false;
    return local && local->dust && local->dust->queueNext(token);
  }
  ClockStatus clockStatus() const override { return currentClock; }
  void readAchievements(AchievementWidget& out) const override {
    if (local && local->pending.achievements && local->achievements)
      out = local->achievements->value();
    else
      out.clear();
  }
  void readPersonalWidgets(PersonalWidgetBatch& out) const override {
    if (local && local->personal)
      out = local->personal->result();
    else
      out.clear();
  }
  Capabilities capabilities() const override {
    ReminderCapabilities support{reminders != nullptr};
    support.sleep = reminders && reminders->sleepAvailable();
    support.clockKnown = currentClock.known();
    return {true, true, false, support};
  }
  UpdateView updateView() const override {
    return updatePorts.view ? updatePorts.view(updatePorts.context) : UpdateView{};
  }
  bool updateCommand(UpdateRequest r) override {
    return updatePorts.command && updatePorts.command(updatePorts.context, r);
  }
  SyncStatus syncStatus() const override {
    return syncPorts.status ? syncPorts.status(syncPorts.context) : SyncStatus::Idle;
  }
  SyncWidget syncWidget() const override { return local ? local->sync : SyncWidget{}; }
  void readTimeWidgets(TimeWidgetBatch& out) const override {
#if BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_MOON || BOOKSYNC_WIDGET_GLYPH
    out = local ? local->time : TimeWidgetBatch{};
#else
    out = {};
#endif
  }
  AccountView accountView() const override { return accountPresentation; }
  CommandStatus selectService(ServiceSelection selection) override {
    if (!settingsMutationAllowed()) return CommandStatus::Unavailable;
    const auto& current = accountPresentation;
    if (selection.ticket.owner != current.ticket.owner || selection.ticket.epoch != current.ticket.epoch)
      return CommandStatus::Unavailable;
    if (selection.service && (!current.available || selection.service != current.service))
      return CommandStatus::Unsupported;
    if (syncPorts.select && !syncPorts.select(syncPorts.context, selection.service)) return CommandStatus::Unavailable;
    accountPresentation.selectedService = selection.service;
    recoverRemote();
    return CommandStatus::Accepted;
  }
  CommandStatus accountAction(AccountFormRequest request) override {
    if (accountSignIn) return accountSignIn->action(request, accountPresentation, accountTime ? accountTime() : 0);
    if (request.ticket.owner != accountPresentation.ticket.owner ||
        request.ticket.epoch != accountPresentation.ticket.epoch)
      return CommandStatus::Unavailable;
    if (request.action == AccountAction::Begin) {
      // The default adapter currently supports retained connectors only. This
      // local facade must never imply a live account/phone transport exists.
      if (accountPresentation.accountSupported || nextAccountForm == UINT64_MAX) return CommandStatus::Unavailable;
      formPresentation = {};
      formPresentation.account = accountPresentation;
      formPresentation.origin = request.ticket;
      formPresentation.form = ++nextAccountForm;
      formPresentation.revision = 1;
      formPresentation.scene = AccountScene::Limited;
      return CommandStatus::Accepted;
    }
    if (request.form == formPresentation.form && request.action == AccountAction::Cancel) {
      formPresentation = {};
      return CommandStatus::Accepted;
    }
    return CommandStatus::Unsupported;
  }
  CommandStatus submitAccount(AccountFormRequest request, AccountEntry& entry) override {
    if (accountSignIn)
      return accountSignIn->submit(request, entry, accountPresentation, accountTime ? accountTime() : 0);
    eraseSecret(&entry, sizeof(entry));
    return CommandStatus::Unsupported;
  }
  void readAccountForm(AccountFormView& out) const override {
    if (accountSignIn)
      accountSignIn->read(out);
    else
      out = formPresentation;
  }
  void remindersList(ReminderList& out) const override {
    if (reminders)
      reminders->list(out);
    else
      out.clear();
  }
  ReminderResult remindersMutate(const ReminderMutation& m) override {
    if (!settingsMutationAllowed()) return {ReminderStatus::ReadOnly};
    return reminders ? reminders->mutate(m) : ReminderResult{};
  }
  void remindersActivity(ReminderActivity activityValue) override {
    if (reminderActivityHook) reminderActivityHook(activityValue);
  }
  bool reminderSleepAvailable() const override { return reminders && reminders->sleepAvailable(); }
  bool remindersRetry() override { return reminders && reminders->retry(); }
  ReminderResult remindersResult() const override { return reminders ? reminders->result() : ReminderResult{}; }
  ReminderEvents remindersEvents() const override { return reminders ? reminders->events() : ReminderEvents{}; }
  bool remindersDue(ReminderDue& out) const override { return reminders && reminders->due(out); }
  ReminderResult remindersClaim(const ReminderDue& d, uint64_t owner) override {
    return reminders ? reminders->claim(d, owner) : ReminderResult{};
  }
  ReminderResult remindersRespond(uint64_t token, uint64_t owner, ReminderAction action) override {
    return reminders ? reminders->respond(token, owner, action) : ReminderResult{};
  }
  ReminderPresentation remindersPresentation(ReminderClaim claim) const override {
    return reminders ? reminders->presentation(claim) : ReminderPresentation{};
  }
  ReminderAuthorization remindersAuthorize(ReminderClaim claim) override {
    return reminders ? reminders->authorize(claim) : ReminderAuthorization{};
  }
  void remindersRetire(uint64_t owner) override {
    if (reminders) reminders->retire(owner);
  }
  CatalogPreparation catalogPreparation() const override {
    CatalogPreparation value;
    if (local && local->directory) {
      value.preparingCatalog = !local->directory->ready() && !local->directory->failed();
      value.preparedBooks = local->directory->done();
      value.preparationBooks = local->directory->total();
      value.failed = local->directory->failed();
    }
    return value;
  }
  Snapshot snapshot() const override {
    Snapshot value;
    value.canOpenLastBook = available;
    value.upgradeNoticePending = noticePending && !noticePresentationRetired;
    value.upgradeRecoveryRequired = upgradeRecovery;
    if (local) {
      value.catalog = local->model.availability();
      value.quickRefreshReady = selectedRemote() && local->remote->index().compact() &&
                                local->remote->hasFingerprints() && local->remote->totals().updatedThrough;
      value.generation = local->index.provenance().generation;
      value.accountEpoch = local->index.provenance().accountEpoch;
    }
    return value;
  }
  CommandStatus requestCover(BookKey key) override {
    if constexpr (CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS) return CommandStatus::Unavailable;
    if (!local || std::string_view(Layout::deviceClass()) == "x3") return CommandStatus::Unavailable;
    auto& index = selectedRemote() ? local->remote->index() : local->index;
    if (!index.ready() || key.provenance != index.provenance() || key.ordinal >= index.count())
      return CommandStatus::Unavailable;
    if (!local->covers) {
      // <=56 KiB (S3) cache/row scratch exceed the task stack. Foreground
      // lifetime only, in PSRAM; reuse eight entries and allocate once.
#ifdef SIMULATOR
      constexpr auto pool = MemoryPool::None;
#else
      constexpr auto pool = MemoryPool::Psram;
#endif
      if (!local->covers.init(pool)) {
        LOG_ERR("BSC", "Cannot allocate cached cover workspace");
        return CommandStatus::Unavailable;
      }
    }
    auto& cache = *local->covers.get();
    for (auto& entry : cache.entries)
      if (entry.used && entry.key == key) {
        if (!entry.id && (!cache.decoding || &entry != &cache.entries[cache.active])) entry.pending = true;
        return CommandStatus::Accepted;
      }
    if (cache.decoding && cache.victim == cache.active) cache.victim = (cache.victim + 1) % cache.entries.size();
    auto& entry = cache.entries[cache.victim];
    entry.key = key;
    entry.id = 0;
    entry.used = entry.pending = true;
    entry.bitmap.width = entry.bitmap.height = 0;
    cache.victim = (cache.victim + 1) % cache.entries.size();
    return CommandStatus::Accepted;
  }
  CoverReference coverReference(BookKey key) const override {
    if constexpr (CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS) return {};
    if (local && local->covers)
      for (const auto& entry : local->covers->entries)
        if (entry.used && entry.key == key && entry.id) return {entry.id, entry.bitmap.width, entry.bitmap.height};
    return {};
  }
  bool readCover(CoverReference ref, CoverBitmap& out) const override {
    if (!readGrayscaleCover(ref, out)) return false;
    if (out.bitsPerPixel == 2) {
      // Forward in-place compaction is safe: each output byte follows reads
      // of its two source bytes. Preserve the legacy 1-bit API without a copy.
      const unsigned stride = (out.width + 7) / 8;
      for (unsigned y = 0; y < out.height; ++y)
        for (unsigned byte = 0; byte < stride; ++byte) {
          uint8_t value = 255;
          for (unsigned n = 0; n < 8 && byte * 8 + n < out.width; ++n)
            if (cover::ditherBlack(cover::pixel(out, byte * 8 + n, y), byte * 8 + n, y)) value &= ~(0x80 >> n);
          out.pixels[y * stride + byte] = value;
        }
      out.bitsPerPixel = 1;
    }
    return true;
  }
  bool readGrayscaleCover(CoverReference ref, CoverBitmap& out) const override {
    if constexpr (CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS) {
      out.width = out.height = 0;
      return false;
    }
    if (local && local->covers && ref.id)
      for (const auto& entry : local->covers->entries)
        if (entry.id == ref.id && ref.width == entry.bitmap.width && ref.height == entry.bitmap.height) {
          out = entry.bitmap;
          return true;
        }
    out.width = out.height = 0;
    return false;
  }
  CatalogSummary catalogSummary() const override {
    CatalogSummary value;
    if (accountPresentation.ticket.owner == syncProblemOwner.owner &&
        accountPresentation.ticket.epoch == syncProblemOwner.epoch && accountPresentation.selectedService)
      value.syncIssue = savedSyncIssue;
    value.signInRequired = accountPresentation.selectedService && savedSyncSignInRequired &&
                           accountPresentation.ticket.owner == syncProblemOwner.owner &&
                           accountPresentation.ticket.epoch == syncProblemOwner.epoch;
    if (local) {
      value.provenance = local->index.provenance();
      value.publication = local->model.subscribe().sequence;
      // A device index proves local files only; never impersonate server totals.
      value.onCard = {local->index.count(), local->index.ready() ? Availability::Ready : Availability::NotSaved};
    }
    if (selectedRemote()) {
      const auto& index = local->remote->index();
      value.provenance = index.provenance();
      value.books = {index.count(), index.ready() ? Availability::Ready : Availability::NotSaved};
      const auto totals = local->remote->totals();
      if (totals.known) {
        value.authors = {totals.authors, Availability::Ready};
        value.series = {totals.series, Availability::Ready};
        value.collections = {totals.collections, Availability::Ready};
        value.libraries = {totals.libraries, Availability::Ready};
        value.lists = {totals.lists, Availability::Ready};
        value.reading = {totals.reading, Availability::Ready};
      }
      if (local->linkedReady) value.linked = {local->linkedCount, Availability::Ready};
      value.online = savedCatalogOnline;
      value.stale = !savedCatalogOnline;
      value.sourceLabel = accountPresentation.serviceLabel;
      if (savedLastCheckUtc && currentClock.hasDateTime() && currentClock.utcSeconds >= 0 &&
          uint64_t(currentClock.utcSeconds) >= savedLastCheckUtc)
        value.checkedAgeMinutes =
            std::min<uint64_t>((uint64_t(currentClock.utcSeconds) - savedLastCheckUtc) / 60, UINT32_MAX - 1);
    }
    return value;
  }
  bool requestWindow(WindowRequest request) override {
    WindowBatchRequest batch;
    batch.windows[0] = request;
    batch.bytes = request.bytes;
    batch.count = 1;
    return requestBatch(batch);
  }
  bool requestBatch(WindowBatchRequest batch) override {
    if (local && local->page.textOnly && batch.nextStop) return false;
    if (!local || !ReadModel::accepts(batch)) return false;
    if (std::string_view(Layout::deviceClass()) == "x3" &&
        (batch.personalWidgets || batch.statsWidgets || batch.timeWidgets || batch.battery || batch.achievements ||
         batch.dust || batch.word || batch.buddy || batch.syncWidget || batch.deviceWidgets || batch.nextStop))
      return false;
    if (batch.battery && local->page.textOnly) return false;
    if (batch.battery) deviceWanted = devices != nullptr;
    if (batch.deviceWidgets) {
      deviceWanted = true;
      if (devices) devices->acknowledgeResult();
    }
    // The Library dashboard owns these two saved-catalog selections. Home's
    // registered widget providers and native windows keep their existing path.
    const bool dashboard =
        selectedRemote() && local->remote->index().ready() && batch.count == 2 &&
        batch.windows[0].source == WindowSource::Random && batch.windows[1].source == WindowSource::Recent &&
        batch.windows[0].presentation == WindowPresentation::Full &&
        batch.windows[1].presentation == WindowPresentation::Full && !batch.personalWidgets && !batch.statsWidgets &&
        !batch.timeWidgets && !batch.battery && !batch.achievements && !batch.dust && !batch.word && !batch.buddy &&
        !batch.syncWidget && !batch.deviceWidgets && !batch.nextStop;
    if (local->shelves) {
      local->shelves.reset();
      local->query.reset();
    }
    if (dashboard) {
      // Shelf rows (<=8 KiB) and the Recently added scan workspace are separate
      // blocks, released on navigation/account exit. The scan workspace is the
      // larger one, so it is taken first while the heap is least split. Without
      // it the hub still shows Discover and marks Recently added unavailable.
      local->query.reset();
      local->query = makeUniqueNoThrow<LocalQueryState>(*local->remote);
      local->shelves = makeUniqueNoThrow<CatalogShelves>();
      if (!local->shelves) {
        LOG_ERR("BSC", "Cannot allocate saved catalog shelf workspace");
        local->query.reset();
        return false;
      }
      if (!local->query)
        LOG_ERR("BSC", "Cannot allocate Recently added scan workspace (%u bytes); shelf unavailable",
                unsigned(sizeof(LocalQueryState)));
      local->pending = batch;
      local->requested = false;
      return true;
    }
    for (uint8_t i = 0; i < batch.count; ++i) {
      const auto source = batch.windows[i].source;
      if (batch.windows[i].presentation != WindowPresentation::Preview || source == WindowSource::Random ||
          source == WindowSource::Recommended || source == WindowSource::Continue || source == WindowSource::Unknown)
        continue;
      if (!local->bookListScratch) {
        local->bookListScratch = makeUniqueNoThrow<BookListProjection>();
        if (!local->bookListScratch) LOG_ERR("BSBL", "Cannot allocate bounded Book list preview workspace");
      }
      local->model.setBookListScratch(local->bookListScratch.get());
      break;
    }
    local->pending = batch;
    local->requested = true;
    return true;
  }
  bool requestQuery(const QueryRequest& request) override {
    if (!local) return false;
    local->shelves.reset();
    if (!local->query) {
      // Optional query-lifetime workspace <=48 KiB, too large for the worker
      // stack. No allocation on ordinary Home entry or per scanned record.
      local->query = selectedRemote() ? makeUniqueNoThrow<LocalQueryState>(*local->remote)
                                      : makeUniqueNoThrow<LocalQueryState>(local->index);
      if (!local->query) {
        LOG_ERR("BSQ", "Cannot allocate query workspace (%u bytes)", unsigned(sizeof(LocalQueryState)));
        return false;
      }
    }
    local->query->source.directory(local->directory.get());
    local->query->source.progressView(local->progress.get(), {savedServer.data(), savedAccount.data()});
    const bool accepted = local->query->worker.start(request);
    if (accepted) {
      local->queryChanged = true;
      local->queryRequestId = request.requestId;
    }
    return accepted;
  }
  void retireQuery(uint64_t requestId) override {
    if (!local || !local->query || local->queryRequestId != requestId) return;
    local->query->worker.cancel();
    local->query.reset();  // Release the optional F22 workspace when its foreground owner leaves.
    local->queryChanged = true;
  }
  void readQuery(QueryResult& out) const override {
    if (local && local->query)
      local->query->worker.copyResult(out);
    else {
      out.clear();
    }
  }
  void readCompactQuery(CompactQueryResult& out) const override {
    if (local && local->query)
      local->query->worker.copyResult(out);
    else
      out.clear();
  }
  void readBatteryWidget(BatteryWidgetValue& out) const override {
    if (local)
      out = local->batteryValue;
    else
      out.clear();
  }
  void readWordWidget(WordWidget& out) const override {
    if constexpr (!BOOKSYNC_WIDGET_WORD) {
      out.clear();
      return;
    }
    if (local && local->word)
      out = local->word->worker.published();
    else {
      out.clear();
      if (local && local->pending.word && !local->page.textOnly) out.state = StatsCardState::Unavailable;
    }
  }
  CommandStatus lookupWord(uint64_t revision) override {
    if constexpr (!BOOKSYNC_WIDGET_WORD) return CommandStatus::Unsupported;
    if (!local || !local->word || local->wordLookup || !wordLookupEnabled) return CommandStatus::Unavailable;
    const auto& wordValue = local->word->worker.published();
    if (!revision || wordValue.revision != revision || !wordValue.canLookup || wordValue.state != StatsCardState::Ready)
      return CommandStatus::Unavailable;
    local->wordLookup = revision;
    return CommandStatus::Accepted;
  }
  void readBuddyWidget(BuddyWidget& out) const override {
    if (local)
      out = local->buddy;
    else
      out.clear();
  }
  CommandStatus bookRemoval(BookRemovalRequest request) override {
    if (!local || !request.foreground || !request.operation ||
        request.owner.owner != accountPresentation.ticket.owner ||
        request.owner.epoch != accountPresentation.ticket.epoch || (local->removal && local->removal->pending) ||
        (acquisition && acquisition->busy()))
      return CommandStatus::Unavailable;
    if (!local->removal) local->removal = makeUniqueNoThrow<LocalRemovalState>();
    if (!local->removal) {
      LOG_ERR("BSRM", "Removal foreground workspace unavailable");
      return CommandStatus::Unavailable;
    }
    local->removal->request = request;
    local->removal->pending = true;
    return CommandStatus::Accepted;
  }
  BookRemovalResult bookRemovalResult() const override {
    if (!local || !local->removal || local->removal->published.owner.owner != accountPresentation.ticket.owner ||
        local->removal->published.owner.epoch != accountPresentation.ticket.epoch)
      return {};
    return local->removal->published;
  }
  CommandStatus bookStatus(BookStatusRequest request) override {
    if (!local || !request.foreground || !request.operation ||
        request.owner.owner != accountPresentation.ticket.owner ||
        request.owner.epoch != accountPresentation.ticket.epoch)
      return CommandStatus::Unavailable;
    if (request.action == BookStatusAction::Release && local->status) {
      local->status->published = local->status->engine.release(request);
      return CommandStatus::Accepted;
    }
    if (!selectedRemote() || !local->savedStatsSource ||
        local->remote->index().provenance() != request.book.provenance ||
        request.book.ordinal >= local->remote->index().count() || (local->status && local->status->pending))
      return CommandStatus::Unavailable;
    if (local->status && request.foreground == local->status->published.foreground &&
        request.operation <= local->status->published.operation)
      return CommandStatus::Unavailable;
    auto* source = local->savedStatsSource->bookStatusSource();
    if (!source) return CommandStatus::Unsupported;
    if (!local->status) local->status = makeUniqueNoThrow<LocalStatusState>(*source);
    if (!local->acquisition) local->acquisition = makeUniqueNoThrow<AcquisitionWorkspace>();
    if (!local->status || !local->acquisition) {
      LOG_ERR("BSF", "Book status workspace unavailable");
      return CommandStatus::Unavailable;
    }
    local->status->request = request;
    local->status->pending = true;
    return CommandStatus::Accepted;
  }
  BookStatusResult bookStatusResult() const override {
    if (!local || !local->status || local->status->published.owner.owner != accountPresentation.ticket.owner ||
        local->status->published.owner.epoch != accountPresentation.ticket.epoch)
      return {};
    return local->status->published;
  }
  void readDownloadChoices(BookKey key, DownloadChoices& out) const override {
    out = {};
    out.key = key;
    if (!local || !selectedRemote()) {
      out.availability = Availability::Unavailable;
      return;
    }
    if (!local->acquisition) local->acquisition = makeUniqueNoThrow<AcquisitionWorkspace>();
    if (!local->acquisition) {
      LOG_ERR("BSA", "Cannot allocate bounded acquisition workspace (%u bytes)",
              unsigned(sizeof(AcquisitionWorkspace)));
      out.availability = Availability::Unavailable;
      return;
    }
    auto& work = *local->acquisition;
    if (!(work.choices.key == key)) {
      work.choices = {};
      work.choices.key = key;
      work.pending = true;
    }
    out = work.choices;
  }
  DownloadStatus bookDownloadStatus(BookKey key) const override {
    return acquisition && selectedRemote() ? acquisition->status(key, accountPresentation.ticket) : DownloadStatus{};
  }
  DownloadStatus downloadStatus(uint64_t id) const override {
    return acquisition && selectedRemote() ? acquisition->status(id, accountPresentation.ticket) : DownloadStatus{};
  }
  CommandStatus connectForDownload(BookKey key) override {
    if (!local || !acquisition || !selectedRemote()) return CommandStatus::Unavailable;
    if (!local->acquisition) local->acquisition = makeUniqueNoThrow<AcquisitionWorkspace>();
    if (!local->acquisition) {
      LOG_ERR("BSA", "Acquisition workspace unavailable");
      return CommandStatus::Unavailable;
    }
    if (!acquisitionSelection(key, local->acquisition->request)) return CommandStatus::Unavailable;
    local->acquisition->request.action = AcquisitionAction::Connect;
    return acquisition->request(local->acquisition->request);
  }
  CommandStatus download(BookKey key, uint8_t ordinal) override {
    if (!local || !local->acquisition || !acquisition || !savedCatalogOnline ||
        !acquisitionSelection(key, local->acquisition->request))
      return CommandStatus::Unavailable;
    auto& work = *local->acquisition;
    bool found = false;
    if (work.choices.key == key && work.choices.availability == Availability::Ready)
      for (unsigned i = 0; i < work.choices.count; ++i) found |= work.choices.rows[i].ordinal == ordinal;
    if (!found) return CommandStatus::Unavailable;
    work.request.action = AcquisitionAction::Start;
    work.request.ordinal = ordinal;
    return acquisition->request(work.request);
  }
  CommandStatus resumeDownload(uint64_t id) override {
    if (!local || !local->acquisition || !acquisition || !selectedRemote()) return CommandStatus::Unavailable;
    auto& request = local->acquisition->request;
    if (!acquisition->status(id, accountPresentation.ticket).id) return CommandStatus::Unavailable;
    request.action = AcquisitionAction::Resume;
    request.job = id;
    return acquisition->request(request);
  }
  CommandStatus cancelDownload(uint64_t id) override {
    return acquisition && selectedRemote() ? acquisition->cancel(id, accountPresentation.ticket)
                                           : CommandStatus::Unavailable;
  }
  std::array<char, 64> requestedDetailSeries{};
  CommandStatus showCatalogSeries(std::array<char, 64> key) override {
    if (!key[0] || key.back()) return CommandStatus::Unavailable;
    requestedDetailSeries = key;
    return CommandStatus::Accepted;
  }
  BookKey requestedDetail{};
  bool detailPending = false;
  CommandStatus showBookDetails(BookKey key) override {
    if (!local) return CommandStatus::Unavailable;
    auto& index = selectedRemote() ? local->remote->index() : local->index;
    if (!index.ready() || key.provenance != index.provenance() || key.ordinal >= index.count())
      return CommandStatus::Unavailable;
    // Details owns foreground navigation now; an earlier list Open must not
    // consume its late file-resolution result in the child activity.
    local->resolveOpen = local->openReady = false;
    local->openKey = {};
    requestedDetail = key;
    detailPending = true;
    return CommandStatus::Accepted;
  }
  CommandStatus detailAction(DetailRequest request) override {
    if (!local || !request.request || request.owner.owner != accountPresentation.ticket.owner ||
        request.owner.epoch != accountPresentation.ticket.epoch)
      return CommandStatus::Unavailable;
    if (request.page > 1 || request.revision == UINT64_MAX) return CommandStatus::Unavailable;
    if (request.action != DetailAction::Begin &&
        (!local->detail || local->detail->published.request != request.request ||
         !(local->detail->published.book.key == request.book) ||
         local->detail->published.revision != request.revision ||
         local->detail->pending.operation >= request.operation))
      return CommandStatus::Unavailable;
    if (request.action == DetailAction::Close || request.action == DetailAction::ReleaseUndo) {
      retireLibraryStatus(request.owner, request.request);
      retireLibraryRemoval(request.owner, request.request);
      return CommandStatus::Accepted;
    }
    if (request.action == DetailAction::MarkRead || request.action == DetailAction::MarkUnread ||
        request.action == DetailAction::Undo || request.action == DetailAction::Retry) {
      auto& detail = *local->detail;
      if (request.action == DetailAction::MarkRead || request.action == DetailAction::MarkUnread)
        detail.statusAction = BookStatusAction::Set;
      if (request.action == DetailAction::Undo) detail.statusAction = BookStatusAction::Undo;
      if (request.action == DetailAction::MarkRead) detail.desired = ReadingStatus::Finished;
      if (request.action == DetailAction::MarkUnread) detail.desired = ReadingStatus::Unread;
      if (detail.desired == ReadingStatus::Unknown && request.action != DetailAction::Undo)
        return CommandStatus::Unavailable;
      BookStatusRequest intent{request.owner, request.book,        request.request, request.operation,
                               request.token, detail.statusAction, detail.desired};
      const auto accepted = bookStatus(intent);
      if (accepted != CommandStatus::Accepted) return accepted;
    } else if (request.action == DetailAction::PreviewRemoval || request.action == DetailAction::Remove) {
      const auto accepted = bookRemoval(
          {request.owner, request.book, request.request, request.operation, request.token,
           request.action == DetailAction::Remove ? BookRemovalAction::Remove : BookRemovalAction::Preview});
      if (accepted != CommandStatus::Accepted) return accepted;
    } else if (request.action != DetailAction::Begin && request.action != DetailAction::Metadata)
      return CommandStatus::Unsupported;
    if (!local->detail) local->detail = makeUniqueNoThrow<DetailWorkspace>();
    if (!local->detail) {
      LOG_ERR("BSD", "Cannot allocate bounded book detail workspace (%u bytes)", unsigned(sizeof(DetailWorkspace)));
      return CommandStatus::Unavailable;
    }
    local->detail->pending = request;
    local->detail->requested = true;
    return CommandStatus::Accepted;
  }
  DetailCore detailCore() const override {
    return detailValue() ? static_cast<const DetailCore&>(*detailValue()) : DetailCore{};
  }
  BookRow detailBookRow() const override { return detailValue() ? detailValue()->book : BookRow{}; }
  DetailFile detailFile(uint8_t i) const override {
    return detailValue() && i < 4 ? detailValue()->files[i] : DetailFile{};
  }
  DetailTextSlice detailText(DetailTextField field, uint8_t part) const override {
    DetailTextSlice out;
    if (!detailValue()) return out;
    const auto& v = *detailValue();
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
  const BookDetail* detailValue() const { return local && local->detail ? &local->detail->published : nullptr; }
  void retireBookDetail(uint64_t request) override {
    if (local && local->detail && local->detail->pending.request == request) {
      retireLibraryStatus(local->detail->pending.owner, request);
      retireLibraryRemoval(local->detail->pending.owner, request);
      local->detail.reset();
      local->acquisition.reset();  // Cold row/choice codecs retire before reader parsing.
    }
  }
  CatalogRoute requestedCatalog{};
  bool catalogPending = false;
  CommandStatus browseCatalog(CatalogRoute route) override {
    if (route.destination > CatalogDestination::BookList) return CommandStatus::Unsupported;
    if (local) {
      local->resolveOpen = local->openReady = false;
      local->openKey = {};
    }
    requestedCatalog = route;
    catalogPending = true;
    return CommandStatus::Accepted;
  }
  bool requestCatalogSources(CatalogSourceRequest request) override {
    if (!local || !request.requestId || request.root != CatalogRoot::Lists) return false;
    if (!local->listPage) {
      local->listPage = makeUniqueNoThrow<SavedListsPage>();
      if (!local->listPage) {
        LOG_ERR("BSWS", "Cannot allocate saved-list source page");
        return false;
      }
    }
    local->pendingCatalogSources = request;
    local->catalogSourcesPending = true;
    return true;
  }
  void readCatalogSources(CatalogSources& out) const override {
    if (local)
      out = local->catalogSources;
    else
      Library::readCatalogSources(out);
  }
  bool requestListBooks(const QueryRequest& request, ListKey key) override {
    if (!local) return false;
    std::array<char, 64> scope{};
    if (!local->model.savedListScope(key, scope)) {
      LOG_ERR("BSWS", "Saved-list membership is unavailable or retired");
      return false;
    }
    if (!local->query) {
      local->query = makeUniqueNoThrow<LocalQueryState>(local->index);
      if (!local->query) {
        LOG_ERR("BSQ", "Cannot allocate saved-list query workspace");
        return false;
      }
    }
    local->query->source.directory(local->directory.get());
    local->query->source.progressView(local->progress.get(), {savedServer.data(), savedAccount.data()});
    const bool accepted = local->query->worker.startSavedScope(request, scope);
    if (accepted) {
      local->queryChanged = true;
      local->queryRequestId = request.requestId;
    }
    return accepted;
  }
  WindowSource requestedSource = WindowSource::Unknown;
  CommandStatus anotherDiscover() override {
    if (!local || !local->homePersonal.another) return CommandStatus::Unavailable;
    const auto scope = local->homePersonal.scope;
    if (scope.owner &&
        (scope.owner != accountPresentation.ticket.owner || scope.epoch != accountPresentation.ticket.epoch))
      return CommandStatus::Unavailable;
    const auto result = local->homePersonal.another(local->homePersonal.context, scope);
    if (result == CommandStatus::Accepted) local->requested = true;
    return result;
  }
  CommandStatus browseSource(WindowSource source) override {
    if (source == WindowSource::Continue || source == WindowSource::Unknown) return CommandStatus::Unsupported;
    if (local) {
      local->resolveOpen = local->openReady = false;
      local->openKey = {};
    }
    requestedSource = source;
    return CommandStatus::Accepted;
  }
  void retireOpen(BookKey key) override {
    if (!local || !(local->openKey == key)) return;
    local->resolveOpen = local->openReady = false;
    local->openResult = {};
  }
  void readStatsWidgets(StatsWidgetBatch& out) const override {
    if (local && local->stats && accountPresentation.ticket.epoch <= UINT32_MAX) {
      out = local->stats->published();
      return;
    }
    out.requested = local ? local->pending.statsWidgets : 0;
    for (auto& statsValue : out.cards) {
      statsValue.clear();
      statsValue.state = StatsCardState::Unavailable;
    }
  }
  void readNextStopWidget(NextStopWidget& out) const override {
    if (local && local->routeWanted)
      out = local->route;
    else
      out.clear();
  }
  CommandStatus open(BookKey key) override {
    if (!local) return CommandStatus::Unavailable;
    auto& index = selectedRemote() ? local->remote->index() : local->index;
    if (!index.ready() || key.provenance != index.provenance() || key.ordinal >= index.count())
      return CommandStatus::Unavailable;
    if (nextNativeOpen == UINT64_MAX) return CommandStatus::Unavailable;
    local->openResult = {key, accountPresentation.ticket, ++nextNativeOpen, NativeOpenState::Pending};
    local->openKey = key;
    local->resolveOpen = true;
    local->openReady = false;
    return CommandStatus::Accepted;
  }
  NativeOpenResult nativeOpenResult() const override { return local ? local->openResult : NativeOpenResult{}; }
  HomePage homePage() const override { return local ? local->page : HomePage{}; }
  bool requestHomePage(uint8_t page) override {
    if (!local) return false;
    local->wantedPage = page;
    local->layoutPending = true;
    return true;
  }
  CommandStatus editLayout(LayoutEdit edit) override {
    if ((recoveryService && recoveryService->basic())) return CommandStatus::Unavailable;
    if (!settingsMutationAllowed()) return CommandStatus::Unavailable;
    if (!local || local->editResult.status == LayoutEditStatus::Pending) return CommandStatus::Unavailable;
    // 3.8 KiB belongs only to a Home that actually edits its layout. Allocate
    // once for that owner; ordinary lists and network restoration do not need it.
    if (!local->editor) local->editor = makeUniqueNoThrow<LayoutEditor>();
    if (!local->editor) {
      LOG_ERR("BSL", "Layout editor workspace allocation failed: %u bytes", unsigned(sizeof(LayoutEditor)));
      return CommandStatus::Unavailable;
    }
    local->edit = edit;
    local->editResult = {LayoutEditStatus::Pending, edit.revision};
    return CommandStatus::Accepted;
  }
  LayoutPreview previewLayout(HomePage draft, uint8_t index, LayoutStep step) const override {
    if (!local || draft.revision != local->page.revision || draft.page != local->page.page)
      return {draft, LayoutEditStatus::Stale};
    return previewGeometry(draft, index, step);
  }
  LayoutEditResult layoutEditResult() const override { return local ? local->editResult : LayoutEditResult{}; }
  void readBookList(WindowRequest request, uint64_t requestId, CompactQueryResult& out) const override {
    out.clear();
    out.requestId = requestId;
    if (!local) return;
    const auto& window = local->model.windowValue();
    out.publication = window.publication;
    out.provenance = window.provenance;
    if (window.windowCount != 1) return;
    out.availability = Availability::Unavailable;
    const auto& span = window.windows[0];
    const bool valid = span.request == request && span.count <= out.entries.size() && span.first <= window.count &&
                       span.count <= window.count - span.first && window.count <= LibraryRows &&
                       window.bytes <= LibraryBytes && span.bytes <= LibraryBytes;
    if (!valid) return;
    out.availability = span.availability;
    out.matchedBooks = span.total;
    if (span.availability != Availability::Ready) return;
    out.count = span.count;
    out.bytes = out.count * sizeof(QueryEntry);
    out.hasMore = request.offset < span.total && out.count < span.total - request.offset;
    for (uint16_t i = 0; i < out.count; ++i) {
      out.entries[i].book = window.rows[span.first + i];
      const auto file = window.fileAvailability[span.first + i];
      out.entries[i].onDevice = file == FileAvailability::OnCard       ? QueryTruth::Yes
                                : file == FileAvailability::ServerOnly ? QueryTruth::No
                                                                       : QueryTruth::Unknown;
    }
  }
  void readWindow(LibraryWindow& out) const override {
    if (local && local->shelves)
      local->shelves->copyTo(out);
    else if (local)
      local->model.copyWindow(out);
    else
      out = {};
  }
  LibraryWindow window() const override {
    if (local && local->shelves) {
      LibraryWindow out;
      local->shelves->copyTo(out);
      return out;
    }
    return local ? local->model.window() : LibraryWindow{};
  }
  Subscription subscribe() const override { return local ? local->model.subscribe() : Subscription{}; }
  bool changed(Subscription value) const override { return local && local->model.changed(value); }
  void readDeviceWidgets(DeviceWidgetBatch& out) const override {
    out = local ? local->deviceCards : DeviceWidgetBatch{};
  }
  bool requestDeviceStatus() override {
    deviceWanted = devices != nullptr;
    return deviceWanted;
  }
  void readReaderTools(ReaderToolsView& out) const override {
    if (readerTools.read)
      readerTools.read(readerTools.context, out);
    else
      out = {};
  }
  CommandStatus readerToolAction(ReaderToolRequest r) override {
    return readerTools.action ? readerTools.action(readerTools.context, r) : CommandStatus::Unavailable;
  }
  FontAssetsView fontAssetsView() const override {
    return fontAssets.read ? fontAssets.read(fontAssets.context) : FontAssetsView{};
  }
  CommandStatus fontAssetAction(FontAssetRequest request) override {
    return fontAssets.action ? fontAssets.action(fontAssets.context, request) : CommandStatus::Unavailable;
  }
  CardView cardControlView() const override {
    return cardControls.read ? cardControls.read(cardControls.context) : CardView{};
  }
  CommandStatus cardControlAction(CardRequest request) override {
    return cardControls.action ? cardControls.action(cardControls.context, request) : CommandStatus::Unavailable;
  }
  SecurityView settingsSecurityView() const override {
    return settingsSecurity.read ? settingsSecurity.read(settingsSecurity.context) : SecurityView{};
  }
  CommandStatus settingsSecurityAction(SecurityRequest request) override {
    return settingsSecurity.action ? settingsSecurity.action(settingsSecurity.context, request)
                                   : CommandStatus::Unavailable;
  }
  SettingsControlView settingsControlView() const override {
    return settingsControls.read ? settingsControls.read(settingsControls.context) : SettingsControlView{};
  }
  CommandStatus saveSettingsControl(SettingsControlRequest request) override {
    if (!settingsMutationAllowed()) return CommandStatus::Unavailable;
    return settingsControls.save ? settingsControls.save(settingsControls.context, request)
                                 : CommandStatus::Unavailable;
  }
  void retireSettingsControl(uint64_t epoch) override {
    if (settingsControls.retire) settingsControls.retire(settingsControls.context, epoch);
  }
  DeviceSnapshot deviceStatus() const override { return devices ? devices->snapshot() : DeviceSnapshot{}; }
  DeviceResult deviceResult() const override { return devices ? devices->result() : DeviceResult{}; }
  CommandStatus deviceCommand(DeviceCommand command) override {
    return devices ? devices->submit(command) : CommandStatus::Unavailable;
  }
  StorageStatus storageStatus() const override { return currentStorage; }
  CommandStatus submit(Intent intent) override {
    if (intent == Intent::ResumeSavedReading) {
      resumeAfterHome = true;
      return CommandStatus::Accepted;
    }
    if (intent == Intent::OpenStorage) {
      if (!readStorage) return CommandStatus::Unavailable;
      currentStorage = readStorage();
      return CommandStatus::Accepted;
    }
    if (intent == Intent::QuickSync) {
      if (!accountPresentation.selectedService || !accountPresentation.syncReady || !syncPorts.quickRequest)
        return CommandStatus::Unavailable;
      return syncPorts.quickRequest(syncPorts.context, accountPresentation.ticket) ? CommandStatus::Accepted
                                                                                   : CommandStatus::Unavailable;
    }
    if (intent == Intent::Sync) {
      if (!accountPresentation.selectedService || !accountPresentation.syncReady || !syncPorts.request)
        return CommandStatus::Unavailable;
      return syncPorts.request(syncPorts.context, accountPresentation.ticket) ? CommandStatus::Accepted
                                                                              : CommandStatus::Unavailable;
    }
    if (intent == Intent::OpenAccount) {
      catalogAccountRequested = true;
      return CommandStatus::Accepted;
    }
    if (intent == Intent::BrowseLibrary) {
      catalogRequested = true;
      return CommandStatus::Accepted;
    }
    if (intent == Intent::BrowseOnDevice) return browseSource(WindowSource::OnDevice);
    if (intent == Intent::ConnectReminderTime) {
      if (!reminderConnectHook) return CommandStatus::Unavailable;
      reminderConnectHook();
      return CommandStatus::Accepted;
    }
    if (intent == Intent::DismissUpgradeNotice) {
      if (!noticeCheckpoint) return CommandStatus::Unavailable;
      noticePresentationRetired = true;
      noticeDismissalPending = true;
      return CommandStatus::Accepted;
    }
    if (intent == Intent::Refresh && local) {
      if (!local->worker.busy()) local->rescan = true;
      return CommandStatus::Accepted;
    }
    if (intent != Intent::OpenLastBook || !available) return CommandStatus::Unavailable;
    openRequested = true;
    return CommandStatus::Accepted;
  }
};
OfflineLibrary& shellLibrary() {
  static OfflineLibrary library;
  return library;
}
}  // namespace
Library& offlineLibrary() { return shellLibrary(); }
void bindUpdates(UpdateBinding ports) { updatePorts = ports; }
void bindStorageStatus(StorageStatus (*read)()) { readStorage = read; }
void bindRecovery(Recovery* value) { recoveryService = value; }
void resumeSavedReadingAfterHomeEntry() {
  if (!resumeAfterHome) return;
  resumeAfterHome = false;
  shellLibrary().openRequested = shellLibrary().available;
}
void publishSleepView(SleepView value) { currentSleep = value; }
void bindReminderConnect(void (*callback)()) { reminderConnectHook = callback; }
void bindReminderActivity(void (*callback)(ReminderActivity)) { reminderActivityHook = callback; }
void publishClockStatus(ClockStatus value) {
  const bool changed =
      currentClock.hasDateTime() != value.hasDateTime() || currentClock.local.year != value.local.year ||
      currentClock.local.month != value.local.month || currentClock.local.day != value.local.day ||
      currentClock.utcOffsetSeconds != value.utcOffsetSeconds || value.utcSeconds < currentClock.utcSeconds;
  // Compare the actual historical calendar window, not just today's offset:
  // two timezone rules can agree today but disagree on last year's DST boundary.
  HistoricDay nextHistoricDay{};
  const bool nextHistoricDayKnown = previousYearDay(value, nextHistoricDay);
  const bool changedHistory = personalHistoricDayKnown != nextHistoricDayKnown ||
                              personalHistoricDay.start != nextHistoricDay.start ||
                              personalHistoricDay.end != nextHistoricDay.end;
  personalHistoricDay = nextHistoricDay;
  personalHistoricDayKnown = nextHistoricDayKnown;
  const bool changedDay = currentClock.hasDateTime() != value.hasDateTime() ||
                          currentClock.local.year != value.local.year ||
                          currentClock.local.month != value.local.month || currentClock.local.day != value.local.day ||
                          currentClock.utcOffsetSeconds != value.utcOffsetSeconds;
  currentClock = value;
  if (changedDay && local && local->pending.dust) local->model.notifyQueryPublication();
  if ((changedDay || changedHistory) && local && local->pending.personalWidgets) {
    if (local->personal) local->personal->retire();
    local->personalPending = true;
    local->model.notifyQueryPublication();
  }
  if (changedDay && local && local->pending.buddy) {
    local->buddy.clear();
    local->requested = true;
    local->model.notifyQueryPublication();
  }
  if (changed && local && local->pending.battery) {
    local->batteryPending = true;
    if (local->battery) local->battery->retire();
    local->batteryValue.clear();
    local->model.notifyQueryPublication();
  }
  if (changedDay && local && local->pending.word) {
    if (local->word) local->word->worker.retire();
    local->wordLookup = 0;
    local->requested = true;
    local->model.notifyQueryPublication();
  }
}
void publishBatteryHistoryDirectory(std::string_view path) {
  if (path.size() >= batteryDirectory.size() || path.find('\0') != path.npos) {
    LOG_ERR("BSBT", "Battery namespace unavailable");
    path = {};
  }
  if (path == std::string_view(batteryDirectory.data())) return;
  batteryDirectory.fill(0);
  if (!path.empty()) std::memcpy(batteryDirectory.data(), path.data(), path.size());
  if (local) {
    if (local->battery) local->battery->retire();
    local->batteryValue.clear();
    local->batteryPending = local->pending.battery;
    local->batteryDeviceRevision = UINT64_MAX;
    local->model.notifyQueryPublication();
  }
}
bool bindHomeBookListSource(BookListSource source, ReadingScope scope, uint16_t year) {
  if (!local || (scope.owner &&
                 (scope.owner != accountPresentation.ticket.owner || scope.epoch != accountPresentation.ticket.epoch)))
    return false;
  local->model.setBookListSource(source, scope, year);
  local->requested = true;
  return true;
}
void bindNativeCoverRoot(NativeCoverRoot resolver) { nativeCoverRoot = resolver; }
void bindWordLookup(bool enabled) { wordLookupEnabled = enabled; }
void cancelWordLookupRequest() {
  if (local) local->wordLookup = 0;
}
bool wordLookupRequested() { return local && local->word && local->wordLookup && wordLookupEnabled; }
bool takeWordLookupRequest(NativeWordRequest& out) {
  if constexpr (!BOOKSYNC_WIDGET_WORD) return false;
  if (!local || !local->word || !local->wordLookup || !wordLookupEnabled) return false;
  const auto revision = local->wordLookup;
  local->wordLookup = 0;
  return local->word->worker.resolveLookupTarget(revision, out);
}
bool bindHomeCollectionSources(const LibraryWidgetInput* summary, ListsWidgetSource lists, ReadingScope scope) {
  if (!local || (scope.owner &&
                 (scope.owner != accountPresentation.ticket.owner || scope.epoch != accountPresentation.ticket.epoch)))
    return false;
  local->model.setLibraryWidgetSource(summary, scope);
  local->model.setListsWidgetSource(lists, scope);
  local->requested = true;
  return true;
}
bool bindHomePersonalSources(PersonalHomeSources source) {
  if (!local || (source.scope.owner && (source.scope.owner != accountPresentation.ticket.owner ||
                                        source.scope.epoch != accountPresentation.ticket.epoch)))
    return false;
  local->homePersonal = source;
  local->model.setPersonalWidgetSources(source.discover, source.recommended, source.scope, source.discoverList);
  local->requested = true;
  return true;
}
void bindLibraryAccountSignIn(AccountSignIn* flow, uint32_t (*clock)()) {
  accountSignIn = flow;
  accountTime = clock;
  formPresentation = {};
}
void publishSyncProblem(DeliveryTicket owner, bool signInRequired) {
  publishSyncIssue(owner, signInRequired ? SyncIssue::SignInRequired : SyncIssue::NoIssue);
}
void publishSyncIssue(DeliveryTicket owner, SyncIssue issue) {
  const bool signInRequired = issue == SyncIssue::SignInRequired;
  if (owner.owner != accountPresentation.ticket.owner || owner.epoch != accountPresentation.ticket.epoch) return;
  if (syncProblemOwner.owner == owner.owner && syncProblemOwner.epoch == owner.epoch && savedSyncIssue == issue) return;
  syncProblemOwner = owner;
  savedSyncSignInRequired = signInRequired;
  savedSyncIssue = issue;
  if (local) local->model.notifyQueryPublication();
}
void bindSavedChanges(SavedChanges* service) { savedChangeService = service; }
bool libraryStatusHeld() { return local && local->status && local->status->engine.held(); }
void retireLibraryStatus(DeliveryTicket owner, uint64_t foreground) {
  if (local && local->status && local->status->request.owner.owner == owner.owner &&
      local->status->request.owner.epoch == owner.epoch && local->status->request.foreground == foreground) {
    local->status->engine.retire(owner, foreground);
    local->status.reset();  // Release the cold F20 codecs before native parsing.
  }
}
void retireLibraryRemoval(DeliveryTicket owner, uint64_t foreground) {
  if (!local || !local->removal) return;
  auto& work = *local->removal;
  const auto& result = work.engine.result();
  if (work.request.owner.owner != owner.owner || work.request.owner.epoch != owner.epoch ||
      work.request.foreground != foreground)
    return;
  if (!work.engine.holdsPayload()) {
    local->removal.reset();
    return;
  }
  if (result.operation == UINT64_MAX) return;
  work.request = {owner, result.book, foreground, result.operation + 1, result.token, BookRemovalAction::Release};
  work.pending = work.retiring = true;
}
bool savedBookStatus(const CatalogRow& row, ReadingStatus& status) {
  auto* source = selectedRemote() && local->savedStatsSource ? local->savedStatsSource->bookStatusSource() : nullptr;
  return source && source->readingStatusView({savedServer.data(), savedAccount.data()}, row, status);
}
void bindLibraryAcquisition(Acquisition* value) { acquisition = value; }
bool acquisitionSelection(BookKey key, AcquisitionRequest& out) {
  if (!selectedRemote() || !local->remote->index().ready() || key.provenance != local->remote->index().provenance() ||
      key.ordinal >= local->remote->index().count())
    return false;
  out = {};
  out.owner = accountPresentation.ticket;
  out.book = key;
  out.server = savedServer;
  out.account = savedAccount;
  return true;
}
bool resolveSavedCopy(BookKey key, storage::IndexRecord& out) {
  if (!selectedRemote() || !local->savedStatsSource) return false;
  if (!local->acquisition) local->acquisition = makeUniqueNoThrow<AcquisitionWorkspace>();
  if (!local->acquisition) {
    LOG_ERR("BSA", "Copy resolver workspace unavailable");
    return false;
  }
  return local->remote->read(key, local->acquisition->row) &&
         local->savedStatsSource->resolveCopy({savedServer.data(), savedAccount.data()}, local->acquisition->row, out);
}
void publishAcquisitionConnection(DeliveryTicket owner, bool online) {
  if (owner.owner == accountPresentation.ticket.owner && owner.epoch == accountPresentation.ticket.epoch)
    savedCatalogOnline = online;
}
void bindLibrarySync(LibrarySyncPorts ports) { syncPorts = ports; }
void publishSyncCatalog(storage::ScopeView scope, DeliveryTicket owner, bool online, uint64_t lastCheckUtc,
                        bool signInRequired) {
  if (owner.owner != accountPresentation.ticket.owner || owner.epoch != accountPresentation.ticket.epoch ||
      scope.server.empty() || scope.server.size() >= savedServer.size() || scope.account.empty() ||
      scope.account.size() >= savedAccount.size() || scope.server.find('\0') != scope.server.npos ||
      scope.account.find('\0') != scope.account.npos)
    return;
  savedServer.fill(0);
  savedAccount.fill(0);
  std::memcpy(savedServer.data(), scope.server.data(), scope.server.size());
  std::memcpy(savedAccount.data(), scope.account.data(), scope.account.size());
  savedCatalogOwner = owner;
  savedCatalogOnline = online;
  publishSyncProblem(owner, signInRequired);
  savedLastCheckUtc = lastCheckUtc;
  if (local) local->model.progressView(local->progress.get(), {savedServer.data(), savedAccount.data()});
  recoverRemote();
}
void bindReminders(RemindersFacade& facade) { reminders = &facade; }
void publishAccountView(AccountView value) {
  if (local && (accountPresentation.ticket.owner != value.ticket.owner ||
                accountPresentation.ticket.epoch != value.ticket.epoch)) {
    local->model.invalidate(Invalidation::Account);
    local->openReady = local->resolveOpen = false;
    local->openKey = {};
    local->requested = true;
  }
  value.serviceLabel.back() = 0;
  if (local && (value.ticket.owner != accountPresentation.ticket.owner ||
                value.ticket.epoch != accountPresentation.ticket.epoch)) {
    local->model.invalidate(Invalidation::Account);
    local->homePersonal = {};
    local->openReady = local->resolveOpen = false;
    local->openKey = {};
    local->requested = true;
    if (local->listPage) local->listPage->clear();
    local->catalogSourcesPending = false;
    auto& sources = local->catalogSources;
    for (auto& entry : sources.rows) entry = {};
    sources.count = 0;
    sources.total = 0;
    sources.provenance = {};
    sources.requestId = sources.publication = 0;
    sources.availability = Availability::NotSaved;
    sources.hasMore = false;
    if (local->query) {
      local->query->worker.invalidate();
      local->queryChanged = true;
    }
    shellLibrary().catalogPending = false;
    shellLibrary().requestedSource = WindowSource::Unknown;
  }
  value.serviceLabel.back() = 0;
  const bool ownerChanged = value.ticket.owner != accountPresentation.ticket.owner ||
                            value.ticket.epoch != accountPresentation.ticket.epoch ||
                            value.selectedService != accountPresentation.selectedService;
  accountPresentation = value;
  if (ownerChanged) recoverRemote();
  if (ownerChanged && local && local->pending.personalWidgets) {
    if (local->personal) local->personal->retire();
    local->personalPending = true;
    local->model.notifyQueryPublication();
  }
}

void publishUpgradeState(bool pending, bool recovery, bool (*dismiss)()) {
  noticePending = pending;
  upgradeRecovery = recovery;
  noticeCheckpoint = dismiss;
}
void publishHomeBook(bool available, const char* title, std::string_view path) {
  shellLibrary().lastPath = available ? path : std::string_view{};
  shellLibrary().lastBook = {};
  if (title) {
    auto& text = shellLibrary().lastBook.title;
    size_t i = 0;
    while (i + 1 < text.size() && title[i]) {
      text[i] = title[i];
      ++i;
    }
  }
  shellLibrary().available = available;
  shellLibrary().openRequested = false;
}
bool takeDetailSeriesRequest(std::array<char, 64>& key) {
  if (!shellLibrary().requestedDetailSeries[0]) return false;
  key = shellLibrary().requestedDetailSeries;
  shellLibrary().requestedDetailSeries.fill(0);
  return true;
}
void publishIndexedOpenResult(NativeOpenResult result) {
  if (!local || !result.sequence || local->openResult.sequence != result.sequence ||
      !(local->openResult.book == result.book) || result.owner.owner != accountPresentation.ticket.owner ||
      result.owner.epoch != accountPresentation.ticket.epoch || local->openResult.state != NativeOpenState::Resolved)
    return;
  if (result.state == NativeOpenState::Opened || result.state == NativeOpenState::Missing ||
      result.state == NativeOpenState::Failed)
    local->openResult = result;
}
bool takeBookDetailRequest(BookKey& key) {
  if (!shellLibrary().detailPending) return false;
  shellLibrary().detailPending = false;
  key = shellLibrary().requestedDetail;
  return true;
}
bool takeCatalogBrowseRequest(CatalogRoute& route) {
  if (!shellLibrary().catalogPending) return false;
  route = shellLibrary().requestedCatalog;
  shellLibrary().catalogPending = false;
  return true;
}
bool takeSourceBrowseRequest(WindowSource& source) {
  source = shellLibrary().requestedSource;
  shellLibrary().requestedSource = WindowSource::Unknown;
  return source != WindowSource::Unknown;
}
bool takeCatalogAccountRequest() {
  const bool requested = catalogAccountRequested;
  catalogAccountRequested = false;
  return requested;
}
bool takeCatalogRequest() {
  const bool requested = catalogRequested;
  catalogRequested = false;
  return requested;
}
bool takeHomeOpenRequest() {
  const bool requested = shellLibrary().openRequested;
  shellLibrary().openRequested = false;
  return requested;
}
bool localLibraryActive() { return bool(local); }
void enterLocalLibrary(ServerAdapter* savedStatsSource) {
  reader::captureChanged = invalidateLocalCapture;
  if (local || localParked) return;
  if (!Storage.exists("/.booksync") && !Storage.mkdir("/.booksync")) {
    LOG_ERR("BSI", "Cannot create index directory");
    return;
  }
  local = makeUniqueNoThrow<LocalState>();
  if (local) {
#if defined(ARDUINO_ARCH_ESP32) && FREEINK_FB_PSRAM && !defined(SIMULATOR)
    // These records previously lived inside the PSRAM Home owner. Splitting
    // them must not move sub-4-KiB allocations into scarce packet memory.
    local->openRecord.init(MemoryPool::Psram);
#else
    local->openRecord = makeUniqueNoThrow<storage::IndexRecord>();
#endif
    if (!local->openRecord) {
      LOG_ERR("BSI", "Cannot allocate local path record");
      local.reset();
      return;
    }
    // One optional small worker projection scratch, shared by queries/Home;
    // too large for task/static storage, released on reader entry.
#if FREEINK_FB_PSRAM && !defined(SIMULATOR)
    local->progress.init(MemoryPool::Psram);
#else
    local->progress = makeUniqueNoThrow<ProgressView>();
#endif
    if (!local->progress) LOG_ERR("BSI", "Progress view workspace unavailable; retaining native display");
    local->model.progressView(local->progress.get(), {savedServer.data(), savedAccount.data()});
  }
  if (!local) {
    LOG_ERR("BSI", "Cannot allocate local worker (%u bytes)", unsigned(sizeof(LocalState)));
    return;
  }
  local->savedStatsSource = savedStatsSource;
  recoverRemote();
  if (!local->index.recover()) {
    local.reset();
    return;
  }
  LOG_INF("BSI", "Local worker bounded allocation: %u bytes", unsigned(sizeof(LocalState)));
  // Warm entry reads a saved manifest/window only. Cold scans yield to input
  // after sixteen entries and stop before any reader/storage handoff.
  if (!local->index.ready()) (void)startLocalScan(*local, {1, 1, 0, 0});
}
void bindDustSource(DustCapture* (*source)(), void (*changed)()) {
  dustSource = source;
  dustChanged = changed;
}
void bindConnections(Connections* service) { connections = service; }
void bindSettingsAuthorization(bool (*check)()) { settingsAuthorization = check; }
void bindReaderToolAccess(ReaderToolAccess access) { readerTools = access; }
void bindFontAssetAccess(FontAssetAccess access) { fontAssets = access; }
void bindCardControlAccess(CardControlAccess access) { cardControls = access; }
void bindSettingsSecurityAccess(SettingsSecurityAccess access) { settingsSecurity = access; }
void bindSettingsControlAccess(SettingsControlAccess access) { settingsControls = access; }
void bindDeviceBridge(DeviceBridge* bridge) {
  devices = bridge;
  deviceWanted = false;
}
bool deviceStatusWanted() { return deviceWanted; }
void notifyDevicePublication() {
  if (local) local->model.notifyQueryPublication();
}
void parkLocalLibrary() {
  if (!local || localParked) return;
  parkedStatsSource = local->savedStatsSource;
  parkedPage = local->wantedPage;
  local->worker.cancel();
  if (local->source) local->source->close();
  local.reset();
  localParked = true;
}
void restoreLocalLibrary() {
  if (!localParked) return;
  localParked = false;
  enterLocalLibrary(parkedStatsSource);
  if (local) {
    local->wantedPage = parkedPage;
    local->layoutPending = true;
  }
}
void leaveLocalLibrary() {
  localParked = false;
  parkedStatsSource = nullptr;
  shellLibrary().catalogPending = false;
  shellLibrary().requestedSource = WindowSource::Unknown;
  if (!local) return;
  local->worker.cancel();
  if (local->source) local->source->close();
  local.reset();
}
void workDeviceWidgets() {
  if constexpr (!(BOOKSYNC_WIDGET_LIGHT || BOOKSYNC_WIDGET_QUICK_CONTROLS)) return;
  if (!local || !local->pending.deviceWidgets || local->page.textOnly) return;
  auto& state = *local;
  const auto value = devices ? devices->snapshot() : DeviceSnapshot{};
  const auto result = devices ? devices->result() : DeviceResult{};
  const auto& a = accountPresentation;
  const auto& old = state.deviceAccount;
  if (state.deviceCards.requested ==
          ((BOOKSYNC_WIDGET_LIGHT || BOOKSYNC_WIDGET_QUICK_CONTROLS) ? state.pending.deviceWidgets : 0) &&
      state.deviceRevision == value.revision && state.deviceOutcome == result.outcome &&
      a.ticket.owner == old.ticket.owner && a.ticket.epoch == old.ticket.epoch && a.available == old.available &&
      a.signedIn == old.signedIn && a.syncSupported == old.syncSupported && a.syncReady == old.syncReady)
    return;
  state.deviceCards.requested =
      ((BOOKSYNC_WIDGET_LIGHT || BOOKSYNC_WIDGET_QUICK_CONTROLS) ? state.pending.deviceWidgets : 0);
  state.deviceRevision = value.revision;
  state.deviceOutcome = result.outcome;
  state.deviceAccount = a;
  if (((BOOKSYNC_WIDGET_LIGHT || BOOKSYNC_WIDGET_QUICK_CONTROLS) ? state.pending.deviceWidgets : 0) &
      deviceWidgetBit(DeviceWidget::QuickControls))
    projectQuickControls(value, result, a, {}, state.deviceCards.controls);
  if (((BOOKSYNC_WIDGET_LIGHT || BOOKSYNC_WIDGET_QUICK_CONTROLS) ? state.pending.deviceWidgets : 0) &
      deviceWidgetBit(DeviceWidget::Light))
    projectLightWidget(value, result, {}, state.deviceCards.light);
  state.model.notifyQueryPublication();
}
void workTimeWidgets(bool twelveHour, GlyphFaceProbe probe, void* context) {
#if BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_MOON || BOOKSYNC_WIDGET_GLYPH
  if (!local) return;
  auto& state = *local;
  if (state.pending.syncWidget && !state.page.textOnly) {
    SyncWidget fresh;
    const bool saved = selectedRemote() && savedLastCheckUtc;
    projectSyncWidget(
        {accountPresentation, currentClock, saved ? savedCatalogOwner : DeliveryTicket{}, saved ? savedLastCheckUtc : 0,
         saved,
         accountPresentation.selectedService && savedSyncSignInRequired &&
             accountPresentation.ticket.owner == syncProblemOwner.owner &&
             accountPresentation.ticket.epoch == syncProblemOwner.epoch,
         accountPresentation.selectedService && accountPresentation.ticket.owner == syncProblemOwner.owner &&
                 accountPresentation.ticket.epoch == syncProblemOwner.epoch
             ? savedSyncIssue
             : SyncIssue::NoIssue},
        {TimeCardState::Ready, 0, true, saved && !savedCatalogOnline}, fresh);
    if (fresh.status.state != state.sync.status.state || fresh.issue != state.sync.issue ||
        fresh.canSync != state.sync.canSync || fresh.ageKnown != state.sync.ageKnown ||
        fresh.ageSeconds / 60 != state.sync.ageSeconds / 60 || fresh.status.stale != state.sync.status.stale ||
        fresh.scope.owner != state.sync.scope.owner || fresh.scope.epoch != state.sync.scope.epoch) {
      state.sync = fresh;
      state.model.notifyQueryPublication();
    }
  }
  if (state.time.requested &&
      (state.timeMinute != currentClock.utcSeconds / 60 || state.timeEvidence != currentClock.evidence ||
       state.timeOffset != currentClock.utcOffsetSeconds || state.twelveHour != twelveHour)) {
    state.timeMinute = currentClock.utcSeconds / 60;
    state.timeEvidence = currentClock.evidence;
    state.timeOffset = currentClock.utcOffsetSeconds;
    state.twelveHour = twelveHour;
    if (state.time.requested & timeWidgetBit(TimeWidget::Clock))
      projectClockWidget(currentClock, {TimeCardState::Ready, 0, true, false, twelveHour}, state.time.clock);
    if (state.time.requested & timeWidgetBit(TimeWidget::Moon)) projectMoonWidget(currentClock, {}, state.time.moon);
    if (state.time.requested & timeWidgetBit(TimeWidget::Glyph)) {
      const auto codepoint = glyphCodepoint(currentClock);
      const bool supported = codepoint && probe && probe(codepoint, context);
      projectGlyphWidget(currentClock, supported, {}, state.time.glyph);
    }
    state.model.notifyQueryPublication();
  }
#else
  (void)twelveHour;
  (void)probe;
  (void)context;
#endif
}
// Serialized worker, at most eight cached-image rows per tick. Close the
// reader on every tick before another Library worker can use storage.
void workCachedCover(LocalState& state) {
  if constexpr (CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS) return;
  if (!state.covers || state.openReady || !nativeCoverRoot) return;
  auto& cache = *state.covers.get();
  ++cache.tick;
  auto& index = selectedRemote() ? state.remote->index() : state.index;
  if (!cache.decoding) {
    unsigned slot = 0;
    while (slot < cache.entries.size()) {
      const auto& entry = cache.entries[slot];
      if (entry.pending || (entry.used && !entry.id && entry.retryAt && int32_t(cache.tick - entry.retryAt) >= 0))
        break;
      ++slot;
    }
    if (slot == cache.entries.size()) return;
    cache.active = slot;
    auto& entry = cache.entries[slot];
    entry.pending = false;
    entry.retryAt = 0;
    if (!index.read(entry.key, *state.openRecord) || (selectedRemote() && !storage::valid(state.openRecord->source)) ||
        !state.openRecord->path[0] || !nativeCoverRoot) {
      // Local binding can arrive after the dashboard publication (e.g. after
      // Home recreated the index). Retry at most once per 256 worker ticks.
      entry.retryAt = (cache.tick + 256) | 1;
      return;
    }
    // Reuse the native EPUB cache identity and legacy-path resolver. These
    // bounded path strings are cold intent setup, never a row/paint hot path.
    const auto root = nativeCoverRoot(state.openRecord->path.data());
    if (root.empty()) {
      entry.retryAt = (cache.tick + 256) | 1;
      return;
    }
    FsFile file;
    for (const char* suffix : {"/cover_absolute_v2.bmp", "/cover_v2.bmp", "/thumb_128x192_v2.bmp"}) {
      std::snprintf(cache.path.data(), cache.path.size(), "%s%s", root.c_str(), suffix);
      if (Storage.exists(cache.path.data())) {
        file = Storage.open(cache.path.data(), O_RDONLY);
        if (file) {
          cache.legacyTone = std::strcmp(suffix, "/cover_v2.bmp") == 0;
          break;
        }
      }
    }
    if (!file) {
      entry.retryAt = (cache.tick + 256) | 1;  // Native cache may be generated after this intent.
      return;
    }
    uint8_t header[54]{};
    bool ok = file.read(header, sizeof(header)) == sizeof(header) && header[0] == 'B' && header[1] == 'M' &&
              coverNumber(header + 14, 4) >= 40 && coverNumber(header + 14, 4) <= 124 &&
              coverNumber(header + 26, 2) == 1 && coverNumber(header + 30, 4) == 0;
    cache.offset = coverNumber(header + 10, 4);
    cache.width = coverNumber(header + 18, 4);
    const int32_t signedHeight = int32_t(coverNumber(header + 22, 4));
    cache.topDown = signedHeight < 0;
    cache.height = signedHeight == INT32_MIN ? 0 : uint32_t(signedHeight < 0 ? -signedHeight : signedHeight);
    cache.bpp = coverNumber(header + 28, 2);
    ok = ok && cache.width && cache.width <= 2048 && cache.height && cache.height <= 2048 &&
         (cache.bpp == 1 || cache.bpp == 2 || cache.bpp == 4 || cache.bpp == 8);
    cache.stride = ((cache.width * cache.bpp + 31) / 32) * 4;
    const unsigned colors = cache.bpp <= 8 ? 1u << cache.bpp : 0;
    const auto paletteAt = 14 + coverNumber(header + 14, 4);
    ok = ok && cache.offset <= 65536 && cache.stride <= cache.row.size() && paletteAt <= cache.offset &&
         cache.offset - paletteAt >= colors * 4 &&
         cache.offset + uint64_t(cache.stride) * cache.height <= file.fileSize();
    if (ok) ok = file.seekSet(paletteAt);
    for (unsigned i = 0; ok && i < colors; ++i) {
      uint8_t color[4]{};
      ok = file.read(color, 4) == 4;
      cache.palette[i] = (uint32_t(color[0]) * 29 + uint32_t(color[1]) * 150 + uint32_t(color[2]) * 77) >> 8;
      // Native legacy caches encode calibrated panel levels, not linear gray.
      // Recover their reconstruction values before the small-tile tone curve.
      if (cache.legacyTone && cache.bpp == 2)
        cache.palette[i] = uint32_t(legacyTonePalette.levels[i]) * 255 / legacyTonePalette.levels[3];
    }
    ok = file.close() && ok;
    if (!ok) {
      LOG_ERR("BSC", "Cached cover BMP invalid; using placeholder");
      return;
    }
    entry.bitmap.pixels.fill(255);
    const auto size = cover::fit(cache.width, cache.height, CoverTileWidth, CoverTileHeight);
    entry.bitmap.bitsPerPixel = 2;
    entry.bitmap.width = size.width;
    entry.bitmap.height = size.height;
    cache.line = cache.sampleLine = 0;
    cache.sums.fill(0);
    cache.decoding = true;
  }
  auto& entry = cache.entries[cache.active];
  auto file = Storage.open(cache.path.data(), O_RDONLY);
  bool ok = bool(file);
  // Eight source-row reads per tick, even for a full-size cached cover.
  const auto width = entry.bitmap.width, height = entry.bitmap.height;
  for (unsigned n = 0; ok && n < 8 && cache.line < height; ++n) {
    const uint32_t y0 = uint32_t(cache.line) * cache.height, y1 = uint32_t(cache.line + 1) * cache.height;
    const auto sy = cache.sampleLine;
    ok = file.seekSet(cache.offset + (cache.topDown ? sy : cache.height - 1 - sy) * cache.stride) &&
         file.read(cache.row.data(), cache.stride) == static_cast<int>(cache.stride);
    if (!ok) break;
    const auto wy = cover::overlap(y0, y1, sy, height);
    for (unsigned x = 0; x < width; ++x) {
      const uint32_t x0 = x * cache.width, x1 = (x + 1) * cache.width;
      uint32_t sum = 0;
      for (auto sx = x0 / width; sx < (x1 + width - 1) / width; ++sx) {
        const auto bit = sx * cache.bpp;
        const auto color = (cache.row[bit / 8] >> (8 - cache.bpp - bit % 8)) & ((1u << cache.bpp) - 1);
        sum += cache.palette[color] * cover::overlap(x0, x1, sx, width);
      }
      cache.sums[x] += sum * wy;
    }
    if (++cache.sampleLine == (y1 + height - 1) / height) {
      const auto area = cache.width * cache.height;
      for (unsigned x = 0; x < width; ++x) {
        const auto level = cover::four(cover::lift(uint8_t((cache.sums[x] + area / 2) / area)), x, cache.line);
        const auto at = cache.line * ((width + 3) / 4) + x / 4;
        const auto shift = 6 - (x % 4) * 2;
        entry.bitmap.pixels[at] = (entry.bitmap.pixels[at] & ~(3 << shift)) | (level << shift);
      }
      ++cache.line;
      cache.sampleLine = uint32_t(cache.line) * cache.height / height;
      cache.sums.fill(0);
    }
  }
  ok = file.close() && ok;
  if (!ok || cache.line == height) {
    cache.decoding = false;
    if (ok && nextCachedCover != UINT64_MAX)
      entry.id = ++nextCachedCover;
    else {
      entry.bitmap.width = entry.bitmap.height = 0;
      LOG_ERR("BSC", "Cached cover read failed");
    }
    state.model.notifyQueryPublication();
  }
}
void workLocalLibrary() {
  if (noticeDismissalPending) {
    noticeDismissalPending = false;
    if (!noticeCheckpoint || !noticeCheckpoint())
      LOG_ERR("BSA", "Notice dismissal checkpoint failed; retained for recovery");
  }
  if (!local) return;
  auto& state = *local;
  if (state.directory && state.directory->busy()) {
    const bool wasReady = state.directory->ready();
    const bool wasFailed = state.directory->failed();
    // Amortize Home's other background work, then return to input. Stop after
    // four bounded slices or 75 ms of measured work (one slice may cross it).
    uint32_t workMs = 0;
    for (unsigned n = 0; n < 4 && state.directory->busy(); ++n) {
      state.directory->tick();
      workMs += state.directory->lastSliceMs();
      if (workMs >= 75) break;
    }
    if (!wasReady && state.directory->nativeCountKnown()) {
      state.linkedCount = state.directory->nativeBooks();
      state.linkedOrdinal = state.remote->index().count();
      state.linkedReady = true;
    }
    if (wasReady != state.directory->ready() || wasFailed != state.directory->failed())
      state.model.notifyQueryPublication();
  }
  if (state.removal && state.removal->pending && bookWriterIdle()) {
    auto& work = *state.removal;
    work.pending = false;
    const storage::ScopeView scope = selectedRemote() ? storage::ScopeView{savedServer.data(), savedAccount.data()}
                                                      : storage::ScopeView{"device", "local"};
    if (work.request.action == BookRemovalAction::Preview) {
      auto& index = selectedRemote() ? state.remote->index() : state.index;
      bool found = index.read(work.request.book, *state.openRecord);
      if (found && !state.openRecord->path[0] && selectedRemote()) {
        if (!state.acquisition) state.acquisition = makeUniqueNoThrow<AcquisitionWorkspace>();
        found = state.acquisition && state.savedStatsSource &&
                state.remote->read(work.request.book, state.acquisition->row) &&
                state.savedStatsSource->localCopyClaim(scope, state.acquisition->row, *state.openRecord);
      }
      if (found && state.openRecord->path[0])
        work.published = work.engine.previewRemoval(work.request, scope, state.openRecord->path.data(),
                                                    state.openRecord->source.revision);
      else {
        work.published = {};
        work.published.owner = work.request.owner;
        work.published.book = work.request.book;
        work.published.foreground = work.request.foreground;
        work.published.operation = work.request.operation;
        work.published.outcome = BookRemovalOutcome::Blocked;
      }
    } else
      work.published = work.engine.execute(work.request, scope);
    state.model.invalidate(Invalidation::Files);
    state.model.notifyQueryPublication();
    if (work.retiring && work.published.outcome == BookRemovalOutcome::Released) state.removal.reset();
  }
  if (state.status && state.status->pending && bookWriterIdle()) {
    auto& work = *state.status;
    work.pending = false;
    if (selectedRemote() && state.acquisition && state.remote->read(work.request.book, state.acquisition->row))
      work.published =
          work.engine.execute(work.request, {savedServer.data(), savedAccount.data()}, state.acquisition->row);
    else {
      work.published = {};
      work.published.owner = work.request.owner;
      work.published.book = work.request.book;
      work.published.foreground = work.request.foreground;
      work.published.operation = work.request.operation;
      work.published.outcome = BookStatusOutcome::Error;
    }
    state.model.notifyQueryPublication();
  }
  if (state.acquisition && state.acquisition->pending) {
    auto& work = *state.acquisition;
    work.pending = false;
    auto& choices = work.choices;
    choices.availability = Availability::Unavailable;
    if (selectedRemote() && state.remote->read(choices.key, work.row)) {
      choices.availability = Availability::Ready;
      if (acquisition && !acquisition->busy() && state.savedStatsSource &&
          acquisitionSelection(choices.key, work.request) &&
          state.savedStatsSource->recoverSyncCopies(accountPresentation.ticket)) {
        DownloadStatus recovered;
        uint8_t ordinal = 0;
        if (state.savedStatsSource->recoveredDownload({savedServer.data(), savedAccount.data()}, work.row, recovered,
                                                      ordinal)) {
          work.request.ordinal = ordinal;
          work.request.action = AcquisitionAction::Start;
          acquisition->restore(work.request, recovered);
        }
      }
      for (unsigned i = 0; i < work.row.fileCount && i < work.row.files.size(); ++i) {
        const auto& file = work.row.files[i];
        if (std::strcmp(file.format.data(), "epub") ||
            (file.rendition[0] && std::strcmp(file.rendition.data(), "original")) || !file.alias[0] ||
            !file.version[0] || std::strlen(file.digest.data()) != 32)
          continue;
        auto& choice = choices.rows[choices.count++];
        std::memcpy(choice.label.data(), "EPUB", 5);
        choice.ordinal = i;
        choice.bytes = file.bytes;
        choice.bytesKnown = file.sizeKnown;
      }
    }
  }
  workCachedCover(state);
  if (state.editResult.status == LayoutEditStatus::Pending) {
    state.editResult.status =
        state.editor ? state.layout.edit(*state.editor, state.edit) : LayoutEditStatus::StorageError;
    state.wantedPage = state.edit.kind == LayoutEditKind::Reset && state.editResult.status == LayoutEditStatus::Saved
                           ? 0
                           : state.edit.page;
    if (state.editResult.status == LayoutEditStatus::Saved) {
      if (state.edit.kind == LayoutEditKind::CreatePage) state.wantedPage = state.edit.page + 1;
      if (state.edit.kind == LayoutEditKind::MovePage) state.wantedPage = state.edit.index;
    }
    state.layoutPending = true;
  }
  if (state.layoutPending) {
    state.layoutPending = false;
    if ((recoveryService && recoveryService->basic())) {
      state.wantedPage = 0;
      state.layout.projectDefault(state.page);
    } else {
      state.layout.load();
      if (!state.layout.project(state.wantedPage, state.page)) {
        LOG_ERR("BSL", "Cannot project selected Home page; retaining source and using default");
        state.wantedPage = 0;
        state.layout.projectDefault(state.page);
      }
    }
  }
  state.editResult.revision = state.page.revision;
  if (state.rescan) {
    state.rescan = false;
    auto provenance = state.index.provenance();
    ++provenance.generation;
    (void)startLocalScan(state, provenance);
  }
  if (state.resolveOpen) {
    state.resolveOpen = false;
    auto& index = selectedRemote() ? state.remote->index() : state.index;
    const bool indexed = index.read(state.openKey, *state.openRecord);
    if (indexed && !state.openRecord->path[0] && selectedRemote()) resolveSavedCopy(state.openKey, *state.openRecord);
    state.openReady = indexed && state.openRecord->path[0] && Storage.exists(state.openRecord->path.data());
    state.openResult.state = state.openReady ? NativeOpenState::Resolved : NativeOpenState::Missing;
    if (!state.openReady) {
      LOG_ERR("BSI", "Indexed file unavailable; scheduling bounded device-index refresh");
      state.model.invalidate(Invalidation::Files);
      state.rescan = true;
      if (state.query) {
        state.query->worker.invalidate();
        state.queryChanged = true;
      }
    }
  }
  if (state.detail && state.detail->requested && !(state.status && state.status->pending) &&
      !(state.removal && state.removal->pending)) {
    auto& workspace = *state.detail;
    workspace.requested = false;
    auto& out = workspace.published;
    out = {};
    const auto& request = workspace.pending;
    out.request = request.request;
    out.owner = request.owner;
    out.revision = request.revision + 1;
    out.pages = 2;
    out.page = request.page;
    out.operation = request.operation;
    out.book.key = request.book;
    auto& index = selectedRemote() ? state.remote->index() : state.index;
    if (request.owner.owner != accountPresentation.ticket.owner ||
        request.owner.epoch != accountPresentation.ticket.epoch || !index.summary(request.book, out.book) ||
        !index.read(request.book, *state.openRecord)) {
      LOG_ERR("BSD", "Detail book is unavailable or retired");
      out.availability = Availability::Unavailable;
    } else {
      out.availability = Availability::Ready;
      if (!state.openRecord->path[0] && selectedRemote() && bookWriterIdle())
        resolveSavedCopy(request.book, *state.openRecord);
      out.canOpen = state.openRecord->path[0] && Storage.exists(state.openRecord->path.data());
      out.canRemove = out.canOpen;
      out.online = selectedRemote() && savedCatalogOnline;
      out.canDownload = selectedRemote() && state.savedStatsSource && state.savedStatsSource->capabilities().delivery;
      out.scene = out.page     ? DetailScene::Metadata
                  : out.online ? (out.canOpen ? DetailScene::Local : DetailScene::Remote)
                               : (out.canOpen ? DetailScene::Offline : DetailScene::OfflineRemote);
      if (selectedRemote() && savedLastCheckUtc && currentClock.hasDateTime() &&
          uint64_t(currentClock.utcSeconds) >= savedLastCheckUtc) {
        out.savedAgeKnown = true;
        out.savedAgeDays = std::min<uint64_t>(65535, (uint64_t(currentClock.utcSeconds) - savedLastCheckUtc) / 86400);
      }
      out.progressKnown = out.book.readingKnown && out.book.pages;
      if (out.progressKnown) out.percent = std::min<uint64_t>(100, uint64_t(out.book.page) * 100 / out.book.pages);
      if (selectedRemote() && state.remote->read(request.book, workspace.catalog)) {
        const auto& row = workspace.catalog;
        if (row.authorCount) out.author = row.authors[0];
        out.series = row.series;
        out.sequence = row.sequence;
        out.seriesKey = row.seriesAlias;
        // Basic metadata is saved offline. Detail URL is never description.
        ReadingStatus saved = ReadingStatus::Unknown;
        if (bookWriterIdle()) savedBookStatus(row, saved);
        switch (row.reading) {
          case CatalogReading::Unstarted:
            out.status = QueryShow::Unread;
            break;
          case CatalogReading::InProgress:
            out.status = QueryShow::Reading;
            break;
          case CatalogReading::Finished:
            out.status = QueryShow::Finished;
            break;
          case CatalogReading::WantToRead:
            out.status = QueryShow::WantToRead;
            break;
          case CatalogReading::Rereading:
            out.status = QueryShow::Rereading;
            break;
          case CatalogReading::OnHold:
            out.status = QueryShow::OnHold;
            break;
          case CatalogReading::Abandoned:
            out.status = QueryShow::Abandoned;
            break;
          default:
            out.status = QueryShow::Unknown;
            break;
        }
        switch (saved) {
          case ReadingStatus::Unread:
            out.status = QueryShow::Unread;
            break;
          case ReadingStatus::Reading:
            out.status = QueryShow::Reading;
            break;
          case ReadingStatus::Finished:
            out.status = QueryShow::Finished;
            break;
          case ReadingStatus::OnHold:
            out.status = QueryShow::OnHold;
            break;
          case ReadingStatus::Abandoned:
            out.status = QueryShow::Abandoned;
            break;
          case ReadingStatus::Rereading:
            out.status = QueryShow::Rereading;
            break;
          case ReadingStatus::WantToRead:
            out.status = QueryShow::WantToRead;
            break;
          default:
            break;
        }
        out.canStatus = state.savedStatsSource && state.savedStatsSource->capabilities().bookStatus &&
                        out.status != QueryShow::Unknown;
        if (row.fractionKnown) {
          out.progressKnown = true;
          out.percent = std::min(100.0, std::max(0.0, row.fraction * 100));
        }
      }
    }
    if (out.availability == Availability::Ready && state.status &&
        (request.action == DetailAction::MarkRead || request.action == DetailAction::MarkUnread ||
         request.action == DetailAction::Undo || request.action == DetailAction::Retry)) {
      const auto result = state.status->published;
      if (result.foreground == request.request && result.operation == request.operation &&
          result.book == request.book && result.owner.owner == request.owner.owner &&
          result.owner.epoch == request.owner.epoch) {
        out.token = result.token;
        out.canUndo = result.canUndo;
        if (result.outcome == BookStatusOutcome::Saved)
          out.scene = DetailScene::Status;
        else if (result.outcome == BookStatusOutcome::Undone)
          out.scene = out.online ? (out.canOpen ? DetailScene::Local : DetailScene::Remote)
                                 : (out.canOpen ? DetailScene::Offline : DetailScene::OfflineRemote);
        else if (result.outcome == BookStatusOutcome::Stale)
          out.scene = DetailScene::UndoStale;
        else
          out.scene = DetailScene::StatusError;
      }
    }
    if (out.availability == Availability::Ready && state.removal &&
        (request.action == DetailAction::PreviewRemoval || request.action == DetailAction::Remove)) {
      const auto result = state.removal->published;
      if (result.foreground == request.request && result.operation == request.operation &&
          result.book == request.book && result.owner.owner == request.owner.owner &&
          result.owner.epoch == request.owner.epoch) {
        out.token = result.token;
        if (result.outcome == BookRemovalOutcome::Ready)
          out.scene = DetailScene::Remove;
        else if (result.outcome == BookRemovalOutcome::Removed) {
          out.scene = DetailScene::Removed;
          out.canOpen = out.canRemove = false;
        } else if (result.outcome == BookRemovalOutcome::Blocked || result.outcome == BookRemovalOutcome::Stale)
          out.scene = DetailScene::RemoveBlocked;
        else
          out.scene = DetailScene::RemoveError;
      }
    }
  }
  const bool scanning = state.worker.busy();
  if (scanning && !state.worker.tick() && state.source) state.source->close();
  if (scanning && !state.worker.busy()) {
    if (state.source) state.source->close();
    state.source.reset();
    state.requested =
        state.pending.count != 0 || state.pending.personalWidgets || (BOOKSYNC_WIDGET_DUST && state.pending.dust);
  }
  if (selectedRemote() && state.remote->index().ready() && !scanning && !state.openReady && !state.linkedReady &&
      !state.linkedFailed && !(state.directory && !state.directory->ready() && !state.directory->failed())) {
    auto& store = *state.remote;
    auto& index = store.index();
    // One read lease per slice, released before returning to input: reopening
    // the index and pack for every row cost ~31 SD ops/row and held Home or
    // Library for ~200 ms per 16 rows (20+ s after a Full refresh landed).
    const bool lease = !store.readsRetained() && store.retainReads();
    for (unsigned n = 0; n < 16 && state.linkedOrdinal < index.count(); ++n, ++state.linkedOrdinal) {
      if (!index.read({index.provenance(), state.linkedOrdinal}, *state.openRecord)) {
        LOG_ERR("BSC", "Linked catalog count interrupted");
        state.linkedFailed = true;
        break;
      }
      if (storage::valid(state.openRecord->source) && state.openRecord->path[0] &&
          Storage.exists(state.openRecord->path.data()))
        ++state.linkedCount;
    }
    if (lease && !store.retainReads(false)) {
      LOG_ERR("BSC", "Linked catalog reader release failed");
      state.linkedFailed = true;
    }
    if (!state.linkedFailed && state.linkedOrdinal == index.count()) {
      state.linkedReady = true;
      state.model.notifyQueryPublication();
    }
  }
  if (state.requested) {
    state.requested = false;
    state.routeWanted = (BOOKSYNC_WIDGET_NEXT_STOP && state.pending.nextStop) && !state.page.textOnly;
    state.routeRevision = UINT64_MAX;
    if (!state.routeWanted) state.route.clear();
    if (((BOOKSYNC_WIDGET_STATS ? state.pending.statsWidgets : 0) || (BOOKSYNC_WIDGET_BUDDY && state.pending.buddy)) &&
        !state.page.textOnly && accountPresentation.ticket.epoch <= UINT32_MAX) {
      // <=30 KiB allocated once per Home lifetime, never on paint or C3. Fixed
      // F39 calendar/accumulator buffers cannot fit on the main-loop stack.
      if (!state.stats) {
        state.stats = makeUniqueNoThrow<StatsWorker>();
        if (BOOKSYNC_WIDGET_STATS && state.stats)
          LOG_INF("BSW", "Stats workspace bounded allocation: %u bytes", unsigned(sizeof(StatsWorker)));
      }
      if (!state.stats)
        LOG_ERR("BSW", "Cannot allocate stats workspace (%u bytes)", unsigned(sizeof(StatsWorker)));
      else {
        auto provenance = state.index.provenance();
        provenance.owner = accountPresentation.ticket.owner;
        provenance.accountEpoch = uint32_t(accountPresentation.ticket.epoch);
        state.stats->begin((BOOKSYNC_WIDGET_STATS ? state.pending.statsWidgets : 0), provenance, currentClock,
                           state.savedStatsSource, (BOOKSYNC_WIDGET_BUDDY && state.pending.buddy));
      }
    }
    if (!(BOOKSYNC_WIDGET_STATS ? state.pending.statsWidgets : 0) && !(BOOKSYNC_WIDGET_BUDDY && state.pending.buddy) &&
        state.stats)
      state.stats->retire();
    if ((BOOKSYNC_WIDGET_ACHIEVEMENTS && state.pending.achievements) && !state.page.textOnly) {
      if (!state.achievements) state.achievements = makeUniqueNoThrow<AchievementsWorker>();
      if (BOOKSYNC_WIDGET_ACHIEVEMENTS && state.achievements)
        state.achievements->begin();
      else
        LOG_ERR("BSAW", "Cannot allocate saved award projection");
    } else
      state.achievements.reset();
    state.dustPending = (BOOKSYNC_WIDGET_DUST && state.pending.dust);
    if (!state.dustPending) state.dust.reset();
    state.personalPending =
        (BOOKSYNC_WIDGET_HIGHLIGHT || BOOKSYNC_WIDGET_YEAR_AGO) && state.pending.personalWidgets != 0;
    if (!state.personalPending) state.personal.reset();
#if BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_MOON || BOOKSYNC_WIDGET_GLYPH
    state.time.requested =
        state.page.textOnly
            ? 0
            : ((BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_MOON || BOOKSYNC_WIDGET_GLYPH) ? state.pending.timeWidgets
                                                                                        : 0);
    state.timeMinute = -1;
#endif
    if (!state.pending.syncWidget || state.page.textOnly) state.sync = {};
    if (!((BOOKSYNC_WIDGET_LIGHT || BOOKSYNC_WIDGET_QUICK_CONTROLS) ? state.pending.deviceWidgets : 0) ||
        state.page.textOnly)
      state.deviceCards = {};
    state.batteryPending = (BOOKSYNC_WIDGET_BATTERY && state.pending.battery) && !state.page.textOnly;
    if (!state.batteryPending) {
      state.battery.reset();
      state.batteryValue.clear();
    }
    state.wordLookup = 0;
    if ((BOOKSYNC_WIDGET_WORD && state.pending.word) && !state.page.textOnly) {
      // One optional <=4-KiB Home-lifetime worker; native decoder buffers cannot fit on task stacks.
      if (!state.word) state.word = makeUniqueNoThrow<LocalWordState>();
      if (!state.word)
        LOG_ERR("BSW", "Cannot allocate word workspace (%u bytes)", unsigned(sizeof(LocalWordState)));
      else {
        state.word->source.begin();
        state.word->worker.begin(state.word->source.ports(), currentClock, wordLookupEnabled);
      }
    } else
      state.word.reset();
    publishBuddy(state);
    if (state.progress && !shellLibrary().lastPath.empty())
      state.progress->apply({savedServer.data(), savedAccount.data()}, {}, shellLibrary().lastPath,
                            shellLibrary().lastBook);
    state.model.setContinue(shellLibrary().lastBook, shellLibrary().available, nullptr, shellLibrary().lastPath);
    if constexpr (BOOKSYNC_WIDGET_LIBRARY) {
      for (uint8_t i = 0; i < state.pending.count; ++i)
        if (state.pending.windows[i].source == WindowSource::LibrarySummary) {
          // Only a visible Library card requests capacity. HAL serializes access;
          // the SDK caches the cluster count for 20 seconds. Never query in paint.
          const auto total = Storage.totalBytes();
          state.model.setLocalStorage(total, total ? Storage.usedBytes() : UINT64_MAX);
          break;
        }
    }
    state.model.materializeBatch(state.pending);
    // One failed widget must not suppress the native position overlay for its
    // ready siblings. beginHistory still checks exact native scope/identity.
    if (state.index.ready() && state.history.start()) state.model.beginHistory(state.history.source());
  }
  if (BOOKSYNC_WIDGET_NEXT_STOP && state.routeWanted &&
      state.routeRevision != reader::chapterCapture().value().revision) {
    const auto& capturedRoute = reader::chapterCapture().value();
    projectNextStopWidget(capturedRoute, {}, state.route);
    state.routeRevision = capturedRoute.revision;
    state.model.notifyQueryPublication();
  }
  if (BOOKSYNC_WIDGET_BATTERY && state.batteryPending) {
    state.batteryPending = false;
    // Optional <=3-KiB Home workspace contains analysis/codec state, never a task-stack object.
    if (!state.battery) state.battery = makeUniqueNoThrow<BatteryWorker>();
    if (!state.battery)
      LOG_ERR("BSBT", "Cannot allocate battery workspace (%u bytes)", unsigned(sizeof(BatteryWorker)));
    else
      state.battery->begin(batteryDirectory.data(), currentClock, devices && devices->snapshot().light.supported);
    updateBatteryPublication(state, true);
  }
  if ((BOOKSYNC_WIDGET_BATTERY && state.pending.battery) && !state.page.textOnly) {
    const bool changed = state.battery && state.battery->tick();
    updateBatteryPublication(state, changed);
  }
  if (BOOKSYNC_WIDGET_ACHIEVEMENTS && state.achievements &&
      state.achievements->tick(state.savedStatsSource, accountPresentation.ticket, currentClock))
    state.model.notifyQueryPublication();
  if ((BOOKSYNC_WIDGET_STATS || BOOKSYNC_WIDGET_BUDDY) && state.stats && state.stats->tick(currentClock)) {
    publishBuddy(state);
    state.model.notifyQueryPublication();
  }
  if (BOOKSYNC_WIDGET_WORD && state.word && state.word->worker.tick()) state.model.notifyQueryPublication();
  if (state.catalogSourcesPending && state.listPage) {
    state.catalogSourcesPending = false;
    state.model.materializeSavedLists({state.pendingCatalogSources.offset, LibraryBytes, CatalogSourceRows},
                                      *state.listPage);
    auto& out = state.catalogSources;
    for (auto& entry : out.rows) entry = {};
    out.requestId = state.pendingCatalogSources.requestId;
    out.provenance = state.listPage->provenance;
    out.publication = state.listPage->publication;
    out.total = state.listPage->total;
    out.count = state.listPage->count;
    out.hasMore = state.listPage->hasMore;
    const auto status = state.listPage->state;
    out.availability = status == CollectionWidgetState::Ready || status == CollectionWidgetState::Empty
                           ? Availability::Ready
                       : status == CollectionWidgetState::NotSaved    ? Availability::NotSaved
                       : status == CollectionWidgetState::Unsupported ? Availability::Unsupported
                       : status == CollectionWidgetState::Off         ? Availability::Unsupported
                                                                      : Availability::Unavailable;
    for (uint8_t i = 0; i < out.count; ++i) {
      const auto& item = state.listPage->entries[i];
      out.rows[i].title = item.name;
      out.rows[i].books = {item.books, item.booksKnown ? Availability::Ready : Availability::NotSaved};
      if (!state.model.savedListScope(item.key, out.rows[i].key)) {
        LOG_ERR("BSWS", "Saved-list source scope retired");
        for (auto& entry : out.rows) entry = {};
        out.count = 0;
        out.total = 0;
        out.provenance = {};
        out.hasMore = false;
        out.availability = Availability::NotSaved;
        break;
      }
    }
  }

  if (state.model.historyBusy()) state.model.historyTick(DeviceIndex::Batch);
  if ((BOOKSYNC_WIDGET_HIGHLIGHT || BOOKSYNC_WIDGET_YEAR_AGO) && !state.worker.busy() && state.personalPending) {
    state.personalPending = false;
    if (!state.personal) {
      // Optional requested-Home workspace <=16 KiB plus source's bounded 80 KiB
      // index. Both exceed the task stack and are released before reader entry.
      state.personal = makeUniqueNoThrow<PersonalWorker>(state.index);
      if (!state.personal) LOG_ERR("BSP", "Cannot allocate personal worker");
    }
    if (state.personal) state.personal->begin(state.pending.personalWidgets, state.pending.personalPick, currentClock);
    state.model.notifyQueryPublication();
  }
  if ((BOOKSYNC_WIDGET_HIGHLIGHT || BOOKSYNC_WIDGET_YEAR_AGO) && !state.worker.busy() && state.personal &&
      state.personal->busy()) {
    state.personal->tick();
    if (!state.personal->busy()) state.model.notifyQueryPublication();
  }
  if (BOOKSYNC_WIDGET_DUST && !state.worker.busy() && state.dustPending) {
    state.dustPending = false;
    if (!state.dust) {
      // Optional <=24 KiB fixed eligibility/ranking buffers exceed the stack.
      // Released with Home; no per-row catalog allocation or X3 workspace.
      state.dust = makeUniqueNoThrow<DustWorker>(
          state.index, storage::PublishPaths{"/.booksync/dust.journal", "/.booksync/dust.journal.tmp",
                                             "/.booksync/dust.journal.bak"});
      if (!state.dust) LOG_ERR("BSDU", "Cannot allocate local eligibility worker");
    }
    if (BOOKSYNC_WIDGET_DUST && state.dust) state.dust->begin(dustSource ? dustSource() : nullptr, currentClock);
    state.model.notifyQueryPublication();
  }
  if (BOOKSYNC_WIDGET_DUST && !state.worker.busy() && state.dust && state.dust->tick(currentClock))
    state.model.notifyQueryPublication();
  if (state.shelves && state.shelves->stage == 0 && selectedRemote() && !state.openReady) {
    auto& out = *state.shelves;
    auto& index = state.remote->index();
    out.provenance = index.provenance();
    out.total = index.count();
    out.availability = Availability::Ready;
    out.stale = !savedCatalogOnline;
    out.bytes = sizeof(LibraryWindow) - sizeof(BookRow) * LibraryRows;
    for (unsigned n = 0; n < 2; ++n) {
      out.windows[n].request = state.pending.windows[n];
      out.windows[n].total = index.count();
      out.windows[n].bytes = sizeof(WindowSpan);
      out.windows[n].availability = Availability::Ready;
      out.windows[n].stale = out.stale;
    }
    // A frozen, evenly spread catalog sample, salted by the published generation.
    // It is discovery, never a fabricated recommendation or server ranking.
    auto& discover = out.windows[0];
    const uint32_t count =
        std::min<uint32_t>(index.count(), std::min<uint16_t>(CatalogShelves::ShelfRows, discover.request.limit));
    const uint32_t seed = index.provenance().generation * 2654435761u ^ uint32_t(index.provenance().owner);
    for (uint32_t i = 0; i < count; ++i) {
      const auto rank = (seed % index.count() + i * index.count() / count) % index.count();
      const BookKey key{index.provenance(), rank};
      if (!index.summary(key, out.rows[out.count]) || !index.read(key, *state.openRecord)) {
        out.availability = discover.availability = Availability::Unavailable;
        break;
      }
      out.fileAvailability[out.count] = storage::valid(state.openRecord->source) && state.openRecord->path[0] &&
                                                Storage.exists(state.openRecord->path.data())
                                            ? FileAvailability::OnCard
                                            : FileAvailability::ServerOnly;
      ++out.count;
      ++discover.count;
      discover.bytes += sizeof(BookRow);
      out.bytes += sizeof(BookRow);
    }
    if (state.query) {
      auto& request = state.query->worker.stagedRequest();  // Fresh workspace: default request.
      request.requestId = ++state.queryRequestId;
      request.limit = std::min<uint16_t>(CatalogShelves::ShelfRows, out.windows[1].request.limit);
      request.filter.sort = QuerySort::Added;
      request.filter.descending = true;
      state.query->source.directory(state.directory.get());
      state.query->worker.start(request);
      out.stage = 1;
    } else {
      // No scan workspace: Discover stands alone; Recently added says so.
      out.windows[1].first = out.count;
      out.availability = out.windows[1].availability = Availability::Unavailable;
      out.stage = 2;
      logShelvesSettled(out);
      state.queryChanged = true;
    }
  }
  if (state.query && state.query->worker.busy()) {
    state.query->worker.tick();
    if (!state.query->worker.busy()) state.queryChanged = true;
  }
  if (state.shelves && state.shelves->stage == 1 && (!state.query || !state.query->worker.busy())) {
    auto& out = *state.shelves;
    auto& result = out.recent;
    if (state.query)
      state.query->worker.copyResult(result);
    else
      result.availability = Availability::Unavailable;  // Workspace retired mid-scan.
    auto& recent = out.windows[1];
    recent.first = out.count;
    recent.availability = result.availability;
    if (result.availability == Availability::Ready && result.provenance == out.provenance) {
      for (uint16_t i = 0; i < result.count && i < CatalogShelves::ShelfRows && out.count < out.rows.size(); ++i) {
        out.rows[out.count] = result.entries[i].book;
        out.fileAvailability[out.count] =
            result.entries[i].onDevice == QueryTruth::Yes ? FileAvailability::OnCard : FileAvailability::ServerOnly;
        ++out.count;
        ++recent.count;
        recent.bytes += sizeof(BookRow);
        out.bytes += sizeof(BookRow);
      }
    } else {
      out.availability = recent.availability = Availability::Unavailable;
    }
    result.clear();
    out.stage = 2;
    logShelvesSettled(out);
    state.query.reset();  // Release the scan workspace before the dashboard rests.
    state.queryChanged = true;
  }
  if (state.queryChanged) {
    state.queryChanged = false;
    state.model.notifyQueryPublication();
    if (state.shelves && state.shelves->stage == 2) state.shelves->publication = state.model.subscribe().sequence;
  }
}
bool takeIndexedOpenRequest(std::string& path) {
  if (!local || !local->openReady) return false;
  local->openReady = false;
  const auto& index = selectedRemote() ? local->remote->index() : local->index;
  if (local->openKey.provenance != index.provenance()) return false;
  // One user-initiated navigation string, copied into ActivityManager ownership.
  path = local->openRecord->path.data();
  return true;
}
void invalidateLocalCapture() {
  if (dustChanged) dustChanged();
  if (local) {
    local->model.invalidate(Invalidation::Capture);
    if (local->query) {
      local->query->worker.invalidate();
      local->queryChanged = true;
    }
    if (local->personal) local->personal->retire();
    if (local->dust) local->dust->retire();
    local->dustPending = local->pending.dust;
    local->requested = local->pending.count != 0 || local->pending.personalWidgets || local->pending.dust;
  }
}
}  // namespace booksync

namespace booksync {
void reloadOwnedSettings() {
  if (!local) return;
  local->wantedPage = 0;
  local->layoutPending = true;
  local->edit = {};
  local->editResult = {};
  local->layout.load();
  local->layout.projectDefault(local->page);
}
}  // namespace booksync
