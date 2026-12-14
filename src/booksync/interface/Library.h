#pragma once
#include "Capabilities.h"
#include "Commands.h"
#include "Models.h"
#include "booksync/interface/AccountForm.h"
#include "booksync/interface/AccountView.h"
#include "booksync/interface/Achievements.h"
#include "booksync/interface/BatteryWidget.h"
#include "booksync/interface/BookDetail.h"
#include "booksync/interface/BookRemoval.h"
#include "booksync/interface/BookStatus.h"
#include "booksync/interface/Buddy.h"
#include "booksync/interface/CardControls.h"
#include "booksync/interface/CatalogView.h"
#include "booksync/interface/Clock.h"
#include "booksync/interface/Connections.h"
#include "booksync/interface/Covers.h"
#include "booksync/interface/Device.h"
#include "booksync/interface/DeviceWidgets.h"
#include "booksync/interface/Downloads.h"
#include "booksync/interface/Dust.h"
#include "booksync/interface/FontAssets.h"
#include "booksync/interface/HomeLayout.h"
#include "booksync/interface/LayoutEdit.h"
#include "booksync/interface/NativeOpen.h"
#include "booksync/interface/NextStop.h"
#include "booksync/interface/PersonalWidgets.h"
#include "booksync/interface/Queries.h"
#include "booksync/interface/ReaderTools.h"
#include "booksync/interface/Recovery.h"
#include "booksync/interface/Reminders.h"
#include "booksync/interface/SavedChanges.h"
#include "booksync/interface/Series.h"
#include "booksync/interface/SeriesFlow.h"
#include "booksync/interface/SettingsControls.h"
#include "booksync/interface/SettingsSecurity.h"
#include "booksync/interface/Sleep.h"
#include "booksync/interface/StatsWidgets.h"
#include "booksync/interface/StorageStatus.h"
#include "booksync/interface/SyncWidget.h"
#include "booksync/interface/TimeWidgets.h"
#include "booksync/interface/Updates.h"
#include "booksync/interface/Word.h"

namespace booksync {
// UI reads bounded published values. No scans, writes, parsing or transport in
// snapshot(). submit() reports acceptance only; it never proves remote delivery.
class Library {
 public:
  virtual ~Library() = default;
  virtual Capabilities capabilities() const = 0;
  virtual StorageStatus storageStatus() const { return {}; }
  virtual RecoveryView recoveryView() const { return {}; }
  virtual RecoveryView openRecovery(RecoveryScene) { return {}; }
  virtual CommandStatus recoveryAction(RecoveryRequest) { return CommandStatus::Unavailable; }
  virtual void retireRecovery(uint32_t) {}
  virtual bool recoveryNoticePending() const { return false; }
  virtual RecoveryScene recoveryNotice() const { return RecoveryScene::FirstRun; }

  virtual void remindersList(ReminderList& out) const { out.clear(); }
  virtual ReminderResult remindersMutate(const ReminderMutation&) { return {}; }
  virtual bool reminderSleepAvailable() const { return false; }
  virtual bool remindersRetry() { return false; }
  virtual ReminderResult remindersResult() const { return {}; }
  virtual ReminderEvents remindersEvents() const { return {}; }
  virtual bool remindersDue(ReminderDue& out) const {
    (void)out;
    return false;
  }
  virtual ReminderResult remindersClaim(const ReminderDue&, uint64_t) { return {}; }
  virtual ReminderResult remindersRespond(uint64_t, uint64_t, ReminderAction) { return {}; }
  virtual void remindersRetire(uint64_t) {}
  virtual ReminderPresentation remindersPresentation(ReminderClaim) const { return {}; }
  virtual void remindersActivity(ReminderActivity) {}
  virtual ReminderAuthorization remindersAuthorize(ReminderClaim) { return {}; }
  virtual uint64_t openConnections(bool = false) { return 0; }
  virtual uint64_t connectionsRevision() const { return 0; }
  virtual void readConnections(ConnectionView& out) const { out.clear(); }
  virtual CommandStatus connectionCommand(ConnectionCommand, ConnectionEntry& entry) {
    entry.clear();
    return CommandStatus::Unavailable;
  }
  virtual void retireConnections(uint64_t) {}
  virtual void connectionsPainted(uint64_t, uint64_t) {}
  virtual SavedChangesView savedChanges() const { return {}; }
  virtual CommandStatus savedChangesAction(SavedChangesRequest) { return CommandStatus::Unavailable; }
  virtual CatalogPreparation catalogPreparation() const { return {}; }
  virtual Snapshot snapshot() const = 0;
  virtual UpdateView updateView() const { return {}; }
  virtual bool updateCommand(UpdateRequest) { return false; }
  virtual SleepView sleepView() const { return {}; }
  virtual void readPersonalWidgets(PersonalWidgetBatch& out) const { out.clear(); }
  virtual void readAchievements(AchievementWidget& out) const { out.clear(); }
  virtual void readDust(DustWidget& out) const { out.clear(); }
  virtual bool nextDust(uint64_t) { return false; }
  virtual ClockStatus clockStatus() const { return {}; }
  virtual void readDeviceWidgets(DeviceWidgetBatch& out) const { out = {}; }
  virtual bool requestDeviceStatus() { return false; }
  virtual DeviceSnapshot deviceStatus() const { return {}; }
  virtual void readReaderTools(ReaderToolsView& out) const { out = {}; }
  virtual CommandStatus readerToolAction(ReaderToolRequest) { return CommandStatus::Unavailable; }
  virtual FontAssetsView fontAssetsView() const { return {}; }
  virtual CommandStatus fontAssetAction(FontAssetRequest) { return CommandStatus::Unavailable; }
  virtual CardView cardControlView() const { return {}; }
  virtual CommandStatus cardControlAction(CardRequest) { return CommandStatus::Unavailable; }
  virtual SecurityView settingsSecurityView() const { return {}; }
  virtual CommandStatus settingsSecurityAction(SecurityRequest) { return CommandStatus::Unavailable; }
  virtual SettingsControlView settingsControlView() const { return {}; }
  virtual CommandStatus saveSettingsControl(SettingsControlRequest) { return CommandStatus::Unavailable; }
  virtual void retireSettingsControl(uint64_t) {}
  virtual DeviceResult deviceResult() const { return {}; }
  virtual CommandStatus deviceCommand(DeviceCommand) { return CommandStatus::Unavailable; }
  virtual SyncStatus syncStatus() const { return SyncStatus::Idle; }
  virtual SyncWidget syncWidget() const { return {}; }
  virtual void readTimeWidgets(TimeWidgetBatch& out) const { out = {}; }
  virtual AccountView accountView() const { return {}; }
  virtual CommandStatus accountAction(AccountFormRequest) { return CommandStatus::Unavailable; }
  virtual void readAccountForm(AccountFormView& out) const { out = {}; }
  virtual CommandStatus submitAccount(AccountFormRequest, AccountEntry& entry) {
    entry.clear();
    return CommandStatus::Unavailable;
  }
  virtual CommandStatus selectService(ServiceSelection) { return CommandStatus::Unavailable; }
  // Called outside paint; one pending visible window, repeated requests coalesce.
  virtual bool requestWindow(WindowRequest) { return false; }
  virtual bool requestBatch(WindowBatchRequest) { return false; }
  // Selection is a saved book key and manifest ordinal; path/identity/transport
  // resolution remains private. UI may poll cached values outside paint and
  // retire its F12 delivery when leaving the originating view.
  virtual CommandStatus bookRemoval(BookRemovalRequest) { return CommandStatus::Unavailable; }
  virtual BookRemovalResult bookRemovalResult() const { return {}; }
  virtual CommandStatus bookStatus(BookStatusRequest) { return CommandStatus::Unavailable; }
  virtual BookStatusResult bookStatusResult() const { return {}; }
  virtual CommandStatus download(BookKey, uint8_t) { return CommandStatus::Unavailable; }
  virtual DownloadStatus downloadStatus(uint64_t) const { return {}; }
  virtual CommandStatus resumeDownload(uint64_t) { return CommandStatus::Unavailable; }
  virtual CommandStatus cancelDownload(uint64_t) { return CommandStatus::Unavailable; }
  virtual bool requestQuery(const QueryRequest&) { return false; }
  virtual void retireQuery(uint64_t) {}
  virtual void readBookList(WindowRequest, uint64_t requestId, CompactQueryResult& out) const {
    out.clear();
    out.requestId = requestId;
    out.availability = Availability::Unsupported;
  }
  virtual void readQuery(QueryResult& out) const {
    out.clear();
    out.availability = Availability::Unsupported;
  }
  // The same published query page, copied into a five-row text-only page. A
  // settled selection larger than the page reads as Unavailable.
  virtual void readCompactQuery(CompactQueryResult& out) const {
    out.clear();
    out.availability = Availability::Unsupported;
  }
  // Worker-owned next-N selection. Unregistered providers fail closed; callers
  // never reconstruct selection by scanning their partial visible windows.
  virtual bool requestSeries(SeriesRequest) { return false; }
  virtual void readSeries(SeriesPlanView& out) const {
    out.clear();
    out.availability = Availability::Unsupported;
  }
  // Sole worker owns manifests, frozen choices, admission and queue execution.
  virtual CommandStatus seriesAction(const SeriesFlowRequest&) { return CommandStatus::Unavailable; }
  virtual void readSeriesFlow(SeriesFlowView& out) const { out.clear(); }
  virtual CommandStatus searchSeries(std::array<char, 64>) { return CommandStatus::Unavailable; }
  // Post-paint intent; cached reference/bitmap reads perform no filesystem or decode work.
  virtual CommandStatus requestCover(BookKey) { return CommandStatus::Unavailable; }
  virtual CoverReference coverReference(BookKey) const { return {}; }
  virtual bool readCover(CoverReference, CoverBitmap& out) const {
    out = {};
    return false;
  }
  // Optional cached four-level view; monochrome providers remain compatible.
  virtual bool readGrayscaleCover(CoverReference ref, CoverBitmap& out) const { return readCover(ref, out); }
  virtual CommandStatus browseCatalog(CatalogRoute) { return CommandStatus::Unavailable; }
  virtual bool requestListBooks(const QueryRequest&, ListKey) { return false; }
  virtual CommandStatus anotherDiscover() { return CommandStatus::Unavailable; }
  virtual CommandStatus browseSource(WindowSource) { return CommandStatus::Unavailable; }
  virtual void retireOpen(BookKey) {}
  virtual CommandStatus showBook(BookKey key) { return open(key); }
  // F36 cached presentation projections. Dispatch/request methods run outside paint.
  virtual CatalogSummary catalogSummary() const { return {}; }
  virtual bool requestCatalogSources(CatalogSourceRequest) { return false; }
  virtual void readCatalogSources(CatalogSources& out) const {
    out = {};
    out.availability = Availability::Unsupported;
  }
  virtual void readDownloadChoices(BookKey, DownloadChoices& out) const { out = {}; }
  virtual DownloadStatus bookDownloadStatus(BookKey) const { return {}; }
  virtual CommandStatus connectForDownload(BookKey) { return CommandStatus::Unavailable; }
  // Foreground-owned bounded detail page. Requests queue worker work; reads are cached.
  virtual CommandStatus detailAction(DetailRequest) { return CommandStatus::Unsupported; }
  virtual DetailCore detailCore() const { return {}; }
  virtual BookRow detailBookRow() const { return {}; }
  virtual DetailTextSlice detailText(DetailTextField, uint8_t) const { return {}; }
  virtual DetailFile detailFile(uint8_t) const { return {}; }
  // Retire auto-open eligibility and held Undo; durable transfers may continue.
  virtual void retireBookDetail(uint64_t) {}
  virtual CommandStatus showBookDetails(BookKey) { return CommandStatus::Unavailable; }
  virtual CommandStatus showCatalogSeries(std::array<char, 64>) { return CommandStatus::Unavailable; }
  virtual CommandStatus showCatalogFilter() { return CommandStatus::Unavailable; }
  virtual CommandStatus showDownloadAccount() { return submit(Intent::OpenAccount); }
  virtual NativeOpenResult nativeOpenResult() const { return {}; }
  virtual CommandStatus open(BookKey) { return CommandStatus::Unavailable; }
  virtual LibraryWindow window() const { return {}; }
  virtual void readWindow(LibraryWindow& out) const { out = window(); }
  virtual void readBatteryWidget(BatteryWidgetValue& out) const { out.clear(); }
  virtual void readWordWidget(WordWidget& out) const { out.clear(); }
  virtual CommandStatus lookupWord(uint64_t) { return CommandStatus::Unavailable; }
  virtual void readBuddyWidget(BuddyWidget& out) const { out.clear(); }
  virtual void readStatsWidgets(StatsWidgetBatch& out) const {
    out.requested = (1u << StatsWidgetCount) - 1;
    for (unsigned i = 0; i < StatsWidgetCount; ++i) {
      out.cards[i].clear();
      out.cards[i].state = StatsCardState::Unsupported;
    }
  }
  virtual void readNextStopWidget(NextStopWidget& out) const {
    out.clear();
    out.state = RouteCardState::Unsupported;
  }
  virtual HomePage homePage() const { return {}; }
  virtual bool requestHomePage(uint8_t) { return false; }
  virtual CommandStatus editLayout(LayoutEdit) { return CommandStatus::Unavailable; }
  virtual LayoutPreview previewLayout(HomePage, uint8_t, LayoutStep) const { return {}; }
  virtual LayoutEditResult layoutEditResult() const { return {}; }
  virtual Subscription subscribe() const { return {}; }
  virtual bool changed(Subscription) const { return false; }

  virtual CommandStatus submit(Intent intent) = 0;
};
}  // namespace booksync
