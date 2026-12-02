// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#ifdef SIMULATOR
#include <WiFi.h>

#include <cstdlib>

#include "activities/Activity.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/settings/SettingsActivity.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/system/NetworkPhase.h"
#include "booksync/system/ReminderSettingsScreen.h"

extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;

// Exercise production Settings dispatch, Reminders clock navigation, picker
// scan/connect, parent lease retention and actual ActivityManager reader refusal.
// The pinned simulator supplies synthetic APs; no host or device radio is used.
struct WifiServiceLeaseScenario {
  static void require(bool ok, const char* message) {
    if (ok) return;
    LOG_ERR("WIFI-LEASE", "%s", message);
    std::_Exit(81);
  }
  struct Reader final : Activity {
    Reader() : Activity("LeaseReader", ::renderer, ::mappedInputManager) {}
    bool isBookReaderActivity() const override { return true; }
  };
  static WifiSelectionActivity& picker(unsigned job) {
    require(activityManager.isCurrentActivityNamed("WifiSelection"), "picker navigation");
    require(tailnet_service_permitted(), "picker started Wi-Fi without service admission");
    require(unsigned(tailnet_service_job()) == job, "wrong parent service job");
    require(booksync::networkDisplayReady(), "foreground picker must retain framebuffer");
    require(!tailnet_display_park(), "foreground picker must not claim framebuffer release");
    return *static_cast<WifiSelectionActivity*>(activityManager.simulatorCurrentActivity());
  }
  static void select(unsigned job) {
    auto& wifi = picker(job);
    require(wifi.state == WifiSelectionState::NETWORK_LIST && wifi.realNetworkCount > 0, "scan must return networks");
    wifi.selectNetwork(0);
    require(WiFi.status() == WL_CONNECTED, "synthetic connection must succeed");
    require(tailnet_service_permitted(), "connect lost its lease");
  }
  static void openSettingsWifi() {
    require(activityManager.isCurrentActivityNamed("Settings"), "Settings entry");
    auto& settings = *static_cast<SettingsActivity*>(activityManager.simulatorCurrentActivity());
    settings.enterCategory(3);
    bool found = false;
    for (size_t i = 0; i < settings.currentSettings->size(); ++i) {
      if ((*settings.currentSettings)[i].action != SettingAction::Network) continue;
      settings.selectedSettingIndex = int(i) + 1;
      settings.toggleCurrentSetting();
      found = true;
      break;
    }
    require(found, "Settings Wi-Fi row");
  }
  static bool selectConnections() {
    require(activityManager.isCurrentActivityNamed("Connections"), "Settings opens owned Connections");
    auto& library = booksync::offlineLibrary();
    booksync::ConnectionView view;
    library.readConnections(view);
    if (view.scene != booksync::ConnectionScene::WifiList) return false;
    require(view.networkCount > 0, "Connections scan returns synthetic APs");
    require(tailnet_service_permitted(), "Connections scan lease");
    require(!tailnet_display_park(), "foreground Wi-Fi keeps the framebuffer");
    booksync::ConnectionEntry entry;
    require(library.connectionCommand({view.epoch, view.revision, booksync::ConnectionAction::Choose, 0}, entry) ==
                booksync::CommandStatus::Accepted,
            "choose AP");
    library.readConnections(view);
    require(library.connectionCommand({view.epoch, view.revision, booksync::ConnectionAction::Join}, entry) ==
                booksync::CommandStatus::Accepted,
            "join AP");
    return true;
  }
  static bool finishConnections() {
    booksync::ConnectionView view;
    booksync::offlineLibrary().readConnections(view);
    require(view.scene != booksync::ConnectionScene::WifiFailed, "synthetic join succeeds");
    if (view.scene != booksync::ConnectionScene::WifiReady) return false;
    require(WiFi.status() == WL_CONNECTED, "Settings connection confirmation");
    activityManager.popActivity();
    return true;
  }
  static bool tick() {
    if (!std::getenv("BOOKSYNC_WIFI_LEASE")) return false;
    static unsigned frame = 0;
    mappedInputManager.simulatorClearInputFrame();
    switch (frame++) {
      case 0:
        SETTINGS.clockHasBeenSynced = SETTINGS.clockDateHasBeenSynced = 1;
        activityManager.replaceActivity(std::make_unique<SettingsActivity>(renderer, mappedInputManager));
        break;
      case 4:
        openSettingsWifi();
        break;
      case 8:
        if (!selectConnections()) --frame;
        break;
      case 12:
        if (!finishConnections()) --frame;
        break;
      case 16:
        require(activityManager.isCurrentActivityNamed("Settings"), "return to Settings");
        require(!tailnet_service_permitted() && WiFi.getMode() == WIFI_OFF, "Settings lease/radio cleanup");
        booksync::showReminderSettings(renderer, mappedInputManager);
        break;
      case 20:
        require(activityManager.connectReminderClock(), "Reminders Connect to Wi-Fi action");
        break;
      case 24:
        select(5);
        break;  // CLOCK; numeric so this regression also compiles on pre-fix main.
      case 28:
        require(activityManager.isCurrentActivityNamed("ClockSync"), "clock parent resumes");
        require(tailnet_service_permitted() && unsigned(tailnet_service_job()) == 5,
                "clock parent must retain lease after picker exits");
        require(WiFi.status() == WL_CONNECTED, "clock parent retains connected radio");
        activityManager.popActivity();
        break;
      case 32:
        require(activityManager.isCurrentActivityNamed("Reminders"), "return to Reminders");
        require(!tailnet_service_permitted() && WiFi.getMode() == WIFI_OFF, "clock lease/radio cleanup");
        activityManager.replaceActivity(std::make_unique<SettingsActivity>(renderer, mappedInputManager));
        break;
      case 36:
        activityManager.pushActivity(std::make_unique<Reader>());
        break;
      case 40:
        activityManager.pushActivity(std::make_unique<WifiSelectionActivity>(renderer, mappedInputManager, false));
        break;
      case 44:
        require(activityManager.isCurrentActivityNamed("LeaseReader"), "reader must refuse picker setup");
        require(!tailnet_service_permitted() && WiFi.getMode() == WIFI_OFF, "no radio while reading");
        require(!tailnet_service_acquire(TAILNET_JOB_PAIRING, false).epoch, "raw lease refused while reading");
        activityManager.popActivity();
        break;
      case 48:
        require(!booksync::networkAdmission().isReading(), "restored Settings must clear reader refusal");
        openSettingsWifi();
        break;
      case 52:
        if (!selectConnections()) --frame;
        break;
      case 56:
        if (!finishConnections()) --frame;
        break;
      case 60:
        require(activityManager.isCurrentActivityNamed("Settings"), "return after reader closes");
        require(!tailnet_service_permitted() && WiFi.getMode() == WIFI_OFF, "final lease cleanup");
        LOG_INF("WIFI-LEASE",
                "Wi-Fi service lease scenario PASS: Settings/Reminders scan/connect, parent lifetime, cleanup, reading "
                "refusal and recovery");
        std::_Exit(0);
    }
    return true;
  }
};
#endif
