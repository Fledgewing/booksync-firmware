// SPDX-License-Identifier: GPL-3.0-or-later
#include "CardControlScreen.h"

#include <AppCapabilities.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include "Bootstrap.h"
#include "ControlActions.h"
#include "FilenameFontSystem.h"
#include "GlobalActions.h"
#include "LibraryBuilder.h"
#include "LibrarySync.h"
#include "NetworkPhase.h"
#include "SdCardFontSystem.h"
#include "SilentRestart.h"
#include "activities/Activity.h"
#include "activities/boot_sleep/ImageFolderIndex.h"
#include "booksync/services/CardControls.h"
#include "booksync/services/LocalLibrary.h"
#include "components/BookSyncPresentation.h"
namespace booksync {
namespace {
namespace kit = BookSyncPresentation;
using Scene = CardScene;
CardControls cards;
CardFacts cardFacts{};
bool homeReleased = false, cardReserved = false;
#ifdef SIMULATOR
uint8_t fakeHealth = 0;
CardHost fakeHost = CardHost::Waiting;
bool fakeStartFailure = false, fakeDrainHold = false, fakeReturnHold = false, fakeStartupRecovered = false;
Rect cardTargets[2];
uint8_t cardScene = 255, cardFocus = 0;
#endif
bool cardTransferSupported() { return CROSSINK_APP_CAP_USB_DRIVE; }
void probeCardHealth() {
  cardFacts = {};
  cardFacts.usb = cardTransferSupported();
  cardFacts.checked = false;
#ifdef SIMULATOR
  if (fakeHealth == 4) return;  // Pending backend probe; the service chooses Checking.
#endif
  if (!networkAdmission().storageIdle() || librarySyncBusy()) return;
  cardFacts.checked = true;
  cardFacts.present = Storage.ready();
  if (!cardFacts.present) return;
  const auto total = Storage.totalBytes(), used = Storage.usedBytes();
  cardFacts.full = total && used <= total && total - used < 4096;
  if (!cardFacts.full && networkAdmission().storageIdle()) {
    // Explicit user-opened storage check. One byte, closed before removal; never
    // touch book/journal files to determine whether the card can accept changes.
    if (Storage.ensureDirectoryExists("/.booksync")) {
      auto probe = Storage.open("/.booksync/card-write-probe", O_WRONLY | O_CREAT | O_TRUNC);
      if (probe) {
        const uint8_t byte = 0;
        cardFacts.writable = probe.write(&byte, 1) == 1 && probe.sync();
        probe.close();
        if (!Storage.remove("/.booksync/card-write-probe")) cardFacts.writable = false;
      }
    }
  }
#ifdef SIMULATOR
  if (fakeHealth == 1) cardFacts.present = false;
  if (fakeHealth == 2) cardFacts.writable = false;
  if (fakeHealth == 3) {
    cardFacts.full = true;
    cardFacts.writable = true;
  }
#endif
}
void reserveCard(void*, bool held) { cardReserved = held; }
bool beginCard(void* context) {
  if (!cardReserved || !activityManager.requiresExclusiveStorageLoop()) return false;
  auto& renderer = *static_cast<GfxRenderer*>(context);
  filenameFontSystem.suspend(renderer);
  sdFontSystem.releaseForNetwork(renderer);
  leaveLocalLibrary();
  homeReleased = true;
#ifndef SIMULATOR
  sdFontSystem.markRegistryDirty();
  ImageFolderIndex::invalidate();
  return Storage.beginUsbDrive();
#else
  return !fakeStartFailure;
#endif
}
bool disconnectCard(void*) {
#ifndef SIMULATOR
  return Storage.disconnectUsbDriveHost();
#else
  return true;
#endif
}
bool stopCard(void*) {
#ifndef SIMULATOR
  return Storage.endUsbDrive();
#else
  return true;
#endif
}
CardPorts cardPorts(GfxRenderer& renderer) { return {&renderer, reserveCard, beginCard, disconnectCard, stopCard}; }
CardFacts pollCardFacts() {
  auto out = cardFacts;
  out.reading = networkAdmission().isReading();
  out.drained = activityManager.requiresExclusiveStorageLoop() && !librarySyncBusy() && !networkAdmission().busy() &&
                tailnet_service_idle();
#ifdef SIMULATOR
  out.drained = out.drained && !fakeDrainHold;
  out.host = fakeHost;
#else
  if (cards.cardView().owned) {
    switch (Storage.usbDriveState()) {
      case UsbDriveState::Connected:
      case UsbDriveState::Accessed:
        out.host = CardHost::Active;
        break;
      case UsbDriveState::Ejected:
        out.host = CardHost::Ejected;
        break;
      case UsbDriveState::Disconnected:
        out.host = CardHost::Detached;
        break;
      case UsbDriveState::IoError:
        out.host = CardHost::Error;
        break;
      default:
        out.host = CardHost::Waiting;
        break;
    }
  }
#endif
  return out;
}
struct CardCopy {
  StrId title, body;
};
static constexpr CardCopy cardCopy[] = {{StrId::STR_C4_USB_CONFIRM_TITLE, StrId::STR_C4_USB_CONFIRM_BODY},
                                        {StrId::STR_C4_USB_PREPARE_TITLE, StrId::STR_C4_USB_PREPARE_BODY},
                                        {StrId::STR_C4_USB_WAIT_TITLE, StrId::STR_C4_USB_WAIT_BODY},
                                        {StrId::STR_C4_USB_ACTIVE_TITLE, StrId::STR_C4_USB_ACTIVE_BODY},
                                        {StrId::STR_C4_USB_DISCONNECT_TITLE, StrId::STR_C4_USB_DISCONNECT_BODY},
                                        {StrId::STR_C4_USB_FAILURE_TITLE, StrId::STR_C4_USB_FAILURE_BODY},
                                        {StrId::STR_C4_USB_RETURN_TITLE, StrId::STR_C4_USB_RETURN_BODY},
                                        {StrId::STR_C4_SD_MISSING_TITLE, StrId::STR_C4_SD_MISSING_BODY},
                                        {StrId::STR_C4_SD_READONLY_TITLE, StrId::STR_C4_SD_READONLY_BODY},
                                        {StrId::STR_SERIES_CARD_FULL, StrId::STR_C4_SD_FULL_BODY},
                                        {StrId::STR_C4_CARD_READER_TITLE, StrId::STR_C4_CARD_READER_BODY},
                                        {StrId::STR_C4_CARD_CHECKING_TITLE, StrId::STR_C4_USB_PREPARE_BODY},
                                        {StrId::STR_C4_CARD_HELP_TITLE, StrId::STR_C4_CARD_HELP_BODY}};
class CardControlActivity final : public Activity {
  Library& library;
  CardView memo{};
  uint64_t painted = 0;
  uint8_t focus = 0;
  bool stopping = false, probeDue = false;
  const bool startupRecovery;
  kit::Frame cardFrame() const { return kit::settingsFrame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()); }
  kit::Flow cardLayout() const {
    return kit::flow(renderer, cardFrame(), I18N.get(cardCopy[unsigned(memo.scene)].title),
                     I18N.get(cardCopy[unsigned(memo.scene)].body));
  }
  int cardBodyTop() const { return cardLayout().bodyY; }
  int cardActionsTop() const { return cardLayout().actionsY; }
  uint8_t cardActions() const {
    return memo.scene == Scene::Returning ? 0
           : memo.scene == Scene::Confirm || memo.scene == Scene::Disconnect || memo.scene == Scene::Missing ||
                   memo.scene == Scene::ReadOnly || memo.scene == Scene::Full || memo.scene == Scene::Available
               ? 2
               : 1;
  }
  const char* cardActionLabel(uint8_t i) const {
    switch (memo.scene) {
      case Scene::Confirm:
        return I18N.get(i ? StrId::STR_C4_START_TRANSFER : StrId::STR_CANCEL);
      case Scene::Preparing:
      case Scene::Checking:
        return tr(STR_CANCEL);
      case Scene::Available:
        return I18N.get(i ? StrId::STR_C4_POWER_OFF : StrId::STR_BACK);
      case Scene::Waiting:
      case Scene::Help:
        return tr(STR_BACK);
      case Scene::Active:
        return tr(STR_C4_DISCONNECT);
      case Scene::Disconnect:
        return I18N.get(i ? StrId::STR_C4_DISCONNECT_RESTART : StrId::STR_C4_KEEP_CONNECTED);
      case Scene::Failed:
        return tr(STR_C4_RETURN_HOME);
      case Scene::Missing:
        return I18N.get(i ? StrId::STR_C4_POWER_OFF : StrId::STR_C4_CHECK_AGAIN);
      case Scene::ReadOnly:
        return I18N.get(i ? StrId::STR_C4_CARD_HELP_TITLE : StrId::STR_ACCOUNT_SAVED_BOOKS);
      case Scene::Full:
        return I18N.get(i ? StrId::STR_BACK : StrId::STR_C4_STORAGE);
      default:
        return "";
    }
  }
  void cardDispatch(CardAction a) {
    if (library.cardControlAction({memo.epoch, memo.revision, a}) == CommandStatus::Accepted && a == CardAction::Check)
      probeDue = true;
    memo = library.cardControlView();
  }
  void activateCard(uint8_t i) {
    switch (memo.scene) {
      case Scene::Confirm:
        cardDispatch(i ? CardAction::Start : CardAction::Cancel);
        break;
      case Scene::Active:
        cardDispatch(CardAction::Disconnect);
        break;
      case Scene::Disconnect:
        cardDispatch(i ? CardAction::ConfirmDisconnect : CardAction::KeepConnected);
        break;
      case Scene::Available:
        cardDispatch(i ? CardAction::PowerOff : CardAction::Cancel);
        break;
      case Scene::Missing:
        if (i) {
          cardDispatch(CardAction::PowerOff);
        } else {
          cardDispatch(CardAction::Check);
        }
        break;
      case Scene::ReadOnly:
        cardDispatch(i ? CardAction::StorageHelp : CardAction::UseSavedBooks);
        break;
      case Scene::Full:
        cardDispatch(i ? CardAction::Cancel : CardAction::StorageHelp);
        break;
      default:
        cardDispatch(CardAction::Cancel);
        break;
    }
  }

 public:
  CardControlActivity(GfxRenderer& r, MappedInputManager& i, bool startup = false)
      : Activity("BookSync card", r, i), library(homeLibrary()), startupRecovery(startup) {}
  void onEnter() override {
    Activity::onEnter();
    homeReleased = false;
    // SyncContext treats this exclusive foreground like reading: cancel/join an
    // existing worker before any HAL handoff; never start recovery against USB.
    drainLibrarySync();
    probeCardHealth();
    if (!cards.enterCard(cardFacts)) {
      LOG_ERR("BSC4", "Card view unavailable");
      finish();
      return;
    }
    bindCardControlAccess({&cards, [](void* c) { return static_cast<CardControls*>(c)->cardView(); },
                           [](void* c, CardRequest r) { return static_cast<CardControls*>(c)->submitCard(r); }});
    memo = library.cardControlView();
    requestUpdate();
  }
  void onExit() override {
    if (!cards.retireCard(memo.epoch, cardPorts(renderer))) LOG_ERR("BSC4", "Refusing to retire host-owned card");
    bindCardControlAccess({});
    filenameFontSystem.resume();
    library::invalidateLibraryIndex();
    Activity::onExit();
  }
  bool requiresExclusiveStorageLoop() const override { return true; }
  bool preventAutoSleep() override { return true; }
  bool allowGlobalHomeSwipeGesture() const override { return false; }
  void loop() override {
    if (stopping) return;
    RenderLock lock;
    bool changed = false;
    const auto before = memo.scene;
    if (memo.scene == Scene::Returning) {
      if (painted != memo.revision) {
        requestUpdate();
        return;
      }
#ifdef SIMULATOR
      if (fakeReturnHold) return;
#endif
      stopping = true;
#ifdef SIMULATOR
      activityManager.goHome();
#else
      if (!restartToHomeAfterStorageHandoff()) {
        LOG_ERR("BSC4", "Card restart deferred");
        stopping = false;
      }
#endif
      return;
    }
    int x = 0, y = 0;
    const bool tap = mappedInput.wasScreenTapped(x, y);
    auto f = cardFrame();
    auto hit = [x, y](Rect r) { return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height; };
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) || (tap && hit(f.back()))) {
      cardDispatch(CardAction::Cancel);
      changed = true;
    } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down)) ||
               mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
      focus = (focus + 1) % cardActions();
      changed = true;
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      activateCard(focus);
      changed = true;
    } else if (tap)
      for (uint8_t i = 0; i < cardActions(); ++i)
        if (hit(f.actions(cardActionsTop(), cardActions()).buttons[i])) {
          activateCard(i);
          changed = true;
          break;
        }
    if (!memo.open) {
      if (memo.exit == CardExit::PowerOff) {
        // Leave a usable view if the root's bounded sleep drain expires. The
        // root, not this frame, owns activity destruction and peripheral sleep.
        cards.retireCard(memo.epoch, cardPorts(renderer));
        if (!cards.enterCard(cardFacts)) LOG_ERR("BSC4", "Card view renewal failed");
        memo = library.cardControlView();
        requestUpdate();
        requestDeepSleep();
      } else if (startupRecovery)
        activityManager.goToFullScreenMessage(StrId::STR_SD_START_ERROR, StrId::STR_SD_START_FAILED);
      else if (homeReleased || memo.exit == CardExit::Home)
        activityManager.goHome();
      else
        finish();
      return;
    }
    // A confirmed check paints before any potentially slow backend probe.
    const bool canWork = (memo.scene != Scene::Preparing && memo.scene != Scene::Checking) || painted == memo.revision;
    if (canWork) {
      if (probeDue || memo.scene == Scene::Checking) {
        const bool explicitRetry = probeDue;
#ifndef SIMULATOR
        if (startupRecovery && explicitRetry && networkAdmission().storageIdle() && !librarySyncBusy() &&
            !Storage.ready()) {
          if (!Storage.begin()) LOG_ERR("BSC4", "Card mount retry failed");
        }
#endif
        probeCardHealth();
        if (startupRecovery && explicitRetry && cardFacts.checked && cardFacts.present) {
          // Preferences have not been loaded on this boot path. The retained
          // restart helper only flushes/arms RTC; never save default preferences.
          stopping = true;
#ifdef SIMULATOR
          fakeStartupRecovered = true;
          activityManager.goHome();
#else
          if (!silentRestart())
            activityManager.goToFullScreenMessage(StrId::STR_SD_START_ERROR, StrId::STR_SD_START_FAILED);
#endif
          return;
        }
        probeDue = !cardFacts.checked;
      }
      changed = cards.workCard(pollCardFacts(), cardPorts(renderer)) || changed;
    }
    memo = library.cardControlView();
    if (before != memo.scene) {
      focus = 0;
      changed = true;
    }
    if (changed) requestUpdate();
  }
  void render(RenderLock&&) override {
    if (!memo.open) return;
    renderer.clearScreen();
    auto f = cardFrame();
    auto c = f.content();
#ifdef SIMULATOR
    cardScene = uint8_t(memo.scene);
    cardFocus = focus;
    for (uint8_t i = 0; i < 2; ++i)
      cardTargets[i] = i < cardActions() ? f.actions(cardActionsTop(), cardActions()).buttons[i] : Rect{};
#endif
    kit::header(renderer, f, tr(STR_C4_SUBTITLE), nullptr, false,
                memo.scene == Scene::Returning ? tr(STR_C4_WAIT_HEADER) : nullptr, memo.scene != Scene::Returning,
                memo.scene == Scene::Returning);
    static constexpr StrId tags[] = {StrId::STR_CONNECTION_WIFI_SAVE_CAPTION,
                                     StrId::STR_CONNECTION_WIFI_SCAN_CAPTION,
                                     StrId::STR_CONNECTION_PAIR_SCAN_CAPTION,
                                     StrId::STR_ACCOUNT_READY,
                                     StrId::STR_CONNECTION_WIFI_SAVE_CAPTION,
                                     StrId::STR_CONNECTION_WIFI_FAILED_CAPTION,
                                     StrId::STR_CONNECTION_WIFI_CAPTIVE_CAPTION,
                                     StrId::STR_CONNECTION_WIFI_FAILED_CAPTION,
                                     StrId::STR_CONNECTION_WIFI_FAILED_CAPTION,
                                     StrId::STR_CONNECTION_WIFI_CAPTIVE_CAPTION,
                                     StrId::STR_C4_UNAVAILABLE_CAP,
                                     StrId::STR_CONNECTION_WIFI_SCAN_CAPTION,
                                     StrId::STR_CONNECTION_WIFI_CAPTIVE_CAPTION};
    kit::section(renderer, f, Rect{c.x, c.y, c.width, f.unit(16)}, I18N.get(tags[unsigned(memo.scene)]));
    kit::paragraph(renderer, f, Rect{c.x, cardLayout().titleY, c.width, f.unit(110)},
                   I18N.get(cardCopy[unsigned(memo.scene)].title), kit::Type::Title);
    kit::paragraph(renderer, f, Rect{c.x, cardBodyTop(), c.width, f.unit(150)},
                   I18N.get(cardCopy[unsigned(memo.scene)].body));
    const char* labels[] = {cardActionLabel(0), cardActionLabel(1)};
    if (cardActions()) drawControlActions(renderer, f, f.actions(cardActionsTop(), cardActions()), labels, 0, focus);
    kit::footer(renderer, f, I18N.get(cardCopy[unsigned(memo.scene)].title),
                memo.scene == Scene::Returning ? tr(STR_C4_PAUSED)
                : f.touch                      ? tr(STR_BOOKSYNC_FOOTER_HINT)
                                               : tr(STR_SERIES_BUTTON_HINT),
                tr(STR_BOOKSYNC_FOOTER_BRAND));
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    painted = memo.revision;
  }
};
static_assert(sizeof(CardControlActivity) <= 512);
}  // namespace
void showCardControls(GfxRenderer& r, MappedInputManager& i) {
  auto activity = makeUniqueNoThrow<CardControlActivity>(r, i);
  if (!activity) {
    LOG_ERR("BSC4", "Card screen allocation failed");
    return;
  }
  activityManager.pushActivity(std::move(activity));
}
bool showStartupCardControls(GfxRenderer& r, MappedInputManager& i) {
  auto screen = makeUniqueNoThrow<CardControlActivity>(r, i, true);
  if (!screen) {
    LOG_ERR("BSC4", "Startup card screen allocation failed");
    return false;
  }
  activityManager.replaceActivity(std::move(screen));
  return true;
}
#ifdef SIMULATOR
bool cardStartupRecovered() { return fakeStartupRecovered; }
bool cardControlCenter(uint8_t i, int& x, int& y) {
  RenderLock lock;
  if (i >= 2 || !cardTargets[i].width) return false;
  x = cardTargets[i].x + cardTargets[i].width / 2;
  y = cardTargets[i].y + cardTargets[i].height / 2;
  return true;
}
uint8_t cardControlFocus() {
  RenderLock lock;
  return cardFocus;
}
void simulateCardReturnHold(bool held) { fakeReturnHold = held; }
uint8_t cardControlScene() {
  RenderLock lock;
  return cardScene;
}
void simulateCardHealth(uint8_t v) { fakeHealth = v; }
void simulateCardHost(uint8_t v) { fakeHost = static_cast<CardHost>(v); }
void simulateCardStartFailure(bool v) { fakeStartFailure = v; }
void simulateCardDrainHold(bool v) { fakeDrainHold = v; }
#endif
}  // namespace booksync
