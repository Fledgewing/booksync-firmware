// SPDX-License-Identifier: GPL-3.0-or-later
#include "LibrarySync.h"

#include <Arduino.h>
#include <Logging.h>
#include <StatsIdentity.h>
#include <TrustedTime.h>
#include <WifiCredentialStore.h>

#include <atomic>
#include <ctime>

#include "../../../lib/hal/HalSyncNetwork.h"
#include "NetworkPhase.h"
#include "SavedChangesRuntime.h"
#include "SyncRuntime.h"
#include "Upgrade.h"
#include "Worker.h"
#include "activities/RenderLock.h"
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
SyncIssue issue() {
  return result == SyncWorkResult::SignInRequired ? SyncIssue::SignInRequired
         : result == SyncWorkResult::Unreachable  ? SyncIssue::Unreachable
         : result == SyncWorkResult::ServerBusy   ? SyncIssue::ServerBusy
                                                  : SyncIssue::NoIssue;
}
bool permit() { return !canceled.load() && networkAdmission().permitted(); }
bool connect() {
  if (HalSyncNetwork::connected()) return true;
  const auto last = WIFI_STORE.getLastConnectedSsid();
  const auto preferred = WIFI_STORE.findCredential(last);
  if (preferred && HalSyncNetwork::join(preferred->ssid.c_str(), preferred->password.c_str(), permit)) return true;
  for (size_t i = 0; permit() && i < WIFI_STORE.getCredentialCount(); ++i) {
    const auto saved = WIFI_STORE.getCredentialAt(i);
    if (saved && saved->ssid != last && HalSyncNetwork::join(saved->ssid.c_str(), saved->password.c_str(), permit))
      return true;
  }
  return false;
}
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
  state.reading = networkAdmission().isReading();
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
  if (canceled.load()) {
    RenderLock lock;
    publishSyncIssue(request.owner, issue());
    return result == SyncWorkResult::SignInRequired ? SyncCompletion::SignInRequired
           : result == SyncWorkResult::RateLimited  ? SyncCompletion::RateLimited
                                                    : SyncCompletion::Unavailable;
  }
  {
    RenderLock lock;
    publishSyncCatalog(publication.scope(), request.owner, result == SyncWorkResult::Complete, publication.lastCheckUtc,
                       result == SyncWorkResult::SignInRequired);
    publishSyncIssue(request.owner, issue());
    invalidateLocalCapture();
    reader::setCaptureContext(publication.scope(), HalSyncNetwork::entropy);
  }
  return result == SyncWorkResult::SignInRequired ? SyncCompletion::SignInRequired
         : result == SyncWorkResult::RateLimited  ? SyncCompletion::RateLimited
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
  reader::setCaptureContext({});
  runtime.observe(context());
  return true;
}
bool submit(void*, DeliveryTicket owner) {
  runtime.observe(context());
  return runtime.request(owner);
}
}  // namespace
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
  bindLibrarySync({nullptr, select, submit});
}
void librarySyncTick() {
  if (account) runtime.tick(context());
  static bool connecting = false;
  const bool next = active && networkTunnelConnecting();
  if (next != connecting) {
    connecting = next;
    RenderLock lock;
    publishSyncIssue(request.owner, next ? SyncIssue::ConnectingTunnel : active ? SyncIssue::NoIssue : issue());
  }
}
bool librarySyncBusy() { return active || runtime.running(); }
bool drainLibrarySync() {
  if (!active) return true;
  canceled.store(true);
  networkAdmission().finish();
  return false;  // Normal main-loop polling performs the join and teardown.
}
}  // namespace booksync
