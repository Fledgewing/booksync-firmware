// SPDX-License-Identifier: GPL-3.0-or-later
#include "LibrarySync.h"

#include <Arduino.h>
#include <Logging.h>
#include <StatsIdentity.h>
#include <TrustedTime.h>

#include <atomic>
#include <ctime>

#include "../../../lib/hal/HalSyncNetwork.h"
#include "ConnectionsRuntime.h"
#include "LibraryAccount.h"
#include "NetworkPhase.h"
#include "SavedChangesRuntime.h"
#include "SavedWifi.h"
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
#include "booksync/storage/ServiceChoice.h"
namespace booksync {
namespace {
Account* account = nullptr;
ServerAdapter* adapter = nullptr;
storage::NativeServiceChoice choice{
    {"/.booksync/service.choice", "/.booksync/service.choice.tmp", "/.booksync/service.choice.bak"}};
uint8_t selected = 0;
std::atomic<bool> canceled{false};
Admission::Token tls, catalog;
SyncWorkRequest request;
SyncPublication publication;
SyncWorkResult result = SyncWorkResult::Unavailable;
std::array<char, 32> device{};
bool active = false, acquiring = false;
SyncStatus status = SyncStatus::Idle;
Acquisition acquisition;
AcquisitionRequest acquisitionRequest;
DownloadStatus acquisitionResult;
SyncIssue issue() {
  return result == SyncWorkResult::SignInRequired ? SyncIssue::SignInRequired
         : result == SyncWorkResult::Unreachable  ? SyncIssue::Unreachable
         : result == SyncWorkResult::ServerBusy   ? SyncIssue::ServerBusy
         : result == SyncWorkResult::Memory       ? SyncIssue::Memory
                                                  : SyncIssue::NoIssue;
}
bool permit() { return !canceled.load() && networkAdmission().permitted(); }
bool connect() { return connectSavedWifi(permit); }
void run(void*) {
  result = SyncWorkResult::Unavailable;
  publication = {};
  if (acquiring) {
    acquisitionResult = adapter->acquire(*account, request, acquisitionRequest, acquisition.observer());
  } else if (permit())
    result = adapter->synchronize(*account, request, publication);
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
bool start(void*, const SyncContext& state) {
  if (active || !StatsIdentity::readerId(device.data(), device.size())) return false;
  if (!adapter->recoverSyncCopies(state.owner)) return false;
  const auto admitted = networkAdmission().begin(TAILNET_JOB_CATALOG);
  if (admitted != AdmissionResult::Admitted) {
    if (admitted != AdmissionResult::Memory || acquiring) return false;
    // Accepted terminal result, not a launch deferral: false makes F12 retry
    // every second. poll() still drains/restores F11 before publishing the pause.
    request = {state.owner, device.data(), permit, HalSyncNetwork::entropy, nullptr, wallClock, connect};
    publication = {};
    result = SyncWorkResult::Memory;
    canceled.store(false);
    active = true;
    status = SyncStatus::Running;
    return true;
  }
  tls = networkAdmission().acquire(Resource::Tls);
  catalog = networkAdmission().acquire(Resource::Catalog);
  canceled.store(false);
  request = {state.owner, device.data(), permit, HalSyncNetwork::entropy, nullptr, wallClock, connect};
  if (tls && catalog && startNetworkWorker(run, nullptr)) {
    active = true;
    if (!acquiring) status = SyncStatus::Running;  // Downloads own their separate progress publication.
    return true;
  }
  tls.reset();
  catalog.reset();
  networkAdmission().finish();
  LOG_ERR("BSS", "Sync worker launch deferred");
  return false;
}
void cancel(void*) {
  canceled.store(true);
  networkAdmission().finish();
}
SyncCompletion poll(void*) {
  if (!pollNetworkWorker()) return SyncCompletion::Pending;
  tls.reset();
  catalog.reset();
  if (!networkAdmission().finish()) return SyncCompletion::Pending;
  active = false;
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
  return result == SyncWorkResult::SignInRequired ? SyncCompletion::SignInRequired
         : result == SyncWorkResult::RateLimited  ? SyncCompletion::RateLimited
         : result == SyncWorkResult::Memory       ? SyncCompletion::Memory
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
bool submit(void*, DeliveryTicket owner) {
  runtime.observe(context());
  if (!runtime.request(owner)) return false;
  if (!runtime.running()) status = SyncStatus::Waiting;
  return true;
}
}  // namespace
bool connectLibraryNetwork(bool (*allowed)()) { return allowed && connectSavedWifi(allowed); }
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
  bindLibrarySync({nullptr, select, submit, [](void*) { return status; }});
  initializeLibraryAccount(value, service);
  bindLibraryAcquisition(&acquisition);
  bindBookFileAccess({[](const char* path) {
                        return networkAdmission().busy() ? !networkAdmission().isReading()
                                                         : !(adapter && adapter->copyProtected(path)) &&
                                                               !activityManager.hasOpenBookPath(path);
                      },
                      HalSyncNetwork::entropy, wallClock, []() { return !networkAdmission().busy(); }});
}
void librarySyncTick() {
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
}  // namespace booksync
