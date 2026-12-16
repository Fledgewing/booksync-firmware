// SPDX-License-Identifier: GPL-3.0-or-later
#include "LibrarySync.h"

#include <Arduino.h>
#include <Logging.h>
#include <StatsIdentity.h>
#include <TrustedTime.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <ctime>

#include "../../../lib/hal/HalSyncNetwork.h"
#include "ConnectionsRuntime.h"
#include "LibraryAccount.h"
#include "Memory.h"
#include "NetworkPhase.h"
#include "RefreshScreen.h"
#include "SavedChangesRuntime.h"
#include "SavedWifi.h"
#include "SyncIssueMap.h"
#include "SyncRuntime.h"
#include "Upgrade.h"
#include "Worker.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
#include "booksync/reader/Bridge.h"
#include "booksync/reader/Completion.h"
#include "booksync/services/Account.h"
#include "booksync/services/BookFileAccess.h"
#include "booksync/services/Finish.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/services/ProgressView.h"
#include "booksync/services/ServerAdapter.h"
#include "booksync/storage/RefreshControl.h"
#include "booksync/storage/ServiceChoice.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace booksync {
namespace {
Account* account = nullptr;
ServerAdapter* adapter = nullptr;
storage::NativeServiceChoice choice{
    {"/.booksync/service.choice", "/.booksync/service.choice.tmp", "/.booksync/service.choice.bak"}};
uint8_t selected = 0;
std::atomic<bool> canceled{false};
// Why an attempt ended without data, so it never fails silently (SyncIssueMap.h).
std::atomic<bool> userCanceled{false}, wifiFailed{false}, withdrawn{false};
uint32_t tunnelFailuresAtStart = 0;
Admission::Token tls, catalog;
SyncWorkRequest request;
SyncPublication publication;
SyncWorkResult result = SyncWorkResult::Unavailable;
std::array<char, 32> device{};
bool active = false, acquiring = false;
RefreshProgress progress;
bool bootScreenPending = false;
bool attemptPrepared = false;
bool visibleRefresh = false, preparing = false, restartPlanned = false, startOver = false, memoryPrepared = false,
     launchFrame = false;
std::atomic<bool> presented{false};
RefreshPreparation preparationState;
// PSRAM builds admit network jobs without parking the display, so Admission
// never runs NetworkPhase park(). A Full refresh started from Home would keep
// the local library (browse directory, remote projection, query state) in
// internal heap while MicroLink takes its ~30 KiB control extent, splitting the
// largest block under the 16 KiB floor. Park it like C3 does; publish rebuilds
// the directory from the new catalog anyway.
#if FREEINK_FB_PSRAM
constexpr bool parkLibraryForFullRefresh = true;
#else
constexpr bool parkLibraryForFullRefresh = false;  // NetworkPhase park() already owns this on C3.
#endif
bool libraryParkedForRefresh = false;
void parkLibraryForRefresh() {
  if (!parkLibraryForFullRefresh || acquiring || !startOver || libraryParkedForRefresh) return;
  parkLocalLibrary();
  libraryParkedForRefresh = true;
}
void restoreLibraryAfterRefresh() {
  if (!libraryParkedForRefresh) return;
  libraryParkedForRefresh = false;
  restoreLocalLibrary();
}
#ifdef SIMULATOR
bool refreshFixture = false;
#endif
uint32_t refreshMillis() { return millis(); }
void preparation() {
  preparing = true;
  restartPlanned = storage::RefreshControl::prepareRestart();
  preparationState.begin(restartPlanned, millis());
  presented = false;
  const auto prior = progress.read();
  progress.publish({RefreshStep::Preparing, prior.done, prior.total, 0, prior.percent, true});
  if (!visibleRefresh) {
    visibleRefresh = showLibraryRefresh(renderer, mappedInputManager);
  }
  activityManager.requestUpdate();
}
SyncStatus status = SyncStatus::Idle;
Acquisition acquisition;
AcquisitionRequest acquisitionRequest;
DownloadStatus acquisitionResult;
SyncIssue issue() {
  SyncAttemptFacts facts;
  facts.userCanceled = userCanceled.load();
  facts.wifiFailed = wifiFailed.load();
  facts.withdrawn = withdrawn.load();
  facts.tunnelUnreachable = networkTunnelUnreachable() != tunnelFailuresAtStart;
  const auto value = syncIssueFor(result, facts);
  if (value == SyncIssue::TunnelUnreachable) LOG_ERR("BSS", "Sync failed: server not reachable over Tailscale");
  if (value == SyncIssue::WifiFailed) LOG_ERR("BSS", "Sync failed: saved Wi-Fi could not be joined");
  if (value == SyncIssue::Interrupted) LOG_ERR("BSS", "Sync stopped early: result=%u", unsigned(result));
  return value;
}
bool permit() { return !canceled.load() && networkAdmission().permitted(); }
// TrustedTime's contract: start SNTP whenever a station connection comes up.
// On the X4 Pro the clock was still unknown after a cold-boot sync, so the
// Home time and reading-stats cards never got a date. The C3 builds keep
// their RTC time and skip it: SNTP's DNS lookup and UDP socket land at the
// sync's internal-heap low point, which sits within bytes of the 32 KiB floor.
bool joinSavedWifi(bool (*allowed)()) {
  const bool connected = connectSavedWifi(allowed);
#if FREEINK_FB_PSRAM
  if (connected) trustedtime::startSync();
#endif
  return connected;
}
bool connect() {
  const bool connected = joinSavedWifi(permit);
  if (connected) LOG_INF("BSS", "WiFi connected");
  // A refusal after a cancel is the cancel, not a Wi-Fi failure.
  if (!connected && permit()) wifiFailed.store(true);
  return connected;
}
void run(void*) {
  result = SyncWorkResult::Unavailable;
  publication = {};
  if (acquiring) {
    acquisitionResult = adapter->acquire(*account, request, acquisitionRequest, acquisition.observer());
  } else if (permit()) {
    result = adapter->synchronize(*account, request, publication);
    // Only the main loop withdraws the permit (reader, Settings, memory, cancel);
    // the worker's own teardown never does, so this is the foreground's stop.
    if (!permit()) withdrawn.store(true);
  }
}
uint64_t wallClock() {
  if (trustedtime::clockStatus() == trustedtime::ClockSource::Unknown) return 0;
  const auto now = std::time(nullptr);
  return now > 0 ? uint64_t(now) : 0;
}
SyncContext context() {
  SyncContext state;
  state.now = millis();
  if (!account) return state;
  const auto value = account->snapshot();
  state.owner = value.ticket;
  state.selected = selected != 0;
  state.credentials = value.syncReady;
  state.activated = retainedUpgradeReady();
  state.reading = networkAdmission().isReading() || activityManager.requiresExclusiveStorageLoop();
  state.wifi = HalSyncNetwork::connected();
  return state;
}
void resetAttemptFacts() {
  userCanceled.store(false);
  wifiFailed.store(false);
  withdrawn.store(false);
  tunnelFailuresAtStart = networkTunnelUnreachable();
}
bool start(void*, const SyncContext& state) {
  if (!acquiring && !attemptPrepared) {
    if (!storage::RefreshControl::beginProgress()) return false;
    if (!visibleRefresh || storage::RefreshControl::highWater == 0) {
      progress.reset();
      progress.seed(uint8_t(storage::RefreshControl::highWater));
      if (visibleRefresh) {
        progress.publish({RefreshStep::Preparing, 0, 0, 0, 0, true});
        presented = false;
        launchFrame = false;
        activityManager.requestUpdate();
      }
    }
    attemptPrepared = true;
  }
  if (visibleRefresh && !presented.load()) return false;
  if (visibleRefresh && !launchFrame) {
    launchFrame = true;
    presented = false;
    const auto old = progress.read();
    progress.publish({RefreshStep::Inventory, 0, 0, 0, old.percent, true});
    activityManager.requestUpdate();
    return false;
  }
  if (active || !StatsIdentity::readerId(device.data(), device.size())) return false;
  startOver = startOver || (storage::RefreshControl::flags() & storage::RefreshControl::Full);
  if (!adapter->recoverSyncCopies(state.owner)) return false;
  memoryPrepared = false;
  const auto admitted = networkAdmission().begin(TAILNET_JOB_CATALOG);
  if (admitted != AdmissionResult::Admitted) {
    if (admitted != AdmissionResult::Memory || acquiring) return false;
    // Accepted terminal result, not a launch deferral: false makes F12 retry
    // every second. poll() still drains/restores F11 before publishing the pause.
    request = {state.owner, device.data(), permit,    HalSyncNetwork::entropy, nullptr,
               wallClock,   connect,       &progress, refreshMillis,           startOver};
    publication = {};
    result = SyncWorkResult::Memory;
    canceled.store(false);
    resetAttemptFacts();
    active = true;
    status = SyncStatus::Running;
    return true;
  }
  parkLibraryForRefresh();
  tls = networkAdmission().acquire(Resource::Tls);
  catalog = networkAdmission().acquire(Resource::Catalog);
  canceled.store(false);
  resetAttemptFacts();
  request = {state.owner, device.data(), permit,    HalSyncNetwork::entropy, nullptr,
             wallClock,   connect,       &progress, refreshMillis,           startOver};
  if (tls && catalog && startNetworkWorker(run, nullptr)) {
    active = true;
    if (!acquiring) status = SyncStatus::Running;  // Downloads own their separate progress publication.
    return true;
  }
  tls.reset();
  catalog.reset();
  networkAdmission().finish();
  LOG_ERR("BSS", "Sync worker launch deferred");
  if (!acquiring) {
    result = SyncWorkResult::Memory;
    publication = {};
    active = true;
    status = SyncStatus::Running;
    return true;
  }
  return false;
}
void cancel(void*) {
  canceled.store(true);
  networkAdmission().finish();
}
SyncCompletion poll(void*) {
  if (preparing) {
    // Cancellation must not depend on creating/painting a hidden screen.
    if (!visibleRefresh && !canceled.load()) {
      visibleRefresh = showLibraryRefresh(renderer, mappedInputManager);
      return SyncCompletion::Pending;
    }
    if (presented.load()) preparationState.painted();
    if (canceled.load()) {
      storage::RefreshControl::cancel();
      preparing = false;
      result = SyncWorkResult::Memory;
      // Join the common settlement path below: restore parked owners, release
      // workspaces and publish one terminal result even during preparation.
    } else if (preparationState.tick(millis()) == RefreshPreparation::Action::Wait)
      return SyncCompletion::Pending;
    if (!canceled.load() && restartPlanned && (storage::RefreshControl::flags() & storage::RefreshControl::Pending)) {
      LOG_INF("BSC", "Refresh warm restart: spent latch persisted");
#ifdef SIMULATOR
      std::fflush(nullptr);
      std::_Exit(75);
#else
      ESP.restart();
#endif
      return SyncCompletion::Pending;
    }
    preparing = false;
  }
  if (!pollNetworkWorker()) return SyncCompletion::Pending;
  if (!acquiring) {
    releaseRefreshWorkspaces();
    releaseSyncTls();
  }
  tls.reset();
  catalog.reset();
  if (!networkAdmission().finish()) return SyncCompletion::Pending;
  if (!acquiring && !canceled.load() && result == SyncWorkResult::Memory && !memoryPrepared) {
    memoryPrepared = true;
    preparation();
    return SyncCompletion::Pending;
  }
  restoreLibraryAfterRefresh();
  active = false;
  attemptPrepared = false;
  startOver = false;
  if (!acquiring) {
    const auto old = progress.read();
    const auto recovery = storage::RefreshControl::flags();
    const auto phase = canceled.load()                                  ? RefreshStep::Paused
                       : result == SyncWorkResult::Complete             ? RefreshStep::Complete
                       : result == SyncWorkResult::Memory               ? RefreshStep::Memory
                       : recovery & storage::RefreshControl::Quarantine ? RefreshStep::Quarantined
                                                                        : RefreshStep::Paused;
    progress.publish(
        {phase, old.done, old.total, 0, uint8_t(result == SyncWorkResult::Complete ? 100 : old.percent), false});
    if (result == SyncWorkResult::Complete || canceled.load()) storage::RefreshControl::cancel();
  }
  savedChangesSyncSettled(publication.confirmedChanges);
  // Cache adoption is serialized here after all clients/files have closed.
  // No worker ever calls a Library publisher or retained consumer.
  LOG_INF("BSS", "Library sync settled: result=%u catalog=%u", unsigned(result), publication.catalog);
  if (acquiring) {
    acquiring = false;
    acquisition.settled(acquisitionResult);
    RenderLock lock;
    publishAcquisitionConnection(request.owner, !canceled.load() && HalSyncNetwork::connected());
    if (acquisitionResult.state == DownloadState::Complete && acquisitionResult.id) invalidateLocalCapture();
    return SyncCompletion::Unavailable;
  }
  status = canceled.load()                      ? SyncStatus::Failed
           : result == SyncWorkResult::Complete ? SyncStatus::Complete
           : result == SyncWorkResult::More     ? SyncStatus::Waiting
                                                : SyncStatus::Failed;
  if (canceled.load()) {
    RenderLock lock;
    publishSyncIssue(request.owner, issue());
    return result == SyncWorkResult::SignInRequired ? SyncCompletion::SignInRequired
           : result == SyncWorkResult::RateLimited  ? SyncCompletion::RateLimited
           : result == SyncWorkResult::Memory       ? SyncCompletion::Memory
           : result == SyncWorkResult::Quarantined  ? SyncCompletion::Quarantined
                                                    : SyncCompletion::Unavailable;
  }
  {
    RenderLock lock;
    publishSyncCatalog(publication.scope(), request.owner, result == SyncWorkResult::Complete, publication.lastCheckUtc,
                       result == SyncWorkResult::SignInRequired);
    publishSyncIssue(request.owner, issue());
    invalidateLocalCapture();
    // A pre-worker memory pause has no new scope. Keep the retained reader
    // binding; account transitions retire it through their existing owner path.
    if (!publication.scope().server.empty() && !publication.scope().account.empty())
      reader::setCaptureContext(publication.scope(), HalSyncNetwork::entropy);
  }
#if BOOKSYNC_REFRESH_PROFILE
  reportMemory("sync published");
#endif
  return result == SyncWorkResult::SignInRequired ? SyncCompletion::SignInRequired
         : result == SyncWorkResult::RateLimited  ? SyncCompletion::RateLimited
         : result == SyncWorkResult::Memory       ? SyncCompletion::Memory
         : result == SyncWorkResult::Quarantined  ? SyncCompletion::Quarantined
         : result == SyncWorkResult::Unreachable  ? SyncCompletion::Unreachable
         : result == SyncWorkResult::ServerBusy   ? SyncCompletion::ServerBusy
         : result == SyncWorkResult::Complete     ? SyncCompletion::Complete
         : result == SyncWorkResult::More         ? SyncCompletion::More
                                                  : SyncCompletion::Unavailable;
}
SyncRuntime runtime{{nullptr, start, cancel, poll}};
bool select(void*, uint8_t value) {
  if (value > 1) return false;
  if (active || networkAdmission().busy()) {
    canceled.store(true);
    return false;
  }
  if (!choice.save(value)) return false;
  selected = value;
  status = SyncStatus::Idle;
  reader::setCaptureContext({});
  runtime.observe(context());
  return true;
}
bool submitRefresh(DeliveryTicket owner, bool full);
bool submitQuick(void*, DeliveryTicket owner) {
  if (!account || !adapter || context().reading) return false;
  const auto current = account->snapshot().ticket;
  if (owner.owner != current.owner || owner.epoch != current.epoch) return false;
  const auto flags = storage::RefreshControl::flags();
  const auto reason = flags & (storage::RefreshControl::Quarantine | storage::RefreshControl::Active)
                          ? FullRefreshReason::Repair
                      : !offlineLibrary().snapshot().quickRefreshReady ? FullRefreshReason::FirstSync
                                                                       : FullRefreshReason::QuickUnavailable;
  if (adapter->capabilities().quickRefresh && reason == FullRefreshReason::QuickUnavailable)
    return submitRefresh(owner, false);
  return offerFullRefresh(renderer, mappedInputManager, owner, reason);
}
bool submitRefresh(DeliveryTicket owner, bool full) {
  if (active || networkAdmission().busy()) {
    if (!visibleRefresh) {
      visibleRefresh = showLibraryRefresh(renderer, mappedInputManager);
    }
    return active;  // Coalesce without touching physical recovery while the worker owns SD.
  }
  if (!storage::RefreshControl::request(full)) return false;
  startOver = full;
  if (!visibleRefresh) {
    visibleRefresh = true;
    presented = false;
    launchFrame = false;
    progress.reset();
    progress.publish({RefreshStep::Preparing, 0, 0, 0, 0, true});
    visibleRefresh = showLibraryRefresh(renderer, mappedInputManager);
    if (!visibleRefresh) return false;
  }
  runtime.observe(context());
  if (!runtime.request(owner)) return false;
  if (!runtime.running()) status = SyncStatus::Waiting;
  return true;
}
bool submit(void*, DeliveryTicket owner) { return submitRefresh(owner, true); }
}  // namespace
bool connectLibraryNetwork(bool (*allowed)()) { return allowed && joinSavedWifi(allowed); }
bool recoverLibraryCopiesAtBoot() {
  // Called after storage mount, before any activity or reader exists. Scope
  // comes from the local journal even without retained credentials or service.
  const bool initiallyReading = networkAdmission().isReading();
  networkAdmission().setReading(false);
  const bool recovered = defaultServerAdapter().recoverSyncCopies({1, 1});
  networkAdmission().setReading(initiallyReading);
  return recovered;
}
void initializeLibrarySync(Account& value, ServerAdapter& service) { initializeLibrarySync(value, service, false); }
void initializeLibrarySync(Account& value, ServerAdapter& service, bool importedLogin) {
  reader::setCaptureContext({});
  bindCompletionReader(reader::bookCompleted, reader::resolveReadingSource);
  bindIncomingCompletion(reader::receiveCompletion);
  account = &value;
  adapter = &service;
  uint16_t saved = 0;
  if (importedLogin && value.snapshot().syncReady && !choice.seedIfMissing(1))
    LOG_ERR("BSA", "Imported service selection deferred; saved login retained");
  selected = choice.load(saved) && saved <= 1 ? uint8_t(saved) : 0;
  if (importedLogin) LOG_INF("BSA", "Imported login service: %s", selected ? "selected" : "local mode retained");
  auto view = offlineLibrary().accountView();
  view.selectedService = selected;
  publishAccountView(view);
  status = SyncStatus::Idle;
  bindLibrarySync({nullptr, select, submit, [](void*) { return status; }, submitQuick});
  initializeLibraryAccount(value, service);
  if (storage::RefreshControl::resumedBoot && value.snapshot().syncReady) {
    visibleRefresh = true;
    presented = false;
    launchFrame = false;
    progress.reset();
    progress.seed(storage::RefreshControl::highWater);
    progress.publish({RefreshStep::Preparing, 0, 0, 0, uint8_t(storage::RefreshControl::highWater), true});
    bootScreenPending = true;
    runtime.observe(context());
    runtime.request(value.snapshot().ticket);
  }
  if (storage::RefreshControl::resumedBoot && !value.snapshot().syncReady) {
    releaseRefreshWorkspaces();
    releaseSyncTls();
  }
  bindLibraryAcquisition(&acquisition);
  bindBookFileAccess({[](const char* path) {
                        return networkAdmission().busy() ? !networkAdmission().isReading()
                                                         : !(adapter && adapter->copyProtected(path)) &&
                                                               !activityManager.hasOpenBookPath(path);
                      },
                      HalSyncNetwork::entropy, wallClock, []() { return !networkAdmission().busy(); }});
}
void librarySyncTick() {
  storage::RefreshControl::guardBoot = false;
#ifdef SIMULATOR
  if (refreshFixture) return;
#endif
  if (bootScreenPending) {
    visibleRefresh = showLibraryRefresh(renderer, mappedInputManager);
    bootScreenPending = !visibleRefresh;
    if (bootScreenPending) return;
  }
  DeliveryTicket approved;
  if (takeFullRefreshApproval(approved) && account) {
    const auto state = context();
    if (!state.reading && state.selected && state.credentials && approved.owner == state.owner.owner &&
        approved.epoch == state.owner.epoch)
      offlineLibrary().submit(Intent::Sync);
  }
  libraryAccountTick();
  if (!account || (libraryAccountBusy() && !active)) return;
  if (!active && libraryStatusHeld()) return;
  if (acquiring) {
    poll(nullptr);
    return;
  }
  if (!active && !runtime.running() && acquisition.take(acquisitionRequest)) {
    const auto state = context();
    if (!state.selected || !state.credentials || state.reading || state.owner.owner != acquisitionRequest.owner.owner ||
        state.owner.epoch != acquisitionRequest.owner.epoch) {
      acquisition.settled({0, 1, 0, 0, DownloadState::Failed, DownloadError::Unavailable});
      return;
    }
    acquiring = true;
    if (!start(nullptr, state)) {
      acquiring = false;
      acquisition.settled({0, 1, 0, 0, DownloadState::Failed, DownloadError::Busy});
    }
    return;
  }
  runtime.tick(context());
  static bool connecting = false;
  const bool next = active && networkTunnelConnecting();
  if (next != connecting) {
    connecting = next;
    RenderLock lock;
    publishSyncIssue(request.owner, next ? SyncIssue::ConnectingTunnel : active ? SyncIssue::NoIssue : issue());
  }
}
uint32_t libraryConnectionOwner() {
  if (!selected || !account || !adapter) return 0;
  const auto value = account->snapshot();
  return value.syncOwner ? value.syncOwner : value.acquisitionOwner;
}
ConnectionHealth probeLibraryConnection(uint32_t owner) {
  return owner && adapter ? adapter->connectionHealth(owner) : ConnectionHealth::Skipped;
}
bool librarySyncBusy() { return active || runtime.running() || libraryAccountBusy() || acquisition.busy(); }
bool drainLibrarySync() {
  if (connectionsBorrowingLogin()) return false;
  if (libraryAccountBusy()) {
    cancelLibraryAccount();
    return false;
  }
  if (!active) return true;
  canceled.store(true);
  networkAdmission().finish();
  return false;  // Normal main-loop polling performs the join and teardown.
}
bool libraryRefreshBootPending() { return storage::RefreshControl::resumedBoot; }
void prepareLibraryRefreshBoot(bool panic) {
  if (!storage::RefreshControl::boot(panic)) LOG_ERR("BSC", "Boot refresh bypass retained");
  if (storage::RefreshControl::resumedBoot) {
    if (!reserveSyncTlsEarly() || !reserveRefreshWorkspaces()) LOG_ERR("BSC", "Early refresh reserve incomplete");
  }
}
void libraryRefreshHidden() { visibleRefresh = false; }
RefreshView libraryRefreshView() { return progress.read(); }
void libraryRefreshPainted() { presented = true; }
void libraryRefreshStartOver() {
  if (active || networkAdmission().busy()) return;
  if (!storage::RefreshControl::request(true)) return;
  startOver = true;
  attemptPrepared = false;
  preparing = false;
  canceled = false;
  presented = false;
  launchFrame = false;
  progress.reset();
  storage::RefreshControl::flags();
  progress.seed(storage::RefreshControl::highWater);
  progress.publish({RefreshStep::Preparing, 0, 0, 0, uint8_t(storage::RefreshControl::highWater), true});
  runtime.observe(context());
  if (account) runtime.request(account->snapshot().ticket);
}
void libraryRefreshCancel() {
  userCanceled = true;
  runtime.cancelRequest();
  canceled = true;
  visibleRefresh = false;
  if (!networkAdmission().busy()) {
    storage::RefreshControl::cancel();
    attemptPrepared = false;
    releaseRefreshWorkspaces();
    releaseSyncTls();
  } else
    networkAdmission().finish();
}
#ifdef SIMULATOR
void setRefreshFixture(RefreshView value) {
  refreshFixture = true;
  progress.publish(value);
}
void refreshMemoryFixture(bool spent) {
  refreshFixture = true;
  visibleRefresh = true;
  active = true;
  canceled = false;
  memoryPrepared = true;
  storage::RefreshControl::request(true);
  if (spent) storage::RefreshControl::change(storage::RefreshControl::Spent);
  result = SyncWorkResult::Memory;
  preparation();
}
void refreshRestartProbeFixture() {
  refreshFixture = true;
  visibleRefresh = true;
  active = true;
  canceled = false;
  memoryPrepared = true;
  storage::RefreshControl::request();
  result = SyncWorkResult::Memory;
  preparation();
}
void advanceRefreshFixture() {
  if (preparing) poll(nullptr);
}
#endif
}  // namespace booksync
