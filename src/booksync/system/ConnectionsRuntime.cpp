// SPDX-License-Identifier: GPL-3.0-or-later
#include "ConnectionsRuntime.h"

#include <Arduino.h>
#include <Logging.h>
#include <WifiCredentialStore.h>

#include <atomic>
#include <cstdio>
#include <cstring>

#include "../../../lib/hal/HalConnections.h"
#include "LibrarySync.h"
#include "NetworkPhase.h"
#include "Worker.h"
#include "activities/RenderLock.h"
#include "booksync/services/Connections.h"
#include "booksync/services/LocalLibrary.h"
#ifndef SIMULATOR
#include "Tailnet.h"
#endif
namespace booksync {
namespace {
using A = ConnectionAction;
using S = ConnectionScene;
Connections service;
// Fixed runtime mailboxes are larger than the task stack budget; no per-frame
// allocation. Only the worker touches work/result/unsaved while active.
ConnectionWork work;
ConnectionView result;
ConnectionEntry unsaved;
Admission::Token probeTls;
uint32_t probeOwner = 0;
std::atomic<bool> canceled{false};
bool active = false, foreground = false, parked = false, draining = false, restoringStation = false;
uint32_t requestedAt = 0, approvalAt = 0;
#ifdef SIMULATOR
bool (*scenarioPort)(const ConnectionWork&, ConnectionView&) = nullptr;
#endif
bool permit() { return !canceled.load() && networkAdmission().permitted(); }
void scan() {
  const int count = HalConnections::scan(permit);
  result.networkCount = 0;
  result.more = false;
  if (count < 0) {
    LOG_ERR("BSC", "Wi-Fi scan did not complete");
    result.scene = S::WifiFailed;
    return;
  }
  const unsigned start = unsigned(work.page) * result.networks.size();
  for (unsigned i = start; i < unsigned(count) && result.networkCount < result.networks.size(); ++i) {
    auto& row = result.networks[result.networkCount];
    if (!HalConnections::scanName(i, row.name.data(), row.name.size())) continue;
    ++result.networkCount;
    row.secured = HalConnections::secured(i);
    row.saved = WIFI_STORE.hasSavedCredential(row.name.data());
  }
  result.more = start + result.networks.size() < unsigned(count);
  HalConnections::clearScan();
  result.scene = result.networkCount ? S::WifiList : S::WifiEmpty;
}
bool savedJoin() {
  if (HalConnections::connected()) return true;
  const auto preferred = WIFI_STORE.findCredential(WIFI_STORE.getLastConnectedSsid());
  if (preferred && HalConnections::join(preferred->ssid.c_str(), preferred->password.c_str(), permit)) return true;
  for (size_t i = 0; permit() && i < WIFI_STORE.getCredentialCount(); ++i) {
    const auto saved = WIFI_STORE.getCredentialAt(i);
    if (saved && HalConnections::join(saved->ssid.c_str(), saved->password.c_str(), permit)) return true;
  }
  return false;
}
#ifndef SIMULATOR
void privateStatus() {
  result.paired = tailnet_joined();
  result.route = ConnectionRoute(tailnet_relay_mode());
  result.fixedRegion = tailnet_relay_fixed_region();
  result.scene = result.paired ? S::PairConnected : S::PrivateOff;
}
void regions() {
  // MicroLink's bounded relay map is copied once per user request, outside paint.
  // Static storage avoids a >256-byte worker frame; sole worker owns it.
  static uint16_t ids[32];
  static char codes[32][8];
  const int count = tailnet_relay_regions(ids, codes, 32);
  result.regionCount = 0;
  const unsigned start = unsigned(work.page) * result.regions.size();
  for (unsigned i = start; i < unsigned(count) && result.regionCount < result.regions.size(); ++i) {
    auto& row = result.regions[result.regionCount++];
    row.id = ids[i];
    std::snprintf(row.code.data(), row.code.size(), "%s", codes[i]);
  }
  result.more = start + result.regions.size() < unsigned(count);
  result.scene = result.regionCount ? S::RelayRegions : S::RelayEmpty;
}
#endif
void run(void*) {
#ifdef SIMULATOR
  if (scenarioPort && scenarioPort(work, result)) {
    work.entry.clear();
    return;
  }
#endif
  result.wifi = HalConnections::connected();
  switch (work.command.action) {
    case A::Scan:
      scan();
      break;
    case A::Next:
      if (work.scene == S::WifiList) scan();
#ifndef SIMULATOR
      else
        regions();
#endif
      break;
    case A::Join: {
      unsaved.clear();
      const auto saved = WIFI_STORE.findCredential(work.network.data());
      const char* password = work.entry.password.data();
      if (!*password && saved) password = saved->password.c_str();
      if (!HalConnections::join(work.network.data(), password, permit)) {
        if (permit()) LOG_ERR("BSC", "Selected Wi-Fi network could not connect");
        result.scene = S::WifiFailed;
        break;
      }
      result.wifi = true;
      result.saved = saved && !work.entry.password[0];
      if (result.saved || !*password) {
        WIFI_STORE.setLastConnectedSsid(work.network.data());
        result.scene = S::WifiReady;
      } else {
        unsaved = work.entry;
        unsaved.name = work.network;
        result.scene = S::WifiSave;
      }
      if (probeOwner && HalConnections::hasIp() && permit() &&
          probeLibraryConnection(probeOwner) == ConnectionHealth::Captive) {
        result.scene = S::WifiCaptive;
      }
      break;
    }
    case A::Save:
      if (!unsaved.name[0] || !WIFI_STORE.addCredential(unsaved.name.data(), unsaved.password.data())) {
        LOG_ERR("BSC", "Wi-Fi credential save failed");
        result.scene = S::WifiFailed;
      } else {
        WIFI_STORE.setLastConnectedSsid(unsaved.name.data());
        result.saved = true;
        result.scene = S::WifiReady;
      }
      unsaved.clear();
      break;
    case A::SkipSave:
      unsaved.clear();
      result.scene = S::WifiReady;
      break;
    case A::Forget:
      if (!WIFI_STORE.removeCredential(work.network.data())) {
        LOG_ERR("BSC", "Wi-Fi credential removal failed");
        result.scene = S::WifiFailed;
      } else {
        result.saved = false;
        result.wifi = false;
        result.scene = S::WifiList;
        HalConnections::disconnect();
      }
      break;
#ifndef SIMULATOR
    case A::Private:
      privateStatus();
      break;
    case A::Pair:
    case A::Check: {
      if (!savedJoin()) {
        if (permit()) LOG_ERR("BSC", "Pairing needs an available saved Wi-Fi connection");
        result.scene = S::PairNoWifi;
        break;
      }
      result.wifi = true;
      if (!tailnet_set_enabled_checked(true)) {
        result.scene = S::PairFailed;
        break;
      }
      tailnet_permit_start(true);
      const auto status = tailnet_login_session(15000);
      if (!permit()) break;
      result.paired = tailnet_joined();
      if (status == TAILNET_CONNECTED) {
        result.scene = S::PairConnected;
        result.link.fill(0);
      } else if (status == TAILNET_NEEDS_LOGIN && tailnet_login_url(result.link.data(), result.link.size()))
        result.scene = work.command.action == A::Check ? S::PairUnapproved : S::PairScan;
      else {
        LOG_ERR("BSC", "Private pairing did not complete: status=%u", unsigned(status));
        result.scene = S::PairFailed;
      }
      break;
    }
    case A::Route:
      privateStatus();
      result.scene = S::Relay;
      break;
    case A::Regions:
      regions();
      break;
    case A::Region:
      if (!tailnet_set_relay((work.scene == S::Relay || work.scene == S::RelayEmpty || !work.command.choice)
                                 ? tailnet_relay_mode_t(work.command.choice)
                                 : TAILNET_RELAY_FIXED,
                             (work.scene == S::Relay || work.scene == S::RelayEmpty || !work.command.choice)
                                 ? 0
                                 : work.command.choice)) {
        result.scene = S::NetworkRecover;
        break;
      }
      privateStatus();
      result.scene = S::Relay;
      break;
    case A::Unpair: {
      tailnet_logout();
      const uint32_t began = millis();
      while (permit() && tailnet_joined() && uint32_t(millis() - began) < 5000) delay(20);
      result.paired = tailnet_joined();
      result.link.fill(0);
      if (result.paired) LOG_ERR("BSC", "Unpair did not complete before its deadline");
      result.scene = result.paired ? S::PairFailed : S::PrivateRepair;
      break;
    }
#else
    default:
      result.scene = S::NetworkRecover;
      break;
#endif
  }
  work.entry.clear();
}
void restoreStation(void*) {
  // Parked TLS teardown releases the radio before restoring the one framebuffer.
  // Rejoin under the existing small foreground lease before claiming Ready/Save.
  // The unsaved slot survives only this command, never a new credential store.
  const auto saved = WIFI_STORE.findCredential(work.network.data());
  const char* password = unsaved.name[0] ? unsaved.password.data() : saved ? saved->password.c_str() : "";
  result.wifi = HalConnections::join(work.network.data(), password, permit);
  if (!result.wifi) {
    if (permit()) LOG_ERR("BSC", "Foreground Wi-Fi restore did not complete");
    result.scene = S::WifiFailed;
  }
  if (result.scene != S::WifiSave) unsaved.clear();
}
bool cachedAction() {
  return work.command.action == A::Private || work.command.action == A::Route || work.command.action == A::Regions ||
         work.command.action == A::Region || work.command.action == A::Save || work.command.action == A::SkipSave ||
         work.command.action == A::Forget || (work.command.action == A::Next && work.scene == S::RelayRegions);
}
void adopt() {
  RenderLock lock;
  if (!service.publish(work.command, result) && service.current(work.command.epoch)) {
    LOG_ERR("BSC", "Rejected malformed connection publication");
    result.link.fill(0);
    result.network.back() = 0;
    result.route = ConnectionRoute::MatchLibrary;
    result.networkCount = result.regionCount = 0;
    result.scene = S::NetworkRecover;
    service.publish(work.command, result);
  }
}
}  // namespace
bool connectionsBorrowingLogin() { return active && probeOwner != 0; }
void connectionsTick() {
  bindConnections(&service);
  if (active) {
    if (!service.current(work.command.epoch)) canceled.store(true);
    if (!pollNetworkWorker()) return;
    probeTls.reset();
    if (parked) {
      if (!networkAdmission().finish()) return;
      parked = false;
    }
    if (!restoringStation && probeOwner && work.command.action == A::Join && !canceled.load() &&
        (result.scene == S::WifiSave || result.scene == S::WifiReady || result.scene == S::WifiCaptive)) {
      // No TLS/client borrows remain. Re-enter the proven foreground Wi-Fi
      // policy rather than keeping the parked transport's larger radio pools.
      foreground = acquireForegroundNetwork(TAILNET_JOB_PAIRING);
      if (foreground && HalConnections::start() && startNetworkWorker(restoreStation, nullptr)) {
        restoringStation = true;
        return;
      }
      LOG_ERR("BSC", "Foreground Wi-Fi restore could not start");
      result.wifi = false;
      result.scene = S::NetworkRecover;
      unsaved.clear();
      if (foreground) releaseForegroundNetwork();
      foreground = false;
      draining = true;
    }
    active = false;
    restoringStation = false;
    if (canceled.load()) {
      unsaved.clear();
      work.entry.clear();
    } else
      adopt();
    return;
  }
  if (draining) {
    if (networkAdmission().busy() && !networkAdmission().finish()) return;
    draining = false;
  }
  if (!service.current(work.command.epoch)) {
    unsaved.clear();
    if (foreground) {
      releaseForegroundNetwork();
      foreground = false;
    }
  }
  if (!service.pending() || !service.ready()) return;
  if (!foreground && networkAdmission().busy() && !networkAdmission().isReading()) {
    RenderLock lock;
    service.waiting();
    return;
  }
  // Paint the accepted progress message before C3 lends its only framebuffer.
  if (!requestedAt) {
    requestedAt = millis();
    return;
  }
  if (uint32_t(millis() - requestedAt) < 150) return;
  requestedAt = 0;
  if (!service.take(work)) return;
  service.read(result);
  canceled.store(false);
  if (networkAdmission().isReading()) {
    result.scene = S::NetworkRefused;
    adopt();
    return;
  }
  if (cachedAction()) {
    if (!foreground && !networkAdmission().storageIdle()) {
      result.scene = S::NetworkWait;
      adopt();
      return;
    }
    run(nullptr);
    adopt();
    return;
  }
  const bool pairing =
      work.command.action == A::Pair || work.command.action == A::Check || work.command.action == A::Unpair;
  probeOwner = work.command.action == A::Join ? libraryConnectionOwner() : 0;
  const bool probing = probeOwner != 0;
  if ((pairing || probing) && foreground) {
    releaseForegroundNetwork();
    foreground = false;
  }
  if (!foreground && networkAdmission().busy()) {
    result.scene = S::NetworkWait;
    adopt();
    return;
  }
  if (pairing || probing) {
    if (work.command.action == A::Check && approvalAt && uint32_t(millis() - approvalAt) >= 600000) {
      result.scene = S::PairExpired;
      result.link.fill(0);
      adopt();
      return;
    }
    if (networkAdmission().begin(TAILNET_JOB_PAIRING) != AdmissionResult::Admitted) {
      result.scene = S::NetworkRecover;
      adopt();
      return;
    }
    parked = true;
    if (probing) {
      probeTls = networkAdmission().acquire(Resource::Tls);
      if (!probeTls) {
        LOG_ERR("BSC", "Library health TLS admission refused");
        result.scene = S::NetworkRecover;
        adopt();
        if (networkAdmission().finish()) parked = false;
        draining = true;
        return;
      }
    }
    if (work.command.action == A::Pair) approvalAt = millis();
  } else if (!foreground) {
    if (!acquireForegroundNetwork(TAILNET_JOB_PAIRING)) {
      result.scene = S::NetworkRecover;
      adopt();
      return;
    }
    foreground = true;
  }
  if ((work.command.action != A::Unpair && !HalConnections::start()) || !startNetworkWorker(run, nullptr)) {
    LOG_ERR("BSC", "Connection worker could not start");
    result.scene = S::NetworkRecover;
    adopt();
    if (foreground) {
      releaseForegroundNetwork();
      foreground = false;
    }
    probeTls.reset();
    if (parked) {
      networkAdmission().finish();
      parked = false;
    }
    draining = true;
    return;
  }
  active = true;
}
#ifdef SIMULATOR
void connectionScenarioPort(bool (*port)(const ConnectionWork&, ConnectionView&)) { scenarioPort = port; }
#endif
}  // namespace booksync
