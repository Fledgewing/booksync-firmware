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
#include "SavedWifi.h"
#include "LibraryAccount.h"
#include "NetworkPhase.h"
#include "SavedChangesRuntime.h"
#include "SyncRuntime.h"
#include "Upgrade.h"
#include "Worker.h"
#include "activities/RenderLock.h"
#include "activities/Activity.h"
#include "booksync/reader/Bridge.h"
#include "booksync/reader/Completion.h"
#include "booksync/services/Account.h"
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
bool active = false;
SyncStatus status = SyncStatus::Idle;
bool permit() { return !canceled.load() && networkAdmission().permitted(); }
bool connect() { return connectSavedWifi(permit); }
void run(void*) {
  result = SyncWorkResult::Unavailable;
  publication = {};
  if (permit()) result = adapter->synchronize(*account, request, publication);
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
  if (admitted != AdmissionResult::Admitted) return false;
  tls = networkAdmission().acquire(Resource::Tls);
  catalog = networkAdmission().acquire(Resource::Catalog);
  canceled.store(false);
  request = {state.owner, device.data(), permit, HalSyncNetwork::entropy, nullptr, wallClock, connect};
  if (tls && catalog && startNetworkWorker(run, nullptr)) {
    active = true;
    status = SyncStatus::Running;
    return true;
  }
  tls.reset();
  catalog.reset();
  networkAdmission().finish();
  LOG_ERR("BSS", "Sync worker launch deferred");
  return false;
}
void cancel(void*) { canceled.store(true); }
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
  status = canceled.load() ? SyncStatus::Failed
           : result == SyncWorkResult::Complete ? SyncStatus::Complete
           : result == SyncWorkResult::More ? SyncStatus::Waiting : SyncStatus::Failed;
  if (canceled.load()) {
    RenderLock lock;
    publishSyncProblem(request.owner, result == SyncWorkResult::SignInRequired);
    return result == SyncWorkResult::SignInRequired ? SyncCompletion::SignInRequired
           : result == SyncWorkResult::RateLimited  ? SyncCompletion::RateLimited
                                                    : SyncCompletion::Unavailable;
  }
  {
    RenderLock lock;
    publishSyncProblem(request.owner, result == SyncWorkResult::SignInRequired);
    publishSyncCatalog(publication.scope(), request.owner, result == SyncWorkResult::Complete, publication.lastCheckUtc,
                       result == SyncWorkResult::SignInRequired);
    invalidateLocalCapture();
    reader::setCaptureContext(publication.scope(), HalSyncNetwork::entropy);
  }
  return result == SyncWorkResult::SignInRequired ? SyncCompletion::SignInRequired
         : result == SyncWorkResult::RateLimited  ? SyncCompletion::RateLimited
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
void initializeLibrarySync(Account& value, ServerAdapter& service) {
  reader::setCaptureContext({});
  bindCompletionReader(reader::bookCompleted, reader::resolveReadingSource);
  bindIncomingCompletion(reader::receiveCompletion);
  account = &value;
  adapter = &service;
  uint16_t saved = 0;
  selected = choice.load(saved) && saved <= 1 ? uint8_t(saved) : 0;
  auto view = offlineLibrary().accountView();
  view.selectedService = selected;
  publishAccountView(view);
  status = SyncStatus::Idle;
  bindLibrarySync({nullptr, select, submit, [](void*) { return status; }});
  initializeLibraryAccount(value, service);
}
void librarySyncTick() {
  libraryAccountTick();
  if (libraryAccountBusy() && !active) return;
  if (account) runtime.tick(context());
}
uint32_t libraryConnectionOwner() {
  if (!selected || !account || !adapter) return 0;
  const auto value = account->snapshot();
  return value.syncOwner ? value.syncOwner : value.acquisitionOwner;
}
ConnectionHealth probeLibraryConnection(uint32_t owner) {
  return owner && adapter ? adapter->connectionHealth(owner) : ConnectionHealth::Skipped;
}
bool librarySyncBusy() { return active || runtime.running() || libraryAccountBusy(); }
bool drainLibrarySync() {
  if (connectionsBorrowingLogin()) return false;
  if (libraryAccountBusy()) {
    cancelLibraryAccount();
    return false;
  }
  if (!active) return true;
  canceled.store(true);
  return false;  // Normal main-loop polling performs the join and teardown.
}
}  // namespace booksync
