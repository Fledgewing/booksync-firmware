#include "Bootstrap.h"

#include <BitmapHelpers.h>
#include <Epub.h>
#include <FreeInkUIGfxRenderer.h>
#include <FreeInkUIIcon.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <ScalableBuiltins.h>
#include <Utf8.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "CrossPointState.h"
#include "NativeWord.h"
#include "RecoveryScreen.h"
#include "booksync/import/Activation.h"
#include "booksync/services/ServerAdapter.h"
#include "booksync/system/ClockLabel.h"
#include "booksync/system/WidgetCopy.h"
#include "booksync/system/WidgetFocus.h"
#include "booksync/system/WidgetText.h"
#include "booksync/ui/WidgetChrome.h"
#include "components/icons/widgetIcons.h"
#ifndef SIMULATOR
#include <esp_mac.h>
#endif
#include "ArtworkCache.h"
#include "BatteryRuntime.h"
#include "BookDetailScreen.h"
#include "CatalogScreen.h"
#include "DeviceRuntime.h"
#include "LibrarySync.h"
#include "NetworkPhase.h"
#include "SettingsControlScreen.h"
#include "SettingsSecurityRuntime.h"
#include "SettingsSecurityScreen.h"
#include "activities/network/WifiSelectionActivity.h"
#include "booksync/reader/Bridge.h"
#include "booksync/services/Layout.h"
#ifndef SIMULATOR
#include <WiFi.h>
#endif
#include <HalClock.h>

#include "ReadingGate.h"
#include "RecentBooksStore.h"
#include "ReminderSettingsScreen.h"
#include "SavedChangesScreen.h"
#include "StorageScreen.h"
#include "activities/Activity.h"
#include "booksync/interface/DeviceMetrics.h"
#include "booksync/services/Layout.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/system/CatalogScreen.h"
#include "booksync/ui/CompactGrid.h"
#include "booksync/ui/EditorAddRemove.h"
#include "booksync/ui/Home.h"
#include "booksync/ui/HomeCards.h"
#include "booksync/ui/HomeGesture.h"
#include "booksync/ui/WidgetHost.h"
#include "booksync/ui/settings/HomeSettingsMenu.h"
#include "booksync/ui/widgets/Achievements.h"
#include "booksync/ui/widgets/Battery.h"
#include "booksync/ui/widgets/Buddy.h"
#include "booksync/ui/widgets/Clock.h"
#include "booksync/ui/widgets/Continue.h"
#include "booksync/ui/widgets/Discover.h"
#include "booksync/ui/widgets/Dust.h"
#include "booksync/ui/widgets/Forecast.h"
#include "booksync/ui/widgets/Glyph.h"
#include "booksync/ui/widgets/Goal.h"
#include "booksync/ui/widgets/Highlight.h"
#include "booksync/ui/widgets/Library.h"
#include "booksync/ui/widgets/Light.h"
#include "booksync/ui/widgets/Lists.h"
#include "booksync/ui/widgets/Monthly.h"
#include "booksync/ui/widgets/Moon.h"
#include "booksync/ui/widgets/NextStop.h"
#include "booksync/ui/widgets/Pages.h"
#include "booksync/ui/widgets/QuickControls.h"
#include "booksync/ui/widgets/Recommended.h"
#include "booksync/ui/widgets/Records.h"
#include "booksync/ui/widgets/Shelf.h"
#include "booksync/ui/widgets/Streak.h"
#include "booksync/ui/widgets/Sync.h"
#include "booksync/ui/widgets/Today.h"
#include "booksync/ui/widgets/Week.h"
#include "booksync/ui/widgets/When.h"
#include "booksync/ui/widgets/Word.h"
#include "booksync/ui/widgets/Year.h"
#include "booksync/ui/widgets/YearAgo.h"
#include "components/BookSyncPresentation.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace booksync {
namespace {
#ifdef SIMULATOR
Rect noticeTargets[3];
// Drawn Settings menu row targets; written under the render lock.
constexpr unsigned kMenuTargetSlots = 16;
Rect menuTargets[kMenuTargetSlots];
uint32_t scenePaints = 0;  // Read only while holding RenderLock in the scenario harness.
#endif
legacy::Activation upgrade;
// Independent connector scopes: two sync logins and up to eight acquisition
// accounts. No secrets or network clients are retained in these small values.
Account syncAccount(defaultServerAdapter()), nativeAccount(defaultServerAdapter());
Account acquisitionAccounts[8] = {Account(defaultServerAdapter()), Account(defaultServerAdapter()),
                                  Account(defaultServerAdapter()), Account(defaultServerAdapter()),
                                  Account(defaultServerAdapter()), Account(defaultServerAdapter()),
                                  Account(defaultServerAdapter()), Account(defaultServerAdapter())};
// Serialized boot/main-loop publication only. Future asynchronous auth must
// hand its result to this main-loop publisher before a presentation can adopt it.
void publishRetainedAccountView() {
  reader::setCaptureContext({});
  const auto account = syncAccount.snapshot();
  AccountView value;
  value.ticket = account.ticket;
  value.signedIn = account.signedIn;
  value.accountSupported = account.capabilities.account;
  value.syncSupported = account.capabilities.sync;
  value.catalogSupported = account.capabilities.acquisition;
  value.syncReady = account.syncAvailable();
  value.catalogReady = account.acquisitionAvailable();
  value.service = 1;
  value.selectedService = offlineLibrary().accountView().selectedService;
  value.available = true;
  const auto* label = defaultServerAdapter().serviceLabel();
  if (label) std::snprintf(value.serviceLabel.data(), value.serviceLabel.size(), "%s", label);
  publishAccountView(value);
}
std::atomic<bool> identityAdmitted{false}, upgradeAdmitted{false};
bool noticePending = false, recoveryRequired = false, priorReaderState = false;
#if CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS || CROSSINK_APP_CAP_REMINDERS
// Home actions use the Library interface; device configuration keeps its native Settings route.
class HomeSettingsActivity;
#ifdef SIMULATOR
HomeSettingsActivity* homeSettingsScene = nullptr;
#endif
constexpr StrId settingsMenuLabel(SettingsMenuLabel value) {
  switch (value) {
    case SettingsMenuLabel::WidgetsMenu:
      return StrId::STR_HOME_WIDGETS;
    case SettingsMenuLabel::RemindersMenu:
      return StrId::STR_REMINDERS;
    case SettingsMenuLabel::DeviceMenu:
      return StrId::STR_C4_HUB_TITLE;
    case SettingsMenuLabel::SyncMenu:
      return StrId::STR_REFRESH_FULL;
    case SettingsMenuLabel::ChangesMenu:
      return StrId::STR_SAVED_CHANGES;
    case SettingsMenuLabel::StorageMenu:
      return StrId::STR_C4_STORAGE;
    case SettingsMenuLabel::ResetMenu:
      return StrId::STR_SAVED_RESET;
    case SettingsMenuLabel::RestartMenu:
      return StrId::STR_RECOVERY_CRASH_SUMMARY_TITLE;
    case SettingsMenuLabel::BackMenu:
      return StrId::STR_BACK;
  }
  return StrId::STR_BACK;
}
class HomeSettingsActivity final : public Activity {
  uint8_t focus = 0;
  SyncStatus sync = SyncStatus::Idle;
  bool syncUnavailable = false, wasReading = true, hasRestartReport = false;
  const bool returnEditor;
  uint8_t entryCount() const { return HomeSettingsMenu::count(hasRestartReport); }
  HomeSettingsMenu::Item entry(unsigned i) const { return HomeSettingsMenu::item(i, hasRestartReport); }
  // Same page frame as every settings leaf: kit header, title line, kit rows.
  struct MenuLayout {
    BookSyncPresentation::Frame frame;
    int top, rowHeight;
    unsigned perPage, first;
    Rect pager;
    Rect row(unsigned slot) const { return frame.row(top + int(slot) * rowHeight, rowHeight); }
    unsigned pages(unsigned count) const { return (count + perPage - 1) / perPage; }
  };
  MenuLayout menuLayout() const {
    namespace kit = BookSyncPresentation;
    MenuLayout l{kit::settingsFrame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()), 0, 0, 1, 0, Rect{}};
    const auto c = l.frame.content();
    l.top = kit::flow(renderer, l.frame, tr(STR_SETTINGS_TITLE), nullptr).rowsY;
    l.rowHeight = l.frame.row(0, kit::kSettingsRowPixels).height;
    const int pagerHeight = DeviceMetrics::target(gpio.deviceIsX3()), gap = l.frame.unit(10);
    const int bottom = c.y + c.height;
    unsigned fit = std::max(1, (bottom - l.top) / l.rowHeight);
    if (fit < entryCount()) fit = std::max(1, (bottom - l.top - pagerHeight - gap) / l.rowHeight);
    l.perPage = std::min<unsigned>(fit, entryCount());
    l.first = focus / l.perPage * l.perPage;
    if (l.perPage < entryCount()) l.pager = Rect{c.x, l.top + int(l.perPage) * l.rowHeight + gap, c.width, pagerHeight};
    return l;
  }
  void turnPage(const MenuLayout& l, bool next) {
    focus = next                   ? std::min<unsigned>(entryCount() - 1, l.first + l.perPage)
            : l.first >= l.perPage ? l.first - l.perPage
                                   : 0;
    requestUpdate();
  }
  void leaveSettings() {
    if (returnEditor)
      finish();
    else
      activityManager.returnHome();
  }

  void performHomeSettingsAction() {
    using Destination = HomeSettingsMenu::Destination;
    switch (entry(focus).destination) {
      case Destination::StoragePage:
        showStorage(renderer, mappedInput, homeLibrary());
        break;
      case Destination::Restart:
        // Recheck before opening: a deleted report must not leave a stale route.
        if (homeLibrary().recoveryView().reports)
          showRecovery(renderer, mappedInput, homeLibrary(), RecoveryScene::Summary);
        break;
      case Destination::ChangesPage:
        showSavedChanges(renderer, mappedInput, homeLibrary(), SavedChangesScene::Status);
        break;
      case Destination::Reset:
        showSavedChanges(renderer, mappedInput, homeLibrary(), SavedChangesScene::ResetConfirm);
        break;
      case Destination::Sync:
        // Emulator proof that the row, not just the menu, took the input.
        LOG_INF("BSS", "Home settings sync row");
        setNetworkReading(!installNetworkMemory());
        if (sync != SyncStatus::Waiting && sync != SyncStatus::Running)
          syncUnavailable = homeLibrary().submit(Intent::Sync) != CommandStatus::Accepted;
        sync = homeLibrary().syncStatus();
        activityManager.requestUpdateAndWait();
        break;
      case Destination::Device:
        showDeviceSettings(renderer, mappedInput);
        break;
      case Destination::RemindersPage:
        selectRemindersEntry();
        break;
      case Destination::Widgets:
        if (returnEditor) {
          setResult(OptionSelectionResult{0});
          finish();
        } else {
          auto editor = createHomeEditor(renderer, mappedInput);
          if (editor) startActivityForResult(std::move(editor), [](const ActivityResult&) {});
        }
        break;
      case Destination::Back:
        break;
    }
  }

 public:
  HomeSettingsActivity(GfxRenderer& renderer, MappedInputManager& input, bool returnEditor = false)
      : Activity("Home menu", renderer, input), returnEditor(returnEditor) {}
  void selectRemindersEntry() { showReminderSettings(renderer, mappedInput); }
  // Pushed over a live Home (returnEditor), this menu is where the user
  // watches and starts Library sync (Destination::Sync, loop()); opening it
  // must not end the sync it shows. ActivityManager keeps the network phase
  // for a pushed observer. The replace path (X3, text-only Home) frees Home
  // and still ends it.
  bool observesNetworkWork() const override { return returnEditor; }
  void onEnter() override {
    Activity::onEnter();
#ifdef SIMULATOR
    homeSettingsScene = this;
#endif
    // X3 replaces Home, whose exit retires network admission. This menu is
    // also a non-reading foreground and must admit its Library sync intent.
    LOG_INF("BSS", "Home settings open");
    hasRestartReport = homeLibrary().recoveryView().reports != 0;
    wasReading = networkAdmission().isReading();
    setNetworkReading(!installNetworkMemory());
    requestUpdate();
  }
  void onExit() override {
#ifdef SIMULATOR
    if (homeSettingsScene == this) homeSettingsScene = nullptr;
#endif
    setNetworkReading(wasReading);
    Activity::onExit();
  }
  void loop() override {
    if (!networkDisplayReady()) return;
    const bool reports = homeLibrary().recoveryView().reports != 0;
    if (reports != hasRestartReport) {
      RenderLock lock;
      hasRestartReport = reports;
      focus = std::min<uint8_t>(focus, entryCount() - 1);
      requestUpdate();
    }
    const auto current = homeLibrary().syncStatus();
    if (sync != current) {
      sync = current;
      requestUpdate();
    }
    const auto swipe = mappedInput.wasSwipe();
    if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down)
      turnPage(menuLayout(), swipe == MappedInputManager::SwipeDir::Up);
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      leaveSettings();
    } else {
      if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down)) ||
          mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
        const int direction = mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up)) ? -1 : 1;
        focus = (focus + entryCount() + direction) % entryCount();
        requestUpdate();
      }
      int x = 0, y = 0;
      bool activate = mappedInput.wasReleased(MappedInputManager::Button::Confirm);
      if (mappedInput.wasScreenTapped(x, y)) {
        const auto l = menuLayout();
        auto hit = [x, y](Rect r) { return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height; };
        if (hit(l.frame.back())) {
          leaveSettings();
          return;
        }
        if (hit(l.pager)) {
          turnPage(l, x >= l.pager.x + l.pager.width / 2);
          return;
        }
        for (unsigned slot = 0; slot < l.perPage && l.first + slot < entryCount(); ++slot)
          if (hit(l.row(slot))) {
            focus = l.first + slot;
            activate = true;
            break;
          }
      }
      if (activate && entry(focus).destination != HomeSettingsMenu::Destination::Sync && settingsSecurityLocked()) {
        auto gate = createSettingsSecurityGate(renderer, mappedInput);
        if (gate)
          startActivityForResult(std::move(gate), [this](const ActivityResult& result) {
            const auto* selected = std::get_if<OptionSelectionResult>(&result.data);
            if (!result.isCancelled && selected && selected->index == 1) performHomeSettingsAction();
          });
      } else if (activate)
        performHomeSettingsAction();
    }
  }
  bool allowsReminderOverlay() const override { return true; }
  void render(RenderLock&&) override {
    // Paint uses only menu-local values; Library intent/polling stays in loop().
    namespace kit = BookSyncPresentation;
    renderer.clearScreen();
    const auto l = menuLayout();
    const auto& f = l.frame;
    const auto c = f.content();
    kit::header(renderer, f, tr(STR_SETTINGS_SUBTITLE));
    kit::paragraph(renderer, f,
                   Rect{c.x, kit::flow(renderer, f, tr(STR_SETTINGS_TITLE), nullptr).titleY, c.width, f.unit(100)},
                   tr(STR_SETTINGS_TITLE), kit::Type::Title);
    const char* status = syncUnavailable                ? tr(STR_HOME_SYNC_SETUP)
                         : sync == SyncStatus::Waiting  ? tr(STR_HOME_SYNC_WAITING)
                         : sync == SyncStatus::Running  ? tr(STR_HOME_SYNC_RUNNING)
                         : sync == SyncStatus::Complete ? tr(STR_HOME_SYNC_COMPLETE)
                         : sync == SyncStatus::Failed   ? tr(STR_SYNC_FAILED_MSG)
                                                        : nullptr;
#ifdef SIMULATOR
    for (auto& target : menuTargets) target = Rect{};
#endif
    for (unsigned slot = 0; slot < l.perPage && l.first + slot < entryCount(); ++slot) {
      const unsigned i = l.first + slot;
      const char* label = I18N.get(settingsMenuLabel(entry(i).label));
      char numbered[96]{};
      if constexpr (CROSSINK_APP_REMINDER_TEXT_LAYOUT) {
        std::snprintf(numbered, sizeof(numbered), tr(STR_REMINDER_NUMBERED_FORMAT), i + 1, label);
        label = numbered;
      }
      const bool syncRow = entry(i).destination == HomeSettingsMenu::Destination::Sync;
      kit::row(renderer, f, l.row(slot), label, syncRow ? status : nullptr, !f.touch && focus == i, !syncRow);
#ifdef SIMULATOR
      if (i < kMenuTargetSlots) menuTargets[i] = l.row(slot);
#endif
    }
    kit::pager(renderer, f, l.pager, l.first / l.perPage, l.pages(entryCount()));
    kit::footer(renderer, f, tr(STR_SETTINGS_TITLE),
                f.touch ? tr(STR_BOOKSYNC_FOOTER_HINT) : tr(STR_SERIES_BUTTON_HINT), tr(STR_BOOKSYNC_FOOTER_BRAND));
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  }
};
static_assert(sizeof(HomeSettingsActivity) <= 512);
#endif
class ShellActivity final : public Activity {
  Library& library;
  Home home;
  UpgradeNotice notice;
  bool editorOnly = false, editorStarted = false;
#if CROSSINK_APP_CAP_HOME_EDITOR
  EditorAddRemove editor;
#if CROSSINK_APP_CAP_TOUCH
  // Fixed SDK hit table reused across frames; no naming-time heap allocation.
  static_assert(sizeof(freeink::ui::InteractionBuffer<56>) <= 2048);
  static_assert(sizeof(freeink::ui::KeyboardEntry) <= 32);
  mutable freeink::ui::InteractionBuffer<56> pageKeys;
  freeink::ui::KeyboardEntry pageEntry;
#endif
  bool namingAttached = false;
  mutable char defaultPageName[24]{};
#endif
  mutable widgets::TimeDrawing timeDrawing;  // Reused geometry keeps the renderer task frame small.
  mutable char batteryTextBuffer[96]{}, batteryCaptionBuffer[128]{};
  mutable widgets::BatteryDrawing batteryDrawing;  // Reused 244-byte geometry, not task-stack storage.
  mutable widgets::WordDrawing wordDrawing;        // Reused 168-byte geometry outside the task stack.
  mutable widgets::BuddyDrawing buddyDrawing;      // Reused 144-byte geometry keeps paint scratch off task stacks.
  std::string bookPath;
  // One fallible Home-lifetime allocation; WidgetHost enforces its combined bound.
  // page is too large for the task stack and must be freed before reader entry.
  std::unique_ptr<WidgetHost> widgets;
  mutable char datedCaption[128]{};
  mutable widgets::YearAgoDrawing datedDrawing;
  // Reused <=160-byte paint scratch avoids adding a chart array to each render frame.
  mutable widgets::StatsDrawing statsDrawing;
  mutable widgets::AchievementDrawing awardDrawing;
  mutable char awardCaptionBuffer[384]{};
#if CROSSINK_APP_CAP_DUST_HISTORY
  // One cached cover and fixed text/geometry scratch, owned by this Home.
  // All preparation occurs in loop; paint reads these values only.
  CoverBitmap dustCoverBitmap{};
  BookKey dustCoverKey{};
  CoverReference dustCoverReference{};
  bool dustCoverKnown = false, dustCoverRequested = false;
  mutable widgets::DustDrawing dustDrawing{};
  mutable char dustCaption[256]{};
#endif
  mutable char highlightExcerptBuffer[224]{};
  mutable widgets::NextStopDrawing routeDrawing;
  uint8_t focus = 0, focusRow = 0;
  bool lastAvailable = false;
  static bool deviceNavigation(void* context, DeviceCommand command) {
    if (command.action != DeviceAction::Wifi) return false;
    auto& self = *static_cast<ShellActivity*>(context);
    if (command.value) {
      // Reuse the approved native foreground network picker and its keyboard.
      // Its controller outlives this frame and is owned by ActivityManager.
      auto picker = makeUniqueNoThrow<WifiSelectionActivity>(self.renderer, self.mappedInput, true);
      if (!picker) {
        LOG_ERR("BSD", "Cannot allocate native Wi-Fi picker");
        return false;
      }
      self.startActivityForResult(std::move(picker),
                                  [](const ActivityResult&) { activityManager.persistGlobalSettings(); });
      return true;
    }
#ifndef SIMULATOR
    // DeviceBridge and DeviceRuntime both require the sole network owner idle.
    // No transport/task is stopped underneath an admitted worker.
    WiFi.disconnect(false);
    if (!WiFi.mode(WIFI_OFF)) {
      LOG_ERR("BSD", "Native Wi-Fi stop deferred");
      return false;
    }
#endif
    return true;
  }
  HomeGesture homeGesture;
  uint8_t cardFirst = 0;
  char nativeClock[16]{};
#ifdef SIMULATOR
  bool widgetGridScene = false;
#endif
  bool textEditorLayout() const {
#if CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
    // Layout::project always supplies the X3 text layout. Make that device
    // policy visible here too, so C3 does not retain the spatial editor.
    return true;
#else
    return widgets->page().textOnly;
#endif
  }
  bool deviceHome() const {
#ifdef SIMULATOR
    if (widgetGridScene) return false;
#endif
    // One card Home on every device (docs/booksync/x4-redesign.md); the
    // widget grid remains only inside the Home editor.
    return !editorOnly && homeEditorClosed();
  }
  int physicalTarget() const { return DeviceMetrics::target(gpio.deviceIsX3()); }
  // The card Home (docs/booksync/x4-redesign.md): a large status bar, full
  // width cards and a tab bar. Geometry lives in booksync/ui/HomeCards.h.
  homecards::Box cardScreen() const {
    const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, false, false);
    return homecards::Box{safe.x, safe.y, safe.width, safe.height};
  }
  homecards::Box cardArea() const {
    const auto s = cardScreen();
    return homecards::cardsArea(s.x, s.y, s.width, s.y + s.height);
  }
  homecards::Plan cardPlan(uint8_t first = UINT8_MAX) const {
    if (!widgets) return {};
    const auto& page = widgets->page();
    WidgetKind kinds[HomeWidgets];
    for (uint8_t i = 0; i < page.count; ++i) kinds[i] = page.widgets[i].kind;
    return homecards::plan(kinds, page.count, first == UINT8_MAX ? cardFirst : first, cardArea());
  }
  uint8_t previousCardScreen() const {
    const auto& page = widgets->page();
    WidgetKind kinds[HomeWidgets];
    for (uint8_t i = 0; i < page.count; ++i) kinds[i] = page.widgets[i].kind;
    return homecards::previousFirst(kinds, page.count, cardFirst, cardArea());
  }
  uint8_t visibleCards() const {
    const auto p = cardPlan();
    return p.next - p.first;
  }
  homecards::Box cardBox(const homecards::Plan& p, uint8_t widget) const {
    for (uint8_t s = 0; s < p.count; ++s)
      if (p.slots[s].widget == widget) return p.slots[s].box;
    return {};
  }
  // Rows a list card shows; menu cards show their tiles.
  uint8_t cardRows(uint8_t index) const {
    const auto kind = widgets->page().widgets[index].kind;
    if (kind == WidgetKind::Lists) return std::min<uint8_t>(homecards::MaxRows, widgets->listsValues(index).count);
    const auto view = widgets->view(index);
    return view.rows && view.viewState == WidgetState::Known ? std::min<int>(homecards::MaxRows, view.count) : 0;
  }
  // Button focus stops: each row or tile, else the whole card.
  uint8_t cardItems(uint8_t index) const {
    if (!widgets || index >= widgets->page().count) return 1;
    const auto kind = widgets->page().widgets[index].kind;
    switch (homecards::cardShape(kind)) {
      case homecards::Shape::Menu:
        return homecards::menuItems(kind);
      case homecards::Shape::List:
        return std::max<uint8_t>(1, cardRows(index));
      default:
        return 1;
    }
  }
  // Card hit (-1 heading, 0.. row/tile) to the WidgetHost item it dispatches.
  int cardDispatchItem(uint8_t index, int hit) const {
    const auto& page = widgets->page();
    const auto kind = page.widgets[index].kind;
    if (homecards::cardShape(kind) != homecards::Shape::List) return hit < 0 ? 0 : hit;
    const bool rows = cardRows(index) > 0;
    if (kind == WidgetKind::Lists) return hit < 0 || !rows ? 0 : hit + 1;
    if (kind == WidgetKind::Browse) return 0;
    if (page.textOnly || kind == WidgetKind::Recommended) return rows && hit >= 0 ? hit : -1;
    if (!rows) hit = -1;  // An empty list opens its destination.
    if (kind == WidgetKind::Shelf) return hit + 1;
    if (kind == WidgetKind::Discover) return hit < 0 ? 0 : hit + 2;
    return hit < 0 ? 0 : hit;
  }
  void activateCard(uint8_t index, int hit) {
    focus = index;
    focusRow = hit < 0 ? 0 : hit;
    if (widgets->retryWidget(index)) return;
    const int item = cardDispatchItem(index, hit);
    if (item >= 0) widgets->dispatchWidget(index, item);
  }
  void stepDeviceFocus(int direction) {
    if (!widgets || !widgets->page().count) return;
    const auto p = cardPlan();
    if (direction > 0 && focusRow + 1 < cardItems(focus))
      ++focusRow;
    else if (direction < 0 && focusRow)
      --focusRow;
    else {
      const int next = int(focus) + direction;
      if (next >= p.first && next < p.next) {
        focus = next;
        focusRow = direction < 0 ? cardItems(focus) - 1 : 0;
      } else {
        turnDeviceCards(direction);
        if (direction < 0 && widgets->page().count) {
          focus = std::max<int>(cardFirst, cardPlan().next - 1);
          focusRow = cardItems(focus) - 1;
        }
        return;
      }
    }
    requestUpdate();
  }
  void enterHomePage(int page) {
    if (!widgets || page < 0 || page >= widgets->page().pages || page == widgets->page().page) return;
    widgets->enter(page);
    cardFirst = focus = focusRow = 0;
    requestUpdate();
  }
  void turnDeviceCards(int direction) {
    if (!widgets) return;
    const auto p = cardPlan();
    if (direction > 0 && p.next < widgets->page().count && p.next != cardFirst)
      cardFirst = p.next;
    else if (direction < 0 && cardFirst)
      cardFirst = previousCardScreen();
    else {
      enterHomePage(int(widgets->page().page) + direction);
      return;
    }
    focus = cardFirst;
    focusRow = 0;
    requestUpdate();
  }
  void openTab(homecards::Tab tab) {
    if (tab == homecards::Tab::Settings) {
      openHomeSettings();
    } else if (tab == homecards::Tab::Library) {
      library.submit(Intent::BrowseLibrary);
    } else if (widgets) {
      // Home again turns to the next widget page (Home, Stats, ...), so every
      // page is one tap away and the first tap always lands on Home.
      const auto& page = widgets->page();
      if (cardFirst) {
        cardFirst = focus = focusRow = 0;
        requestUpdate();
      } else
        enterHomePage(page.page + 1 < page.pages ? page.page + 1 : 0);
    }
  }
  // Shared by the grid and card Homes: swipe up from the bottom edge opens
  // Settings and horizontal swipes turn pages. Card Homes also scroll cards.
  bool homeGestureInput() {
    if (!homeEditorClosed() || editorOnly) return false;
    int x = 0, y = 0;
    const bool multiple = gpio.getTouchSnapshot().reportedCount > 1;
    if (mappedInput.wasScreenTouchDown(x, y))
      homeGesture.trackHomeContact(true, false, false, multiple, x, y, millis(), renderer.getScreenHeight(),
                                   physicalTarget());
    const bool held = mappedInput.isScreenTouchHeld(x, y);
    const auto action = homeGesture.trackHomeContact(false, held, mappedInput.wasScreenTouchReleased(), multiple, x, y,
                                                     millis(), renderer.getScreenHeight(), physicalTarget());
    if (action == HomeGesture::Action::Settings) {
      openHomeSettings();
      return true;
    }
    if (widgets && (action == HomeGesture::Action::Next || action == HomeGesture::Action::Previous)) {
      enterHomePage(int(widgets->page().page) + (action == HomeGesture::Action::Next ? 1 : -1));
      return true;
    }
    if (deviceHome() && (action == HomeGesture::Action::Up || action == HomeGesture::Action::Down)) {
      turnDeviceCards(action == HomeGesture::Action::Up ? 1 : -1);
      return true;
    }
    return false;
  }
  // Push Settings over this live Home so leaving it is a pop, not a rebuild of
  // Home's library, widgets and artwork from SD. X3 and the parked text-only
  // Home keep the replace: they free Home's memory while Settings is open.
  // Every Settings entry (tab, status bar, swipe up) comes through here.
  void openHomeSettings() {
#if CROSSINK_APP_CAP_REMINDERS || CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
    if (!widgets || editorOnly || BOOKSYNC_WIDGET_C3 || widgets->page().textOnly) {
      showHomeSettings(renderer, mappedInput);
      return;
    }
    // Keep this Home and its Library owned by the activity stack. The menu
    // returns an action; it never substitutes the default Library or opens a
    // second Home editor over this one.
    auto settings = makeUniqueNoThrow<HomeSettingsActivity>(renderer, mappedInput, true);
    if (!settings) {
      LOG_ERR("BSH", "Cannot allocate Home settings");
      return;
    }
    startActivityForResult(std::move(settings), [this](const ActivityResult& result) {
#if CROSSINK_APP_CAP_HOME_EDITOR
      const auto* selected = std::get_if<OptionSelectionResult>(&result.data);
      if (!result.isCancelled && selected && selected->index == 0) {
        editor.enter();
        requestUpdate();
      }
#else
      (void)result;
#endif
    });
#else
    showHomeSettings(renderer, mappedInput);
#endif
  }
  uint16_t cardBattery = UINT16_MAX;
  bool deviceHomeInput() {
    if (!deviceHome()) return false;
    char clock[sizeof(nativeClock)]{};
    clockLabel(library.clockStatus(), clock, sizeof(clock), SETTINGS.clockFormat == 1);
    const auto battery = library.deviceStatus().battery;
    const uint16_t percent = battery.percentKnown && battery.percent <= 100 ? battery.percent : UINT16_MAX;
    if (std::strcmp(clock, nativeClock) || percent != cardBattery) {
      std::memcpy(nativeClock, clock, sizeof(clock));
      cardBattery = percent;
      requestUpdate();
    }
    int x = 0, y = 0;
    if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Right))) {
      openTab(homecards::Tab::Settings);
      return true;
    }
    if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Left))) {
      openTab(homecards::Tab::Library);
      return true;
    }
    if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) {
      stepDeviceFocus(1);
      return true;
    }
    if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
      stepDeviceFocus(-1);
      return true;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) && widgets && widgets->page().count) {
      activateCard(focus, focusRow);
      return true;
    }
    if (!mappedInput.wasScreenTapped(x, y)) return false;
    const auto screen = cardScreen();
    // The battery half of the status bar is a second, familiar way into Settings.
    if (y < screen.y + homecards::StatusPixels && x >= screen.x + screen.width / 2) {
      LOG_INF("BSQI", "Input preparing=%u action=1", unsigned(library.catalogPreparation().preparingCatalog));
      openTab(homecards::Tab::Settings);
      return true;
    }
    for (uint8_t t = 0; t < homecards::TabCount; ++t)
      if (homecards::tabBox(screen.x, screen.width, screen.y + screen.height, t, homecards::TabCount).encloses(x, y)) {
        LOG_INF("BSQI", "Input preparing=%u tab=%u", unsigned(library.catalogPreparation().preparingCatalog),
                unsigned(t));
        openTab(homecards::TabOrder[t]);
        return true;
      }
    if (!widgets) return false;
    const auto p = cardPlan();
    for (uint8_t s = 0; s < p.count; ++s) {
      const auto i = p.slots[s].widget;
      const int hit = homecards::cardHit(widgets->page().widgets[i].kind, p.slots[s].box, x, y);
      if (hit == -2) continue;
      activateCard(i, hit);
      return true;
    }
    return false;
  }
  bool refreshConfirmHeld = false;
  bool refreshHoldInput() {
    if (!widgets || !widgets->page().count) return false;
    const auto refreshAction = [&](uint8_t widget, unsigned row) {
      const auto kind = widgets->page().widgets[widget].kind;
      return (kind == WidgetKind::Sync && row == 0) || (kind == WidgetKind::QuickControls && row == 3);
    };
    if (!mappedInput.isPressed(MappedInputManager::Button::Confirm)) refreshConfirmHeld = false;
    if (refreshConfirmHeld) return true;
    if (focus < widgets->page().count && refreshAction(focus, focusRow) &&
        mappedInput.isPressed(MappedInputManager::Button::Confirm) && mappedInput.getHeldTime() >= 1000) {
      refreshConfirmHeld = true;
      mappedInput.suppressNextConfirmRelease();
      widgets->dispatchWidget(focus, focusRow, true);
      return true;
    }
    int x = 0, y = 0;
    unsigned long heldMs = 0;
    if (!mappedInput.isScreenTouchTapCandidate(x, y, heldMs)) return false;
    const auto plan = deviceHome() ? cardPlan() : homecards::Plan{};
    for (uint8_t i = 0; i < widgets->page().count; ++i) {
      unsigned row = 0;
      if (deviceHome()) {
        const auto box = cardBox(plan, i);
        const int hit = homecards::cardHit(widgets->page().widgets[i].kind, box, x, y);
        if (hit == -2) continue;
        row = unsigned(std::max(0, hit));
      } else {
        const auto rect = tileRect(i);
        if (x < rect.x || x >= rect.x + rect.width || y < rect.y || y >= rect.y + rect.height) continue;
        row = widgets->hitWidgetRow(i, widgetBox(i), x - rect.x, y - rect.y);
      }
      if (!refreshAction(i, row)) return false;
      if (heldMs >= 1000) {
        mappedInput.suppressCurrentTouchContact();
        widgets->dispatchWidget(i, row, true);
      }
      return true;  // Keep a short refresh contact away from Home's editor hold.
    }
    return false;
  }
  // --- Card Home painting ---------------------------------------------------
  using CardType = BookSyncPresentation::Type;
  Rect cardRect(homecards::Box b) const { return Rect{b.x, b.y, b.width, b.height}; }
  void cardText(homecards::Box b, const char* label, CardType type, bool centered = false, bool black = true) const {
    BookSyncPresentation::text(renderer, cardFrame(), cardRect(b), label, type, centered, black);
  }
  BookSyncPresentation::Frame cardFrame() const {
    return BookSyncPresentation::frame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3());
  }
  void paintStatusBar() const {
    const auto s = cardScreen();
    const int m = homecards::Margin, h = homecards::StatusPixels;
    cardText({s.x + m, s.y, s.width / 2, h}, nativeClock[0] ? nativeClock : I18N.get(homeClockUnknownCopy()),
             CardType::Display);
    // Battery: a drawn cell and a bold percentage, right aligned.
    char percent[16]{};
    if (cardBattery <= 100) std::snprintf(percent, sizeof(percent), "%u%%", unsigned(cardBattery));
    const int textWidth = percent[0] ? renderer.getTextWidth(BookSyncPresentation::font(CardType::Title), percent,
                                                             BookSyncPresentation::weight(CardType::Title))
                                     : 0;
    const int right = s.x + s.width - m;
    const int cellW = 36, cellH = 20, cellY = s.y + (h - cellH) / 2;
    const int cellX = right - cellW - 4;
    renderer.drawRect(cellX, cellY, cellW, cellH, 2, true);
    renderer.fillRect(cellX + cellW, cellY + 6, 4, cellH - 12, true);
    if (cardBattery <= 100) renderer.fillRect(cellX + 4, cellY + 4, (cellW - 8) * cardBattery / 100, cellH - 8, true);
    if (percent[0]) cardText({cellX - 8 - textWidth, s.y, textWidth, h}, percent, CardType::Title);
    const auto preparation = library.catalogPreparation();
    if (preparation.preparingCatalog) {
      char progress[48];
      std::snprintf(progress, sizeof(progress), "%s %u/%u", tr(STR_INDEXING), unsigned(preparation.preparedBooks),
                    unsigned(preparation.preparationBooks));
      cardText({s.x + s.width / 2 - 70, s.y, 140, h}, progress, CardType::Caption, true);
    }
    renderer.fillRect(s.x, s.y + h - 2, s.width, 2, true);
  }
  void paintTabBar() const {
    const auto s = cardScreen();
    const int bottom = s.y + s.height;
    renderer.fillRect(s.x, bottom - homecards::TabPixels, s.width, 2, true);
    for (uint8_t t = 0; t < homecards::TabCount; ++t) {
      const auto tab = homecards::TabOrder[t];
      const auto b = homecards::tabBox(s.x, s.width, bottom, t, homecards::TabCount);
      const bool active = tab == homecards::Tab::Home;
      const char* label = tab == homecards::Tab::Home      ? tr(STR_HOME)
                          : tab == homecards::Tab::Library ? tr(STR_LIBRARY)
                                                           : tr(STR_SETTINGS_SHORT);
      const int pages = widgets ? widgets->page().pages : 1;
      // Inset 4 px top and bottom so the label never runs off the screen edge.
      const int labelH = (active && pages > 1 ? b.height - 16 : b.height) - 8;
      // Active tab: black text on white with a thick bar on top. Inverted
      // labels ghost on a fast e-ink refresh, so no tab is drawn white on black.
      if (active) renderer.fillRect(b.x + 8, b.y, b.width - 16, 6, true);
      cardText({b.x + 6, b.y + 4, b.width - 12, labelH}, active && widgets ? pageLabel(widgets->page()) : label,
               active ? CardType::Title : CardType::Label, true);
      if (active && pages > 1) {
        // Page dots: the current page filled, the others outlined.
        const int dot = 8, gap = 8, width = pages * dot + (pages - 1) * gap;
        int x = b.x + (b.width - width) / 2;
        for (int p = 0; p < pages; ++p, x += dot + gap) {
          if (p == widgets->page().page)
            renderer.fillRect(x, b.y + b.height - 16, dot, dot, true);
          else
            renderer.drawRect(x, b.y + b.height - 16, dot, dot, 1, true);
        }
      }
    }
  }
  bool cardFocused(uint8_t index) const { return !mappedInput.hasTouch() && focus == index; }
  void paintCardEmpty(homecards::Box area, uint8_t index) const {
    const auto kind = widgets->page().widgets[index].kind;
    BookSyncPresentation::paragraph(renderer, cardFrame(), cardRect(area),
                                    I18N.get(homeCardCopy(kind, widgets->view(index).viewState)), CardType::Body);
  }
  void formatStat(uint8_t index, char* value, size_t size) const {
    const auto kind = widgets->page().widgets[index].kind;
    value[0] = 0;
    if (kind == WidgetKind::Clock) {
      if (nativeClock[0]) std::snprintf(value, size, "%s", nativeClock);
      return;
    }
    if (kind == WidgetKind::Battery) {
      if (cardBattery <= 100) std::snprintf(value, size, "%u%%", unsigned(cardBattery));
      return;
    }
    const auto stats = widgets->statsCard(index);
    if (!stats || stats->state != StatsCardState::Ready || !stats->value.known) return;
    const auto n = static_cast<unsigned long long>(stats->value.value);
    if (kind == WidgetKind::Week || kind == WidgetKind::Today || kind == WidgetKind::Year ||
        kind == WidgetKind::Monthly || kind == WidgetKind::Forecast) {
      // Ten hours or more reads as whole hours so the number fits a half card.
      if (stats->hours >= 10)
        std::snprintf(value, size, tr(STR_HOME_STATS_HOURS_FORMAT), static_cast<unsigned long long>(stats->hours));
      else
        std::snprintf(value, size, tr(STR_HOME_STATS_TIME_FORMAT), static_cast<unsigned long long>(stats->hours),
                      static_cast<unsigned long long>(stats->minutes));
    } else if (kind == WidgetKind::Goal && stats->best.known)
      std::snprintf(value, size, "%llu/%llu", n, static_cast<unsigned long long>(stats->best.value));
    else
      std::snprintf(value, size, "%llu", n);
  }
  void paintStatCard(homecards::Box b, uint8_t index) const {
    const auto kind = widgets->page().widgets[index].kind;
    const int pad = homecards::Pad;
    cardText({b.x + pad, b.y + 12, b.width - 2 * pad, 28}, widgetTitle(kind), CardType::Label);
    char value[48];
    formatStat(index, value, sizeof(value));
    const homecards::Box rest{b.x + pad, b.y + 44, b.width - 2 * pad, b.height - 52};
    if (!value[0]) {
      paintCardEmpty(rest, index);
      return;
    }
    cardText({rest.x, rest.y, rest.width, 46}, value, CardType::Display);
    if (kind == WidgetKind::Streak) cardText({rest.x, rest.y + 48, rest.width, 26}, tr(STR_STATS_DAYS), CardType::Body);
  }
  void paintHeroCard(homecards::Box b, uint8_t index) const {
    const auto view = widgets->view(index);
    const int pad = homecards::Pad;
    cardText({b.x + pad, b.y + 12, b.width - 2 * pad, 28}, widgetTitle(WidgetKind::Continue), CardType::Label);
    const homecards::Box body{b.x + pad, b.y + 44, b.width - 2 * pad, b.height - 56};
    if (view.viewState != WidgetState::Known || !view.rows || !view.count) {
      paintCardEmpty(body, index);
      return;
    }
    const auto& row = view.rows[0];
    BookSyncPresentation::paragraph(renderer, cardFrame(), Rect{body.x, body.y, body.width, 64}, row.title.data(),
                                    CardType::Title);
    if (!row.progressKnown) return;
    const int barY = b.y + b.height - 36, barW = body.width - 80;
    renderer.drawRect(body.x, barY, barW, 16, 2, true);
    renderer.fillRect(body.x + 3, barY + 3, (barW - 6) * std::min<int>(row.progressPercent, 100) / 100, 10, true);
    char progress[16];
    std::snprintf(progress, sizeof(progress), "%u%%", unsigned(row.progressPercent));
    cardText({body.x + barW, barY - 8, 80, 32}, progress, CardType::Title, true);
  }
  const char* syncStatusText(const SyncWidget* value, TimeCardState state) const {
    if (!value) return tr(STR_HOME_CARD_NOT_SYNCED);
    return I18N.get(homeSyncCardCopy(value->issue, state));
  }
  void paintActionCard(homecards::Box b, uint8_t index) const {
    const int pad = homecards::Pad;
    const int pillW = std::min(176, b.width / 2 - pad);
    const homecards::Box action{b.x + b.width - pad - pillW, b.y + (b.height - 56) / 2, pillW, 56};
    const homecards::Box left{b.x + pad, b.y + 12, action.x - b.x - 2 * pad, b.height - 24};
    cardText({left.x, left.y, left.width, 30}, tr(STR_SYNC), CardType::Title);
    char caption[48]{};
    const char* status = tr(STR_HOME_CARD_NOT_SYNCED);
    if constexpr (BOOKSYNC_WIDGET_SYNC) {
      const auto* value = widgets->syncCard(index);
      const auto state = value ? widgets::Sync::syncState(*value) : TimeCardState::NotSaved;
      if (value && value->ageKnown && (value->issue == SyncIssue::NoIssue || value->issue == SyncIssue::ClockUnknown)) {
        const auto age = static_cast<unsigned long>(value->ageSeconds);
        if (age >= 86400)
          std::snprintf(caption, sizeof(caption), tr(STR_HOME_SYNC_DAYS_FORMAT), age / 86400);
        else if (age >= 3600)
          std::snprintf(caption, sizeof(caption), tr(STR_HOME_SYNC_HOURS_FORMAT), age / 3600);
        else if (age >= 60)
          std::snprintf(caption, sizeof(caption), tr(STR_HOME_SYNC_MINUTES_FORMAT), age / 60);
        status = caption[0] ? caption : tr(STR_HOME_SYNC_JUST_NOW);
      } else
        status = syncStatusText(value, state);
    }
    BookSyncPresentation::paragraph(renderer, cardFrame(), Rect{left.x, left.y + 32, left.width, left.height - 32},
                                    status, CardType::Body);
    renderer.fillRoundedRect(action.x, action.y, action.width, action.height, action.height / 2, Color::Black);
    cardText(action, tr(STR_HOME_SYNC_NOW), CardType::Title, true, false);
  }
  const char* cardRowTitle(uint8_t index, uint8_t row) const {
    if (widgets->page().widgets[index].kind == WidgetKind::Lists)
      return widgets->listsValues(index).entries[row].name.data();
    return widgets->view(index).rows[row].title.data();
  }
  const char* cardTitle(uint8_t index) const {
    const auto& placement = widgets->page().widgets[index];
    if (placement.kind == WidgetKind::Shelf) return shelfTitle(placement.source);
    if (placement.kind == WidgetKind::Browse) return tr(STR_HOME_STATS_ON_READER);
    return widgetTitle(placement.kind);
  }
  void paintListCard(homecards::Box b, uint8_t index) const {
    const auto view = widgets->view(index);
    const int pad = homecards::Pad;
    cardText({b.x + pad, b.y + 8, b.width - 2 * pad - 40, homecards::CardTitle - 12}, cardTitle(index),
             CardType::Title);
    cardText({b.x + b.width - pad - 32, b.y + 8, 32, homecards::CardTitle - 12}, "\xE2\x80\xBA", CardType::Title, true);
    renderer.drawLine(b.x + pad, b.y + homecards::CardTitle - 2, b.x + b.width - pad, b.y + homecards::CardTitle - 2);
    const uint8_t rows = cardRows(index);
    if (!rows) {
      paintCardEmpty({b.x + pad, b.y + homecards::CardTitle + 12, b.width - 2 * pad, homecards::RowPixels * 2}, index);
      return;
    }
    for (uint8_t r = 0; r < rows; ++r) {
      const auto cell = homecards::listRow(b, r);
      if (cell.y + cell.height > b.y + b.height) break;
      const bool focused = cardFocused(index) && focusRow == r;
      if (focused) renderer.fillRect(cell.x - 6, cell.y + 2, cell.width + 12, cell.height - 4, true);
      int textW = cell.width;
      if (view.rows && widgets->page().widgets[index].kind != WidgetKind::Lists && view.rows[r].progressKnown) {
        char progress[16];
        std::snprintf(progress, sizeof(progress), "%u%%", unsigned(view.rows[r].progressPercent));
        cardText({cell.x + cell.width - 64, cell.y, 64, cell.height}, progress, CardType::Label, false, !focused);
        textW -= 72;
      }
      cardText({cell.x, cell.y, textW, cell.height}, cardRowTitle(index, r), CardType::Label, false, !focused);
      if (r + 1 < rows)
        renderer.drawLine(cell.x, cell.y + cell.height - 1, cell.x + cell.width, cell.y + cell.height - 1);
    }
  }
  const char* menuLabel(WidgetKind kind, int item) const {
    if (kind == WidgetKind::Light) return item ? tr(STR_HOME_LIGHT_INCREASE) : tr(STR_HOME_LIGHT_DECREASE);
    if (kind == WidgetKind::QuickControls) return controlLabel(item);
    return item == 0   ? tr(STR_CATALOG_ALL)
           : item == 1 ? tr(STR_HOME_AUTHORS)
           : item == 2 ? tr(STR_HOME_SERIES)
                       : tr(STR_CATALOG_COLLECTIONS);
  }
  void paintMenuCard(homecards::Box b, uint8_t index) const {
    const auto kind = widgets->page().widgets[index].kind;
    const int pad = homecards::Pad;
    char title[64];
    const char* heading = widgetTitle(kind);
    if (kind == WidgetKind::Library && widgets->libraryValues().booksKnown) {
      std::snprintf(title, sizeof(title), "%s · %lu", heading,
                    static_cast<unsigned long>(widgets->libraryValues().books));
      heading = title;
    }
    cardText({b.x + pad, b.y + 8, b.width - 2 * pad, homecards::CardTitle - 12}, heading, CardType::Title);
    for (int item = 0; item < homecards::menuItems(kind); ++item) {
      const auto t = homecards::menuTile(b, item);
      if (t.y + t.height > b.y + b.height) break;
      const bool focused = cardFocused(index) && focusRow == item;
      if (focused)
        renderer.fillRoundedRect(t.x, t.y, t.width, t.height, 10, Color::Black);
      else
        renderer.drawRoundedRect(t.x, t.y, t.width, t.height, 2, 10, true);
      cardText({t.x + 8, t.y, t.width - 16, t.height}, menuLabel(kind, item), CardType::Label, true, !focused);
    }
  }
  void paintPlainCard(homecards::Box b, uint8_t index) const {
    const auto kind = widgets->page().widgets[index].kind;
    const int pad = homecards::Pad;
    cardText({b.x + pad, b.y + 12, b.width - 2 * pad, 30}, widgetTitle(kind), CardType::Title);
    const auto state = widgets->view(index).viewState;
    if (state != WidgetState::Known) paintCardEmpty({b.x + pad, b.y + 48, b.width - 2 * pad, b.height - 56}, index);
  }
  void paintDeviceHome() {
    paintStatusBar();
    // Home entered during a sync (the boot sync, say) builds its widget host
    // while the local library is parked, so its page has no cards yet.
    const bool cards = widgets && widgets->page().count;
    if (cards) {
      const auto p = cardPlan();
      for (uint8_t s = 0; s < p.count; ++s) {
        const auto b = p.slots[s].box;
        const auto i = p.slots[s].widget;
        const auto kind = widgets->page().widgets[i].kind;
        const auto shape = homecards::cardShape(kind);
        const bool wholeFocus =
            cardFocused(i) && cardItems(i) == 1 && !(shape == homecards::Shape::List && cardRows(i));
        renderer.drawRoundedRect(b.x, b.y, b.width, b.height, wholeFocus ? 4 : 2, 12, true);
        switch (shape) {
          case homecards::Shape::Hero:
            paintHeroCard(b, i);
            break;
          case homecards::Shape::Stat:
#if BOOKSYNC_WIDGET_STATS || BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_BATTERY
            paintStatCard(b, i);
#endif
            break;
          case homecards::Shape::Action:
#if BOOKSYNC_WIDGET_SYNC
            paintActionCard(b, i);
#endif
            break;
          case homecards::Shape::List:
            paintListCard(b, i);
            break;
          case homecards::Shape::Menu:
#if BOOKSYNC_WIDGET_LIBRARY || BOOKSYNC_WIDGET_QUICK_CONTROLS || BOOKSYNC_WIDGET_LIGHT
            paintMenuCard(b, i);
#endif
            break;
          default:
            paintPlainCard(b, i);
            break;
        }
      }
      // More cards on this page: a bold chevron centred above the tab bar
      // (down = more below, up = earlier cards above).
      const bool below = p.next < widgets->page().count;
      if (below || cardFirst) {
        const auto a = cardArea();
        const int cx = a.x + a.width / 2, cy = a.y + a.height + homecards::Margin / 2, d = below ? 1 : -1;
        renderer.drawLine(cx - 12, cy - 4 * d, cx, cy + 4 * d, 3, true);
        renderer.drawLine(cx, cy + 4 * d, cx + 12, cy - 4 * d, 3, true);
      }
    } else if (networkCachesParked || networkAdmission().busy()) {
      // A sync parks the widget owner and the local library to free internal
      // RAM (NetworkPhase.cpp park()). The Pro keeps its framebuffer and still
      // repaints Home then, so say what is happening instead of a blank Home.
      const auto a = cardArea();
      const int pad = homecards::Pad, height = 132;
      renderer.drawRoundedRect(a.x, a.y, a.width, height, 2, 12, true);
      cardText({a.x + pad, a.y + 16, a.width - 2 * pad, 40}, tr(STR_HOME_SYNC_RUNNING), CardType::Title);
      const auto refresh = libraryRefreshView();
      char count[80];
      if (refresh.running && refresh.total)
        std::snprintf(count, sizeof(count), tr(STR_REFRESH_STEP_COUNT_FORMAT), static_cast<unsigned long>(refresh.done),
                      static_cast<unsigned long>(refresh.total));
      cardText({a.x + pad, a.y + 64, a.width - 2 * pad, height - 72},
               refresh.running && refresh.total ? count : tr(STR_HOME_CARD_SYNC_PARKED), CardType::Body);
    }
    paintTabBar();
  }
  int homeSettingsActionWidth() const {
#if CROSSINK_APP_CAP_REMINDERS
    return std::min(renderer.getScreenWidth() / 2,
                    std::max(80, renderer.getTextWidth(UI_10_FONT_ID, tr(STR_SETTINGS_TITLE)) + 24));
#else
    return 80;
#endif
  }
  static void compactTextFace(int& font, int& scale, bool bold) {
    // Native hinted micro faces preserve crossbars and stems at CSS pixels.
    BookSyncPresentation::nativeSmallText(font, scale, bold);
    if ((font != UI_10_FONT_ID && font != SMALL_FONT_ID) || scale > 256) return;
    const bool small = font == SMALL_FONT_ID;
    font = scale <= 210 ? (bold    ? BookSyncPresentation::widgetFont(BookSyncPresentation::Type::WidgetLabel)
                           : small ? BOOKSYNC_CAPTION_FONT_ID
                                   : BOOKSYNC_VALUE_FONT_ID)
                        : BOOKSYNC_BODY_FONT_ID;
    scale = 256;
  }
#if !BOOKSYNC_WIDGET_C3
  uint16_t headerMinute = UINT16_MAX, headerPercent = UINT16_MAX;
  bool headerTimeKnown = false;
#endif
  const char* pageLabel(const HomePage& page) const {
    if (page.title[0]) return page.title.data();
    if (page.preset == HomePreset::Library) return tr(STR_LIBRARY);
    if (page.preset == HomePreset::Stats) return tr(STR_HOME_STATS_TAB);
    return tr(STR_HOME);
  }
  bool compactHome() const {
    return widgets && widgets->page().revision ? !widgets->page().textOnly
                                               : std::string_view(Layout::deviceClass()) != "x3";
  }
  bool homeEditorClosed() const {
#if CROSSINK_APP_CAP_HOME_EDITOR
    return editor.panel() == EditorAddRemove::Panel::Closed;
#else
    return true;
#endif
  }
  Rect homeSafeArea() const {
    // The approved footer is reserved once by tileRect, not again by native
    // button-hint metrics. Bezel-safe bounds still come from the native theme.
    return UITheme::getInstance().getScreenSafeArea(renderer, !compactHome() || !homeEditorClosed(), false);
  }
  Rect homeHeader(Rect safe) const {
    return UITheme::getHeaderRect(
        renderer, compactHome() && homeEditorClosed() ? 64 : UITheme::getInstance().getMetrics().headerHeight, safe);
  }
  struct HomeFooter {
    Rect home{};
    int textY = 0;
  };
  HomeFooter homeFooter() const {
    const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, false, false);
    const int top = safe.y + safe.height - 42;
    const int labelWidth = renderer.getTextWidth(
        BOOKSYNC_CAPTION_FONT_ID, widgets ? pageLabel(widgets->page()) : tr(STR_HOME), EpdFontFamily::BOLD);
    const auto slot = homeFooterSlot(safe.x + 18, safe.width - 36, labelWidth);
    HomeFooter out;
    out.home = Rect{slot.x, top, slot.width, 42};
    out.textY = top + 15;
    return out;
  }
  Rect tileRect(uint8_t index) const {
    const auto safe = homeSafeArea();
    const auto header = homeHeader(safe);
    const auto& pg =
#if CROSSINK_APP_CAP_HOME_EDITOR
        editor.draftPage() ? *editor.draftPage() :
#endif
                           widgets->page();
    const auto& p = pg.widgets[index];
    if (!pg.textOnly) {
      int topInset, rightInset, bottomInset, leftInset;
      renderer.getOrientedViewableTRBL(&topInset, &rightInset, &bottomInset, &leftInset);
      const CompactGrid compactGrid;
      auto grid = compactGrid.forHomePanel(renderer.getScreenWidth(), renderer.getScreenHeight(), topInset, rightInset,
                                           bottomInset, leftInset, pg.cols, pg.rows);
#if CROSSINK_APP_CAP_HOME_EDITOR
      if (!homeEditorClosed()) {
        // Editor controls own separate bands; saved grid coordinates do not change.
        const auto toolbar = editorHeaderButton(0);
        grid.gridTop = toolbar.y + toolbar.height + 10;
        grid.gridEdge = editorPageButton(0).y - 10;
      }
#endif
      const auto tile = grid.compactTile(p);
      return Rect{tile.x, tile.y, tile.width, tile.height};
    }
    const int top = header.y + header.height + 16;
    const int height = safe.y + safe.height - top - 56;
    const int width = safe.width - 16;
    return Rect{safe.x + 8 + width * p.x / pg.cols, top + height * p.y / pg.rows, width * p.w / pg.cols - 8,
                height * p.h / pg.rows - 8};
  }
  WidgetBox widgetBox(uint8_t index) const {
    const auto r = tileRect(index);
    WidgetBox box{r.width, r.height, renderer.getLineHeight(UI_10_FONT_ID), widgets->page().textOnly,
                  mappedInput.hasTouch()};
    const auto view = widgets->view(index);
    if (!box.textOnly && widgets->page().widgets[index].kind == WidgetKind::Continue && box.width >= 360 &&
        box.height >= 210 && view.viewState == WidgetState::Known && view.rows && view.count &&
        renderer.getTextWidth(UI_10_FONT_ID, view.rows[0].title.data(), EpdFontFamily::BOLD) > box.width - 156)
      box.titleLines = 2;
    const auto& placement = widgets->page().widgets[index];
    box.spanW = placement.w;
    box.spanH = placement.h;
    return box;
  }
  uint8_t focusRows(uint8_t index) const {
    if (!widgets || index >= widgets->page().count) return 1;
    const auto rows = widgets->widgetRows(index, widgetBox(index));
    return rows ? rows : 1;
  }
  const char* kindTitle(WidgetKind kind) const {
    switch (kind) {
      case WidgetKind::Dust:
        return tr(STR_HOME_DUST);
      case WidgetKind::Sync:
        return tr(STR_HOME_SYNC_NOW);
      case WidgetKind::Light:
        return tr(STR_LIGHT);
      case WidgetKind::QuickControls:
        return tr(STR_HOME_QUICK_CONTROLS);
      case WidgetKind::Clock:
        return tr(STR_HOME_CLOCK);
      case WidgetKind::Moon:
        return tr(STR_HOME_MOON);
      case WidgetKind::Glyph:
        return tr(STR_HOME_GLYPH);
      case WidgetKind::Highlight:
        return tr(STR_HOME_HIGHLIGHT);
      case WidgetKind::Continue:
        return tr(STR_CONTINUE_READING);
      case WidgetKind::Shelf:
        return tr(STR_HOME_SHELF);
      default:
        return tr(STR_HOME_BROWSE);
    }
  }
  void highlightLine(Rect rect, WidgetCell cell, const char* text, bool bold = false, int font = SMALL_FONT_ID,
                     bool forceEllipsis = false, int scale = 256) const {
    compactTextFace(font, scale, bold);
    if (!cell.width || !cell.height) return;
    const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    char caption[96]{};
    size_t bytes = 0;
    while (bytes + 1 < sizeof(caption) && text[bytes]) {
      caption[bytes] = text[bytes];
      ++bytes;
    }
    const bool clipped = text[bytes] || forceEllipsis;
    const auto fitted = widgets::fitTextLine(renderer, font, caption, style, scale, cell.height);
    scale = fitted.scale;
    const int logicalWidth = cell.width * 256 / scale;
    bytes = static_cast<size_t>(utf8SafeTruncateBuffer(caption, static_cast<int>(bytes)));
    caption[bytes] = 0;
    if (clipped || renderer.getTextWidth(font, caption, style) > logicalWidth) {
      const int dots = renderer.getTextWidth(font, "...", style);
      while (bytes &&
             (bytes + 3 >= sizeof(caption) || renderer.getTextWidth(font, caption, style) + dots > logicalWidth)) {
        do {
          --bytes;
        } while (bytes && (static_cast<unsigned char>(caption[bytes]) & 0xc0) == 0x80);
        caption[bytes] = 0;
      }
      if (dots <= logicalWidth) {
        std::memcpy(caption + bytes, "...", 4);
      }
    }
    renderer.beginTextClip(rect.x + cell.x, rect.y + cell.y, cell.width, cell.height);
    const auto* cursor = reinterpret_cast<const unsigned char*>(caption);
    int x = rect.x + cell.x;
    const int baseline = rect.y + cell.y + fitted.baseline;
    while (*cursor) x += renderer.drawScaledCodepoint(font, utf8NextCodepoint(&cursor), style, x, baseline, scale);
    renderer.endTextClip();
  }
  void highlightExcerpt(Rect rect, WidgetCell cell, const char* text,
                        int font = BookSyncPresentation::widgetFont(BookSyncPresentation::Type::Serif),
                        int scale = 181) const {
    if (!cell.width || !cell.height) return;
    // Bounded display scratch; the complete 901-byte saved passage stays in the
    // cached value. Native font metrics determine both lines outside any I/O.
    auto& caption = highlightExcerptBuffer;
    const int logicalWidth = cell.width * 256 / scale;
    const int length = std::snprintf(caption, sizeof(caption), "%s", text);
    const bool shortened = length >= static_cast<int>(sizeof(caption));
    caption[utf8SafeTruncateBuffer(caption, static_cast<int>(std::strlen(caption)))] = 0;
    for (char& c : caption) {
      if (!c) break;
      if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    }
    size_t split = 0, lastSpace = 0;
    while (caption[split]) {
      if (caption[split] == ' ') lastSpace = split;
      if ((static_cast<unsigned char>(caption[split + 1]) & 0xc0) == 0x80) {
        ++split;
        continue;
      }
      const char held = caption[split + 1];
      caption[split + 1] = 0;
      const bool fits = renderer.getTextWidth(font, caption) <= logicalWidth;
      caption[split + 1] = held;
      if (!fits) break;
      ++split;
    }
    if (!caption[split]) {
      highlightLine(rect, cell, caption, false, font, false, scale);
      return;
    }
    if (lastSpace)
      split = lastSpace;
    else
      split = static_cast<size_t>(utf8SafeTruncateBuffer(caption, static_cast<int>(split)));
    if (!split) {
      highlightLine(rect, cell, caption, false, font, false, scale);
      return;
    }
    const bool space = caption[split] == ' ';
    const char held = caption[split];
    caption[split] = 0;
    highlightLine(rect, {cell.x, cell.y, cell.width, 21}, caption, false, font, false, scale);
    caption[split] = held;
    highlightLine(rect, {cell.x, cell.y + 21, cell.width, 21}, caption + split + (space ? 1 : 0), false, font,
                  shortened, scale);
  }
  void highlightAttribution(Rect rect, WidgetCell cell, const HighlightWidget& value) const {
    char caption[192];
    if (value.source[0])
      std::snprintf(caption, sizeof(caption), tr(STR_HOME_HIGHLIGHT_ATTRIBUTION_SOURCE_FORMAT), value.book.title.data(),
                    value.source.data(), tr(STR_HOME_HIGHLIGHT_SAVED));
    else
      std::snprintf(caption, sizeof(caption), tr(STR_HOME_HIGHLIGHT_ATTRIBUTION_FORMAT), value.book.title.data(),
                    tr(STR_HOME_HIGHLIGHT_SAVED));
    if (value.canOpen) {
      const size_t used = std::strlen(caption);
      std::snprintf(caption + used, sizeof(caption) - used, tr(STR_HOME_METADATA_LINK_SUFFIX_FORMAT),
                    tr(STR_HOME_HIGHLIGHT_OPEN_LINK));
    }
    caption[utf8SafeTruncateBuffer(caption, static_cast<int>(std::strlen(caption)))] = 0;
    highlightLine(rect, cell, caption, false, SMALL_FONT_ID, false, 160);
  }
  void paintRetryBorder(Rect rect, WidgetCell cell) const {
    if (cell.width > 0 && cell.height > 0)
      renderer.drawRoundedRect(rect.x + cell.x, rect.y + cell.y, cell.width, cell.height, 1, 6, true);
  }
  void paintHighlightWidget(uint8_t index, Rect rect, bool selected) const {
    if constexpr (!BOOKSYNC_WIDGET_HIGHLIGHT) return;
    const auto* value = widgets->highlightCard(index);
    widgets::HighlightDrawing drawing;
    const bool fitted = value ? widgets::Highlight::layoutHighlight(*value, widgetBox(index), drawing) : false;
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 1, 8, true);
    highlightLine(rect, {10, 6, rect.width - 42, 18}, tr(STR_HOME_HIGHLIGHT), true, UI_10_FONT_ID, false, 192);
    paintWidgetIcon(icon_quote_hooks_21, rect.x + rect.width - 31, rect.y + 6);
    if (!fitted) {
      highlightLine(rect, {10, 31, rect.width - 20, 18},
                    value ? tr(STR_HOME_WIDGET_SMALL_TILE) : tr(STR_HOME_NOT_SAVED));
      return;
    }
    const auto state = value ? widgets::Highlight::highlightState(*value) : PersonalCardState::Unavailable;
    if (state != PersonalCardState::Ready) {
      const char* message = state == PersonalCardState::Empty         ? tr(STR_HOME_HIGHLIGHT_EMPTY)
                            : state == PersonalCardState::Off         ? stateText(WidgetState::Off)
                            : state == PersonalCardState::Unsupported ? stateText(WidgetState::Unsupported)
                            : state == PersonalCardState::NotSaved    ? tr(STR_HOME_NOT_SAVED)
                                                                      : tr(STR_HOME_WIDGET_DATA_ERROR);
      deviceMessage(rect, drawing.message, message);
      paintRetryBorder(rect, drawing.retryTarget);
      if (drawing.retryTarget.width) highlightLine(rect, widgetRetryLabel(drawing.retryTarget), tr(STR_RETRY));
      return;
    }
    highlightExcerpt(rect, drawing.passage, value->passage.data());
    highlightAttribution(rect, drawing.attribution, *value);
    if (drawing.stale.width) {
      char caption[64];
      if (value->status.ageKnown)
        std::snprintf(caption, sizeof(caption), tr(STR_HOME_SAVED_DAYS_FORMAT),
                      static_cast<unsigned long>(value->status.ageDays));
      else
        std::snprintf(caption, sizeof(caption), "%s", tr(STR_HOME_SAVED_SNAPSHOT));
      paintMicroText(rect, drawing.stale, caption);
    }
  }
  bool retryVisible(uint8_t index) const {
    if (!widgets || index >= widgets->page().count) return false;
    const auto kind = widgets->page().widgets[index].kind;
    if (BOOKSYNC_WIDGET_HIGHLIGHT && kind == WidgetKind::Highlight) {
      const auto* value = widgets->highlightCard(index);
      widgets::HighlightDrawing drawing;
      return value ? widgets::Highlight::layoutHighlight(*value, widgetBox(index), drawing) : false;
    }
    if (BOOKSYNC_WIDGET_ACHIEVEMENTS && kind == WidgetKind::Achievements)
      return widgetBox(index).width >= 350 && widgetBox(index).height >= 104;
    if (BOOKSYNC_WIDGET_DUST && kind == WidgetKind::Dust)
      return !widgets->page().textOnly && widgetBox(index).width >= 420 && widgetBox(index).height >= 104;
    if ((BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_MOON || BOOKSYNC_WIDGET_GLYPH) && isTimeWidget(kind))
      return widgets::timeBoxFits(widgetBox(index));
    return true;
  }
  const char* moonPhase(uint8_t phase) const {
    static constexpr StrId names[] = {StrId::STR_HOME_MOON_NEW,           StrId::STR_HOME_MOON_WAXING_CRESCENT,
                                      StrId::STR_HOME_MOON_FIRST_QUARTER, StrId::STR_HOME_MOON_WAXING_GIBBOUS,
                                      StrId::STR_HOME_MOON_FULL,          StrId::STR_HOME_MOON_WANING_GIBBOUS,
                                      StrId::STR_HOME_MOON_LAST_QUARTER,  StrId::STR_HOME_MOON_WANING_CRESCENT};
    return I18N.get(names[phase < 8 ? phase : 0]);
  }
  void paintTimeText(Rect rect, WidgetCell cell, const char* text, int font = SMALL_FONT_ID, int scale = 192,
                     bool bold = false) const {
    // Ages, units and other tiny rows use the same native caption face as
    // Continue metadata; do not bypass it just because the cell is short.
    compactTextFace(font, scale, bold);
    const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const auto fitted = widgets::fitTextLine(renderer, font, text, style, scale, cell.height);
    scale = fitted.scale;
    int x = rect.x + cell.x;
    const int right = x + cell.width;
    const int baseline = rect.y + cell.y + fitted.baseline;
    const auto* cursor = reinterpret_cast<const unsigned char*>(text);
    renderer.beginTextClip(x, rect.y + cell.y, cell.width, cell.height);
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
    if (font == BOOKSYNC_CLOCK_FONT_ID && scale == 256) {
      renderer.drawTextCss(font, x, baseline - renderer.getFontAscenderSize(font), text, -87, true, style);
      renderer.endTextClip();
      return;
    }
#endif
    while (*cursor) {
      const auto cp = utf8NextCodepoint(&cursor);
      int32_t advance = 0;
      int top = 0;
      if (!renderer.getCodepointMetrics(font, cp, style, advance, top)) continue;
      const int pixels = (advance * scale / 256 + 8) / 16;
      if (x + pixels > right) break;
      x += renderer.drawScaledCodepoint(font, cp, style, x, baseline, scale);
    }
    renderer.endTextClip();
  }
  void awardText(Rect rect, WidgetCell cell, const char* text, int scale = 128, bool bold = false,
                 int font = UI_10_FONT_ID) const {
    if (cell.width <= 0 || cell.height <= 0) return;
    if (text != awardCaptionBuffer) std::snprintf(awardCaptionBuffer, sizeof(awardCaptionBuffer), "%s", text);
    const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    auto width = [&](const char* value) {
      int pixels = 0;
      const auto* cursor = reinterpret_cast<const unsigned char*>(value);
      while (*cursor) {
        const auto cp = utf8NextCodepoint(&cursor);
        int32_t advance = 0;
        int top = 0;
        if (renderer.getCodepointMetrics(font, cp, style, advance, top)) pixels += (advance * scale / 256 + 8) / 16;
      }
      return pixels;
    };
    if (width(awardCaptionBuffer) > cell.width) {
      const int ellipsis = width("…");
      int pixels = 0;
      const auto* cursor = reinterpret_cast<const unsigned char*>(awardCaptionBuffer);
      size_t kept = 0;
      while (*cursor) {
        const auto* before = cursor;
        const auto cp = utf8NextCodepoint(&cursor);
        int32_t advance = 0;
        int top = 0;
        if (!renderer.getCodepointMetrics(font, cp, style, advance, top)) break;
        const int next = (advance * scale / 256 + 8) / 16;
        if (pixels + next + ellipsis > cell.width) {
          cursor = before;
          break;
        }
        pixels += next;
        kept = cursor - reinterpret_cast<const unsigned char*>(awardCaptionBuffer);
      }
      if (kept + 4 < sizeof(awardCaptionBuffer)) {
        std::memcpy(awardCaptionBuffer + kept, "…", 4);
      }
    }
    paintTimeText(rect, cell, awardCaptionBuffer, font, scale, bold);
  }
  void paintAchievements(uint8_t index, Rect rect, bool selected) const {
    if constexpr (!BOOKSYNC_WIDGET_ACHIEVEMENTS) return;
    const auto* value = widgets->achievementCard(index);
    auto& drawing = awardDrawing;
    const bool fitted = value ? widgets::Achievements::layoutAwards(*value, widgetBox(index), drawing) : false;
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 1, 8, true);
    awardText(rect, {10, 6, rect.width - 42, 18}, tr(STR_HOME_AWARDS), 192, true);
    const int iconX = rect.x + rect.width - 30, iconY = rect.y + 7;
    // The approved i-award symbol is a trophy, drawn in its 24-unit viewbox.
    static constexpr int8_t awardLines[][4] = {
        {7, 3, 17, 3},  {17, 3, 17, 10}, {17, 10, 16, 14}, {16, 14, 12, 16}, {12, 16, 8, 14}, {8, 14, 7, 10},
        {7, 10, 7, 3},  {7, 5, 3, 5},    {3, 5, 3, 9},     {3, 9, 4, 12},    {4, 12, 8, 13},  {17, 5, 21, 5},
        {21, 5, 21, 9}, {21, 9, 20, 12}, {20, 12, 16, 13}, {12, 16, 12, 21}, {7, 22, 17, 22}};
    for (const auto& edge : awardLines)
      renderer.drawLine(iconX + edge[0] * 18 / 24, iconY + edge[1] * 18 / 24, iconX + edge[2] * 18 / 24,
                        iconY + edge[3] * 18 / 24);
    if (!fitted) {
      awardText(rect, {10, 33, rect.width - 20, 20}, value ? tr(STR_HOME_WIDGET_SMALL_TILE) : tr(STR_HOME_NOT_SAVED),
                179);
      return;
    }
    const auto state = value ? widgets::Achievements::awardState(*value) : TimeCardState::Unavailable;
    if (state != TimeCardState::Ready) {
      const char* message = state == TimeCardState::Empty         ? tr(STR_HOME_AWARDS_EMPTY)
                            : state == TimeCardState::Off         ? stateText(WidgetState::Off)
                            : state == TimeCardState::Unsupported ? stateText(WidgetState::Unsupported)
                            : state == TimeCardState::NotSaved    ? tr(STR_HOME_NOT_SAVED)
                                                                  : tr(STR_HOME_WIDGET_DATA_ERROR);
      awardText(rect, drawing.message, message, 179);
      if (drawing.retryTarget.width) {
        const auto c = drawing.retryTarget;
        renderer.drawRoundedRect(rect.x + c.x, rect.y + c.y, c.width, c.height, 1, 6, true);
        awardText(rect, widgetRetryLabel(c), tr(STR_RETRY), 166);
      }
      return;
    }
    std::snprintf(awardCaptionBuffer, sizeof(awardCaptionBuffer), tr(STR_HOME_AWARDS_COUNT_FORMAT),
                  (unsigned long long)value->earned);
    awardText(rect, drawing.earnedCell, awardCaptionBuffer, 384, true);
    char total[32];
    std::snprintf(total, sizeof(total), tr(STR_HOME_AWARDS_TOTAL_FORMAT), (unsigned long long)value->total);
    // The count's actual advance determines the smaller inline denominator.
    char count[32];
    std::snprintf(count, sizeof(count), tr(STR_HOME_AWARDS_COUNT_FORMAT), (unsigned long long)value->earned);
    const int earnedWidth = (renderer.getTextWidth(UI_10_FONT_ID, count, EpdFontFamily::BOLD) * 384 + 128) / 256;
    awardText(rect, {drawing.earnedCell.x + earnedWidth + 4, drawing.earnedCell.y + 13, 75 - earnedWidth - 4, 24},
              total, 242, true, BOOKSYNC_BODY_FONT_ID);  // Specimen denominator17px/700.

    awardText(rect, drawing.sourceCell, tr(STR_HOME_AWARDS_EARNED));
    const auto latest = drawing.latestCell, next = drawing.nextCell;
    if (value->dateKnown && value->month >= 1 && value->month <= 12) {
      static constexpr StrId months[] = {
          StrId::STR_MONTH_JAN_SHORT, StrId::STR_MONTH_FEB_SHORT, StrId::STR_MONTH_MAR_SHORT,
          StrId::STR_MONTH_APR_SHORT, StrId::STR_MONTH_MAY_SHORT, StrId::STR_MONTH_JUN_SHORT,
          StrId::STR_MONTH_JUL_SHORT, StrId::STR_MONTH_AUG_SHORT, StrId::STR_MONTH_SEP_SHORT,
          StrId::STR_MONTH_OCT_SHORT, StrId::STR_MONTH_NOV_SHORT, StrId::STR_MONTH_DEC_SHORT};
      std::snprintf(awardCaptionBuffer, sizeof(awardCaptionBuffer), tr(STR_HOME_AWARDS_LATEST_DATE_FORMAT),
                    unsigned(value->day), I18N.get(months[value->month - 1]));
    } else
      std::snprintf(awardCaptionBuffer, sizeof(awardCaptionBuffer), "%s", tr(STR_HOME_AWARDS_LATEST));
    awardText(rect, {latest.x, latest.y + 5, latest.width, 14}, awardCaptionBuffer);
    awardText(rect, {latest.x, latest.y + 19, latest.width, 20},
              value->latest[0] ? value->latest.data() : tr(STR_HOME_NOT_SAVED), 179, true);
    awardText(rect, {latest.x, latest.y + 43, latest.width, 14}, tr(STR_HOME_AWARDS_SOURCE));
    std::snprintf(awardCaptionBuffer, sizeof(awardCaptionBuffer), tr(STR_HOME_AWARDS_NEXT_FORMAT),
                  value->next[0] ? value->next.data() : tr(STR_HOME_NOT_SAVED));
    awardText(rect, {next.x, next.y + 7, next.width, 14}, awardCaptionBuffer);
    if (value->progressKnown) {
      std::snprintf(awardCaptionBuffer, sizeof(awardCaptionBuffer), tr(STR_HOME_AWARDS_PROGRESS_FORMAT),
                    value->progress, value->threshold);
      const auto* unit = value->unit == AchievementUnit::Days    ? tr(STR_HOME_AWARDS_DAYS)
                         : value->unit == AchievementUnit::Pages ? tr(STR_HOME_AWARDS_PAGES)
                         : value->unit == AchievementUnit::Books
                             ? (value->threshold == 1 ? tr(STR_HOME_AWARDS_BOOK) : tr(STR_HOME_AWARDS_BOOKS))
                             : "";
      const size_t used = std::strlen(awardCaptionBuffer);
      if (*unit) std::snprintf(awardCaptionBuffer + used, sizeof(awardCaptionBuffer) - used, " %s", unit);
      awardText(rect, {next.x, next.y + 19, next.width, 20}, awardCaptionBuffer, 179, true);
      const auto c = drawing.trackCell;
      renderer.drawRect(rect.x + c.x, rect.y + c.y, c.width, c.height);
      if (drawing.fillPercent)
        renderer.fillRect(rect.x + c.x + 1, rect.y + c.y + 1, (c.width - 2) * drawing.fillPercent / 100, c.height - 2);
    } else
      awardText(rect, {next.x, next.y + 19, next.width, 20}, tr(STR_HOME_AWARDS_PROGRESS_UNKNOWN), 179);
    if (value->status.stale) {
      if (value->ageKnown)
        std::snprintf(awardCaptionBuffer, sizeof(awardCaptionBuffer), tr(STR_HOME_SAVED_DAYS_FORMAT),
                      (unsigned long)value->status.ageDays);
      else
        std::snprintf(awardCaptionBuffer, sizeof(awardCaptionBuffer), "%s", tr(STR_HOME_SAVED_SNAPSHOT));
      paintMicroText(rect, drawing.savedCell, awardCaptionBuffer);
    }
  }
  int dustAdvance(const char* text, int scale, bool bold = false, int font = UI_10_FONT_ID) const {
    const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    int pixels = 0;
    const auto* cursor = reinterpret_cast<const unsigned char*>(text);
    while (*cursor) {
      const auto cp = utf8NextCodepoint(&cursor);
      int32_t advance = 0;
      int top = 0;
      if (renderer.getCodepointMetrics(font, cp, style, advance, top)) pixels += (advance * scale / 256 + 8) / 16;
    }
    return pixels;
  }
  void dustText(Rect rect, WidgetCell cell, const char* text, int scale = 128, bool bold = false,
                int font = UI_10_FONT_ID) const {
#if CROSSINK_APP_CAP_DUST_HISTORY
    if (cell.width <= 0 || cell.height <= 0) return;
    if (text != dustCaption) std::snprintf(dustCaption, sizeof(dustCaption), "%s", text);
    if (dustAdvance(dustCaption, scale, bold, font) > cell.width) {
      const int ellipsis = dustAdvance("…", scale, bold, font);
      int pixels = 0;
      size_t kept = 0;
      const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
      const auto* cursor = reinterpret_cast<const unsigned char*>(dustCaption);
      while (*cursor) {
        const auto cp = utf8NextCodepoint(&cursor);
        int32_t advance = 0;
        int top = 0;
        if (!renderer.getCodepointMetrics(font, cp, style, advance, top)) break;
        const int next = (advance * scale / 256 + 8) / 16;
        if (pixels + next + ellipsis > cell.width) break;
        pixels += next;
        kept = cursor - reinterpret_cast<const unsigned char*>(dustCaption);
      }
      if (kept + 4 < sizeof(dustCaption)) std::memcpy(dustCaption + kept, "…", 4);
    }
    paintTimeText(rect, cell, dustCaption, font, scale, bold);
#else
    (void)rect;
    (void)cell;
    (void)text;
    (void)scale;
    (void)bold;
    (void)font;
#endif
  }
  bool prepareDustCover() {
#if CROSSINK_APP_CAP_DUST_HISTORY
    const DustWidget* picked = nullptr;
    if (widgets)
      for (uint8_t i = 0; i < widgets->page().count; ++i) {
        const auto* value = widgets->dustCard(i);
        if (value && widgetBox(i).width >= 420 && widgetBox(i).height >= 104 &&
            widgets::Dust::dustState(*value) == TimeCardState::Ready) {
          picked = value;
          break;
        }
      }
    if (!picked) {
      const bool changed = dustCoverKnown;
      dustCoverKnown = false;
      dustCoverRequested = false;
      dustCoverReference = {};
      return changed;
    }
    if (!dustCoverRequested || !(dustCoverKey == picked->book.key)) {
      dustCoverKey = picked->book.key;
      dustCoverKnown = false;
      dustCoverReference = {};
      dustCoverRequested = true;
      library.requestCover(dustCoverKey);  // Existing post-paint intent, never file work here.
    }
    const auto reference = library.coverReference(dustCoverKey);
    if (!reference.id || reference == dustCoverReference) return false;
    dustCoverReference = reference;
    dustCoverKnown = library.readCover(reference, dustCoverBitmap) && dustCoverBitmap.width && dustCoverBitmap.height &&
                     dustCoverBitmap.width <= CoverWidth && dustCoverBitmap.height <= CoverHeight &&
                     dustCoverBitmap.width == reference.width && dustCoverBitmap.height == reference.height;
    if (!dustCoverKnown) {
      dustCoverBitmap.width = dustCoverBitmap.height = 0;
    }
    return true;
#else
    return false;
#endif
  }
  void paintDust(uint8_t index, Rect rect, bool selected) const {
    if constexpr (!BOOKSYNC_WIDGET_DUST) return;
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 1, 8, true);
#if CROSSINK_APP_CAP_DUST_HISTORY
    const auto* value = widgets->dustCard(index);
    auto& drawing = dustDrawing;
    const bool fitted = value ? widgets::Dust::layoutDust(*value, widgetBox(index), drawing) : false;
    dustText(rect, {10, 6, rect.width - 42, 18}, tr(STR_HOME_DUST), 192, true);
    const int ix = rect.x + rect.width - 31, iy = rect.y + 7;
    static constexpr int8_t icon[][4] = {{4, 4, 18, 4}, {18, 4, 18, 20}, {18, 20, 4, 20}, {4, 20, 4, 4},
                                         {7, 8, 15, 8}, {7, 12, 15, 12}, {21, 3, 21, 7},  {19, 5, 23, 5}};
    for (const auto& edge : icon)
      renderer.drawLine(ix + edge[0] * 21 / 24, iy + edge[1] * 21 / 24, ix + edge[2] * 21 / 24, iy + edge[3] * 21 / 24);
    if (!fitted) {
      dustText(rect, {10, 33, rect.width - 20, 30}, value ? tr(STR_HOME_WIDGET_SMALL_TILE) : tr(STR_HOME_NOT_SAVED),
               179);
      return;
    }
    const auto state = value ? widgets::Dust::dustState(*value) : TimeCardState::Unavailable;
    if (state != TimeCardState::Ready) {
      const char* message = state == TimeCardState::Empty         ? tr(STR_HOME_DUST_EMPTY)
                            : state == TimeCardState::Off         ? stateText(WidgetState::Off)
                            : state == TimeCardState::Unsupported ? stateText(WidgetState::Unsupported)
                            : state == TimeCardState::NotSaved    ? tr(STR_HOME_NOT_SAVED)
                                                                  : tr(STR_HOME_WIDGET_DATA_ERROR);
      dustText(rect, drawing.title, message, 179);
      if (drawing.retryTarget.width) {
        const auto c = drawing.retryTarget;
        renderer.drawRoundedRect(rect.x + c.x, rect.y + c.y, c.width, c.height, 1, 6, true);
        dustText(rect, widgetRetryLabel(c), tr(STR_RETRY), 166);
      }
      return;
    }
    const auto cover = drawing.cover;
    renderer.drawRect(rect.x + cover.x, rect.y + cover.y, cover.width, cover.height);
    if (dustCoverKnown && dustCoverKey == value->book.key) {
      const unsigned stride = (dustCoverBitmap.width + 7) / 8;
      for (int y = 1; y < cover.height - 1; ++y)
        for (int x = 1; x < cover.width - 1; ++x) {
          const unsigned sx = (x - 1) * dustCoverBitmap.width / (cover.width - 2),
                         sy = (y - 1) * dustCoverBitmap.height / (cover.height - 2);
          if (!(dustCoverBitmap.pixels[sy * stride + sx / 8] & (0x80 >> (sx % 8))))
            renderer.drawPixel(rect.x + cover.x + x, rect.y + cover.y + y);
        }
    } else {
      renderer.drawRect(rect.x + cover.x + 10, rect.y + cover.y + 20, 18, 24);
      renderer.drawLine(rect.x + cover.x + 14, rect.y + cover.y + 20, rect.x + cover.x + 14, rect.y + cover.y + 44);
      renderer.drawLine(rect.x + cover.x + 17, rect.y + cover.y + 27, rect.x + cover.x + 24, rect.y + cover.y + 27);
    }
    dustText(rect, drawing.title, value->book.title[0] ? value->book.title.data() : tr(STR_HOME_DUST_TITLE_UNKNOWN),
             208, true, BOOKSYNC_LABEL_FONT_ID);  // 13px/700, retaining bounded title ellipsizing.
    if (value->fileAgeKnown) {
      const uint32_t days = value->fileAgeDays;
      const uint32_t count = days >= 365 ? days / 365 : days >= 30 ? days / 30 : days;
      const char* pattern = days >= 365 ? (count == 1 ? tr(STR_HOME_DUST_YEAR_FORMAT) : tr(STR_HOME_DUST_YEARS_FORMAT))
                            : days >= 30
                                ? (count == 1 ? tr(STR_HOME_DUST_MONTH_FORMAT) : tr(STR_HOME_DUST_MONTHS_FORMAT))
                                : (count == 1 ? tr(STR_HOME_DUST_DAY_FORMAT) : tr(STR_HOME_DUST_DAYS_FORMAT));
      char age[48];
      std::snprintf(age, sizeof(age), pattern, static_cast<unsigned long>(count));
      dustText(rect, drawing.age, age, 282, true);
      const int width = dustAdvance(age, 282, true);
      dustText(rect, {drawing.age.x + width + 4, drawing.age.y + 12, drawing.age.width - width - 4, 14},
               tr(STR_HOME_DUST_FILE_AGE), 128);
    } else
      dustText(rect, drawing.age, tr(STR_HOME_DUST_AGE_UNKNOWN), 166);
    char size[32];
    const auto bytes = value->totalBytes;
    const char* pattern = bytes >= 1024ull * 1024 * 1024 ? tr(STR_HOME_DUST_GB_FORMAT)
                          : bytes >= 1024 * 1024         ? tr(STR_HOME_DUST_MB_FORMAT)
                          : bytes >= 1024                ? tr(STR_HOME_DUST_KB_FORMAT)
                                                         : tr(STR_HOME_DUST_BYTES_FORMAT);
    const uint64_t divisor = bytes >= 1024ull * 1024 * 1024 ? 1024ull * 1024 * 1024
                             : bytes >= 1024 * 1024         ? 1024 * 1024
                             : bytes >= 1024                ? 1024
                                                            : 1;
    std::snprintf(size, sizeof(size), pattern, static_cast<unsigned long long>(bytes / divisor));
    std::snprintf(dustCaption, sizeof(dustCaption),
                  value->files == 1 ? tr(STR_HOME_DUST_FILE_POOL_FORMAT) : tr(STR_HOME_DUST_FILES_POOL_FORMAT),
                  static_cast<unsigned long>(value->files), size);
    dustText(rect, drawing.poolCaption, dustCaption, 115);
    for (unsigned button = 0; button < 2; ++button) {
      const auto c = button ? drawing.next : drawing.open;
      renderer.drawRoundedRect(rect.x + c.x, rect.y + c.y, c.width, c.height, 1, 23, true);
      if (!mappedInput.hasTouch()) paintActionFocus(rect, c, 23);
      const char* caption = button ? tr(STR_HOME_DUST_NEXT) : tr(STR_OPEN);
      const int actionFont = BookSyncPresentation::widgetFont(BookSyncPresentation::Type::WidgetAction);
      const auto actionWeight = BookSyncPresentation::weight(BookSyncPresentation::Type::WidgetAction);
      const int textWidth =
          std::min(renderer.getTextWidth(actionFont, caption, actionWeight), c.width - (button ? 28 : 12));
      const int start = c.x + (c.width - textWidth - (button ? 14 : 0)) / 2;
      paintTimeText(rect, {start, c.y + 18, textWidth + 2, 17}, caption, actionFont, 256, true);
      if (button) {
        const int x = rect.x + start + textWidth + 5, y = rect.y + c.y + 20;
        auto dustArrowSegment = [&](int x1, int y1, int x2, int y2) {
          renderer.drawLine(x + x1 * 3 / 4, y + y1 * 3 / 4, x + x2 * 3 / 4, y + y2 * 3 / 4);
        };
        dustArrowSegment(2, 0, 9, 0);
        dustArrowSegment(9, 0, 12, 4);
        dustArrowSegment(12, 4, 12, 9);
        dustArrowSegment(12, 9, 8, 12);
        dustArrowSegment(8, 12, 2, 12);
        dustArrowSegment(2, 12, 0, 8);
        dustArrowSegment(9, 0, 9, 5);
        dustArrowSegment(9, 5, 5, 3);
      }
    }
    if (value->status.stale) {
      if (value->status.ageDays)
        std::snprintf(dustCaption, sizeof(dustCaption), tr(STR_HOME_SAVED_DAYS_FORMAT),
                      static_cast<unsigned long>(value->status.ageDays));
      else
        std::snprintf(dustCaption, sizeof(dustCaption), "%s", tr(STR_HOME_DUST_SAVED_SNAPSHOT));
      paintMicroText(rect, drawing.saved, dustCaption);
    }
#else
    (void)index;
    renderer.drawText(UI_10_FONT_ID, rect.x + 10, rect.y + 10, stateText(WidgetState::Unsupported));
#endif
  }
  static bool glyphFace(uint32_t cp, void* context) {
    auto& self = *static_cast<ShellActivity*>(context);
    if (cp < 65 || cp > 90) return false;
    const auto& fonts = self.renderer.getFontMap();
    const auto serif = fonts.find(BookSyncPresentation::widgetFont(BookSyncPresentation::Type::Serif));
    if (serif == fonts.end()) return false;
    const auto* actual = serif->second.getData(EpdFontFamily::REGULAR);
    const auto recovery = fonts.find(UI_12_FONT_ID);
    // Check the same built-in regular UI serif that the widget paints. A
    // recovery sans fallback must not be labeled serif; probe the exact glyph too.
    if (recovery != fonts.end() && actual == recovery->second.getData(EpdFontFamily::REGULAR)) return false;
    const auto found = serif->second.findGlyphData(cp, EpdFontFamily::REGULAR);
    return found.glyph && found.fontData == actual && self.renderer.getGlyphBitmap(found.fontData, found.glyph);
  }
  void paintWidgetIcon(const freeink::Icon& icon, int x, int y) const {
    namespace fui = freeink::ui;
    fui::GfxRendererTarget target(renderer);
    target.bitmap(
        {static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(icon.w), static_cast<int16_t>(icon.h)},
        fui::bitmapFromIcon(icon), fui::BitmapMode::Center);
  }
  void paintSyncWidget(uint8_t index, Rect rect, bool selected) const {
    if constexpr (!BOOKSYNC_WIDGET_SYNC) return;
    const auto* value = widgets->syncCard(index);
    widgets::SyncDrawing drawing;
    const bool fitted = value ? widgets::Sync::layoutSync(*value, widgetBox(index), drawing) : false;
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 1, 8, true);
    if (!fitted) {
      paintTimeText(rect, {10, 6, rect.width - 42, 18}, tr(STR_HOME_SYNC_NOW), UI_10_FONT_ID, 192, true);
      paintFittedText(SMALL_FONT_ID, rect.x + 10, rect.y + 32,
                      value ? tr(STR_HOME_WIDGET_SMALL_TILE) : stateText(widgets->view(index).viewState),
                      rect.width - 20);
      return;
    }
    paintWidgetIcon(icon_circular_refresh_21, rect.x + rect.width - 32, rect.y + 9);
    const auto state = value ? widgets::Sync::syncState(*value) : TimeCardState::Unavailable;
    for (uint8_t i = 0; i < drawing.count; ++i) {
      const auto& mark = drawing.marks[i];
      if (mark.line == widgets::SyncLine::Retry) paintRetryBorder(rect, mark.cell);
      const auto c = mark.line == widgets::SyncLine::Retry ? widgetRetryLabel(mark.cell) : mark.cell;
      char caption[96]{};
      const char* text = caption;
      int font = SMALL_FONT_ID;
      const bool emphasized = mark.line == widgets::SyncLine::Title || mark.line == widgets::SyncLine::Action;
      switch (mark.line) {
        case widgets::SyncLine::Title:
          text = tr(STR_HOME_SYNC_NOW);
          font = UI_10_FONT_ID;
          break;
        case widgets::SyncLine::Age:
          font = UI_12_FONT_ID;
          if (!value->ageKnown) {
            text = tr(STR_HOME_SYNC_SAVED_RESULT);
            font = UI_10_FONT_ID;
          } else if (value->ageSeconds >= 86400)
            std::snprintf(caption, sizeof(caption), tr(STR_HOME_SYNC_DAYS_VALUE_FORMAT),
                          static_cast<unsigned long>(value->ageSeconds / 86400));
          else if (value->ageSeconds >= 3600)
            std::snprintf(caption, sizeof(caption), tr(STR_HOME_SYNC_HOURS_VALUE_FORMAT),
                          static_cast<unsigned long>(value->ageSeconds / 3600));
          else if (value->ageSeconds >= 60)
            std::snprintf(caption, sizeof(caption), tr(STR_HOME_SYNC_MINUTES_VALUE_FORMAT),
                          static_cast<unsigned long>(value->ageSeconds / 60));
          else {
            text = tr(STR_HOME_SYNC_JUST_NOW);
            font = UI_10_FONT_ID;
          }
          break;
        case widgets::SyncLine::Check:
          text =
              value->issue == SyncIssue::ClockUnknown ? tr(STR_HOME_SYNC_TIME_UNKNOWN) : tr(STR_HOME_SYNC_LAST_CHECK);
          break;
        case widgets::SyncLine::Action:
          text = syncRetryAvailable(value->issue) ? tr(STR_RETRY) : tr(STR_HOME_SYNC_NOW);
          font = UI_10_FONT_ID;
          break;
        case widgets::SyncLine::Stale:
          std::snprintf(caption, sizeof(caption), tr(STR_HOME_SAVED_DAYS_FORMAT),
                        static_cast<unsigned long>(value->status.ageDays));
          break;
        case widgets::SyncLine::Retry:
          text = tr(STR_RETRY);
          break;
        default:
          text = value->issue == SyncIssue::ConnectingTunnel    ? tr(STR_SYNC_TUNNEL_CONNECTING)
                 : value->issue == SyncIssue::Unreachable       ? tr(STR_SYNC_CANNOT_REACH_SERVER)
                 : value->issue == SyncIssue::TunnelUnreachable ? tr(STR_SYNC_TAILNET_UNREACHABLE)
                 : value->issue == SyncIssue::WifiFailed        ? tr(STR_SYNC_WIFI_FAILED)
                 : value->issue == SyncIssue::Interrupted       ? tr(STR_SYNC_INTERRUPTED)
                 : value->issue == SyncIssue::Memory            ? tr(STR_CATALOG_LOW_MEMORY)
                 : value->issue == SyncIssue::Quarantined       ? tr(STR_REFRESH_QUARANTINED)
                 : value->issue == SyncIssue::ServerBusy        ? tr(STR_SYNC_SERVER_NOT_READY)
                 : value->issue == SyncIssue::SignInRequired    ? tr(STR_ACCOUNT_SIGN_IN_AGAIN)
                 : state == TimeCardState::Off                  ? stateText(WidgetState::Off)
                 : state == TimeCardState::Unsupported          ? stateText(WidgetState::Unsupported)
                 : state == TimeCardState::Empty                ? tr(STR_HOME_SYNC_EMPTY)
                 : state == TimeCardState::NotSaved             ? tr(STR_HOME_SYNC_NOT_CONNECTED)
                                                                : tr(STR_HOME_WIDGET_DATA_ERROR);
          break;
      }
      if (mark.line == widgets::SyncLine::Stale) {
        paintMicroText(rect, c, text);
        continue;
      }
      if (mark.line == widgets::SyncLine::State) {
        deviceMessage(rect, c, text);
        continue;
      }
      if (mark.line == widgets::SyncLine::Action && (syncRetryAvailable(value->issue))) {
        const auto f = BookSyncPresentation::frame(renderer, mappedInput.hasTouch(), false);
        BookSyncPresentation::text(renderer, f, Rect{rect.x + c.x, rect.y + c.y, c.width, c.height}, text,
                                   BookSyncPresentation::Type::WidgetAction);
        continue;
      }
      if (mark.line == widgets::SyncLine::Age && value->ageKnown && value->ageSeconds >= 60) {
        constexpr int scale = 331;  // 31 px from the native 24 px sans family.
        const int width = renderer.getTextWidth(UI_12_FONT_ID, text, EpdFontFamily::BOLD) * scale / 256;
        paintTimeText(rect, c, text, UI_12_FONT_ID, scale, true);
        paintTimeText(rect, {c.x + width + 5, c.y + 16, c.width - width - 5, 18}, tr(STR_HOME_SYNC_AGO),
                      BOOKSYNC_VALUE_FONT_ID, 256);
      } else {
        const int scale = mark.line == widgets::SyncLine::Title    ? 192
                          : mark.line == widgets::SyncLine::Action ? 154
                          : mark.line == widgets::SyncLine::Age    ? 154
                                                                   : 160;
        paintTimeText(rect, c, text, font, scale, emphasized || mark.line == widgets::SyncLine::Age);
      }
    }
  }
  void deviceText(Rect rect, WidgetCell cell, const char* text, int font = SMALL_FONT_ID,
                  EpdFontFamily::Style style = EpdFontFamily::REGULAR, bool centered = false, int scale = 160) const {
    compactTextFace(font, scale, style == EpdFontFamily::BOLD);
    if (!cell.width || !cell.height) return;
    const auto fitted = widgets::fitTextLine(renderer, font, text, style, scale, cell.height);
    scale = fitted.scale;
    const int width = renderer.getTextWidth(font, text, style) * scale / 256;
    int x = rect.x + cell.x + (centered ? std::max(0, (cell.width - width) / 2) : 0);
    const int right = rect.x + cell.x + cell.width;
    const int baseline = rect.y + cell.y + fitted.baseline;
    const auto* cursor = reinterpret_cast<const unsigned char*>(text);
    renderer.beginTextClip(rect.x + cell.x, rect.y + cell.y, cell.width, cell.height);
    while (*cursor) {
      const auto cp = utf8NextCodepoint(&cursor);
      int32_t advance = 0;
      int top = 0;
      if (!renderer.getCodepointMetrics(font, cp, style, advance, top)) continue;
      const int pixels = (advance * scale / 256 + 8) / 16;
      if (x + pixels > right) break;
      x += renderer.drawScaledCodepoint(font, cp, style, x, baseline, scale);
    }
    renderer.endTextClip();
  }
  void deviceMessage(Rect rect, WidgetCell cell, const char* text, bool cardClip = false, bool black = true) const {
    // Pinned strips specify 12px/400. The shared positioned text run retains
    // fractional advances; rounding each glyph separately clipped long reasons.
    int8_t tracking = 0;
    while (tracking > -16 && renderer.getTextAdvanceXCss(BOOKSYNC_CAPTION_FONT_ID, text, EpdFontFamily::REGULAR,
                                                         tracking) > cell.width - 2)
      --tracking;
    if (!cardClip) renderer.beginTextClip(rect.x + cell.x, rect.y + cell.y, cell.width, cell.height);
    renderer.drawTextCss(BOOKSYNC_CAPTION_FONT_ID, rect.x + cell.x, rect.y + cell.y, text, tracking, black,
                         EpdFontFamily::REGULAR);
    if (!cardClip) renderer.endTextClip();
  }

  void paintMicroText(Rect rect, WidgetCell cell, const char* text, bool black = true, bool cardClip = false) const {
    if (cell.width <= 0 || cell.height <= 0) return;
    const int font = BookSyncPresentation::sansFace(cell.height < 12 ? 8 : 10).id;
    const auto fitted = widgets::fitTextLine(renderer, font, text, EpdFontFamily::REGULAR, 256, cell.height);
    const int top = rect.y + cell.y + fitted.baseline - renderer.getFontAscenderSize(font);
    int8_t tracking = 0;
    while (tracking > -16 && renderer.getTextAdvanceXCss(font, text, EpdFontFamily::REGULAR, tracking) > cell.width - 2)
      --tracking;
    if (!cardClip) renderer.beginTextClip(rect.x + cell.x, rect.y + cell.y, cell.width, cell.height);
    renderer.drawTextCss(font, rect.x + cell.x, top, text, tracking, black, EpdFontFamily::REGULAR);
    if (!cardClip) renderer.endTextClip();
  }
  const char* controlLabel(uint8_t index) const {
    static constexpr StrId labels[] = {StrId::STR_HOME_CONTROL_WIFI, StrId::STR_HOME_CONTROL_NIGHT,
                                       StrId::STR_HOME_CONTROL_ROTATE, StrId::STR_SYNC};
    return I18N.get(labels[index < 4 ? index : 0]);
  }
  void paintActionFocus(Rect rect, WidgetCell cell, int radius) const {
    const auto f = widgetActionFocus(cell, radius);
    renderer.drawRoundedRect(rect.x + f.cell.x, rect.y + f.cell.y, f.cell.width, f.cell.height, f.width, f.radius,
                             true);
  }
  void controlSymbol(uint8_t index, int x, int y) const {
    if (index == 0) {
      renderer.drawLine(x, y + 4, x + 3, y + 1);
      renderer.drawLine(x + 3, y + 1, x + 9, y + 1);
      renderer.drawLine(x + 9, y + 1, x + 12, y + 4);
      renderer.drawLine(x + 3, y + 7, x + 5, y + 5);
      renderer.drawLine(x + 5, y + 5, x + 7, y + 5);
      renderer.drawLine(x + 7, y + 5, x + 9, y + 7);
      renderer.fillRect(x + 5, y + 10, 2, 2);
    } else if (index == 1) {
      static constexpr int8_t shape[][2] = {{9, 0},  {5, 3}, {5, 7}, {8, 10}, {11, 10}, {8, 12},
                                            {3, 11}, {0, 8}, {0, 4}, {3, 1},  {9, 0}};
      for (unsigned n = 1; n < 11; ++n)
        renderer.drawLine(x + shape[n - 1][0], y + shape[n - 1][1], x + shape[n][0], y + shape[n][1]);
    } else {
      paintWidgetIcon(icon_circular_refresh_13, x, y);
    }
  }
  const char* deviceStateText(TimeCardState state, bool light) const {
    return state == TimeCardState::Off        ? stateText(WidgetState::Off)
           : state == TimeCardState::Empty    ? (light ? tr(STR_HOME_LIGHT_EMPTY) : tr(STR_HOME_CONTROLS_EMPTY))
           : state == TimeCardState::NotSaved ? tr(STR_HOME_NOT_SAVED)
           : state == TimeCardState::Unsupported
               ? (light ? I18N.get(lightUnsupportedCopy()) : stateText(WidgetState::Unsupported))
               : tr(STR_HOME_WIDGET_DATA_ERROR);
  }
  void paintControlsWidget(uint8_t index, Rect rect, bool selected) const {
    if constexpr (!BOOKSYNC_WIDGET_QUICK_CONTROLS) return;
    const auto* value = widgets->controlsCard(index);
    widgets::ControlsDrawing drawing;
    const bool fitted = value ? widgets::QuickControls::layoutControls(*value, widgetBox(index), drawing) : false;
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 1, 8, true);
    if (!fitted) {
      deviceText(rect, {10, 6, rect.width - 20, 18}, tr(STR_HOME_QUICK_CONTROLS), UI_10_FONT_ID, EpdFontFamily::BOLD,
                 false, 192);
      deviceMessage(rect, {10, 30, rect.width - 20, 40},
                    value ? tr(STR_HOME_WIDGET_SMALL_TILE) : stateText(widgets->view(index).viewState));
      return;
    }
    deviceText(rect, drawing.title, tr(STR_HOME_QUICK_CONTROLS), UI_10_FONT_ID, EpdFontFamily::BOLD, false, 192);
    const int ix = rect.x + rect.width - 26, iy = rect.y + 8;
    for (int n = 0; n < 3; ++n) {
      renderer.drawLine(ix, iy + n * 6, ix + 16, iy + n * 6);
      renderer.drawLine(ix + 4 + n * 4, iy + n * 6 - 2, ix + 4 + n * 4, iy + n * 6 + 2);
    }
    const auto state = value ? widgets::QuickControls::controlsState(*value) : TimeCardState::Unavailable;
    if (state != TimeCardState::Ready) {
      deviceMessage(rect, drawing.message, deviceStateText(state, false));
      paintRetryBorder(rect, drawing.retryTarget);
      deviceText(rect, widgetRetryLabel(drawing.retryTarget), tr(STR_RETRY));
      return;
    }
    for (uint8_t i = 0; i < 4; ++i) {
      const auto& c = drawing.actions[i];
      renderer.drawRoundedRect(rect.x + c.x, rect.y + c.y, c.width, c.height, 1, 6, true);
      if (selected && focusRow == i) paintActionFocus(rect, c, 6);
      controlSymbol(widgets::QuickControls::symbolIndex(i), rect.x + c.x + c.width - 17, rect.y + c.y + 4);
      const int top = c.height < 60 ? 8 : 15;
      deviceText(rect, {c.x + 4, c.y + top, c.width - 8, 18}, controlLabel(i),
                 BookSyncPresentation::sansFace(13, false, true).id, EpdFontFamily::BOLD, true, 256);
      const char* label =
          i == 0   ? ((value->enabled & 1) ? (value->wifi ? tr(STR_HOME_CONTROL_ON) : tr(STR_HOME_CONTROL_OFF))
                                           : tr(STR_HOME_CONTROL_BUSY))
          : i == 1 ? (value->night ? tr(STR_HOME_CONTROL_ON) : tr(STR_HOME_CONTROL_OFF))
          : i == 2 ? (value->orientation == 0   ? tr(STR_PORTRAIT)
                      : value->orientation == 2 ? tr(STR_INVERTED)
                                                : tr(STR_HOME_CONTROL_LANDSCAPE))
          : value->syncReady ? tr(STR_HOME_CONTROL_READY)
                             : tr(STR_HOME_CONTROL_NOT_READY);
      deviceText(rect, {c.x + 4, c.y + c.height - 26, c.width - 8, 16}, label, BookSyncPresentation::sansFace(10).id,
                 EpdFontFamily::REGULAR, true, 256);
    }
    if (drawing.stale.width) {
      char caption[64];
      std::snprintf(caption, sizeof(caption), tr(STR_HOME_SAVED_DAYS_FORMAT),
                    static_cast<unsigned long>(value->status.ageDays));
      paintMicroText(rect, drawing.stale, caption);
    }
  }
  void paintLightWidget(uint8_t index, Rect rect, bool selected) const {
    if constexpr (!BOOKSYNC_WIDGET_LIGHT) return;
    const auto* value = widgets->lightCard(index);
    widgets::LightDrawing drawing;
    const bool fitted = value ? widgets::Light::layoutLight(*value, widgetBox(index), drawing) : false;
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 1, 8, true);
    if (!fitted) {
      deviceText(rect, {10, 6, rect.width - 20, 18}, tr(STR_LIGHT), UI_10_FONT_ID, EpdFontFamily::BOLD, false, 192);
      deviceMessage(rect, {10, 30, rect.width - 20, 40},
                    value ? tr(STR_HOME_WIDGET_SMALL_TILE) : stateText(widgets->view(index).viewState));
      return;
    }
    deviceText(rect, drawing.title, tr(STR_LIGHT), UI_10_FONT_ID, EpdFontFamily::BOLD, false, 192);
    const int ix = rect.x + rect.width - 23, iy = rect.y + 8;
    static constexpr int8_t bulb[][2] = {{3, 0},  {8, 0},  {11, 3}, {11, 7}, {8, 10}, {8, 13},
                                         {3, 13}, {3, 10}, {0, 7},  {0, 3},  {3, 0}};
    for (unsigned n = 1; n < 11; ++n)
      renderer.drawLine(ix + bulb[n - 1][0], iy + bulb[n - 1][1], ix + bulb[n][0], iy + bulb[n][1]);
    renderer.drawLine(ix + 3, iy + 16, ix + 8, iy + 16);
    const auto state = value ? widgets::Light::lightState(*value) : TimeCardState::Unavailable;
    auto paintAge = [&]() {
      if (!drawing.stale.width) return;
      char age[64];
      std::snprintf(age, sizeof(age), tr(STR_HOME_SAVED_DAYS_FORMAT),
                    static_cast<unsigned long>(value->status.ageDays));
      paintMicroText(rect, drawing.stale, age);
    };
    if (state != TimeCardState::Ready && state != TimeCardState::Off) {
      if (state == TimeCardState::Unsupported && value->hardwareAbsent) {
        deviceText(rect, {10, 40, rect.width - 20, 25}, tr(STR_HOME_LIGHT_NONE), BOOKSYNC_BODY_FONT_ID,
                   EpdFontFamily::BOLD, false, 284);  // Specimen 20px / existing 18px Body, bold.
        deviceText(rect, {10, 72, rect.width - 20, 17}, tr(STR_HOME_LIGHT_READER), SMALL_FONT_ID,
                   EpdFontFamily::REGULAR, false, 192);
      } else
        deviceMessage(rect, drawing.message, deviceStateText(state, true));
      paintRetryBorder(rect, drawing.retryTarget);
      deviceText(rect, widgetRetryLabel(drawing.retryTarget), tr(STR_RETRY));
      paintAge();
      return;
    }
    for (uint8_t i = 0; i < 2; ++i) {
      const auto& c = drawing.actions[i];
      renderer.drawRoundedRect(rect.x + c.x, rect.y + c.y, c.width, c.height, 1, 23, true);
      if (selected && focusRow == i) paintActionFocus(rect, c, 23);
      const int x = rect.x + c.x + c.width / 2, y = rect.y + c.y + c.height / 2;
      renderer.drawLine(x - 7, y, x + 7, y, 2, true);
      if (i == 1) renderer.drawLine(x, y - 7, x, y + 7, 2, true);
    }
    char caption[64];
    std::snprintf(caption, sizeof(caption), "%u", unsigned(value->level));
    auto textWidth = [this](int font, const char* text, int scale) {
      int width = 0;
      for (const auto* p = text; *p; ++p) {
        int32_t advance = 0;
        int top = 0;
        if (renderer.getCodepointMetrics(font, static_cast<unsigned char>(*p), EpdFontFamily::BOLD, advance, top))
          width += (advance * scale / 256 + 8) / 16;
      }
      return width + 2;
    };
    const int numberWidth = textWidth(UI_12_FONT_ID, caption, 320);
    const int suffixWidth = textWidth(UI_10_FONT_ID, "%", 230);
    const auto cell = drawing.value;
    const int offset = std::max(0, (cell.width - numberWidth - suffixWidth) / 2);
    deviceText(rect, {cell.x + offset, cell.y + 5, numberWidth, 40}, caption, UI_12_FONT_ID, EpdFontFamily::BOLD, false,
               320);
    deviceText(rect, {cell.x + offset + numberWidth, cell.y + 17, suffixWidth, 24}, "%", UI_10_FONT_ID,
               EpdFontFamily::BOLD, false, 230);
    const auto& meter = drawing.meter;
    renderer.drawRect(rect.x + meter.x, rect.y + meter.y, meter.width, meter.height, 1, true);
    const int fill = (meter.width - 2) * value->level / 100;
    if (fill) renderer.fillRect(rect.x + meter.x + 1, rect.y + meter.y + 1, fill, meter.height - 2);
    if (state == TimeCardState::Off && !value->status.stale)
      paintMicroText(rect, widgetAgeCell(widgetBox(index)), tr(STR_HOME_LIGHT_OFF_LEVEL));
    paintAge();
  }
  void paintTimeWidget(uint8_t index, Rect rect, bool selected) const {
    if constexpr (!(BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_MOON || BOOKSYNC_WIDGET_GLYPH)) return;
    const auto kind = widgets->page().widgets[index].kind;
    const auto view = widgets->view(index);
    const auto* clock = widgets->clockCard(index);
    const auto* moon = widgets->moonCard(index);
    const auto* glyph = widgets->glyphCard(index);
    // Geometry scratch is bounded below 256 bytes; captions are reused per line
    // on the dedicated render stack. No per-paint allocation or source work.
    auto& drawing = timeDrawing;
    const bool laidOut = clock   ? widgets::Clock::layoutTime(*clock, widgetBox(index), drawing)
                         : moon  ? widgets::Moon::layoutTime(*moon, widgetBox(index), drawing)
                         : glyph ? widgets::Glyph::layoutTime(*glyph, widgetBox(index), drawing)
                                 : false;
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 1, 8, true);
    if (!laidOut) {
      paintTimeText(rect, {10, 6, rect.width - 20, 18}, kindTitle(kind), UI_10_FONT_ID, 192, true);
      paintFittedText(SMALL_FONT_ID, rect.x + 10, rect.y + 32,
                      clock || moon || glyph ? tr(STR_HOME_WIDGET_SMALL_TILE) : stateText(view.viewState),
                      rect.width - 20);
      return;
    }
    // Small header symbols use fixed native primitives; no asset/source work.
    const int iconX = rect.x + rect.width - 26, iconY = rect.y + 7;
    static constexpr int8_t clockOutline[][2] = {{8, 0},  {12, 2}, {15, 6}, {15, 9}, {12, 13}, {8, 15},
                                                 {3, 13}, {0, 9},  {0, 6},  {3, 2},  {8, 0}};
    static constexpr int8_t moonOutline[][2] = {{12, 0}, {8, 3},  {7, 7}, {9, 11}, {13, 13}, {9, 15},
                                                {4, 14}, {1, 10}, {0, 6}, {3, 2},  {7, 0},   {12, 0}};
    const auto* outline = clock ? clockOutline : moonOutline;
    const unsigned outlineCount = glyph ? 0 : clock ? 11 : 12;
    for (unsigned n = 1; n < outlineCount; ++n)
      renderer.drawLine(iconX + outline[n - 1][0], iconY + outline[n - 1][1], iconX + outline[n][0],
                        iconY + outline[n][1]);
    if (glyph) {
      renderer.drawLine(iconX, iconY + 15, iconX + 7, iconY);
      renderer.drawLine(iconX + 7, iconY, iconX + 15, iconY + 15);
      renderer.drawLine(iconX + 3, iconY + 10, iconX + 12, iconY + 10);
    }
    if (clock) {
      renderer.drawLine(iconX + 8, iconY + 3, iconX + 8, iconY + 8);
      renderer.drawLine(iconX + 8, iconY + 8, iconX + 12, iconY + 10);
    }
    if (moon && drawing.moon.width) {
      const auto& c = drawing.moon;
      const int radius = c.width * 29 / 64;
      for (int dy = -radius; dy <= radius; ++dy) {
        int half = radius;
        while (half * half + dy * dy > radius * radius) --half;
        const int cx = rect.x + c.x + c.width / 2, y = rect.y + c.y + c.height / 2 + dy;
        renderer.drawPixel(cx - half, y);
        renderer.drawPixel(cx + half, y);
        const auto shadow = moon ? widgets::Moon::shadowRow(*moon, radius, dy) : WidgetCell{};
        if (shadow.width) renderer.drawLine(cx + shadow.x, y, cx + shadow.x + shadow.width - 1, y);
      }
    }
    if (glyph && drawing.glyph.width) {
      const auto& cell = drawing.glyph;
      const int serif = BookSyncPresentation::widgetFont(BookSyncPresentation::Type::Serif);
      const char sample[] = {static_cast<char>(glyph->codepoint), 0};
      const auto ink = renderer.getTextVerticalBounds(serif, sample);
      const int height = ink.bottom - ink.top;
      if (height > 0) {
        int32_t advance = 0;
        int top = 0;
        if (renderer.getCodepointMetrics(serif, glyph->codepoint, EpdFontFamily::REGULAR, advance, top)) {
          const int scale =
              std::min(44 * 256 / height, advance > 0 ? static_cast<int>((cell.width - 4) * 16 * 256 / advance) : 256);
          const int width = static_cast<int>(int64_t(advance) * scale / (16 * 256));
          const int baseline = rect.y + cell.y + (cell.height - height * scale / 256) / 2 +
                               (renderer.getFontAscenderSize(serif) - ink.top) * scale / 256;
          renderer.beginTextClip(rect.x + cell.x, rect.y + cell.y, cell.width, cell.height);
          renderer.drawScaledCodepoint(serif, glyph->codepoint, EpdFontFamily::REGULAR,
                                       rect.x + cell.x + std::max(0, (cell.width - width) / 2), baseline, scale);
          renderer.endTextClip();
        }
      }
    }
    for (uint8_t i = 0; i < drawing.count; ++i) {
      const auto& mark = drawing.marks[i];
      if (mark.line == widgets::TimeLine::Retry) paintRetryBorder(rect, mark.cell);
      const auto c = mark.line == widgets::TimeLine::Retry ? widgetRetryLabel(mark.cell) : mark.cell;
      char caption[96]{};
      const char* text = caption;
      switch (mark.line) {
        case widgets::TimeLine::Title:
          text = kindTitle(kind);
          break;
        case widgets::TimeLine::Value:
          if (clock->twelveHour) {
            const unsigned hour = clock->reading.local.hour;
            std::snprintf(caption, sizeof(caption), tr(STR_HOME_CLOCK_12H_FORMAT), hour % 12 ? hour % 12 : 12,
                          unsigned(clock->reading.local.minute), (hour < 12 ? tr(STR_AM) : tr(STR_PM)));
          } else {
            std::snprintf(caption, sizeof(caption), tr(STR_HOME_CLOCK_TIME_FORMAT), unsigned(clock->reading.local.hour),
                          unsigned(clock->reading.local.minute));
          }
          break;
        case widgets::TimeLine::Date: {
          static constexpr StrId weekdays[] = {StrId::STR_HOME_SUN_SHORT, StrId::STR_HOME_MON_SHORT,
                                               StrId::STR_HOME_TUE_SHORT, StrId::STR_HOME_WED_SHORT,
                                               StrId::STR_HOME_THU_SHORT, StrId::STR_HOME_FRI_SHORT,
                                               StrId::STR_HOME_SAT_SHORT};
          static constexpr StrId months[] = {
              StrId::STR_MONTH_JAN_SHORT, StrId::STR_MONTH_FEB_SHORT, StrId::STR_MONTH_MAR_SHORT,
              StrId::STR_MONTH_APR_SHORT, StrId::STR_MONTH_MAY_SHORT, StrId::STR_MONTH_JUN_SHORT,
              StrId::STR_MONTH_JUL_SHORT, StrId::STR_MONTH_AUG_SHORT, StrId::STR_MONTH_SEP_SHORT,
              StrId::STR_MONTH_OCT_SHORT, StrId::STR_MONTH_NOV_SHORT, StrId::STR_MONTH_DEC_SHORT};
          const auto& date = clock->reading.local;
          std::snprintf(caption, sizeof(caption), tr(STR_HOME_CLOCK_DATE_FORMAT),
                        I18N.get(weekdays[date.weekday < 7 ? date.weekday : 0]), unsigned(date.day),
                        I18N.get(months[date.month >= 1 && date.month <= 12 ? date.month - 1 : 0]),
                        unsigned(date.year));
          break;
        }
        case widgets::TimeLine::GlyphCode:
          std::snprintf(caption, sizeof(caption), tr(STR_HOME_GLYPH_CODE_FORMAT),
                        static_cast<unsigned long>(glyph->codepoint));
          break;
        case widgets::TimeLine::GlyphName:
          std::snprintf(caption, sizeof(caption), tr(STR_HOME_GLYPH_NAME_FORMAT), static_cast<char>(glyph->codepoint));
          break;
        case widgets::TimeLine::GlyphSource:
          text = tr(STR_HOME_GLYPH_SERIF);
          break;
        case widgets::TimeLine::TimeSource:
          text = tr(STR_HOME_CLOCK_ESTABLISHED);
          break;
        case widgets::TimeLine::TimePhase:
          text = moonPhase(moon->phase);
          break;
        case widgets::TimeLine::Illumination:
          std::snprintf(caption, sizeof(caption), tr(STR_HOME_MOON_LIT_FORMAT), unsigned(moon->illumination));
          break;
        case widgets::TimeLine::Next:
          std::snprintf(caption, sizeof(caption), tr(STR_HOME_MOON_NEXT_FORMAT),
                        moon->nextPhase == 2 ? tr(STR_HOME_MOON_QUARTER) : moonPhase(moon->nextPhase),
                        unsigned((moon->nextSeconds + 43200) / 86400));
          break;
        case widgets::TimeLine::Stale:
          std::snprintf(caption, sizeof(caption), tr(STR_HOME_SAVED_DAYS_FORMAT),
                        static_cast<unsigned long>(clock  ? clock->status.ageDays
                                                   : moon ? moon->status.ageDays
                                                          : glyph->status.ageDays));
          break;
        case widgets::TimeLine::Retry:
          text = tr(STR_RETRY);
          break;
        default:
          text = view.viewState == WidgetState::Off           ? stateText(WidgetState::Off)
                 : view.viewState == WidgetState::NotSaved    ? tr(STR_HOME_NOT_SAVED)
                 : view.viewState == WidgetState::Unsupported ? stateText(WidgetState::Unsupported)
                 : view.viewState == WidgetState::Empty || view.viewState == WidgetState::Known
                     ? (kind == WidgetKind::Clock  ? tr(STR_HOME_CLOCK_EMPTY)
                        : kind == WidgetKind::Moon ? tr(STR_HOME_MOON_EMPTY)
                                                   : tr(STR_HOME_GLYPH_EMPTY))
                 : view.viewState == WidgetState::Error || view.viewState == WidgetState::Oversize
                     ? tr(STR_HOME_WIDGET_DATA_ERROR)
                     : stateText(view.viewState);
          break;
      }
      if (mark.line == widgets::TimeLine::Stale) {
        paintMicroText(rect, c, text);
        continue;
      }
      if (mark.line == widgets::TimeLine::State) {
        deviceMessage(rect, c, text);
        continue;
      }
      if (glyph) {
        const bool title = mark.line == widgets::TimeLine::Title;
        const bool code = mark.line == widgets::TimeLine::GlyphCode;
        const int size = title ? 192 : code ? 242 : mark.line == widgets::TimeLine::Stale ? 144 : 160;
        const int font = code    ? BookSyncPresentation::widgetFont(BookSyncPresentation::Type::Body)
                         : title ? UI_10_FONT_ID
                                 : SMALL_FONT_ID;
        paintTimeText(rect, c, text, font, size, title);
        continue;
      }
      if (mark.line == widgets::TimeLine::Illumination) {
        char number[4];
        std::snprintf(number, sizeof(number), "%u", unsigned(moon->illumination));
        paintTimeText(rect, c, number, UI_12_FONT_ID, 267, true);
        const int width = renderer.getTextWidth(UI_12_FONT_ID, number, EpdFontFamily::BOLD) * 267 / 256;
        paintTimeText(rect, {c.x + width + 3, c.y + 11, c.width - width - 3, 16}, tr(STR_HOME_MOON_LIT_UNIT),
                      BOOKSYNC_CAPTION_FONT_ID, 256, true);
      } else {
        const bool title = mark.line == widgets::TimeLine::Title;
        const bool date = mark.line == widgets::TimeLine::Date;
        const bool value = mark.line == widgets::TimeLine::Value;
        const bool phase = mark.line == widgets::TimeLine::TimePhase;
        const int font = value           ? BookSyncPresentation::widgetFont(BookSyncPresentation::Type::WidgetAction)
                         : phase         ? BOOKSYNC_CAPTION_FONT_ID
                         : title || date ? UI_10_FONT_ID
                                         : SMALL_FONT_ID;
        const int scale = title                                                                                 ? 192
                          : value                                                                               ? 725
                          : phase                                                                               ? 256
                          : date                                                                                ? 154
                          : mark.line == widgets::TimeLine::Next                                                ? 160
                          : mark.line == widgets::TimeLine::TimeSource || mark.line == widgets::TimeLine::Stale ? 144
                                                                                                                : 192;
        // Caption12 has a 16px line advance; retain its native size in the
        // phase's spare row rather than shrinking it to the old 15px cell.
        const WidgetCell textCell{c.x, c.y, c.width, phase ? 16 : c.height};
#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
        if (value && kind == WidgetKind::Clock && BookSyncPresentation::clockDigits(text)) {
          paintTimeText(rect, c, text, BookSyncPresentation::widgetFont(BookSyncPresentation::Type::Clock), 256, true);
          continue;
        }
#endif
        if (kind == WidgetKind::Clock && date) {
          paintTimeText(rect, textCell, text, BOOKSYNC_CAPTION_FONT_ID, 256, true);
        } else if (kind == WidgetKind::Clock && mark.line == widgets::TimeLine::TimeSource) {
          paintTimeText(rect, textCell, text, BookSyncPresentation::sansFace(9).id, 256);
        } else {
          paintTimeText(rect, textCell, text, font, scale, title || date || value || phase);
        }
      }
    }
  }
  const char* shelfTitle(WindowSource source) const {
    switch (source) {
      case WindowSource::AlsoReading:
        return tr(STR_HOME_ALSO_READING);
      case WindowSource::AllFinished:
        return tr(STR_HOME_ALL_FINISHED);
      case WindowSource::UpNext:
        return widgets && !widgets->page().textOnly ? tr(STR_HOME_UP_NEXT_IN_SERIES) : tr(STR_HOME_UP_NEXT);
      case WindowSource::WantToRead:
        return tr(STR_HOME_WANT_TO_READ);
      case WindowSource::Unopened:
        return widgets && !widgets->page().textOnly ? tr(STR_HOME_UNOPENED_WIDGET) : tr(STR_HOME_UNOPENED);
      case WindowSource::Random:
        return widgets && !widgets->page().textOnly ? tr(STR_HOME_DISCOVER) : tr(STR_HOME_RANDOM);
      case WindowSource::FinishedYear:
        return tr(STR_HOME_FINISHED_YEAR);
      case WindowSource::PickBackUp:
        return tr(STR_HOME_PICK_BACK_UP);
      case WindowSource::OnDevice:
        return tr(STR_SERIES_ON_DEVICE);
      case WindowSource::NamedList:
        return tr(STR_HOME_BOOK_LIST);
      default:
        return tr(STR_HOME_RECENT);
    }
  }
  const char* widgetTitle(WidgetKind kind) const {
    if (kind == WidgetKind::YearAgo) return tr(STR_HOME_YEAR_AGO);
    if (kind == WidgetKind::Goal) return tr(STR_HOME_STATS_GOAL);
    if (kind == WidgetKind::Forecast) return tr(STR_HOME_STATS_FORECAST);
    if (kind == WidgetKind::When) return tr(STR_HOME_STATS_WHEN);
    if (kind == WidgetKind::Records) return tr(STR_HOME_STATS_RECORDS);
    if (kind == WidgetKind::Battery) return tr(STR_HOME_BATTERY);
    if (kind == WidgetKind::Word) return tr(STR_HOME_WORD);
    if (kind == WidgetKind::Buddy) return tr(STR_HOME_BUDDY);
    if (kind == WidgetKind::Discover) return tr(STR_HOME_DISCOVER);
    if (kind == WidgetKind::Recommended) return tr(STR_HOME_RECOMMENDED);
    if (kind == WidgetKind::Today) return tr(STR_HOME_STATS_TODAY);
    if (kind == WidgetKind::Pages) return tr(STR_HOME_STATS_PAGES);
    if (kind == WidgetKind::Year) return tr(STR_HOME_YEAR_IN_READING);
    if (kind == WidgetKind::Monthly) return tr(STR_HOME_MONTHLY_READING);
    if (kind == WidgetKind::Dust) return tr(STR_HOME_DUST);
    if (kind == WidgetKind::Achievements) return tr(STR_HOME_AWARDS);
    if (kind == WidgetKind::Dust) return tr(STR_HOME_DUST);
    if (kind == WidgetKind::Clock) return tr(STR_HOME_CLOCK);
    if (kind == WidgetKind::Moon) return tr(STR_HOME_MOON);
    if (kind == WidgetKind::NextStop) return tr(STR_HOME_NEXT_STOP);
    if (kind == WidgetKind::Library) return tr(STR_LIBRARY);
    if (kind == WidgetKind::Lists) return tr(STR_HOME_LISTS);
    if (kind == WidgetKind::Week) return tr(STR_HOME_THIS_WEEK);
    if (kind == WidgetKind::Streak) return tr(STR_HOME_READING_STREAK);
    return kind == WidgetKind::Continue ? tr(STR_CONTINUE_READING)
           : kind == WidgetKind::Shelf  ? tr(STR_HOME_SHELF)
                                        : tr(STR_HOME_BROWSE);
  }
  const char* stateText(WidgetState state) const { return I18N.get(widgetStateCopy(state)); }
  void paintNativeLine(int font, int x, int y, const char* text, bool black = true,
                       EpdFontFamily::Style style = EpdFontFamily::REGULAR) const {
    const int height = std::min(renderer.getLineHeight(font), renderer.getTextClipBottom() - y);
    if (height <= 0) return;
    const auto fitted = widgets::fitTextLine(renderer, font, text, style, 256, height);
    if (fitted.scale == 256)
      renderer.drawText(font, x, y + fitted.baseline - renderer.getFontAscenderSize(font), text, black, style);
    else {
      const auto* cursor = reinterpret_cast<const uint8_t*>(text);
      while (const auto cp = utf8NextCodepoint(&cursor))
        x += renderer.drawScaledCodepoint(font, cp, style, x, y + fitted.baseline, fitted.scale, black);
    }
  }
  void paintFittedText(int font, int x, int y, const char* text, int width, bool black = true,
                       EpdFontFamily::Style style = EpdFontFamily::REGULAR) const {
    char caption[96]{};
    size_t bytes = 0;
    while (bytes + 1 < sizeof(caption) && text[bytes]) {
      caption[bytes] = text[bytes];
      caption[++bytes] = 0;
      if ((static_cast<unsigned char>(text[bytes]) & 0xc0) == 0x80) continue;
      if (renderer.getTextWidth(font, caption, style) > width) {
        do {
          --bytes;
        } while (bytes && (static_cast<unsigned char>(caption[bytes]) & 0xc0) == 0x80);
        caption[bytes] = 0;
        break;
      }
    }
    paintNativeLine(font, x, y, caption, black, style);
  }
  // Draw prepared built-in glyphs at the approved UI density. The 96-byte
  // line scratch is reused; no string allocation, font loading or Library call.
  void paintWidgetText(int x, int y, int width, int height, const char* caption, bool black, int font, int scale,
                       bool bold = false, bool alignRight = false, int rightReserve = 0, int linePitch = 0) const {
    if (font == UI_10_FONT_ID) {
      const int pixels = (22 * scale + 128) / 256;
      const auto face = BookSyncPresentation::sansFace(pixels, false, bold);
      font = face.id;
      scale = pixels <= 14 ? 256 : pixels * 256 / face.sourcePixels;
    }
    const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const int line = linePitch > 0 ? linePitch : renderer.getLineHeight(font) * scale / 256;
    if (line <= 0 || width <= 0 || height <= 0 || !caption) return;
#ifdef SIMULATOR
    BookSyncPresentation::auditText(Rect{x, y, width, height}, caption);
#endif
    const int textWidth = std::max(0, width - rightReserve);
    char captionLine[96]{};
    size_t start = 0;
    renderer.beginTextClip(x, y, width, height);
    for (int top = 0; top < height && (top == 0 || top + line <= height) && caption[start]; top += line) {
      size_t bytes = 0, lastSpace = 0;
      captionLine[0] = 0;
      while (caption[start + bytes] && bytes + 1 < sizeof(captionLine)) {
        captionLine[bytes] = caption[start + bytes];
        ++bytes;
        captionLine[bytes] = 0;
        if ((static_cast<uint8_t>(caption[start + bytes]) & 0xc0) == 0x80) continue;
        if (captionLine[bytes - 1] == ' ') lastSpace = bytes - 1;
        if (renderer.getTextWidth(font, captionLine, style) * scale / 256 <= textWidth) continue;
        if (lastSpace)
          bytes = lastSpace;
        else {
          do {
            --bytes;
          } while (bytes && (static_cast<uint8_t>(captionLine[bytes]) & 0xc0) == 0x80);
        }
        captionLine[bytes] = 0;
        break;
      }
      if (!bytes) break;
      const auto* cursor = reinterpret_cast<const uint8_t*>(captionLine);
      int pen =
          x + (alignRight ? std::max(0, textWidth - renderer.getTextWidth(font, captionLine, style) * scale / 256) : 0);
      const auto fitted = widgets::fitTextLine(renderer, font, captionLine, style, scale, std::min(line, height - top));
      const int baseline = y + top + fitted.baseline;
      uint32_t prior = 0;
      while (const uint32_t codepoint = utf8NextCodepoint(&cursor)) {
        if (prior) pen += renderer.getKerning(font, prior, codepoint, style) * scale / 256;
        pen += renderer.drawScaledCodepoint(font, codepoint, style, pen, baseline, fitted.scale, black);
        prior = codepoint;
      }
      start += bytes;
      while (caption[start] == ' ') ++start;
    }
    renderer.endTextClip();
  }
#if CROSSINK_APP_CAP_HOME_EDITOR && !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
  mutable widgets::Canvas continueDrawing;  // <=1536 B, activity-owned reusable paint scratch.
  widgets::Continue continueRenderer;
  widgets::Shelf shelfRenderer;
  widgets::LibraryCard libraryRenderer;
  widgets::ListsCard listsRenderer;
  widgets::Discover discoverRenderer;
  widgets::Recommended recommendedRenderer;
  ArtworkCache artworkCache;
  mutable bool continuePainted = false;
  struct GrayArtwork {
    const CoverBitmap* bitmap = nullptr;
    int x = 0, y = 0;
    cover::Size size{};
  };
  // Reused bounded replay descriptors; cached pixels and one framebuffer only.
  mutable std::array<GrayArtwork, LibraryRows> grayArtwork{};
  mutable unsigned grayArtworkCount = 0;
  void paintArtwork(const GrayArtwork& image) const {
    const auto& bitmap = *image.bitmap;
    const auto mode = renderer.getRenderMode();
    for (unsigned y = 0; y < image.size.height; ++y)
      for (unsigned x = 0; x < image.size.width; ++x) {
        const auto gray = cover::gray(bitmap, x, y, image.size);
        if (bitmap.bitsPerPixel != 2) {
          if (mode == GfxRenderer::BW) renderer.drawPixel(image.x + x, image.y + y, cover::ditherBlack(gray, x, y));
          continue;
        }
        const auto level = cover::level(bitmap, x, y, image.size);
        if (mode == GfxRenderer::BW)
          renderer.drawPixel(image.x + x, image.y + y, level < 3);
        else {
          const auto pixel =
              grayPlanePixel(level, mode == GfxRenderer::GRAYSCALE_MSB, renderer.grayPlanesAreAbsolute());
          if (pixel.write) renderer.drawPixel(image.x + x, image.y + y, pixel.black);
        }
      }
  }

  void pollContinueArtwork() {
    if (!widgets || !continuePainted) return;
    bool changed = false;
    for (uint8_t i = 0; i < widgets->page().count; ++i) {
      const auto view = widgets->view(i);
      if (view.viewState != WidgetState::Known || !view.rows) continue;
      for (uint16_t n = 0; n < view.count; ++n) changed |= artworkCache.pollArtworkKey(library, view.rows[n].key);
    }
    if (changed) requestUpdate();
  }
  void paintTitleLines(int font, int x, int y, int width, int height, const char* caption, bool black,
                       bool bold) const {
    char line[96]{};  // Bounded title scratch; never a heap string or row payload.
    const auto family = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const int lineHeight = renderer.getLineHeight(font);
    if (lineHeight <= 0) {
      LOG_ERR("BSW", "Widget title font unavailable");
      return;
    }
    const int lines = std::clamp(height / lineHeight, 1, 2);
    size_t start = 0;
    for (int rowIndex = 0; rowIndex < lines && caption[start]; ++rowIndex) {
      size_t bytes = 0, lastSpace = 0;
      line[0] = 0;
      while (caption[start + bytes] && bytes + 1 < sizeof(line)) {
        line[bytes] = caption[start + bytes];
        ++bytes;
        line[bytes] = 0;
        if ((static_cast<unsigned char>(caption[start + bytes]) & 0xc0) == 0x80) continue;
        if (line[bytes - 1] == ' ') lastSpace = bytes - 1;
        if (renderer.getTextWidth(font, line, family) <= width) continue;
        if (lastSpace)
          bytes = lastSpace;
        else {
          do {
            --bytes;
          } while (bytes && (static_cast<unsigned char>(line[bytes]) & 0xc0) == 0x80);
        }
        line[bytes] = 0;
        break;
      }
      if (!bytes) break;
      renderer.drawText(font, x, y + rowIndex * lineHeight, line, black, family);
      start += bytes;
      while (caption[start] == ' ') ++start;
    }
  }
  void groupedWidgetNumber(uint64_t number, char* out) const {
    char reversed[32]{};
    uint8_t used = 0, digits = 0;
    do {
      reversed[used++] = static_cast<char>('0' + number % 10);
      number /= 10;
      if (++digits == 3 && number) {
        reversed[used++] = ',';
        digits = 0;
      }
    } while (number && used < 31);
    for (uint8_t i = 0; i < used; ++i) out[i] = reversed[used - i - 1];
    out[used] = 0;
  }
  void paintContinueCommands(Rect r) const {
    for (unsigned i = 0; i < continueDrawing.count; ++i) {
      const auto& command = continueDrawing.commands[i];
      const auto b = command.box;
      const bool black = command.black;
      const int x = r.x + b.x, y = r.y + b.y;
      if (command.kind == widgets::Drawing::Fill) {
        if (b.w > 0 && b.h > 0) {
          if (command.radius)
            renderer.fillRoundedRect(x, y, b.w, b.h, command.radius, black ? Color::Black : Color::White);
          else
            renderer.fillRect(x, y, b.w, b.h, black);
        }
        continue;
      }
      if (command.kind == widgets::Drawing::Border) {
        if (command.radius)
          renderer.drawRoundedRect(x, y, b.w, b.h, command.thickness, command.radius, black);
        else
          renderer.drawRect(x, y, b.w, b.h, command.thickness, black);
        continue;
      }
      if (command.kind == widgets::Drawing::OnCardMark) {
        renderer.fillRoundedRect(x, y, b.w, b.h, b.w / 2, Color::White);
        renderer.drawRoundedRect(x, y, b.w, b.h, 1, b.w / 2, true);
        renderer.drawLine(x + 3, y + 7, x + 6, y + 10, true);
        renderer.drawLine(x + 6, y + 10, x + 11, y + 3, true);
        continue;
      }
      if (command.kind == widgets::Drawing::BooksIcon) {
        static constexpr int8_t segments[][4] = {{4, 3, 8, 3},   {8, 3, 8, 21},   {8, 21, 4, 21},   {4, 21, 4, 3},
                                                 {10, 3, 14, 3}, {14, 3, 14, 21}, {14, 21, 10, 21}, {10, 21, 10, 3},
                                                 {17, 3, 21, 4}, {21, 4, 18, 21}, {18, 21, 14, 20}, {14, 20, 17, 3}};
        for (const auto& segment : segments)
          for (int stroke = 0; stroke < 2; ++stroke)
            renderer.drawLine(x + segment[0] * b.w / 24 + stroke, y + segment[1] * b.h / 24,
                              x + segment[2] * b.w / 24 + stroke, y + segment[3] * b.h / 24, black);
        continue;
      }
      if (command.kind == widgets::Drawing::StarIcon) {
        static constexpr int8_t points[10][2] = {{10, 1},  {13, 7}, {20, 8}, {15, 13}, {16, 20},
                                                 {10, 17}, {4, 20}, {5, 13}, {0, 8},   {7, 7}};
        for (uint8_t i = 0; i < 10; ++i) {
          const auto next = (i + 1) % 10;
          renderer.drawLine(x + points[i][0], y + points[i][1], x + points[next][0], y + points[next][1], black);
        }
        continue;
      }
      if (command.kind == widgets::Drawing::ShuffleIcon) {
        // Approved shuffle path in a centered 21-pixel icon; the target stays 50 pixels.
        static constexpr int8_t paths[][4] = {{3, 6, 6, 6},     {6, 6, 9, 8},     {9, 8, 12, 12},   {12, 12, 15, 16},
                                              {15, 16, 18, 18}, {18, 18, 22, 18}, {3, 18, 6, 18},   {6, 18, 9, 16},
                                              {9, 16, 12, 12},  {12, 12, 15, 8},  {15, 8, 18, 6},   {18, 6, 22, 6},
                                              {19, 3, 22, 6},   {22, 6, 19, 9},   {19, 15, 22, 18}, {22, 18, 19, 21}};
        for (const auto& segment : paths)
          for (int stroke = 0; stroke < 2; ++stroke)
            renderer.drawLine(x + 14 + segment[0] * 21 / 24 + stroke, y + 14 + segment[1] * 21 / 24,
                              x + 14 + segment[2] * 21 / 24 + stroke, y + 14 + segment[3] * 21 / 24, black);
        continue;
      }
      if (command.kind == widgets::Drawing::Title || command.kind == widgets::Drawing::SerifTitle) {
        int face = command.kind == widgets::Drawing::SerifTitle ? BITTER_10_FONT_ID
                   : command.bold ? BookSyncPresentation::widgetFont(BookSyncPresentation::Type::WidgetTitle)
                                  : BOOKSYNC_VALUE_FONT_ID;
        int scale = command.scale;
        if (command.kind != widgets::Drawing::SerifTitle && scale) {
          face = command.bold ? UI_10_FONT_ID : SMALL_FONT_ID;
          compactTextFace(face, scale, command.bold);
        }
        if (scale)
          paintWidgetText(x, y, b.w, b.h, command.caption, black, face, scale, command.bold);
        else {
          renderer.beginTextClip(x, y, b.w, b.h);
          paintTitleLines(face, x, y, b.w, b.h, command.caption, black, command.bold);
          renderer.endTextClip();
        }
        continue;
      }
      if (command.kind == widgets::Drawing::BookJacket) {
        if (const auto* artwork = artworkCache.bitmapForArtwork(command.book->key)) {
          const auto size = cover::fit(artwork->width, artwork->height, std::min(b.w, int(artwork->width)),
                                       std::min(b.h, int(artwork->height)));
          const GrayArtwork image{artwork, x + (b.w - size.width) / 2, y, size};
          paintArtwork(image);
          if (artwork->bitsPerPixel == 2 && grayArtworkCount < grayArtwork.size())
            grayArtwork[grayArtworkCount++] = image;
          if (black) renderer.drawRect(x, y, b.w, b.h, 1, black);
          continue;
        }
        renderer.drawRect(x, y, b.w, b.h, 1, black);
        char initial[2] = {command.book->title[0] >= 32 && command.book->title[0] < 127 ? command.book->title[0] : '?',
                           0};
        paintFittedText(UI_10_FONT_ID, x + 8, y + 8, initial, b.w - 16, black);
        continue;
      }
      const char* value = tr(STR_HOME_NOT_SAVED);
      char formatted[96]{};
      switch (command.label) {
        case widgets::Label::LibraryEmpty:
          value = tr(STR_HOME_LIBRARY_EMPTY);
          break;
        case widgets::Label::LibraryNotSaved:
          value = tr(STR_HOME_LIBRARY_NOT_SAVED);
          break;
        case widgets::Label::LibraryTitle:
          value = tr(STR_LIBRARY);
          break;
        case widgets::Label::ListsTitle:
          value = tr(STR_HOME_LISTS);
          break;
        case widgets::Label::ListBooksCaption:
          value = command.second && command.first == 1 ? tr(STR_HOME_BOOK_CAPTION) : tr(STR_HOME_BOOKS_CAPTION);
          break;
        case widgets::Label::ListBooksNumber:
        case widgets::Label::LibraryBooksNumber:
        case widgets::Label::OnCardNumber:
          if (command.second) {
            groupedWidgetNumber(command.first, formatted);
            value = formatted;
          } else
            value = tr(STR_HOME_UNKNOWN_COUNT);
          break;
        case widgets::Label::LibraryBooksCaption:
          value = command.second && command.first == 1 ? tr(STR_HOME_LIBRARY_BOOK) : tr(STR_HOME_LIBRARY_BOOKS);
          break;
        case widgets::Label::OnCardCaption:
          value = tr(STR_HOME_ON_CARD);
          break;
        case widgets::Label::StorageFree:
          if (command.second) {
            std::snprintf(formatted, sizeof(formatted), tr(STR_HOME_STORAGE_FREE_FORMAT),
                          static_cast<unsigned long long>(command.first / 1000000000),
                          static_cast<unsigned long long>(command.first % 1000000000 / 100000000));
            value = formatted;
          } else
            value = tr(STR_HOME_STORAGE_UNKNOWN);
          break;
        case widgets::Label::AllLists:
          if (command.second) {
            std::snprintf(formatted, sizeof(formatted), tr(STR_HOME_ALL_BOOKS_FORMAT),
                          static_cast<unsigned long>(command.first));
            value = formatted;
          } else
            value = tr(STR_HOME_ALL_UNKNOWN);
          break;
        case widgets::Label::EmptyLists:
          value = tr(STR_HOME_NO_LISTS);
          break;
        case widgets::Label::ListBooks:
        case widgets::Label::ListCountLink: {
          char amount[32]{};
          if (command.second)
            groupedWidgetNumber(command.first, amount);
          else
            std::snprintf(amount, sizeof(amount), "%s", tr(STR_HOME_UNKNOWN_COUNT));
          const char* format = command.label == widgets::Label::ListCountLink ? tr(STR_HOME_BROWSE_LINK_FORMAT)
                               : command.second && command.first == 1         ? tr(STR_HOME_LIST_ONE_BOOK_FORMAT)
                                                                              : tr(STR_HOME_LIST_BOOKS_FORMAT);
          std::snprintf(formatted, sizeof(formatted), format, amount);
          value = formatted;
          break;
        }
        case widgets::Label::AuthorsLink:
        case widgets::Label::SeriesLink:
        case widgets::Label::CollectionsLink: {
          const char* name = command.label == widgets::Label::AuthorsLink  ? tr(STR_HOME_AUTHORS)
                             : command.label == widgets::Label::SeriesLink ? tr(STR_HOME_SERIES)
                                                                           : tr(STR_HOME_COLLECTIONS_TITLE);
          std::snprintf(formatted, sizeof(formatted), tr(STR_HOME_BROWSE_LINK_FORMAT), name);
          value = formatted;
          break;
        }

        case widgets::Label::Reading:
          value = tr(STR_HOME_HERO_READING);
          break;
        case widgets::Label::DiscoverTitle:
          value = tr(STR_HOME_DISCOVER);
          break;
        case widgets::Label::RecommendedTitle:
          value = tr(STR_HOME_RECOMMENDED);
          break;
        case widgets::Label::EmptyDiscover:
          value = tr(STR_HOME_DISCOVER_EMPTY);
          break;
        case widgets::Label::EmptyRecommended:
          value = tr(STR_HOME_RECOMMENDED_EMPTY);
          break;
        case widgets::Label::ReadingHistory:
          value = tr(STR_HOME_READING_HISTORY);
          break;
        case widgets::Label::NamedList:
          if (command.caption && command.caption[0]) {
            std::snprintf(formatted, sizeof(formatted), tr(STR_HOME_NAMED_LIST_FORMAT), command.caption);
            value = formatted;
          } else
            value = tr(STR_HOME_NAMED_LIST);
          break;
        case widgets::Label::ShelfTitle:
          if (static_cast<WindowSource>(command.first) == WindowSource::FinishedYear && command.second &&
              command.second <= 9999) {
            std::snprintf(formatted, sizeof(formatted), tr(STR_HOME_FINISHED_IN_YEAR_FORMAT),
                          static_cast<unsigned>(command.second));
            value = formatted;
          } else
            value = shelfTitle(static_cast<WindowSource>(command.first));
          break;
        case widgets::Label::UnopenedMeaning:
          value = tr(STR_HOME_UNOPENED_MEANING);
          break;
        case widgets::Label::UnopenedSavedData:
          value = tr(STR_HOME_UNOPENED_SAVED_DATA);
          break;
        case widgets::Label::UnopenedSavedAge:
          std::snprintf(formatted, sizeof(formatted), tr(STR_HOME_UNOPENED_SAVED_AGE_FORMAT),
                        static_cast<unsigned long>(command.first));
          value = formatted;
          break;
        case widgets::Label::AllBooks:
          std::snprintf(formatted, sizeof(formatted), tr(STR_HOME_ALL_BOOKS_FORMAT),
                        static_cast<unsigned long>(command.first));
          value = formatted;
          break;
        case widgets::Label::EmptyShelf:
          value = tr(STR_HOME_NO_BOOKS);
          break;
        case widgets::Label::Continue:
          value = tr(STR_CONTINUE_READING);
          break;
        case widgets::Label::Resume:
          value = tr(STR_HOME_RESUME);
          break;
        case widgets::Label::EmptyContinue:
          value = tr(STR_HOME_START_READING);
          break;
        case widgets::Label::Off:
          value = stateText(WidgetState::Off);
          break;
        case widgets::Label::Unsupported:
          value = stateText(WidgetState::Unsupported);
          break;
        case widgets::Label::OversizedData:
          value = tr(STR_HOME_WIDGET_DATA_UNAVAILABLE);
          break;
        case widgets::Label::Error:
          value = tr(STR_HOME_WIDGET_ERROR);
          break;
        case widgets::Label::Retry:
          value = tr(STR_RETRY);
          break;
        case widgets::Label::BookProgress:
        case widgets::Label::Progress:
          std::snprintf(
              formatted, sizeof(formatted), tr(STR_HOME_PERCENT_FORMAT),
              static_cast<unsigned long>(
                  command.second ? (command.first < command.second ? command.first * 100 / command.second : 100) : 0));
          value = formatted;
          break;
        case widgets::Label::TimeLeft:
          std::snprintf(formatted, sizeof(formatted),
                        command.second == static_cast<uint8_t>(ContinueTimeUnit::Hours)
                            ? tr(STR_HOME_TIME_LEFT_HOURS_FORMAT)
                            : tr(STR_HOME_TIME_LEFT_FORMAT),
                        static_cast<unsigned long>(command.first));
          value = formatted;
          break;
        case widgets::Label::FinishDayText:
          switch (command.first) {
            case 0:
              value = tr(STR_HOME_FINISH_THU);
              break;
            case 1:
              value = tr(STR_HOME_FINISH_FRI);
              break;
            case 2:
              value = tr(STR_HOME_FINISH_SAT);
              break;
            case 3:
              value = tr(STR_HOME_FINISH_SUN);
              break;
            case 4:
              value = tr(STR_HOME_FINISH_MON);
              break;
            case 5:
              value = tr(STR_HOME_FINISH_TUE);
              break;
            default:
              value = tr(STR_HOME_FINISH_WED);
              break;
          }
          break;
        case widgets::Label::SavedUnknown:
          value = tr(STR_HOME_SAVED_DATA);
          break;
        case widgets::Label::SavedAge:
          std::snprintf(formatted, sizeof(formatted), tr(STR_HOME_SAVED_DAYS_FORMAT),
                        static_cast<unsigned long>(command.first));
          value = formatted;
          break;
        default:
          break;
      }
      const bool headerLink = command.label == widgets::Label::AllBooks || command.label == widgets::Label::AllLists;
      if (command.label == widgets::Label::Reading || command.label == widgets::Label::Resume || headerLink) {
        namespace kit = BookSyncPresentation;
        const auto role = command.label == widgets::Label::Reading ? kit::Type::WidgetEyebrow : kit::Type::WidgetAction;
        const int width =
            headerLink ? std::min(b.w, renderer.getTextWidth(kit::font(role), value, kit::weight(role))) : b.w;
        kit::text(renderer, noticeFrame(), Rect{x + b.w - width, y, width, b.h}, value, role,
                  command.label == widgets::Label::Resume, black);
        continue;
      }
      int font = command.bold ? UI_10_FONT_ID : SMALL_FONT_ID;
      int scale = command.scale ? command.scale : 192;
      bool rightAligned = false;
      if (command.label == widgets::Label::Progress) {
        font = BookSyncPresentation::widgetFont(BookSyncPresentation::Type::Body);
        scale = 256;
        rightAligned = true;
      }
      if (command.label == widgets::Label::SavedAge || command.label == widgets::Label::SavedUnknown ||
          command.label == widgets::Label::FinishDayText)
        scale = 144;
      if (command.label == widgets::Label::ShelfTitle) scale = 192;
      if (command.label == widgets::Label::UnopenedMeaning || command.label == widgets::Label::UnopenedSavedAge ||
          command.label == widgets::Label::UnopenedSavedData)
        scale = 144;
      if (command.label == widgets::Label::AllBooks) {
        scale = 154;
        rightAligned = true;
      }
      if (command.label == widgets::Label::BookProgress) {
        scale = 160;
        rightAligned = true;
      }
      if (command.label == widgets::Label::ListBooksNumber) {
        font = BookSyncPresentation::widgetFont(BookSyncPresentation::Type::WidgetAction);
        scale = 427;
        rightAligned = true;
      }
      if (command.label == widgets::Label::ListBooksCaption) {
        font = BookSyncPresentation::widgetFont(BookSyncPresentation::Type::WidgetAction);
        scale = 213;  // 10px/600, including the small books caption.
        rightAligned = true;
      }
      if (command.label == widgets::Label::ListCountLink) {
        font = BOOKSYNC_VALUE_FONT_ID;  // Expanded list counts are15px/400.
        scale = 274;
        rightAligned = true;
      }
      if (command.label == widgets::Label::LibraryTitle || command.label == widgets::Label::ListsTitle) scale = 192;
      if (command.label == widgets::Label::LibraryBooksNumber || command.label == widgets::Label::OnCardNumber) {
        font = UI_12_FONT_ID;
        scale = command.scale ? command.scale : 256;
      }
      if (command.label == widgets::Label::LibraryBooksCaption || command.label == widgets::Label::OnCardCaption)
        scale = 144;
      if (command.label == widgets::Label::StorageFree) scale = 128;
      if (command.label == widgets::Label::StorageFree) {
        font = BookSyncPresentation::sansFace(9).id;
        scale = 256;
      }
      if (command.label == widgets::Label::LibraryBooksCaption || command.label == widgets::Label::OnCardCaption) {
        font = BookSyncPresentation::sansFace(10).id;
        scale = 256;
      }
      if (command.label == widgets::Label::ListBooksCaption) {
        font = BookSyncPresentation::widgetFont(BookSyncPresentation::Type::WidgetCount);
        scale = 256;
      }
      if (command.label == widgets::Label::NamedList) scale = 144;
      if (command.label == widgets::Label::AllLists) {
        scale = 154;
        rightAligned = true;
      }
      if (command.label == widgets::Label::AuthorsLink || command.label == widgets::Label::SeriesLink ||
          command.label == widgets::Label::CollectionsLink)
        scale = 154;
      if (command.label == widgets::Label::DiscoverTitle || command.label == widgets::Label::RecommendedTitle)
        scale = 192;
      if (command.label == widgets::Label::ReadingHistory) {
        font = BookSyncPresentation::sansFace(10).id;
        scale = 256;
      }
      if (command.label == widgets::Label::SavedAge || command.label == widgets::Label::SavedUnknown ||
          command.label == widgets::Label::FinishDayText) {
        paintMicroText(r, {b.x, b.y, b.w, b.h}, value, black);
        continue;
      }
      const bool stateSentence =
          command.label == widgets::Label::Off || command.label == widgets::Label::Unsupported ||
          command.label == widgets::Label::Error || command.label == widgets::Label::OversizedData ||
          command.label == widgets::Label::NotSaved || command.label == widgets::Label::EmptyContinue ||
          command.label == widgets::Label::EmptyShelf || command.label == widgets::Label::LibraryEmpty ||
          command.label == widgets::Label::LibraryNotSaved || command.label == widgets::Label::EmptyLists ||
          command.label == widgets::Label::EmptyRecommended || command.label == widgets::Label::EmptyDiscover;
      if (stateSentence) {
        deviceMessage(r, {b.x, b.y, b.w, b.h}, value, false, black);
        continue;
      }

      const bool numberValue = command.label == widgets::Label::LibraryBooksNumber ||
                               command.label == widgets::Label::OnCardNumber ||
                               command.label == widgets::Label::ListBooksNumber;
      if (!numberValue && command.label != widgets::Label::Progress) compactTextFace(font, scale, command.bold);
      if (command.label == widgets::Label::RecommendedTitle) {
        font = BOOKSYNC_LABEL_FONT_ID;
        scale = 224;  // Fit the complete approved title beside the star.
      }
      if (command.label == widgets::Label::AuthorsLink || command.label == widgets::Label::SeriesLink ||
          command.label == widgets::Label::CollectionsLink) {
        font = BookSyncPresentation::widgetFont(BookSyncPresentation::Type::WidgetAction);
        scale = 256;
      }
      if (numberValue || rightAligned) {
        const int measured =
            renderer.getTextWidth(font, value, command.bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
        if (measured > 0 && measured * scale / 256 > b.w) scale = b.w * 256 / measured;
      }
      if (command.label == widgets::Label::ReadingHistory) {
        // Align the hinted face’s first ink with the serif title.
        paintWidgetText(x - 1, y, b.w, b.h, value, black, font, scale, command.bold);
      } else if (command.label == widgets::Label::ListBooksCaption) {
        // The explicit10px semibold face fits without the legacy extra reserve;
        // retain the specimen's right edge rather than shifting the caption left.
        paintWidgetText(x, y, b.w, b.h, value, black, font, scale, command.bold, rightAligned);
      } else if (command.label == widgets::Label::AuthorsLink || command.label == widgets::Label::SeriesLink ||
                 command.label == widgets::Label::CollectionsLink || command.label == widgets::Label::Resume) {
        const int measured = renderer.getTextWidth(font, value, EpdFontFamily::BOLD) * scale / 256;
        const int centered = measured < b.w ? (b.w - measured) / 2 : 0;
        paintWidgetText(x + centered, y, b.w - centered, b.h, value, black, font, scale, command.bold);
      } else
        paintWidgetText(x, y, b.w, b.h, value, black, font, scale, command.bold, rightAligned);
    }
  }
#endif
  void paintStatText(int font, int x, int y, const char* text, int width, int scale = 224, bool bold = false) const {
    // Existing bitmap glyph scaling: no new font, buffer, filesystem or allocation.
    if (font == UI_12_FONT_ID) bold = true;
    compactTextFace(font, scale, bold);
    const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const auto fitted = widgets::fitTextLine(renderer, font, text, style, scale, renderer.getTextClipBottom() - y);
    scale = fitted.scale;
    const auto* cursor = reinterpret_cast<const unsigned char*>(text);
    const int right = x + width;
    const int baseline = y + fitted.baseline;
    while (*cursor) {
      const auto cp = utf8NextCodepoint(&cursor);
      int32_t advance = 0;
      int top = 0;
      if (!renderer.getCodepointMetrics(font, cp, style, advance, top)) continue;
      const int pixels = (advance * scale / 256 + 8) / 16;
      if (x + pixels > right) break;
      x += renderer.drawScaledCodepoint(font, cp, style, x, baseline, scale);
    }
  }
  bool widgetSelected(uint8_t index) const {
#if CROSSINK_APP_CAP_HOME_EDITOR
    if (editor.panel() != EditorAddRemove::Panel::Closed)
      return editor.panel() != EditorAddRemove::Panel::Selected && editor.focus() == index;
#endif
    return focus == index && !mappedInput.hasTouch();
  }
  void paintStatsAge(uint8_t index, int y, const char* text) const {
    const auto r = tileRect(index);
    const int font = BookSyncPresentation::sansFace(10).id;
    const int width = std::min(r.width - 20, renderer.getTextAdvanceXCss(font, text, EpdFontFamily::REGULAR, 0) + 2);
    const bool header = y <= 12;
    int left = r.width - (header ? 38 : 12) - width;
    if (header) {
      const int titleRight =
          10 + renderer.getTextWidth(BOOKSYNC_LABEL_FONT_ID, widgetTitle(widgets->page().widgets[index].kind),
                                     EpdFontFamily::BOLD);
      if (left < titleRight + 8) {
        // The clear band between heading and value keeps a long title and
        // the complete native caption; neither needs to shrink or truncate.
        left = 10;
        y = 23;
      }
    }
    paintMicroText(r, {left, y, width, 14}, text, true, true);
  }
  void paintCalendarStats(uint8_t index, const StatsCard& statsValue, int line) const {
    const auto r = tileRect(index);
    const bool yearTile = widgets->page().widgets[index].kind == WidgetKind::Year;
    const bool expandedYear = yearTile && r.height >= 180;
    const int summaryWidth = expandedYear ? r.width - 20 : r.width * (yearTile ? 75 : 90) / 456;
    const int metadataScale = 160 * std::min(r.height, 108) / 108;
    char text[64];
    std::snprintf(text, sizeof(text),
                  yearTile ? (expandedYear ? tr(STR_HOME_STATS_DAYS_FORMAT) : "%llu") : tr(STR_HOME_STATS_HOURS_FORMAT),
                  (unsigned long long)(yearTile ? statsValue.best.value : statsValue.hours));
    paintStatText(UI_12_FONT_ID, r.x + 10,
                  r.y + (expandedYear ? 40
                         : yearTile   ? 30
                                      : 32),
                  text, summaryWidth, (yearTile ? 288 : 266) * std::min(r.height, 108) / 108);
    if (!expandedYear)
      paintStatText(BookSyncPresentation::sansFace(10).id, r.x + 10, r.y + (yearTile ? 65 : 64),
                    yearTile ? tr(STR_HOME_STATS_DAYS_READ) : tr(STR_HOME_STATS_KNOWN_TOTAL), summaryWidth, 256);
    if (expandedYear && widgets->statsYear(index))
      std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_YEAR_DETAIL_FORMAT), (unsigned long long)statsValue.hours,
                    (unsigned long long)widgets->statsYear(index)->unknown);
    else if (yearTile)
      std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_HOURS_KNOWN_FORMAT), (unsigned long long)statsValue.hours);
    else if (statsValue.best.known)
      std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_LAST_MONTH_FORMAT),
                    (unsigned long long)(statsValue.best.value / 3600));
    else
      std::snprintf(text, sizeof(text), "%s", tr(STR_HOME_STATS_LAST_MONTH_UNKNOWN));
    if (expandedYear) {
      const int width = std::min(r.width / 2 - 10, renderer.getTextWidth(BOOKSYNC_CAPTION_FONT_ID, text));
      paintStatText(BOOKSYNC_CAPTION_FONT_ID, r.x + r.width - 12 - width, r.y + 48, text, r.width / 2 - 10, 256);
    } else
      paintStatText(BookSyncPresentation::sansFace(10).id, r.x + 10, r.y + (yearTile ? 81 : 78), text,
                    summaryWidth + (yearTile ? 0 : 8), 256);
    if (statsValue.stale) {
      std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_SAVED_AGE_FORMAT), (unsigned long long)statsValue.ageDays);
      if (expandedYear)
        paintStatText(BOOKSYNC_CAPTION_FONT_ID, r.x + 10, r.y + 78, text, summaryWidth, 256);
      else
        paintStatText(UI_10_FONT_ID, r.x + r.width - 180, r.y + 5, text, 140, 160);
    }
    auto box = widgetBox(index);
    box.line = line;
    widgets::StatsMark mark;
    if (yearTile) {
      const auto* heat = widgets->statsYear(index);
      if (!heat) return;
      widgets::Year yearRenderer;
      for (unsigned day = 0; day < std::min<unsigned>(heat->count, 366); ++day) {
        if (!yearRenderer.heatCell(statsValue, *heat, box, day, mark) || mark.future) continue;
        const int x = r.x + mark.x, y = r.y + mark.y;
        if (!mark.known) {
          // Four alternating arcs of the approved dashed hollow dot, at 1-bit density.
          renderer.drawPixel(x + 1, y);
          renderer.drawPixel(x + mark.width - 1, y + 1);
          renderer.drawPixel(x + mark.width - 2, y + mark.height - 1);
          renderer.drawPixel(x, y + mark.height - 2);
        } else if (!mark.active)
          renderer.fillRect(x + mark.width / 2, y + mark.height / 2, 1, 1);
        else {
          renderer.fillRoundedRect(x, y, mark.width, mark.height, mark.width / 2, Black);
        }
      }
      static constexpr StrId labels[] = {StrId::STR_HOME_STATS_JAN, StrId::STR_HOME_STATS_MAR,
                                         StrId::STR_HOME_STATS_MAY, StrId::STR_HOME_STATS_JUL,
                                         StrId::STR_HOME_STATS_SEP, StrId::STR_HOME_STATS_NOV};
      for (unsigned month = 0; month < 12; month += 2) {
        if (yearRenderer.heatCell(statsValue, *heat, box, heat->monthStarts[month], mark))
          paintStatText(BookSyncPresentation::sansFace(8).id, r.x + mark.x, r.y + (expandedYear ? 98 : 33),
                        I18N.get(labels[month / 2]), 42, 256);
      }
      if (expandedYear) {
        const int y = r.y + r.height - 30;
        int cursor = r.x + 10;
        renderer.fillRoundedRect(cursor, y + 5, 4, 4, 2, Black);
        cursor += 8;
        const StrId labels[] = {StrId::STR_HOME_STATS_LEGEND_READING, StrId::STR_HOME_STATS_LEGEND_ZERO,
                                StrId::STR_HOME_STATS_LEGEND_UNKNOWN, StrId::STR_HOME_STATS_LEGEND_FUTURE};
        for (unsigned n = 0; n < 4; ++n) {
          if (n) {
            renderer.drawPixel(cursor + 4, y + 7);
            cursor += 13;
            if (n == 1) {
              renderer.drawPixel(cursor + 1, y + 7);
              cursor += 7;
            }
            if (n == 2) {
              renderer.drawRoundedRect(cursor, y + 4, 4, 4, 1, 2, true);
              cursor += 8;
            }
          }
          const auto* caption = I18N.get(labels[n]);
          paintStatText(BookSyncPresentation::sansFace(11).id, cursor, y, caption, r.x + r.width - 10 - cursor, 256);
          cursor += renderer.getTextWidth(BookSyncPresentation::sansFace(11).id, caption) + 4;
        }
      }
    } else {
      const auto* months = widgets->statsMonths(index);
      if (!months) return;
      widgets::Monthly monthlyRenderer;
      static constexpr StrId labels[] = {
          StrId::STR_HOME_STATS_MONTH_J, StrId::STR_HOME_STATS_MONTH_F, StrId::STR_HOME_STATS_MONTH_M,
          StrId::STR_HOME_STATS_MONTH_A, StrId::STR_HOME_STATS_MONTH_M, StrId::STR_HOME_STATS_MONTH_J,
          StrId::STR_HOME_STATS_MONTH_J, StrId::STR_HOME_STATS_MONTH_A, StrId::STR_HOME_STATS_MONTH_S,
          StrId::STR_HOME_STATS_MONTH_O, StrId::STR_HOME_STATS_MONTH_N, StrId::STR_HOME_STATS_MONTH_D};
      const auto baseline = widgets::Monthly{}.baseline(box, statsValue.stale);
      renderer.drawLine(r.x + baseline.x, r.y + baseline.y, r.x + baseline.x + baseline.width - 1, r.y + baseline.y);
      for (unsigned month = 0; month < 12; ++month) {
        if (!monthlyRenderer.monthColumn(statsValue, *months, box, month, mark)) continue;
        const int x = r.x + mark.x, y = r.y + mark.y;
        if (!mark.known) {
          for (int dy = 0; dy < mark.height; ++dy)
            if ((dy / 2) % 2 == 0) {
              renderer.drawPixel(x, y + dy);
              renderer.drawPixel(x + mark.width - 1, y + dy);
            }
          for (int dx = 0; dx < mark.width; ++dx)
            if ((dx / 2) % 2 == 0) {
              renderer.drawPixel(x + dx, y);
              renderer.drawPixel(x + dx, y + mark.height - 1);
            }
        } else if (mark.active && mark.latestDay)
          renderer.fillRect(x, y, mark.width, mark.height);
        else if (mark.active)
          renderer.drawRect(x, y, mark.width, mark.height);
        else
          renderer.drawLine(x, y, x + mark.width, y);
        if (mark.known)
          std::snprintf(text, sizeof(text), "%llu", (unsigned long long)(months->totals[month].value / 3600));
        else
          std::snprintf(text, sizeof(text), "?");
        const int valueY = mark.known ? mark.y - 11 : mark.y + mark.height - 11;
        paintStatText(BookSyncPresentation::sansFace(8).id, x + 3, r.y + valueY, text, mark.width, 256);
        paintStatText(BookSyncPresentation::sansFace(8).id, x + 3, r.y + r.height * 87 / 108, I18N.get(labels[month]),
                      mark.width, 256);
      }
    }
  }
  void paintStatsHeaderIcon(uint8_t index) const {
    const auto r = tileRect(index);
    const int edge = std::min(21, r.height / 5), left = r.x + r.width - edge - 10, top = r.y + 6;
    auto stroke = [&](int x1, int y1, int x2, int y2) {
      renderer.drawLine(left + x1 * edge / 24, top + y1 * edge / 24, left + x2 * edge / 24, top + y2 * edge / 24);
    };
    if (widgets->page().widgets[index].kind == WidgetKind::Today) {
      renderer.drawRoundedRect(left + 7 * edge / 24, top + 7 * edge / 24, 10 * edge / 24, 10 * edge / 24, 1,
                               5 * edge / 24, true);
      static constexpr int8_t rays[][4] = {{12, 0, 12, 4}, {12, 20, 12, 24}, {0, 12, 4, 12}, {20, 12, 24, 12},
                                           {3, 3, 6, 6},   {18, 18, 21, 21}, {3, 21, 6, 18}, {18, 6, 21, 3}};
      for (const auto& ray : rays) stroke(ray[0], ray[1], ray[2], ray[3]);
    } else if (widgets->page().widgets[index].kind == WidgetKind::When) {
      renderer.drawRoundedRect(left + 2, top + 2, edge - 4, edge - 4, 1, (edge - 4) / 2, true);
      stroke(12, 6, 12, 12);
      stroke(12, 12, 16, 15);
    } else if (widgets->page().widgets[index].kind == WidgetKind::Goal) {
      renderer.drawRoundedRect(left + 2, top + 2, edge - 4, edge - 4, 1, (edge - 4) / 2, true);
      renderer.drawRoundedRect(left + 6, top + 6, edge - 12, edge - 12, 1, (edge - 12) / 2, true);
      stroke(12, 12, 22, 2);
    } else if (widgets->page().widgets[index].kind == WidgetKind::Records) {
      stroke(7, 3, 17, 3);
      stroke(17, 3, 17, 10);
      stroke(17, 10, 12, 16);
      stroke(12, 16, 7, 10);
      stroke(7, 10, 7, 3);
      stroke(7, 5, 3, 5);
      stroke(3, 5, 3, 10);
      stroke(3, 10, 8, 13);
      stroke(17, 5, 21, 5);
      stroke(21, 5, 21, 10);
      stroke(21, 10, 16, 13);
      stroke(12, 16, 12, 21);
      stroke(7, 22, 17, 22);
    } else if (widgets->page().widgets[index].kind == WidgetKind::Pages) {
      stroke(6, 2, 20, 2);
      stroke(20, 2, 20, 22);
      stroke(20, 22, 4, 22);
      stroke(4, 22, 4, 5);
      stroke(6, 2, 6, 22);
      stroke(9, 6, 17, 6);
      stroke(9, 10, 17, 10);
      stroke(9, 14, 17, 14);
      stroke(9, 18, 17, 18);
    } else if ((widgets->page().widgets[index].kind == WidgetKind::Year ||
                widgets->page().widgets[index].kind == WidgetKind::Forecast)) {
      stroke(3, 5, 21, 5);
      stroke(21, 5, 21, 21);
      stroke(21, 21, 3, 21);
      stroke(3, 21, 3, 5);
      stroke(3, 10, 21, 10);
      stroke(7, 2, 7, 8);
      stroke(17, 2, 17, 8);
      stroke(7, 14, 10, 14);
      stroke(14, 14, 17, 14);
    } else if (widgets->page().widgets[index].kind == WidgetKind::Streak) {
      // Fixed samples of the approved flame outline; flash-resident, no asset allocation.
      static constexpr int8_t outline[][2] = {
          {13, 2},  {14, 6},  {13, 9},  {10, 11}, {8, 10}, {8, 8},   {9, 6},   {5, 10},  {3, 14}, {5, 18}, {9, 23},
          {14, 23}, {18, 19}, {21, 15}, {20, 11}, {17, 8}, {17, 11}, {16, 12}, {14, 13}, {15, 8}, {14, 4}, {13, 2}};
      for (unsigned i = 1; i < sizeof(outline) / sizeof(outline[0]); ++i)
        stroke(outline[i - 1][0], outline[i - 1][1], outline[i][0], outline[i][1]);
    } else {
      stroke(3, 21, 22, 21);
      stroke(6, 17, 6, 9);
      stroke(12, 17, 12, 3);
      stroke(18, 17, 18, 12);
    }
  }
  static void formatStatsCount(uint64_t value, char (&out)[32]) {
    char reversed[27];
    unsigned n = 0, digits = 0;
    do {
      if (digits && digits % 3 == 0) reversed[n++] = ',';
      reversed[n++] = char('0' + value % 10);
      value /= 10;
      ++digits;
    } while (value);
    for (unsigned i = 0; i < n; ++i) out[i] = reversed[n - i - 1];
    out[n] = 0;
  }
  void paintDailyStats(uint8_t index, const StatsCard& statsValue, int line, int scale) const {
    const auto r = tileRect(index);
    const bool todayTile = widgets->page().widgets[index].kind == WidgetKind::Today;
    widgets::StatsSummary positions;
    widgets::Today todayRenderer;
    widgets::Pages pagesRenderer;
    auto box = widgetBox(index);
    box.line = line;
    if (!(todayTile ? todayRenderer.summaryPositions(statsValue, box, positions)
                    : pagesRenderer.summaryPositions(statsValue, box, positions)))
      return;
    if (!todayTile) {
      const int unit = std::min(r.height, 108);
      const int half = (r.width - 30) / 2;
      const auto divider = widgets::Pages{}.divider(box);
      const int rightX = divider.x + 11, rightWidth = r.width - rightX - 10;
      char number[32], age[64];
      if (statsValue.value.known) {
        formatStatsCount(statsValue.value.value, number);
        paintStatText(UI_12_FONT_ID, r.x + 10, r.y + 31 * unit / 108, number, half, 288 * unit / 108, true);
      }
      if (statsValue.best.known) {
        formatStatsCount(statsValue.best.value, number);
        paintStatText(UI_12_FONT_ID, r.x + rightX, r.y + 31 * unit / 108, number, rightWidth, 288 * unit / 108, true);
      }
      renderer.drawLine(r.x + divider.x, r.y + divider.y, r.x + divider.x, r.y + divider.y + divider.height - 1);
      paintStatText(UI_10_FONT_ID, r.x + 10, r.y + 64 * unit / 108, tr(STR_HOME_STATS_TODAY_LABEL), half,
                    128 * unit / 108);
      paintStatText(UI_10_FONT_ID, r.x + rightX, r.y + 64 * unit / 108, tr(STR_HOME_STATS_SAVED_HISTORY), rightWidth,
                    128 * unit / 108);
      paintStatText(UI_10_FONT_ID, r.x + 10, r.y + 85 * unit / 108, tr(STR_HOME_STATS_PAGE_VISITS_READER), r.width - 20,
                    128 * unit / 108);
      if (statsValue.stale) {
        std::snprintf(age, sizeof(age), tr(STR_HOME_STATS_SAVED_AGE_FORMAT), (unsigned long long)statsValue.ageDays);
        paintStatsAge(index, 8 * unit / 108, age);
      }
      return;
    }
    char text[64], number[32];
    if (statsValue.value.known)
      formatStatsCount(statsValue.value.value, number);
    else
      std::snprintf(number, sizeof(number), "?");
    const int unit = std::min(r.height, 108), numberScale = 320 * unit / 108;
    const int metadataScale = scale * 5 / 7;
    const int numberWidth = std::min(
        r.width * 2 / 3, renderer.getTextWidth(UI_12_FONT_ID, number, EpdFontFamily::BOLD) * numberScale / 256);
    paintStatText(UI_12_FONT_ID, r.x + 10, r.y + positions.numberY, number, r.width * 2 / 3, numberScale);
    paintStatText(BOOKSYNC_VALUE_FONT_ID, r.x + 16 + numberWidth, r.y + positions.numberY + 17 * unit / 108,
                  todayTile ? tr(STR_HOME_STATS_MIN) : tr(STR_HOME_STATS_TODAY_LABEL), r.width - numberWidth - 26,
                  256 * unit / 108);
    if (todayTile) {
      paintStatText(UI_10_FONT_ID, r.x + 10, r.y + positions.captionY,
                    statsValue.source == StatsCardSource::Account ? tr(STR_HOME_STATS_ACCOUNT_TIME)
                                                                  : tr(STR_HOME_STATS_ON_READER),
                    r.width - 20, metadataScale);
      const bool native = statsValue.source != StatsCardSource::Account;
      const auto other = native ? statsValue.account : statsValue.reader;
      if (other.known)
        std::snprintf(text, sizeof(text),
                      native ? tr(STR_HOME_STATS_ACCOUNT_MINUTES_FORMAT) : tr(STR_HOME_STATS_READER_MINUTES_FORMAT),
                      (unsigned long long)other.value);
      else
        std::snprintf(text, sizeof(text), "%s",
                      native ? tr(STR_HOME_STATS_ACCOUNT_UNKNOWN) : tr(STR_HOME_STATS_READER_UNKNOWN));
      paintStatText(UI_10_FONT_ID, r.x + 10, r.y + positions.sourceY, text, r.width - 20, metadataScale);
    } else {
      if (statsValue.best.known)
        formatStatsCount(statsValue.best.value, number);
      else
        std::snprintf(number, sizeof(number), "?");
      const int historyScale = (statsValue.stale ? 160 : 224) * unit / 108;
      const int historyWidth =
          std::min(r.width / 2, renderer.getTextWidth(UI_10_FONT_ID, number) * historyScale / 256 + 4);
      paintStatText(UI_10_FONT_ID, r.x + 10, r.y + positions.captionY, number, r.width / 2, historyScale);
      paintStatText(UI_10_FONT_ID, r.x + 14 + historyWidth,
                    r.y + positions.captionY + (statsValue.stale ? 0 : 4 * unit / 108),
                    tr(STR_HOME_STATS_SAVED_HISTORY), r.width - historyWidth - 24, metadataScale);
      paintStatText(UI_10_FONT_ID, r.x + 10, r.y + positions.sourceY, tr(STR_HOME_STATS_PAGE_VISITS_READER),
                    r.width - 20, metadataScale);
    }
    if (statsValue.stale) {
      std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_SAVED_AGE_FORMAT), (unsigned long long)statsValue.ageDays);
      paintStatsAge(index, positions.footerY, text);
    }
  }
  void paintHoursStats(uint8_t index, const StatsCard& card) const {
    const auto* hours = widgets->statsHours(index);
    if (!hours) return;
    const auto r = tileRect(index);
    const int unit = std::min(r.height, 108), datedCaptionCell = 160 * unit / 108;
    char text[64];
    if (hours->peakKnown)
      std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_HOUR_FORMAT), unsigned(hours->peakHour));
    else
      std::snprintf(text, sizeof(text), "?");
    paintStatText(UI_12_FONT_ID, r.x + 10, r.y + 28 * unit / 108, text, r.width / 2 - 16, 224 * unit / 108, true);
    std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_AFTER18_FORMAT), unsigned(hours->after18));
    const int shareFont = BookSyncPresentation::sansFace(9).id;
    const int shareScale = 256;  // Native 9px specimen caption.
    const int shareWidth = renderer.getTextWidth(shareFont, text) * shareScale / 256;
    paintStatText(shareFont, r.x + r.width - 10 - shareWidth, r.y + 44 * unit / 108, text, shareWidth + 2, shareScale);
    const auto baseline = widgets::When{}.baseline(widgetBox(index), card.stale);
    renderer.drawLine(r.x + baseline.x, r.y + baseline.y, r.x + baseline.x + baseline.width - 1, r.y + baseline.y);
    widgets::StatsMark mark;
    for (unsigned hour = 0; hour < 24; ++hour) {
      if (!widgets::When::hourColumn(card, *hours, widgetBox(index), hour, mark)) continue;
      const int x = r.x + mark.x, y = r.y + mark.y;
      if (!mark.known)
        renderer.drawRect(x, y - 3, mark.width, 4);
      else if (mark.active) {
        if (mark.latestDay)
          renderer.fillRect(x, y, mark.width, mark.height);
        else
          renderer.drawRect(x, y, mark.width, mark.height);
      } else
        renderer.drawLine(x, y, x + mark.width, y);
      if (hour % 6 == 0) {
        std::snprintf(text, sizeof(text), "%02u", hour);
        paintStatText(BookSyncPresentation::sansFace(8).id, x, r.y + 93 * unit / 108, text, 24 * unit / 108, 256);
      }
    }
    if (card.stale) {
      std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_SAVED_AGE_FORMAT), (unsigned long long)card.ageDays);
      paintStatText(UI_10_FONT_ID, r.x + r.width / 2, r.y + 25 * unit / 108, text, r.width / 2 - 10, datedCaptionCell);
    }
  }
  void paintRecordsStats(uint8_t index, const StatsCard& card) const {
    const auto* records = widgets->statsRecords(index);
    if (!records) return;
    const auto r = tileRect(index);
    const int unit = std::min(r.height, 108), datedCaptionCell = 128 * unit / 108;
    static constexpr StrId labels[] = {StrId::STR_HOME_STATS_RECORD_PAGES, StrId::STR_HOME_STATS_RECORD_SESSION,
                                       StrId::STR_HOME_STATS_RECORD_DAY, StrId::STR_HOME_STATS_RECORD_BOOKS,
                                       StrId::STR_HOME_STATS_RECORD_STREAK};
    widgets::StatsMark cell;
    for (unsigned column = 0; column < 5; ++column) {
      if (!widgets::Records::recordCell(card, widgetBox(index), column, cell)) continue;
      char number[32], text[48];
      const auto value = records->values[column];
      if (!value.known)
        std::snprintf(text, sizeof(text), "?");
      else if (column == 1)
        std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_SESSION_FORMAT), (unsigned long long)(value.value / 3600),
                      unsigned(value.value / 60 % 60));
      else if (column == 4)
        std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_STREAK_SHORT_FORMAT), (unsigned long long)value.value);
      else {
        formatStatsCount(value.value, number);
        std::snprintf(text, sizeof(text), "%s", number);
      }
      paintStatText(UI_12_FONT_ID, r.x + cell.x, r.y + cell.y, text, cell.width, 224 * unit / 108, true);
      paintStatText(
          UI_10_FONT_ID, r.x + cell.x, r.y + 64 * unit / 108,
          (column == 3 && value.known && value.value == 1 ? tr(STR_HOME_STATS_RECORD_BOOK) : I18N.get(labels[column])),
          cell.width, datedCaptionCell);
    }
    renderer.drawLine(r.x + 10, r.y + 85 * unit / 108, r.x + r.width - 10, r.y + 85 * unit / 108);
    paintStatText(UI_10_FONT_ID, r.x + 10, r.y + 90 * unit / 108,
                  card.accountLinked ? tr(STR_HOME_STATS_RECORD_SOURCES) : tr(STR_HOME_STATS_RECORD_NATIVE),
                  r.width - 20, 160 * unit / 108);
    if (card.stale) {
      char text[64];
      std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_SAVED_AGE_FORMAT), (unsigned long long)card.ageDays);
      paintStatText(UI_10_FONT_ID, r.x + r.width - 182, r.y + 8, text, 142, 160 * unit / 108);
    }
  }
  int paintStatsNumber(int pixels, int x, int y, const char* value, int width, int unit) const {
    // Map the specimen's 31px/700 value onto #130's existing 18px bold
    // body face. Measure that same face/scale before placing the unit.
    const int scale = (pixels * 256 + 9) / 18 * unit / 108;
    paintStatText(BOOKSYNC_BODY_FONT_ID, x, y, value, width, scale, true);
    return std::min(width, renderer.getTextWidth(BOOKSYNC_BODY_FONT_ID, value, EpdFontFamily::BOLD) * scale / 256);
  }
  void paintGoalStats(uint8_t index, const StatsCard& card) const {
    const auto* goal = widgets->statsGoal(index);
    if (!goal) return;
    const auto r = tileRect(index);
    const int unit = std::min(r.height, 108);
    char number[32], text[80];
    formatStatsCount(card.value.value, number);
    // Keep the specimen's two-digit value column despite face advance differences.
    const int width =
        std::max(38 * unit / 108, paintStatsNumber(31, r.x + 10, r.y + 29 * unit / 108, number, r.width * 2 / 3, unit));
    std::snprintf(
        text, sizeof(text),
        (card.best.value == 1 ? tr(STR_HOME_STATS_GOAL_TARGET_ONE_FORMAT) : tr(STR_HOME_STATS_GOAL_TARGET_FORMAT)),
        (unsigned long long)card.best.value);
    paintStatText(UI_10_FONT_ID, r.x + 16 + width, r.y + 41 * unit / 108, text, r.width - width - 26, 192 * unit / 108);
    widgets::StatsMark bar;
    if (widgets::Goal::progressBar(card, *goal, widgetBox(index), bar)) {
      renderer.drawRect(r.x + bar.x, r.y + bar.y, r.width - 20, bar.height);
      if (bar.width > 0) renderer.fillRect(r.x + bar.x, r.y + bar.y, bar.width, bar.height);
    }
    std::snprintf(text, sizeof(text),
                  goal->ahead ? tr(STR_HOME_STATS_GOAL_AHEAD_FORMAT) : tr(STR_HOME_STATS_GOAL_BEHIND_FORMAT),
                  unsigned(goal->year), unsigned(goal->paceTenths / 10), unsigned(goal->paceTenths % 10),
                  (unsigned long long)goal->difference);
    paintStatText(BOOKSYNC_CAPTION_FONT_ID, r.x + 10, r.y + 83 * unit / 108, text, r.width - 20, 224 * unit / 108);
    if (card.stale) {
      std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_SAVED_AGE_FORMAT), (unsigned long long)card.ageDays);
      paintStatsAge(index, 8 * unit / 108, text);
    }
  }
  void paintForecastStats(uint8_t index, const StatsCard& card) const {
    const auto* detail = widgets->statsForecast(index);
    if (!detail) return;
    const auto r = tileRect(index);
    widgets::StatsSummary positions;
    if (!widgets::Forecast::summaryPositions(card, widgetBox(index), positions)) return;
    const int unit = std::min(r.height, 108);
    char text[80];
    if (card.hours)
      std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_FORECAST_HOURS_FORMAT), (unsigned long long)card.hours);
    else
      std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_FORECAST_MINUTES_FORMAT), unsigned(card.minutes));
    // Keep the specimen's 44px value slot even when the retained numeral
    // face is narrower. Longer values still advance the unit normally.
    const int numberWidth =
        std::max(44 * unit / 108,
                 paintStatsNumber(31, r.x + 10, r.y + positions.numberY - 5 * unit / 108, text, r.width * 2 / 3, unit));
    paintStatText(BOOKSYNC_VALUE_FONT_ID, r.x + 16 + numberWidth, r.y + positions.numberY + 15 * unit / 108,
                  tr(STR_HOME_STATS_LEFT), r.width - numberWidth - 26, 256 * unit / 108);
    if (detail->dateKnown && detail->month >= 1 && detail->month <= 12 && detail->day >= 1 && detail->day <= 31) {
      static constexpr StrId weekdays[] = {StrId::STR_HOME_STATS_SUNDAY,   StrId::STR_HOME_STATS_MONDAY,
                                           StrId::STR_HOME_STATS_TUESDAY,  StrId::STR_HOME_STATS_WEDNESDAY,
                                           StrId::STR_HOME_STATS_THURSDAY, StrId::STR_HOME_STATS_FRIDAY,
                                           StrId::STR_HOME_STATS_SATURDAY};
      static constexpr StrId months[] = {
          StrId::STR_HOME_STATS_JAN, StrId::STR_HOME_STATS_FEB, StrId::STR_HOME_STATS_MAR, StrId::STR_HOME_STATS_APR,
          StrId::STR_HOME_STATS_MAY, StrId::STR_HOME_STATS_JUN, StrId::STR_HOME_STATS_JUL, StrId::STR_HOME_STATS_AUG,
          StrId::STR_HOME_STATS_SEP, StrId::STR_HOME_STATS_OCT, StrId::STR_HOME_STATS_NOV, StrId::STR_HOME_STATS_DEC};
      std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_FINISH_DATE_FORMAT), I18N.get(weekdays[detail->weekday % 7]),
                    unsigned(detail->day), I18N.get(months[detail->month - 1]));
    } else
      std::snprintf(text, sizeof(text), "%s", tr(STR_HOME_STATS_FINISH_UNKNOWN));
    paintStatText(UI_10_FONT_ID, r.x + 10, r.y + positions.captionY, text, r.width - 20, 160 * unit / 108);
    const char* book = detail->title[0] ? detail->title.data() : tr(STR_HOME_STATS_CURRENT_BOOK);
    const char* pace = tr(STR_HOME_STATS_MEASURED_PACE);
    auto advance = [&](const char* value) {
      int width = 0;
      const auto* cursor = reinterpret_cast<const unsigned char*>(value);
      while (*cursor) {
        int32_t glyph = 0;
        int top = 0;
        if (renderer.getCodepointMetrics(BOOKSYNC_CAPTION_FONT_ID, utf8NextCodepoint(&cursor), EpdFontFamily::REGULAR,
                                         glyph, top))
          width += (glyph * 224 / 256 + 8) / 16;
      }
      return width;
    };
    const auto attribution = widgets::Forecast{}.attributionCells(widgetBox(index), positions.sourceY, advance(book),
                                                                  advance(pace), advance(" "));
    paintStatText(BOOKSYNC_CAPTION_FONT_ID, r.x + attribution.title.x, r.y + attribution.title.y, book,
                  attribution.title.width, 224);
    paintStatText(BOOKSYNC_CAPTION_FONT_ID, r.x + attribution.pace.x, r.y + attribution.pace.y, pace,
                  attribution.pace.width, 224);
    if (card.stale) {
      std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_SAVED_AGE_FORMAT), (unsigned long long)card.ageDays);
      paintStatsAge(index, positions.footerY, text);
    }
  }
  void datedText(Rect rect, WidgetCell cell, const char* text, int font = SMALL_FONT_ID, int scale = 192,
                 bool bold = false) const {
    compactTextFace(font, scale, bold);
    auto& caption = datedCaption;
    const int written = std::snprintf(caption, sizeof(caption), "%s", text);
    size_t size = utf8SafeTruncateBuffer(caption, static_cast<int>(std::strlen(caption)));
    caption[size] = 0;
    const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const int logical = cell.width * 256 / scale;
    if (written >= static_cast<int>(sizeof(caption)) || renderer.getTextWidth(font, caption, style) > logical) {
      const int dots = renderer.getTextWidth(font, "...", style);
      while (size && (size + 3 >= sizeof(caption) || renderer.getTextWidth(font, caption, style) + dots > logical)) {
        do {
          --size;
        } while (size && (static_cast<unsigned char>(caption[size]) & 0xc0) == 0x80);
        caption[size] = 0;
      }
      if (dots <= logical) std::memcpy(caption + size, "...", 4);
    }
    text = caption;
    const auto fitted = widgets::fitTextLine(renderer, font, text, style, scale, cell.height);
    scale = fitted.scale;
    int x = rect.x + cell.x;
    const int right = x + cell.width;
    const int baseline = rect.y + cell.y + fitted.baseline;
    const auto* cursor = reinterpret_cast<const unsigned char*>(text);
    renderer.beginTextClip(x, rect.y + cell.y, cell.width, cell.height);
    while (*cursor) {
      const auto cp = utf8NextCodepoint(&cursor);
      int32_t advance = 0;
      int top = 0;
      if (!renderer.getCodepointMetrics(font, cp, style, advance, top)) continue;
      const int pixels = (advance * scale / 256 + 8) / 16;
      if (x + pixels > right) break;
      x += renderer.drawScaledCodepoint(font, cp, style, x, baseline, scale);
    }
    renderer.endTextClip();
  }
  void paintYearAgoWidget(uint8_t index, Rect rect, bool selected) const {
    if constexpr (!BOOKSYNC_WIDGET_YEAR_AGO) return;
    const auto* value = widgets->yearAgoCard(index);
    auto& d = datedDrawing;
    const bool fitted = value ? widgets::YearAgo::layoutDated(*value, widgetBox(index), d) : false;
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 1, 8, true);
    datedText(rect, {10, 6, rect.width - 42, 18}, tr(STR_HOME_YEAR_AGO), UI_10_FONT_ID, 192, true);
    paintWidgetIcon(icon_calendar_days_21, rect.x + rect.width - 31, rect.y + 6);
    if (!fitted) {
      datedText(rect, {10, 32, rect.width - 20, 40}, tr(STR_HOME_YEAR_AGO_SMALL), SMALL_FONT_ID, 224);
      return;
    }
    const auto state = value ? widgets::YearAgo::datedState(*value) : PersonalCardState::Unavailable;
    if (state != PersonalCardState::Ready) {
      const char* message = state == PersonalCardState::Empty         ? tr(STR_HOME_YEAR_AGO_EMPTY)
                            : state == PersonalCardState::NotSaved    ? tr(STR_HOME_NOT_SAVED)
                            : state == PersonalCardState::Off         ? stateText(WidgetState::Off)
                            : state == PersonalCardState::Unsupported ? stateText(WidgetState::Unsupported)
                            : state == PersonalCardState::Oversize    ? tr(STR_HOME_STATS_OVERSIZE)
                                                                      : tr(STR_HOME_YEAR_AGO_UNAVAILABLE);
      deviceMessage(rect, d.message, message);
      if (d.retryTarget.width) {
        renderer.drawRoundedRect(rect.x + d.retryTarget.x, rect.y + d.retryTarget.y, d.retryTarget.width,
                                 d.retryTarget.height, 1, 6, true);
        datedText(rect, widgetRetryLabel(d.retryTarget), tr(STR_RETRY), SMALL_FONT_ID, 192);
      }
      return;
    }
    datedText(rect, d.book, value->book.title.data(),
              BookSyncPresentation::widgetFont(BookSyncPresentation::Type::WidgetAction), 277, true);
    char caption[96];
    auto metric = [&](WidgetCell c, const char* number, const char* unit, int gap = 4) {
      int width = 0;
      const auto* cursor = reinterpret_cast<const unsigned char*>(number);
      while (*cursor) {
        const auto cp = utf8NextCodepoint(&cursor);
        int32_t advance = 0;
        int top = 0;
        if (renderer.getCodepointMetrics(UI_10_FONT_ID, cp, EpdFontFamily::BOLD, advance, top))
          width += (advance * 230 / 256 + 8) / 16;
      }
      datedText(rect, c, number, UI_10_FONT_ID, 230, true);
      if (unit[0])
        datedText(rect, {c.x + width + gap, c.y + 7, c.width - width - gap, 15}, unit, BOOKSYNC_CAPTION_FONT_ID, 213,
                  true);  // Inherits the specimen's10px/700 metric weight.
    };
    if (!value->secondsKnown)
      std::snprintf(caption, sizeof(caption), "%s", tr(STR_HOME_YEAR_AGO_UNKNOWN));
    else if (value->seconds && value->seconds < 60)
      std::snprintf(caption, sizeof(caption), "%s", tr(STR_HOME_YEAR_AGO_SUBMINUTE));
    else
      std::snprintf(caption, sizeof(caption), "%llu", static_cast<unsigned long long>(value->seconds / 60));
    metric(d.minutes, caption, tr(STR_HOME_YEAR_AGO_MIN));
    if (value->daysKnown)
      std::snprintf(caption, sizeof(caption), "%lu", static_cast<unsigned long>(value->days));
    else
      std::snprintf(caption, sizeof(caption), "%s", tr(STR_HOME_YEAR_AGO_UNKNOWN));
    metric(d.days, caption, tr(STR_HOME_YEAR_AGO_DAYS));
    const auto percentage = value ? widgets::YearAgo::historicalPercent(*value) : 255;
    if (percentage == 255)
      std::snprintf(caption, sizeof(caption), "%s", tr(STR_HOME_YEAR_AGO_UNKNOWN));
    else
      std::snprintf(caption, sizeof(caption), "%u", unsigned(percentage));
    metric(d.percent, caption, tr(STR_HOME_YEAR_AGO_PERCENT), 0);
    static constexpr StrId months[] = {
        StrId::STR_MONTH_JAN_SHORT, StrId::STR_MONTH_FEB_SHORT, StrId::STR_MONTH_MAR_SHORT, StrId::STR_MONTH_APR_SHORT,
        StrId::STR_MONTH_MAY_SHORT, StrId::STR_MONTH_JUN_SHORT, StrId::STR_MONTH_JUL_SHORT, StrId::STR_MONTH_AUG_SHORT,
        StrId::STR_MONTH_SEP_SHORT, StrId::STR_MONTH_OCT_SHORT, StrId::STR_MONTH_NOV_SHORT, StrId::STR_MONTH_DEC_SHORT};
    if (value->stopKnown)
      std::snprintf(
          caption, sizeof(caption),
          value->stopIsChapter ? tr(STR_HOME_YEAR_AGO_DATE_CHAPTER_FORMAT) : tr(STR_HOME_YEAR_AGO_DATE_STOP_FORMAT),
          unsigned(value->day), I18N.get(months[value->month - 1]), int(value->year),
          static_cast<unsigned long>(value->stop));
    else
      std::snprintf(caption, sizeof(caption), tr(STR_HOME_YEAR_AGO_DATE_FORMAT), unsigned(value->day),
                    I18N.get(months[value->month - 1]), int(value->year));
    datedText(rect, d.datedCaptionCell, caption, SMALL_FONT_ID, 160);
    if (value->status.stale) {
      if (value->status.ageKnown)
        std::snprintf(caption, sizeof(caption), tr(STR_HOME_YEAR_AGO_SAVED_DAYS_FORMAT),
                      static_cast<unsigned long>(value->status.ageDays));
      else
        std::snprintf(caption, sizeof(caption), "%s", tr(STR_HOME_YEAR_AGO_SAVED));
      paintMicroText(rect, d.stale, caption);
    }
  }
  void routeText(Rect rect, WidgetCell cell, const char* text, int scale = 224, bool bold = false,
                 int font = SMALL_FONT_ID) const {
    compactTextFace(font, scale, bold);
    if (!cell.width || !cell.height) return;
    const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    char caption[128];
    const int written = std::snprintf(caption, sizeof(caption), "%s", text);
    size_t bytes = static_cast<size_t>(utf8SafeTruncateBuffer(caption, static_cast<int>(std::strlen(caption))));
    caption[bytes] = 0;
    const auto fitted = widgets::fitTextLine(renderer, font, caption, style, scale, cell.height);
    scale = fitted.scale;
    const int width = cell.width * 256 / scale;
    if (written >= static_cast<int>(sizeof(caption)) || renderer.getTextWidth(font, caption, style) > width) {
      const int dots = renderer.getTextWidth(font, "...", style);
      while (bytes && (bytes + 3 >= sizeof(caption) || renderer.getTextWidth(font, caption, style) + dots > width)) {
        do {
          --bytes;
        } while (bytes && (static_cast<unsigned char>(caption[bytes]) & 0xc0) == 0x80);
        caption[bytes] = 0;
      }
      if (dots <= width) std::memcpy(caption + bytes, "...", 4);
    }
    renderer.beginTextClip(rect.x + cell.x, rect.y + cell.y, cell.width, cell.height);
    const auto* cursor = reinterpret_cast<const unsigned char*>(caption);
    int x = rect.x + cell.x;
    const int baseline = rect.y + cell.y + fitted.baseline;
    while (*cursor) x += renderer.drawScaledCodepoint(font, utf8NextCodepoint(&cursor), style, x, baseline, scale);
    renderer.endTextClip();
  }
  void routeCaption(Rect rect, WidgetCell cell, const char* text, bool bold = true) const {
    char caption[128];
    std::snprintf(caption, sizeof(caption), "%s", text);
    caption[utf8SafeTruncateBuffer(caption, static_cast<int>(std::strlen(caption)))] = 0;
    const int width = cell.width * 256 / 179;
    size_t split = 0, lastSpace = 0;
    while (caption[split]) {
      if (caption[split] == ' ') lastSpace = split;
      if ((static_cast<unsigned char>(caption[split + 1]) & 0xc0) == 0x80) {
        ++split;
        continue;
      }
      const char held = caption[split + 1];
      caption[split + 1] = 0;
      const bool fits =
          renderer.getTextWidth(UI_10_FONT_ID, caption, bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR) <= width;
      caption[split + 1] = held;
      if (!fits) break;
      ++split;
    }
    if (!caption[split]) {
      routeText(rect, cell, caption, 179, bold, UI_10_FONT_ID);
      return;
    }
    if (lastSpace)
      split = lastSpace;
    else
      split = static_cast<size_t>(utf8SafeTruncateBuffer(caption, static_cast<int>(split)));
    if (!split) {
      routeText(rect, cell, caption, 179, bold, UI_10_FONT_ID);
      return;
    }
    const bool space = caption[split] == ' ';
    const char held = caption[split];
    caption[split] = 0;
    routeText(rect, {cell.x, cell.y, cell.width, 16}, caption, 179, bold, UI_10_FONT_ID);
    caption[split] = held;
    routeText(rect, {cell.x, cell.y + 17, cell.width, 17}, caption + split + (space ? 1 : 0), 179, bold, UI_10_FONT_ID);
  }
  bool routeRetryVisible(uint8_t index) const {
    if constexpr (!BOOKSYNC_WIDGET_NEXT_STOP) return true;
    if (widgets->page().widgets[index].kind != WidgetKind::NextStop) return true;
    return widgets::NextStop::routeBoxFits(widgetBox(index)) ? true : false;
  }
  void paintRouteWidget(uint8_t index) const {
    if constexpr (!BOOKSYNC_WIDGET_NEXT_STOP) return;
    const auto rect = tileRect(index);
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 1, 9, true);
    const auto* routeValue = widgets->nextStopCard(index);
    auto& drawing = routeDrawing;
    const bool fitted = routeValue ? widgets::NextStop::layoutNextStop(*routeValue, widgetBox(index), drawing) : false;
    routeText(rect, {10, 6, rect.width - 42, 18}, tr(STR_HOME_NEXT_STOP), 192, true, UI_10_FONT_ID);
    const int iconX = rect.x + rect.width - 25, iconY = rect.y + 5;
    renderer.drawLine(iconX, iconY, iconX, iconY + 19);
    for (int y : {1, 10, 19}) renderer.drawLine(iconX, iconY + y, iconX + 15, iconY + y);
    renderer.drawLine(iconX + 12, iconY + 7, iconX + 15, iconY + 10);
    renderer.drawLine(iconX + 12, iconY + 13, iconX + 15, iconY + 10);
    if (!fitted) {
      routeText(rect, {10, 32, rect.width - 20, 20}, tr(STR_HOME_ROUTE_SMALL));
      return;
    }
    const auto state = routeValue ? widgets::NextStop::routeState(*routeValue) : RouteCardState::NotSaved;
    if (state != RouteCardState::Ready) {
      const char* message = state == RouteCardState::Empty         ? tr(STR_HOME_ROUTE_EMPTY)
                            : state == RouteCardState::NotSaved    ? tr(STR_HOME_NOT_SAVED)
                            : state == RouteCardState::Off         ? stateText(WidgetState::Off)
                            : state == RouteCardState::Unsupported ? stateText(WidgetState::Unsupported)
                            : state == RouteCardState::Oversize    ? tr(STR_HOME_STATS_OVERSIZE)
                                                                   : tr(STR_HOME_ROUTE_UNAVAILABLE);
      routeCaption(rect, drawing.message, message, false);
      if (drawing.retryTarget.width) {
        renderer.drawRoundedRect(rect.x + drawing.retryTarget.x, rect.y + drawing.retryTarget.y,
                                 drawing.retryTarget.width, drawing.retryTarget.height, 1, 6, true);
        routeText(rect, widgetRetryLabel(drawing.retryTarget), tr(STR_RETRY));
      }
      return;
    }
    char caption[128];
    routeText(rect, drawing.currentHeading, tr(STR_HOME_ROUTE_CURRENT), 144);
    if (routeValue->nextKnown) {
      std::snprintf(caption, sizeof(caption), tr(STR_HOME_ROUTE_NEXT_FORMAT),
                    static_cast<unsigned long>((routeValue->nextSeconds + 59) / 60));
      routeText(rect, drawing.nextHeading, caption, 144);
    } else
      routeText(rect, drawing.nextHeading, tr(STR_HOME_ROUTE_NEXT_UNKNOWN), 144);
    std::snprintf(caption, sizeof(caption), tr(STR_HOME_ROUTE_END_FORMAT), unsigned(routeValue->remaining));
    routeText(rect, drawing.endHeading, caption, 144);
    std::snprintf(caption, sizeof(caption), tr(STR_HOME_ROUTE_CHAPTER_FORMAT), unsigned(routeValue->chapter),
                  routeValue->current.data());
    routeCaption(rect, drawing.current, caption);
    if (routeValue->remaining)
      std::snprintf(caption, sizeof(caption), tr(STR_HOME_ROUTE_CHAPTER_FORMAT), unsigned(routeValue->chapter + 1),
                    routeValue->next.data());
    else
      std::snprintf(caption, sizeof(caption), "%s", tr(STR_HOME_ROUTE_END_BOOK));
    routeCaption(rect, drawing.next, caption);
    if (routeValue->endKnown) {
      const uint32_t minutes = (routeValue->endSeconds + 59) / 60;
      if (!minutes || minutes < 60)
        std::snprintf(caption, sizeof(caption), tr(STR_HOME_ROUTE_ABOUT_MINUTES_FORMAT),
                      static_cast<unsigned long>(minutes));
      else if (!(minutes % 60))
        std::snprintf(caption, sizeof(caption), tr(STR_HOME_ROUTE_ABOUT_HOURS_FORMAT),
                      static_cast<unsigned long>(minutes / 60));
      else
        std::snprintf(caption, sizeof(caption), tr(STR_HOME_ROUTE_ABOUT_FORMAT),
                      static_cast<unsigned long>(minutes / 60), static_cast<unsigned long>(minutes % 60));
      routeText(rect, drawing.endCaption, caption, 179, true, UI_10_FONT_ID);
    } else
      routeText(rect, drawing.endCaption, tr(STR_HOME_ROUTE_PACE_UNKNOWN), 179, true, UI_10_FONT_ID);
    for (int x : {drawing.firstArrowX, drawing.secondArrowX}) {
      renderer.drawLine(rect.x + x, rect.y + 56, rect.x + x + 5, rect.y + 61);
      renderer.drawLine(rect.x + x + 5, rect.y + 61, rect.x + x, rect.y + 66);
    }
    if (routeValue->stale) {
      if (routeValue->ageKnown) {
        std::snprintf(caption, sizeof(caption), tr(STR_HOME_ROUTE_SAVED_FORMAT),
                      static_cast<unsigned long>(routeValue->ageDays));
        paintMicroText(rect, drawing.stale, caption);
      } else
        paintMicroText(rect, drawing.stale, tr(STR_HOME_ROUTE_SAVED));
    }
  }
  void paintStatsWidget(uint8_t index) const {
    if constexpr (!BOOKSYNC_WIDGET_STATS) return;
    const auto r = tileRect(index);
    const auto kind = widgets->page().widgets[index].kind;
    const auto view = widgets->view(index);
    const auto* card = widgets->statsCard(index);
    const int font = UI_10_FONT_ID;
    constexpr int MainHeight = 108;
    const int unit = std::min(r.height, MainHeight);
    const int smallScale = 224 * unit / MainHeight;
    const int line = std::min(renderer.getLineHeight(font) * smallScale / 256, 18 * unit / MainHeight);
    renderer.drawRoundedRect(r.x, r.y, r.width, r.height, 1, 9, true);
    // Approved statistics cards are read-only. Only a Retry state has a card
    // action that needs a selection outline on button-driven devices.
    renderer.beginTextClip(r.x + 8, r.y + 4, r.width - 16, r.height - 8);
    const bool calendarAge =
        card && card->stale && r.height < 180 && (kind == WidgetKind::Year || kind == WidgetKind::Monthly);
    paintStatText(BOOKSYNC_LABEL_FONT_ID, r.x + 10, r.y + 5, widgetTitle(kind), r.width - (calendarAge ? 228 : 48), 256,
                  true);
    paintStatsHeaderIcon(index);
    if (view.viewState != WidgetState::Known || !card) {
      const char* message =
          view.viewState == WidgetState::Empty ? (kind == WidgetKind::Goal       ? tr(STR_HOME_STATS_GOAL_EMPTY)
                                                  : kind == WidgetKind::Forecast ? tr(STR_HOME_STATS_FINISHED)
                                                  : kind == WidgetKind::When     ? tr(STR_HOME_STATS_WHEN_EMPTY)
                                                  : kind == WidgetKind::Records  ? tr(STR_HOME_STATS_RECORDS_EMPTY)
                                                  : kind == WidgetKind::Today    ? tr(STR_HOME_STATS_TODAY_EMPTY)
                                                  : kind == WidgetKind::Pages    ? tr(STR_HOME_STATS_PAGES_EMPTY)
                                                  : kind == WidgetKind::Year     ? tr(STR_HOME_STATS_YEAR_EMPTY)
                                                  : kind == WidgetKind::Monthly  ? tr(STR_HOME_STATS_MONTHLY_EMPTY)
                                                  : kind == WidgetKind::Week     ? tr(STR_HOME_STATS_WEEK_EMPTY)
                                                                                 : tr(STR_HOME_STATS_STREAK_EMPTY))
          : view.viewState == WidgetState::Unsupported                           ? stateText(WidgetState::Unsupported)
          : view.viewState == WidgetState::Oversize                              ? tr(STR_HOME_STATS_OVERSIZE)
          : kind == WidgetKind::Today && view.viewState == WidgetState::NotSaved ? tr(STR_HOME_TODAY_NOT_SAVED)
          : kind == WidgetKind::Forecast && view.viewState == WidgetState::NotSaved
              ? tr(STR_HOME_STATS_FORECAST_MISSING)
              : stateText(view.viewState);
      if (kind == WidgetKind::Week && view.viewState == WidgetState::Unsupported)
        message = stateText(WidgetState::Unsupported);
      if (kind == WidgetKind::Week && view.viewState == WidgetState::Off) message = stateText(WidgetState::Off);
      // This painter already owns the card clip; use the same 12px state face
      // directly, without nesting a second text clip.
      deviceMessage(r, {10, 30, r.width - 20, 18}, message, true);
      if (card && card->stale && view.viewState == WidgetState::Empty) {
        char age[64];
        std::snprintf(age, sizeof(age), tr(STR_HOME_STATS_SAVED_AGE_FORMAT), (unsigned long long)card->ageDays);
        paintStatText(font, r.x + 10, r.y + r.height - line - 5, age, r.width - 20, smallScale);
      }
      if (view.viewState == WidgetState::Oversize || view.viewState == WidgetState::Error)
        paintNativeLine(font, r.x + 10, r.y + r.height - line - 6, tr(STR_RETRY));
    } else if (kind == WidgetKind::Goal) {
      paintGoalStats(index, *card);
    } else if (kind == WidgetKind::Forecast) {
      paintForecastStats(index, *card);
    } else if (kind == WidgetKind::When) {
      paintHoursStats(index, *card);
    } else if (kind == WidgetKind::Records) {
      paintRecordsStats(index, *card);
    } else if (kind == WidgetKind::Today || kind == WidgetKind::Pages) {
      paintDailyStats(index, *card, line, smallScale);
    } else if (kind == WidgetKind::Year || kind == WidgetKind::Monthly) {
      paintCalendarStats(index, *card, line);
    } else {
      char text[80]{};
      if (kind == WidgetKind::Week) {
        std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_TIME_FORMAT), (unsigned long long)card->hours,
                      (unsigned long long)card->minutes);
        paintStatText(BOOKSYNC_BODY_FONT_ID, r.x + 10, r.y + 28 * unit / MainHeight, text, r.width - 20, 256, true);
      } else {
        std::snprintf(text, sizeof(text), "%llu", (unsigned long long)card->value.value);
        const int numberY = (card->stale ? 24 : 28) * unit / MainHeight;
        const int numberWidth =
            std::max(19 * unit / 108, paintStatsNumber(31, r.x + 10, r.y + numberY, text, r.width * 2 / 3, unit));
        paintStatText(BOOKSYNC_VALUE_FONT_ID, r.x + 16 + numberWidth, r.y + numberY + 17 * unit / MainHeight,
                      card->value.value == 1 ? tr(STR_STATS_DAY) : tr(STR_STATS_DAYS), r.width - numberWidth - 26,
                      256 * unit / MainHeight);
      }
      if (kind == WidgetKind::Streak) {
        if (card->best.known)
          std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_BEST_FORMAT), (unsigned long long)card->best.value);
        else
          std::snprintf(text, sizeof(text), "%s", tr(STR_HOME_STATS_BEST_UNKNOWN));
      } else if (card->stale)
        std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_SAVED_AGE_FORMAT), (unsigned long long)card->ageDays);
      else
        std::snprintf(text, sizeof(text), "%s",
                      card->complete ? tr(STR_HOME_STATS_KNOWN_TIME) : tr(STR_HOME_STATS_PARTIAL));
      if (kind == WidgetKind::Streak)
        paintStatText(font, r.x + 10, r.y + 89 * unit / MainHeight, text, r.width - 20, 160 * unit / MainHeight);
      else if (card->stale || !card->complete)
        // Saved/partial coverage fits beside the value, retaining the chart's
        // full bar geometry instead of shortening it to make another text row.
        paintStatText(font, r.x + r.width / 2, r.y + 35 * unit / MainHeight, text, r.width / 2 - 10,
                      128 * unit / MainHeight);
      if (kind == WidgetKind::Streak && card->stale) {
        std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_SAVED_AGE_FORMAT), (unsigned long long)card->ageDays);
        paintStatText(font, r.x + r.width / 2, r.y + 35 * unit / MainHeight, text, r.width / 2 - 10,
                      128 * unit / MainHeight);
      }
      auto& drawing = statsDrawing;
      widgets::Week weekRenderer;
      widgets::Streak streakRenderer;
      auto box = widgetBox(index);
      box.line = line;
      const bool drawn = kind == WidgetKind::Week ? weekRenderer.layoutStats(*card, box, drawing)
                                                  : streakRenderer.layoutStats(*card, box, drawing);
      if (drawn && kind == WidgetKind::Week) {
        // The approved chart has one continuous baseline across all seven
        // slots, including known-zero weekends and gaps between bars.
        const auto& first = drawing.marks.front();
        const auto& last = drawing.marks.back();
        const int baseline = r.y + last.y + last.height - 1;
        renderer.drawLine(r.x + first.x, baseline, r.x + last.x + last.width - 1, baseline);
        const char* labels[] = {tr(STR_HOME_STATS_SUN), tr(STR_HOME_STATS_MON), tr(STR_HOME_STATS_TUE),
                                tr(STR_HOME_STATS_WED), tr(STR_HOME_STATS_THU), tr(STR_HOME_STATS_FRI),
                                tr(STR_HOME_STATS_SAT)};
        for (unsigned day = 0; day < 7; ++day) {
          const auto* label = labels[(card->firstWeekday + day) % 7];
          const int labelFont = BookSyncPresentation::sansFace(8).id;
          const int scale = 256;
          const int width = renderer.getTextWidth(labelFont, label);
          paintStatText(labelFont, r.x + drawing.marks[day].x + (drawing.marks[day].width - width) / 2,
                        r.y + drawing.labelY, label, drawing.marks[day].width, scale);
        }
      }
      if (drawn)
        for (const auto& mark : drawing.marks) {
          const int x = r.x + mark.x, y = r.y + mark.y;
          if (mark.future) continue;
          if (drawing.dots) {
            if (mark.known && mark.active)
              renderer.fillRoundedRect(x, y, mark.width, mark.height, mark.width / 2, Black);
            else {
              renderer.drawRoundedRect(x, y, mark.width, mark.height, 1, mark.width / 2, true);
              if (!mark.known)
                paintStatText(BookSyncPresentation::sansFace(8).id, x + 2, y - 1, "?", mark.width - 2, 256);
            }
          } else if (!mark.known) {
            renderer.drawRect(x, y - 3, mark.width, 4);
            // Unknown evidence is not a saved zero day. Keep its question mark
            // above the baseline and its civil weekday label below it.
            paintStatText(BookSyncPresentation::sansFace(8).id, x + mark.width / 2 - 3, y - 12, "?", 8, 256);
          } else if (mark.active) {
            if (mark.latestDay)
              renderer.fillRect(x, y, mark.width, mark.height);
            else
              renderer.drawRect(x, y, mark.width, mark.height);
          } else
            renderer.drawLine(x, y, x + mark.width, y);
        }
    }
    renderer.endTextClip();
  }
  void batteryText(Rect rect, WidgetCell cell, const char* text, int scale = 224, bool bold = false,
                   int font = SMALL_FONT_ID) const {
    compactTextFace(font, scale, bold);
    if (!cell.width || !cell.height) return;
    const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    char caption[128];
    const int written = std::snprintf(caption, sizeof(caption), "%s", text);
    size_t bytes = static_cast<size_t>(utf8SafeTruncateBuffer(caption, static_cast<int>(std::strlen(caption))));
    caption[bytes] = 0;
    const auto fitted = widgets::fitTextLine(renderer, font, caption, style, scale, cell.height);
    scale = fitted.scale;
    const int width = cell.width * 256 / scale;
    if (written >= static_cast<int>(sizeof(caption)) || renderer.getTextWidth(font, caption, style) > width) {
      const int dots = renderer.getTextWidth(font, "...", style);
      while (bytes && (bytes + 3 >= sizeof(caption) || renderer.getTextWidth(font, caption, style) + dots > width)) {
        do {
          --bytes;
        } while (bytes && (static_cast<unsigned char>(caption[bytes]) & 0xc0) == 0x80);
        caption[bytes] = 0;
      }
      if (dots <= width) std::memcpy(caption + bytes, "...", 4);
    }
    renderer.beginTextClip(rect.x + cell.x, rect.y + cell.y, cell.width, cell.height);
    const auto* cursor = reinterpret_cast<const unsigned char*>(caption);
    int x = rect.x + cell.x;
    const int baseline = rect.y + cell.y + fitted.baseline;
    while (*cursor) x += renderer.drawScaledCodepoint(font, utf8NextCodepoint(&cursor), style, x, baseline, scale);
    renderer.endTextClip();
  }
  void batteryCaption(Rect rect, WidgetCell cell, const char* text, int scale = 224, bool bold = false,
                      int font = SMALL_FONT_ID) const {
    compactTextFace(font, scale, bold);
    char caption[128];
    std::snprintf(caption, sizeof(caption), "%s", text);
    caption[utf8SafeTruncateBuffer(caption, static_cast<int>(std::strlen(caption)))] = 0;
    const int width = cell.width * 256 / scale;
    size_t split = 0, lastSpace = 0;
    while (caption[split]) {
      if (caption[split] == ' ') lastSpace = split;
      if ((static_cast<unsigned char>(caption[split + 1]) & 0xc0) == 0x80) {
        ++split;
        continue;
      }
      const char held = caption[split + 1];
      caption[split + 1] = 0;
      const bool fits =
          renderer.getTextWidth(font, caption, bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR) <= width;
      caption[split + 1] = held;
      if (!fits) break;
      ++split;
    }
    if (!caption[split]) {
      batteryText(rect, cell, caption, scale, bold, font);
      return;
    }
    if (lastSpace)
      split = lastSpace;
    else
      split = static_cast<size_t>(utf8SafeTruncateBuffer(caption, static_cast<int>(split)));
    if (!split) {
      batteryText(rect, cell, caption, scale, bold, font);
      return;
    }
    const bool space = caption[split] == ' ';
    const char held = caption[split];
    caption[split] = 0;
    batteryText(rect, {cell.x, cell.y, cell.width, 16}, caption, scale, bold, font);
    caption[split] = held;
    batteryText(rect, {cell.x, cell.y + (scale <= 160 ? 11 : 17), cell.width, 17}, caption + split + (space ? 1 : 0),
                scale, bold, font);
  }
  bool batteryRetryVisible(uint8_t index) const {
    if constexpr (!BOOKSYNC_WIDGET_BATTERY) return true;
    if (widgets->page().widgets[index].kind != WidgetKind::Battery) return true;
    return widgets::Battery::batteryBoxFits(widgetBox(index)) ? true : false;
  }
  void paintBattery(uint8_t index) const {
    if constexpr (!BOOKSYNC_WIDGET_BATTERY) return;
    const auto r = tileRect(index);
    renderer.drawRoundedRect(r.x, r.y, r.width, r.height, 1, 9, true);
    const auto* batteryValue = widgets->batteryCard(index);
    if (!batteryValue) return;
    auto& drawing = batteryDrawing;
    if (!widgets::Battery::layoutBattery(*batteryValue, widgetBox(index), drawing)) return;
    batteryText(r, drawing.title, tr(STR_HOME_BATTERY), 192, true, UI_10_FONT_ID);
    paintWidgetIcon(icon_battery_outline_21, r.x + r.width - 31, r.y + 6);
    const auto state = batteryValue ? widgets::Battery::batteryCardState(*batteryValue) : StatsCardState::NotSaved;
    if (state != StatsCardState::Ready) {
      const char* message = state == StatsCardState::Empty         ? tr(STR_HOME_BATTERY_EMPTY)
                            : state == StatsCardState::NotSaved    ? tr(STR_HOME_NOT_SAVED)
                            : state == StatsCardState::Off         ? stateText(WidgetState::Off)
                            : state == StatsCardState::Unsupported ? stateText(WidgetState::Unsupported)
                                                                   : tr(STR_HOME_STATS_OVERSIZE);
      deviceMessage(r, drawing.message, message);
      if (drawing.retryTarget.width) {
        const auto cell = drawing.retryTarget;
        renderer.drawRoundedRect(r.x + cell.x, r.y + cell.y, cell.width, cell.height, 1, 9, true);
        batteryText(r, widgetRetryLabel(cell), tr(STR_RETRY), 192);
      }
      return;
    }
    const auto gauge = drawing.gauge;
    renderer.drawRect(r.x + gauge.x, r.y + gauge.y, gauge.width - 5, gauge.height, 2, true);
    renderer.fillRect(r.x + gauge.x + gauge.width - 3, r.y + gauge.y + 5, 3, 7);
    const int fill = (gauge.width - 11) * batteryValue->percentage / 100;
    if (fill) renderer.fillRect(r.x + gauge.x + 4, r.y + gauge.y + 4, fill, gauge.height - 8);
    auto& text = batteryTextBuffer;
    std::snprintf(text, sizeof(text), "%u", unsigned(batteryValue->percentage));
    batteryText(r, drawing.percentageCell, text, 331, true, UI_12_FONT_ID);
    const int numberWidth = renderer.getTextWidth(UI_12_FONT_ID, text, EpdFontFamily::BOLD) * 331 / 256;
    batteryText(r,
                {drawing.percentageCell.x + numberWidth + 2, drawing.percentageCell.y + 12,
                 drawing.percentageCell.width - numberWidth - 2, 22},
                "%", 288);
    if (batteryValue->charging)
      std::snprintf(text, sizeof(text), "%s", tr(STR_HOME_BATTERY_EXTERNAL));
    else if (!batteryValue->usualSeconds.known)
      std::snprintf(text, sizeof(text), "%s", tr(STR_HOME_BATTERY_NEEDS_DATA));
    else {
      const auto seconds = batteryValue->usualSeconds.value;
      if (seconds >= 86400)
        std::snprintf(text, sizeof(text), tr(STR_HOME_BATTERY_USUAL_DAYS_FORMAT),
                      static_cast<unsigned long>(seconds / 86400), static_cast<unsigned long>(seconds % 86400 / 3600));
      else if (seconds >= 3600)
        std::snprintf(text, sizeof(text), tr(STR_HOME_BATTERY_USUAL_HOURS_FORMAT),
                      static_cast<unsigned long>(seconds / 3600));
      else
        std::snprintf(text, sizeof(text), tr(STR_HOME_BATTERY_USUAL_MINUTES_FORMAT),
                      static_cast<unsigned long>(seconds / 60));
    }
    batteryCaption(r, drawing.estimate, text, 160);
    if (drawing.source.width)
      batteryText(r, drawing.source, batteryValue->usualSeconds.known ? tr(STR_HOME_BATTERY_MEASURED) : "", 160);
    if (drawing.expanded) {
      static constexpr StrId labels[] = {StrId::STR_HOME_BATTERY_READING, StrId::STR_HOME_BATTERY_STANDBY,
                                         StrId::STR_HOME_BATTERY_READING_RATE, StrId::STR_HOME_BATTERY_STANDBY_RATE,
                                         StrId::STR_HOME_BATTERY_WEEK_USED};
      const StatsMetric* values[] = {&batteryValue->readingRemaining, &batteryValue->standbyRemaining,
                                     &batteryValue->readingRate, &batteryValue->standbyRate, &batteryValue->weekUsed};
      const auto details = drawing.details;
      const int half = details.width / 2;
      for (unsigned row = 0; row < 5; ++row) {
        const int y = details.y + int(row) * 25;
        batteryText(r, {details.x, y, half, 20}, I18N.get(labels[row]), 192);
        const auto metric = *values[row];
        if (!metric.known)
          std::snprintf(text, sizeof(text), "%s", tr(STR_HOME_NOT_SAVED));
        else if (row < 2) {
          if (metric.value >= 86400)
            std::snprintf(text, sizeof(text), tr(STR_HOME_BATTERY_DURATION_DAYS_FORMAT),
                          static_cast<unsigned long>(metric.value / 86400));
          else if (metric.value >= 3600)
            std::snprintf(text, sizeof(text), tr(STR_HOME_BATTERY_DURATION_HOURS_FORMAT),
                          static_cast<unsigned long>(metric.value / 3600),
                          static_cast<unsigned long>(metric.value % 3600 / 60));
          else
            std::snprintf(text, sizeof(text), tr(STR_HOME_BATTERY_DURATION_MINUTES_FORMAT),
                          static_cast<unsigned long>(metric.value / 60));
        } else if (row < 4) {
          const auto tenths = (metric.value + 5) / 10;
          std::snprintf(text, sizeof(text), tr(STR_HOME_BATTERY_RATE_FORMAT), static_cast<unsigned long>(tenths / 10),
                        static_cast<unsigned long>(tenths % 10));
        } else
          std::snprintf(text, sizeof(text), tr(STR_HOME_BATTERY_USED_FORMAT),
                        static_cast<unsigned long>((metric.value + 50) / 100));
        const int valueWidth = renderer.getTextWidth(
            BookSyncPresentation::widgetFont(BookSyncPresentation::Type::WidgetLabel), text, EpdFontFamily::BOLD);
        batteryText(r, {r.width - 10 - valueWidth, y, valueWidth, 20}, text, 192, true);
      }
      if (batteryValue->lastChargeLocalKnown) {
        static constexpr StrId days[] = {StrId::STR_HOME_BATTERY_SUN, StrId::STR_HOME_BATTERY_MON,
                                         StrId::STR_HOME_BATTERY_TUE, StrId::STR_HOME_BATTERY_WED,
                                         StrId::STR_HOME_BATTERY_THU, StrId::STR_HOME_BATTERY_FRI,
                                         StrId::STR_HOME_BATTERY_SAT};
        std::snprintf(text, sizeof(text), tr(STR_HOME_BATTERY_CHARGE_TIME_FORMAT),
                      I18N.get(days[batteryValue->lastChargeWeekday]), unsigned(batteryValue->lastChargeHour),
                      unsigned(batteryValue->lastChargeMinute));
      } else
        std::snprintf(text, sizeof(text), "%s", tr(STR_HOME_NOT_SAVED));
      auto& caption = batteryCaptionBuffer;
      std::snprintf(caption, sizeof(caption), tr(STR_HOME_BATTERY_LAST_CHARGE_FORMAT), text);
      batteryText(r, drawing.lastCharge, caption, 160);
    }
    if (batteryValue->stale) {
      if (batteryValue->ageKnown)
        std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_SAVED_AGE_FORMAT),
                      static_cast<unsigned long long>(batteryValue->ageDays));
      else
        std::snprintf(text, sizeof(text), "%s", tr(STR_HOME_STATS_SAVED_HISTORY));
      paintMicroText(r, drawing.saved, text);
    }
  }
  void wordText(Rect rect, WidgetCell cell, const char* text, int scale = 224, bool bold = false,
                int font = SMALL_FONT_ID) const {
    compactTextFace(font, scale, bold);
    if (!cell.width || !cell.height) return;
    const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    char caption[128];
    const int written = std::snprintf(caption, sizeof(caption), "%s", text);
    size_t bytes = static_cast<size_t>(utf8SafeTruncateBuffer(caption, static_cast<int>(std::strlen(caption))));
    caption[bytes] = 0;
    const auto fitted = widgets::fitTextLine(renderer, font, caption, style, scale, cell.height);
    scale = fitted.scale;
    const int width = cell.width * 256 / scale;
    if (written >= static_cast<int>(sizeof(caption)) || renderer.getTextWidth(font, caption, style) > width) {
      const int dots = renderer.getTextWidth(font, "...", style);
      while (bytes && (bytes + 3 >= sizeof(caption) || renderer.getTextWidth(font, caption, style) + dots > width)) {
        do {
          --bytes;
        } while (bytes && (static_cast<unsigned char>(caption[bytes]) & 0xc0) == 0x80);
        caption[bytes] = 0;
      }
      if (dots <= width) std::memcpy(caption + bytes, "...", 4);
    }
    renderer.beginTextClip(rect.x + cell.x, rect.y + cell.y, cell.width, cell.height);
    const auto* cursor = reinterpret_cast<const unsigned char*>(caption);
    int x = rect.x + cell.x;
    const int baseline = rect.y + cell.y + fitted.baseline;
    while (*cursor) x += renderer.drawScaledCodepoint(font, utf8NextCodepoint(&cursor), style, x, baseline, scale);
    renderer.endTextClip();
  }
  void wordCaption(Rect rect, WidgetCell cell, const char* text, int scale = 224, bool bold = false,
                   int font = SMALL_FONT_ID) const {
    compactTextFace(font, scale, bold);
    char caption[128];
    std::snprintf(caption, sizeof(caption), "%s", text);
    caption[utf8SafeTruncateBuffer(caption, static_cast<int>(std::strlen(caption)))] = 0;
    const int width = cell.width * 256 / scale;
    size_t split = 0, lastSpace = 0;
    while (caption[split]) {
      if (caption[split] == ' ') lastSpace = split;
      if ((static_cast<unsigned char>(caption[split + 1]) & 0xc0) == 0x80) {
        ++split;
        continue;
      }
      const char held = caption[split + 1];
      caption[split + 1] = 0;
      const bool fits =
          renderer.getTextWidth(font, caption, bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR) <= width;
      caption[split + 1] = held;
      if (!fits) break;
      ++split;
    }
    if (!caption[split]) {
      wordText(rect, cell, caption, scale, bold, font);
      return;
    }
    if (lastSpace)
      split = lastSpace;
    else
      split = static_cast<size_t>(utf8SafeTruncateBuffer(caption, static_cast<int>(split)));
    if (!split) {
      wordText(rect, cell, caption, scale, bold, font);
      return;
    }
    const bool space = caption[split] == ' ';
    const char held = caption[split];
    caption[split] = 0;
    wordText(rect, {cell.x, cell.y, cell.width, 16}, caption, scale, bold, font);
    caption[split] = held;
    wordText(rect, {cell.x, cell.y + (scale <= 160 ? 11 : 17), cell.width, 17}, caption + split + (space ? 1 : 0),
             scale, bold, font);
  }
  bool wordRetryVisible(uint8_t index) const {
    if constexpr (!BOOKSYNC_WIDGET_WORD) return true;
    if (widgets->page().widgets[index].kind != WidgetKind::Word) return true;
    return widgets::Word::wordBoxFits(widgetBox(index)) ? true : false;
  }
  void paintWord(uint8_t index) const {
    if constexpr (!BOOKSYNC_WIDGET_WORD) return;
    const auto r = tileRect(index);
    renderer.drawRoundedRect(r.x, r.y, r.width, r.height, 1, 9, true);
    const auto* wordValue = widgets->wordCard(index);
    if (!wordValue) return;
    auto& drawing = wordDrawing;
    if (!widgets::Word::layoutWord(*wordValue, widgetBox(index), drawing)) return;
    wordText(r, drawing.title, tr(STR_HOME_WORD), 256, true,
             BookSyncPresentation::widgetFont(BookSyncPresentation::Type::WidgetLabel));
    const int iconX = r.x + r.width - 29, iconY = r.y + 5;
    auto iconStroke = [&](int ax, int ay, int bx, int by) {
      renderer.drawLine(iconX + ax * 21 / 24, iconY + ay * 21 / 24, iconX + bx * 21 / 24, iconY + by * 21 / 24);
    };
    renderer.drawRect(iconX + 3 * 21 / 24, iconY + 5 * 21 / 24, 18 * 21 / 24, 14 * 21 / 24);
    iconStroke(7, 16, 11, 7);
    iconStroke(11, 7, 15, 16);
    iconStroke(9, 13, 13, 13);
    iconStroke(17, 8, 17, 16);
    const auto state = wordValue ? widgets::Word::wordCardState(*wordValue) : StatsCardState::NotSaved;
    if (state == StatsCardState::Ready) {
      wordText(r, drawing.word, wordValue->word.data(), 256, false,
               BookSyncPresentation::widgetFont(BookSyncPresentation::Type::Serif));
#if BOOKSYNC_WIDGET_WORD
      if (wordValue->definition[0])
        wordText(r, drawing.definition, wordValue->definition.data(), 208, false, BOOKSYNC_CAPTION_FONT_ID);
      const char* origin = wordValue->origin[0] ? wordValue->origin.data() : tr(STR_HOME_WORD_SOURCE);
#else
      const char* origin = tr(STR_HOME_WORD_SOURCE);
#endif
      char attribution[160];
      std::snprintf(attribution, sizeof(attribution),
                    wordValue->canLookup ? tr(STR_HOME_WORD_ORIGIN_LOOKUP_FORMAT) : "%s", origin,
                    tr(STR_HOME_WORD_LOOKUP_LINK));
      wordText(r, drawing.source, attribution, 160);
      if (wordValue->stale) {
        char text[64];
        if (wordValue->ageKnown)
          std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_SAVED_AGE_FORMAT),
                        static_cast<unsigned long long>(wordValue->ageDays));
        else
          std::snprintf(text, sizeof(text), "%s", tr(STR_HOME_STATS_SAVED_HISTORY));
        paintMicroText(r, drawing.saved, text);
      }
    } else {
      const char* message = state == StatsCardState::Empty         ? tr(STR_HOME_WORD_EMPTY)
                            : state == StatsCardState::NotSaved    ? tr(STR_HOME_NOT_SAVED)
                            : state == StatsCardState::Off         ? stateText(WidgetState::Off)
                            : state == StatsCardState::Unsupported ? stateText(WidgetState::Unsupported)
                                                                   : tr(STR_HOME_STATS_OVERSIZE);
      deviceMessage(r, drawing.message, message);
      if (drawing.retryTarget.width) {
        const auto cell = drawing.retryTarget;
        renderer.drawRoundedRect(r.x + cell.x, r.y + cell.y, cell.width, cell.height, 1, 9, true);
        wordText(r, widgetRetryLabel(cell), tr(STR_RETRY), 192);
      }
    }
  }
  void buddyText(Rect rect, WidgetCell cell, const char* text, int scale = 224, bool bold = false,
                 int font = SMALL_FONT_ID) const {
    compactTextFace(font, scale, bold);
    if (!cell.width || !cell.height) return;
    const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    char caption[128];
    const int written = std::snprintf(caption, sizeof(caption), "%s", text);
    size_t bytes = static_cast<size_t>(utf8SafeTruncateBuffer(caption, static_cast<int>(std::strlen(caption))));
    caption[bytes] = 0;
    const auto fitted = widgets::fitTextLine(renderer, font, caption, style, scale, cell.height);
    scale = fitted.scale;
    const int width = cell.width * 256 / scale;
    if (written >= static_cast<int>(sizeof(caption)) || renderer.getTextWidth(font, caption, style) > width) {
      const int dots = renderer.getTextWidth(font, "...", style);
      while (bytes && (bytes + 3 >= sizeof(caption) || renderer.getTextWidth(font, caption, style) + dots > width)) {
        do {
          --bytes;
        } while (bytes && (static_cast<unsigned char>(caption[bytes]) & 0xc0) == 0x80);
        caption[bytes] = 0;
      }
      if (dots <= width) std::memcpy(caption + bytes, "...", 4);
    }
    renderer.beginTextClip(rect.x + cell.x, rect.y + cell.y, cell.width, cell.height);
    const auto* cursor = reinterpret_cast<const unsigned char*>(caption);
    int x = rect.x + cell.x;
    const int baseline = rect.y + cell.y + fitted.baseline;
    while (*cursor) x += renderer.drawScaledCodepoint(font, utf8NextCodepoint(&cursor), style, x, baseline, scale);
    renderer.endTextClip();
  }
  void buddyCaption(Rect rect, WidgetCell cell, const char* text, int scale = 224, bool bold = false,
                    int font = SMALL_FONT_ID) const {
    compactTextFace(font, scale, bold);
    char caption[128];
    std::snprintf(caption, sizeof(caption), "%s", text);
    caption[utf8SafeTruncateBuffer(caption, static_cast<int>(std::strlen(caption)))] = 0;
    const int width = cell.width * 256 / scale;
    size_t split = 0, lastSpace = 0;
    while (caption[split]) {
      if (caption[split] == ' ') lastSpace = split;
      if ((static_cast<unsigned char>(caption[split + 1]) & 0xc0) == 0x80) {
        ++split;
        continue;
      }
      const char held = caption[split + 1];
      caption[split + 1] = 0;
      const bool fits =
          renderer.getTextWidth(font, caption, bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR) <= width;
      caption[split + 1] = held;
      if (!fits) break;
      ++split;
    }
    if (!caption[split]) {
      buddyText(rect, cell, caption, scale, bold, font);
      return;
    }
    if (lastSpace)
      split = lastSpace;
    else
      split = static_cast<size_t>(utf8SafeTruncateBuffer(caption, static_cast<int>(split)));
    if (!split) {
      buddyText(rect, cell, caption, scale, bold, font);
      return;
    }
    const bool space = caption[split] == ' ';
    const char held = caption[split];
    caption[split] = 0;
    buddyText(rect, {cell.x, cell.y, cell.width, 16}, caption, scale, bold, font);
    caption[split] = held;
    buddyText(rect, {cell.x, cell.y + (scale <= 160 ? 11 : 17), cell.width, 17}, caption + split + (space ? 1 : 0),
              scale, bold, font);
  }
  bool buddyRetryVisible(uint8_t index) const {
    if constexpr (!BOOKSYNC_WIDGET_BUDDY) return true;
    if (widgets->page().widgets[index].kind != WidgetKind::Buddy) return true;
    return widgets::Buddy::buddyBoxFits(widgetBox(index)) ? true : false;
  }
  void buddyOwl(Rect r, WidgetCell owl) const {
    if (owl.width == 46 && owl.height == 46) {
      // SVG rasterization strokes perpendicular to the path. drawLine's
      // thickness offsets only y and leaves vertical sides one pixel wide.
      paintWidgetIcon(icon_buddy_owl_46, r.x + owl.x, r.y + owl.y);
      return;
    }
    const int stroke = 2;
    // The approved i-buddy path, sampled before integer device scaling.
    static constexpr int16_t outline[][2] = {
        {400, 700},   {300, 200},   {900, 500},   {1000, 444},  {1100, 411},  {1200, 400},  {1300, 411},
        {1400, 444},  {1500, 500},  {2100, 200},  {2000, 700},  {2040, 908},  {2061, 1100}, {2062, 1275},
        {2044, 1433}, {2007, 1575}, {1950, 1700}, {1874, 1808}, {1778, 1900}, {1662, 1975}, {1528, 2033},
        {1374, 2075}, {1200, 2100}, {1026, 2075}, {872, 2033},  {738, 1975},  {622, 1900},  {526, 1808},
        {450, 1700},  {393, 1575},  {356, 1433},  {338, 1275},  {339, 1100},  {360, 908},   {400, 700}};
    const int x = r.x + owl.x, y = r.y + owl.y;
    for (unsigned i = 1; i < sizeof(outline) / sizeof(outline[0]); ++i)
      renderer.drawLine(x + outline[i - 1][0] * owl.width / 2400, y + outline[i - 1][1] * owl.height / 2400,
                        x + outline[i][0] * owl.width / 2400, y + outline[i][1] * owl.height / 2400, stroke, true);
    renderer.drawLine(x + 6 * owl.width / 24, y + 10 * owl.height / 24, x + 9 * owl.width / 24,
                      y + 10 * owl.height / 24, stroke, true);
    renderer.drawLine(x + 15 * owl.width / 24, y + 10 * owl.height / 24, x + 18 * owl.width / 24,
                      y + 10 * owl.height / 24, stroke, true);
    renderer.drawLine(x + 10 * owl.width / 24, y + 14 * owl.height / 24, x + 12 * owl.width / 24,
                      y + 16 * owl.height / 24, stroke, true);
    renderer.drawLine(x + 12 * owl.width / 24, y + 16 * owl.height / 24, x + 14 * owl.width / 24,
                      y + 14 * owl.height / 24, stroke, true);
  }
  void paintBuddy(uint8_t index) const {
    if constexpr (!BOOKSYNC_WIDGET_BUDDY) return;
    const auto r = tileRect(index);
    renderer.drawRoundedRect(r.x, r.y, r.width, r.height, 1, 9, true);
    const auto* buddyValue = widgets->buddyCard(index);
    if (!buddyValue) return;
    auto& drawing = buddyDrawing;
    if (!widgets::Buddy::layoutBuddy(*buddyValue, widgetBox(index), drawing)) return;
    buddyText(r, drawing.title, tr(STR_HOME_BUDDY), 192, true, UI_10_FONT_ID);
    buddyOwl(r, {r.width - 31, 6, 21, 21});
    const auto state = buddyValue ? widgets::Buddy::buddyState(*buddyValue) : StatsCardState::Unavailable;
    if (state == StatsCardState::Ready) {
      buddyOwl(r, drawing.owl);
      buddyText(r, drawing.message, tr(STR_HOME_BUDDY_MESSAGE), 224, true, BOOKSYNC_LABEL_FONT_ID);
      char text[96];
      if (buddyValue->seconds < 60)
        std::snprintf(text, sizeof(text), "%s", tr(STR_HOME_BUDDY_SUBMINUTE));
      else
        std::snprintf(text, sizeof(text), tr(STR_HOME_BUDDY_MINUTES_FORMAT),
                      static_cast<unsigned long>(buddyValue->seconds / 60));
      paintMicroText(r, drawing.time, text);
      if (buddyValue->stale) {
        if (buddyValue->ageKnown)
          std::snprintf(text, sizeof(text), tr(STR_HOME_STATS_SAVED_AGE_FORMAT),
                        static_cast<unsigned long long>(buddyValue->ageDays));
        else
          std::snprintf(text, sizeof(text), "%s", tr(STR_HOME_STATS_SAVED_HISTORY));
        paintMicroText(r, drawing.stale, text);
      }
    } else {
      const char* message = state == StatsCardState::Empty         ? tr(STR_HOME_BUDDY_EMPTY)
                            : state == StatsCardState::Off         ? stateText(WidgetState::Off)
                            : state == StatsCardState::Unsupported ? stateText(WidgetState::Unsupported)
                            : state == StatsCardState::NotSaved    ? tr(STR_HOME_NOT_SAVED)
                                                                   : tr(STR_HOME_WIDGET_DATA_ERROR);
      deviceMessage(r, drawing.message, message);
      if (drawing.retryTarget.width) {
        const auto cell = drawing.retryTarget;
        renderer.drawRoundedRect(r.x + cell.x, r.y + cell.y, cell.width, cell.height, 1, 9, true);
        buddyText(r, widgetRetryLabel(cell), tr(STR_RETRY), 192);
      }
    }
  }
  void paintWidget(uint8_t index) const {
    paintWidgetBody(index);
    const auto r = tileRect(index);
    const auto& p = widgets->page().widgets[index];
    const auto style = widgetFocusStyle(p.kind, widgets->view(index).viewState, widgetBox(index), widgetSelected(index),
                                        widgets->page().preset != HomePreset::Custom);
    if (style.cell.width)
      renderer.drawRoundedRect(r.x + style.cell.x, r.y + style.cell.y, style.cell.width, style.cell.height, style.width,
                               style.radius, true);
  }
  void paintWidgetBody(uint8_t index) const {
    const auto r = tileRect(index);
    if (r.width < 24 || r.height < 24) return;
    const auto& p = widgets->page().widgets[index];
    if (p.kind == WidgetKind::Battery) {
      paintBattery(index);
      return;
    }
    if (p.kind == WidgetKind::YearAgo) {
      paintYearAgoWidget(index, r, focus == index && !mappedInput.hasTouch());
      return;
    }
    if (p.kind == WidgetKind::Word) {
      paintWord(index);
      return;
    }
    if (p.kind == WidgetKind::Buddy) {
      paintBuddy(index);
      return;
    }
    if (p.kind == WidgetKind::NextStop) {
      paintRouteWidget(index);
      return;
    }
    if (isStatsWidget(p.kind)) {
      paintStatsWidget(index);
      return;
    }
    const auto view = widgets->view(index);
    const bool textOnly = widgets->page().textOnly;
    const bool heroTile = p.kind == WidgetKind::Continue && !textOnly;
#if CROSSINK_APP_CAP_HOME_EDITOR
    const bool editing = editor.panel() != EditorAddRemove::Panel::Closed;
    const bool selected = editing ? (editor.panel() != EditorAddRemove::Panel::Selected && editor.focus() == index)
                                  : focus == index && !mappedInput.hasTouch();
#else
    const bool selected = focus == index && !mappedInput.hasTouch();
#endif
    if (p.kind == WidgetKind::Achievements) {
      paintAchievements(index, r, selected);
      return;
    }
    if (p.kind == WidgetKind::Dust) {
      paintDust(index, r, selected);
      return;
    }
    if (p.kind == WidgetKind::Highlight) {
      paintHighlightWidget(index, r, selected);
      return;
    }
    if (p.kind == WidgetKind::Sync) {
      paintSyncWidget(index, r, selected);
      return;
    }
    if (p.kind == WidgetKind::QuickControls) {
      paintControlsWidget(index, r, selected);
      return;
    }
    if (p.kind == WidgetKind::Light) {
      paintLightWidget(index, r, selected);
      return;
    }
    if (isTimeWidget(p.kind)) {
      paintTimeWidget(index, r, selected);
      return;
    }
#if CROSSINK_APP_CAP_HOME_EDITOR && !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
    if (!textOnly && (p.kind == WidgetKind::Library || p.kind == WidgetKind::Lists)) {
      if (p.kind == WidgetKind::Library)
        libraryRenderer.paint(continueDrawing, widgets->libraryValues(), widgetBox(index), selected ? focusRow : 255,
                              view.viewState);
      else
        listsRenderer.paint(continueDrawing, widgets->listsValues(index), widgetBox(index), selected ? focusRow : 255,
                            view.viewState);
      paintContinueCommands(r);
      return;
    }
    if (!textOnly && (p.kind == WidgetKind::Continue || p.kind == WidgetKind::Shelf || p.kind == WidgetKind::Discover ||
                      p.kind == WidgetKind::Recommended)) {
      continueDrawing.clear();
      if (p.kind == WidgetKind::Continue) {
        const BookSyncStyle::FocusOutline actionFocus{
            BookSyncStyle::focus(BookSyncStyle::FocusKind::WidgetAction, BookSyncStyle::widgetActionRadius)};
        continueRenderer.paint(continueDrawing, view, widgets->continueValues(), widgetBox(index), selected,
                               {BookSyncStyle::widgetActionRadius, BookSyncStyle::widgetActionBorder,
                                actionFocus.outset, actionFocus.width, actionFocus.radius});
      } else if (p.kind == WidgetKind::Discover)
        discoverRenderer.paint(continueDrawing, view, widgetBox(index), selected ? focusRow : 255);
      else if (p.kind == WidgetKind::Recommended)
        recommendedRenderer.paint(continueDrawing, view, widgetBox(index), selected);
      else
        shelfRenderer.paint(continueDrawing, view, p.source, p.style, widgetBox(index), selected ? focusRow : 255);
      paintContinueCommands(r);
      continuePainted = true;
      return;
    }
#endif
    const bool hero = heroTile && !selected;
    const int font = UI_10_FONT_ID;
    const int line = renderer.getLineHeight(font);
    if (hero)
      renderer.fillRect(r.x, r.y, r.width, r.height);
    else if (!textOnly)
      renderer.drawRoundedRect(r.x, r.y, r.width, r.height, 1, 12, true);
    else
      renderer.drawLine(r.x, r.y, r.x + r.width, r.y);
    auto boundedNativeText = [&](int face, int x, int y, const char* text, bool black = true,
                                 EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
      paintNativeLine(face, x, y, text, black, style);
    };
    renderer.beginTextClip(r.x + 10, r.y + 8, r.width - 20, r.height - 16);
    const char* title = p.kind == WidgetKind::Continue ? tr(STR_CONTINUE_READING)
                        : p.kind == WidgetKind::Shelf  ? shelfTitle(p.source)
                                                       : tr(STR_HOME_BROWSE);
    boundedNativeText(font, r.x + 12, r.y + 10, title, !hero, EpdFontFamily::BOLD);
    int y = r.y + line + 22;
    if (view.viewState != WidgetState::Known) {
      boundedNativeText(font, r.x + 12, y, stateText(view.viewState), !hero);
      if ((view.viewState == WidgetState::Error || view.viewState == WidgetState::Oversize) &&
          y + 2 * line < r.y + r.height)
        boundedNativeText(font, r.x + 12, y + line + 8, tr(STR_RETRY), !hero);
    } else if (p.kind == WidgetKind::Browse) {
      char text[80];
      std::snprintf(text, sizeof(text),
                    (view.total == 1 ? tr(STR_HOME_BOOK_COUNT_ONE_FORMAT) : tr(STR_HOME_BOOK_COUNT_FORMAT)),
                    static_cast<unsigned long>(view.total));
      boundedNativeText(font, r.x + 12, y, text);
      // Root links use named Library intents; their surfaces land in F36.
      y += line + 8;
      boundedNativeText(font, r.x + 12, y, tr(STR_HOME_ON_DEVICE));
    } else if (p.kind == WidgetKind::Shelf) {
      WidgetCell cell;
      for (uint8_t row = 0; row < view.count && widgets->widgetCell(index, widgetBox(index), row, cell); ++row) {
        const int x = r.x + cell.x;
        const int cellY = r.y + cell.y;
        if (selected && focusRow == row) renderer.drawRect(x - 3, cellY - 3, cell.width + 6, cell.height + 6, 2, true);
        const auto& book = view.rows[row];
        if (cell.cover) {
          const int coverHeight = cell.height - line - 6;
          const int coverWidth = coverHeight * 2 / 3;
          renderer.drawRect(x, cellY, coverWidth < cell.width ? coverWidth : cell.width, coverHeight);
          char initial[2] = {book.title[0] >= 32 && book.title[0] < 127 ? book.title[0] : '?', 0};
          boundedNativeText(BITTER_12_FONT_ID, x + 8, cellY + 8, initial);
          paintFittedText(font, x, cellY + coverHeight + 6, book.title.data(), cell.width - 8);
        } else {
          int titleWidth = cell.width;
          if (cell.progress) {
            char text[48];
            std::snprintf(text, sizeof(text), tr(STR_HOME_PROGRESS_FORMAT), static_cast<unsigned long>(book.page),
                          static_cast<unsigned long>(book.pages));
            if (textOnly) {
              const int width = renderer.getTextWidth(font, text);
              titleWidth -= width + 12;
              boundedNativeText(font, x + cell.width - width, cellY, text);
            } else
              boundedNativeText(font, x, cellY + line + 12, text);
          }
          paintFittedText(font, x, cellY, book.title.data(), titleWidth);
        }
      }
    } else {
      const int coverWidth = heroTile && r.height >= 140 ? 66 : 0;
      const int textX = r.x + 12 + (coverWidth ? coverWidth + 16 : 0);
      if (coverWidth) {
        // No saved bitmap is required: the approved typographic cover placeholder
        // is drawn from immutable title bytes, never acquired during paint.
        renderer.drawRect(r.x + 12, y, coverWidth, r.height - (y - r.y) - 18, 2, !hero);
        char initial[2] = {view.rows[0].title[0] ? view.rows[0].title[0] : '?', 0};
        boundedNativeText(BITTER_16_FONT_ID, r.x + 30, y + 18, initial, !hero);
      }
      for (uint8_t row = 0; row < view.count && y + line < r.y + r.height - 8; ++row) {
        const auto& book = view.rows[row];
        boundedNativeText(heroTile ? BITTER_14_FONT_ID : font, textX, y,
                          book.title[0] ? book.title.data() : tr(STR_CONTINUE_READING), !hero);
        y += line + 12;
        if ((book.progressKnown || (book.readingKnown && book.pages)) && y + line < r.y + r.height - 8) {
          char text[48];
          if (book.progressKnown)
            std::snprintf(text, sizeof(text), tr(STR_HOME_PERCENT_FORMAT),
                          static_cast<unsigned long>(
                              (book.progressKnown ? book.progressPercent
                                                  : uint8_t(uint64_t(book.page < book.pages ? book.page : book.pages) *
                                                            100 / (book.pages ? book.pages : 1)))));
          else
            std::snprintf(text, sizeof(text), tr(STR_HOME_PROGRESS_FORMAT), static_cast<unsigned long>(book.page),
                          static_cast<unsigned long>(book.pages));
          boundedNativeText(font, textX, y, text, !hero);
          y += line + 8;
        }
      }
      if (heroTile && r.height > 100)
        boundedNativeText(font, textX, r.y + r.height - line - 14, tr(STR_OPEN), !hero, EpdFontFamily::BOLD);
    }
    renderer.endTextClip();
  }
  // Bounded UTF-8 wrapping shared by the static notice and text editor.
  int paragraph(const char* text, int x, int y, int width, int maxLines, bool bold = false,
                int font = UI_10_FONT_ID) const {
    char line[128]{};
    unsigned offset = 0;
    const int height = renderer.getLineHeight(font);
    for (int row = 0; row < maxLines && text[offset]; ++row) {
      unsigned n = 0, word = 0;
      while (text[offset + n] && n + 1 < sizeof(line)) {
        line[n] = text[offset + n];
        line[++n] = 0;
        if (line[n - 1] == ' ') word = n;
        if ((static_cast<unsigned char>(text[offset + n]) & 0xc0) == 0x80) continue;
        if (renderer.getTextWidth(font, line) > width) {
          if (word)
            n = word;
          else
            do {
              --n;
            } while (n && (static_cast<unsigned char>(line[n]) & 0xc0) == 0x80);
          break;
        }
      }
      if (!n) break;
      line[n] = 0;
      paintNativeLine(font, x, y, line, true, bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
      y += height;
      offset += n;
      while (text[offset] == ' ') ++offset;
    }
    return y;
  }
  BookSyncPresentation::Frame noticeFrame() const {
    return BookSyncPresentation::screenFrame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3());
  }
  int noticeContent(bool paint) const {
    namespace kit = BookSyncPresentation;
    const auto f = noticeFrame();
    const auto c = f.content();
    int y = c.y + f.unit(12);
    auto flow = [&](const char* label, kit::Type type) {
      const int height = kit::paragraphHeight(renderer, f, c.width, label, type);
      if (paint) kit::paragraph(renderer, f, Rect{c.x, y, c.width, height}, label, type);
      y += height;
    };
    flow(tr(STR_UPGRADE_TITLE), kit::Type::Title);
    y += f.unit(16);
    flow(tr(STR_UPGRADE_CARRIED), kit::Type::Section);
    flow(tr(STR_UPGRADE_RETAINED), kit::Type::Body);
    y += f.unit(22);
    flow(tr(STR_UPGRADE_FRESH), kit::Type::Section);
    flow(tr(STR_UPGRADE_DEFAULTS), kit::Type::Body);
    y += f.unit(22);
    flow(tr(STR_UPGRADE_RESTORE), kit::Type::Section);
    char text[192]{};
    std::snprintf(text, sizeof(text), tr(STR_UPGRADE_RESTORE_FORMAT), notice.serviceName());
    flow(text, kit::Type::Body);
    return y + f.unit(22);
  }
  Rect noticeAction(uint8_t row) const { return noticeFrame().actions(noticeContent(false), 2).buttons[row]; }
  void paintNotice() const {
    namespace kit = BookSyncPresentation;
    const auto f = noticeFrame();
    kit::header(renderer, f, tr(STR_UPGRADE_FROM));
    const int y = noticeContent(true);
#ifdef SIMULATOR
    noticeTargets[0] = f.actions(y, 2).buttons[0];
    noticeTargets[1] = f.actions(y, 2).buttons[1];
    noticeTargets[2] = f.back();
#endif
    char text[192]{};
    std::snprintf(text, sizeof(text), tr(STR_UPGRADE_SYNC_FORMAT), notice.serviceName());
    const char* labels[] = {text, tr(STR_LATER)};
    kit::drawActions(renderer, f, f.actions(y, 2), labels, 0, notice.focus());
    kit::footer(renderer, f, tr(STR_UPGRADE_TITLE));
  }
  bool noticeInput() {
    if (!notice.visible()) return false;
    int x = 0, y = 0;
    if (mappedInput.wasReleased(MappedInputManager::Button::Back))
      notice.back();
    else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm))
      notice.choose(notice.focus());
    else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down)))
      notice.stepNotice(1);
    else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up)))
      notice.stepNotice(-1);
    else if (mappedInput.wasScreenTapped(x, y)) {
      for (uint8_t i = 0; i < 2; ++i) {
        const auto r = noticeAction(i);
        if (x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height) notice.choose(i);
      }
      const auto back = noticeFrame().back();
      if (x >= back.x && x < back.x + back.width && y >= back.y && y < back.y + back.height) notice.back();
    } else
      return true;
    requestUpdate();
    return true;
  }
#if CROSSINK_APP_CAP_HOME_EDITOR
  // F35a's approved 356x517 specimen is a design coordinate system,
  // scaled to the runtime bezel-safe viewport rather than a fixed device size.
  int textEditorUnit(int value) const {
    const auto area = UITheme::getInstance().getScreenSafeArea(renderer, false, false);
    return std::min(value * area.width / 356, value * area.height / 517);
  }
  Rect textEditorRow(uint8_t row) const {
    if (textEditorLayout()) {
      using Panel = EditorAddRemove::Panel;
      const auto area = UITheme::getInstance().getScreenSafeArea(renderer, false, false);
      const auto panel = editor.panel();
      const int top =
          area.y + textEditorUnit(panel == Panel::Select || panel == Panel::Add                                  ? 88
                                  : panel == Panel::Error && editor.editorFailure() == LayoutEditStatus::NoSpace ? 178
                                                                                                                 : 205);
      const int height = textEditorUnit(54);
      const int capacity = std::max(1, (area.y + area.height - textEditorUnit(86) - top) / height);
      const int first = editor.focus() >= capacity ? editor.focus() - capacity + 1 : 0;
      return Rect{area.x + textEditorUnit(23), top + (int(row) - first) * height, area.width - textEditorUnit(46),
                  height};
    }
    const auto safe = homeSafeArea();
    const auto header = homeHeader(safe);
    const int line = renderer.getLineHeight(UI_10_FONT_ID);
    const int top = header.y + header.height +
                    ((editor.panel() == EditorAddRemove::Panel::Select || editor.panel() == EditorAddRemove::Panel::Add)
                         ? 12
                         : 6 * line);
    const int height = line + 30;
    const int capacity = std::max(1, (safe.y + safe.height - 48 - top) / height);
    const int first = editor.focus() >= capacity ? editor.focus() - capacity + 1 : 0;
    return Rect{safe.x + 24, top + (row - first) * height, safe.width - 48, height};
  }
  const char* textEditorTitle(char (&caption)[96]) const {
    using Panel = EditorAddRemove::Panel;
    const auto panel = editor.panel();
    if (panel == Panel::Selected || panel == Panel::Options) {
      std::snprintf(caption, sizeof(caption), tr(STR_HOME_REMOVE_CONFIRM_FORMAT),
                    widgetTitle(widgets->page().widgets[editor.selected()].kind));
      caption[utf8SafeTruncateBuffer(caption, std::strlen(caption))] = 0;
      return caption;
    }
    if (panel == Panel::Add) return tr(STR_HOME_ADD_WIDGET);
    if (panel == Panel::Reset) return tr(STR_HOME_RESET_TITLE);
    if (panel == Panel::Error)
      return editor.editorFailure() == LayoutEditStatus::NoSpace ? tr(STR_HOME_ADD_FAILED)
                                                                 : tr(STR_HOME_LAYOUT_NOT_SAVED);
    if (panel == Panel::Waiting) return tr(STR_HOME_EDIT_SAVING);
    return tr(STR_HOME_WIDGETS);
  }
  void paintTextEditor() const {
    using Panel = EditorAddRemove::Panel;
    const auto panel = editor.panel();
    const auto safe = homeSafeArea();
    const auto header = homeHeader(safe);
    const char* body = panel == Panel::Selected || panel == Panel::Options ? tr(STR_HOME_REMOVE_EXPLAIN)
                       : panel == Panel::Reset                             ? tr(STR_HOME_RESET_EXPLAIN)
                       : panel == Panel::Error
                           ? (editor.editorFailure() == LayoutEditStatus::NoSpace ? tr(STR_HOME_NO_SPACE_EXPLAIN)
                              : editor.editorFailure() == LayoutEditStatus::Stale ? tr(STR_HOME_EDIT_STALE)
                                                                                  : tr(STR_HOME_NOT_SAVED_EXPLAIN))
                           : nullptr;
    if (textEditorLayout()) {
      const auto area = UITheme::getInstance().getScreenSafeArea(renderer, false, false);
      const int x = area.x + textEditorUnit(23), width = area.width - textEditorUnit(46);
      const int scale = textEditorUnit(256);
      if (body)
        paintWidgetText(x, area.y + textEditorUnit(106), width, textEditorUnit(81), body, true, BOOKSYNC_BODY_FONT_ID,
                        scale, false, false, 0, textEditorUnit(27));
      if (panel == Panel::Waiting) return;
      for (uint8_t i = 0; i < editor.rows(); ++i) {
        const auto r = textEditorRow(i);
        if (r.y < area.y + textEditorUnit(88) || r.y + r.height > area.y + area.height - textEditorUnit(86)) continue;
        const bool selected = i == editor.focus();
        if (selected)
          renderer.fillRect(r.x, r.y, r.width, r.height, true);
        else
          renderer.drawLine(r.x, r.y + r.height - 1, r.x + r.width - 1, r.y + r.height - 1);
        char label[96]{};
        const char* text = editorLabel(i);
        if (panel == Panel::Select && i < widgets->page().count &&
            widgets->page().widgets[i].kind == WidgetKind::Shelf) {
          std::snprintf(label, sizeof(label), tr(STR_HOME_SHELF_SOURCE_FORMAT),
                        widgets->page().widgets[i].source == WindowSource::Recent
                            ? tr(STR_HOME_EDITOR_RECENT)
                            : shelfTitle(widgets->page().widgets[i].source));
          text = label;
        }
        paintWidgetText(r.x + textEditorUnit(8), r.y + textEditorUnit(16), r.width - textEditorUnit(16),
                        textEditorUnit(22), text, !selected, BOOKSYNC_BODY_FONT_ID, scale);
      }
      if (panel == Panel::Add && editor.rows()) {
        const auto last = textEditorRow(editor.rows() - 1);
        paintWidgetText(x, last.y + last.height + textEditorUnit(18), width, textEditorUnit(81),
                        tr(STR_HOME_ADD_EXPLAIN), true, BOOKSYNC_BODY_FONT_ID, scale, false, false, 0,
                        textEditorUnit(27));
      }
      return;
    }
    if (body) paragraph(body, safe.x + 24, header.y + header.height + 12, safe.width - 48, 3);
    if (panel == Panel::Waiting) return;
    const int minY = panel == Panel::Select || panel == Panel::Add
                         ? header.y + header.height + 12
                         : header.y + header.height + 6 * renderer.getLineHeight(UI_10_FONT_ID);
    for (uint8_t i = 0; i < editor.rows(); ++i) {
      const auto r = textEditorRow(i);
      if (r.y < minY || r.y + r.height > safe.y + safe.height - 48) continue;
      const bool selected = i == editor.focus();
      if (selected)
        renderer.fillRect(r.x, r.y, r.width, r.height, true);
      else
        renderer.drawLine(r.x, r.y + r.height - 1, r.x + r.width, r.y + r.height - 1);
      char label[96]{};
      const char* text = editorLabel(i);
      if (panel == Panel::Select && i < widgets->page().count && widgets->page().widgets[i].kind == WidgetKind::Shelf) {
        std::snprintf(label, sizeof(label), tr(STR_HOME_SHELF_SOURCE_FORMAT),
                      widgets->page().widgets[i].source == WindowSource::Recent
                          ? tr(STR_HOME_EDITOR_RECENT)
                          : shelfTitle(widgets->page().widgets[i].source));
        text = label;
      }
      paintFittedText(UI_10_FONT_ID, r.x + 12, r.y + 14, text, r.width - 24, !selected);
    }
    if (panel == Panel::Add && editor.rows()) {
      const auto last = textEditorRow(editor.rows() - 1);
      paragraph(tr(STR_HOME_ADD_EXPLAIN), safe.x + 24, last.y + last.height + 16, safe.width - 48, 2);
    }
  }

#endif
  HalDisplay::RefreshMode initialRefresh;

#if CROSSINK_APP_CAP_HOME_EDITOR
  bool canEdit() const { return widgets && widgets->page().revision && !settingsSecurityLocked(); }
  const char* editorLabel(uint8_t row) const {
    using Panel = EditorAddRemove::Panel;
    const auto panel = editor.panel();
    if (panel == Panel::Selected || panel == Panel::Options) {
      if (textEditorLayout() || panel == Panel::Options)
        return row == 0 ? tr(STR_HOME_KEEP_WIDGET) : tr(STR_HOME_REMOVE_WIDGET);
      return row == 0 ? tr(STR_HOME_REMOVE_WIDGET) : row == 1 ? tr(STR_DONE) : tr(STR_BACK);
    }
    if (panel == Panel::Name) {
      if (row == 0) return editor.pageName();
      if (!mappedInput.hasTouch() && row <= 10) return pageNameOption(row - 1);
      return row == (mappedInput.hasTouch() ? 1 : 11) ? tr(STR_CANCEL) : tr(STR_SAVE);
    }
    if (panel == Panel::Reset) return row == 0 ? tr(STR_HOME_KEEP_LAYOUT) : tr(STR_HOME_RESET_LAYOUT);
    if (panel == Panel::Error) return tr(STR_BACK);
    if (panel == Panel::Add)
      return textEditorLayout() && editor.editorAddKind(row) == WidgetKind::Continue
                 ? tr(STR_HOME_EDITOR_CONTINUE)
                 : widgetTitle(editor.editorAddKind(row));
    const auto count = widgets->page().count;
    if (row < count) {
      const auto kind = widgets->page().widgets[row].kind;
      return textEditorLayout() && kind == WidgetKind::Continue ? tr(STR_HOME_EDITOR_CONTINUE) : widgetTitle(kind);
    }
    if (row >= count + 3) {
      const char* labels[] = {tr(STR_HOME_PAGE_PREVIOUS),    tr(STR_HOME_PAGE_NEXT), tr(STR_HOME_PAGE_ADD),
                              tr(STR_HOME_PAGE_NAME_ACTION), tr(STR_HOME_PAGE_LEFT), tr(STR_HOME_PAGE_RIGHT)};
      return labels[row - count - 3];
    }
    return row == count ? tr(STR_HOME_ADD_WIDGET) : row == count + 1 ? tr(STR_HOME_RESET_LAYOUT) : tr(STR_DONE);
  }
  Rect editorHeaderButton(uint8_t index) const {
    const auto safe = homeSafeArea();
    const auto header = homeHeader(safe);
    const int width = (header.width - 24) / 3;
    const int height = renderer.getLineHeight(UI_10_FONT_ID) + 12;
    return Rect{header.x + 12 + index * width, header.y + renderer.getLineHeight(BITTER_14_FONT_ID) + 8, width - 4,
                height < 50 ? 50 : height};
  }
  Rect editorRow(uint8_t index) const {
    if (editor.panel() == EditorAddRemove::Panel::Reset || editor.panel() == EditorAddRemove::Panel::Error ||
        editor.panel() == EditorAddRemove::Panel::Options)
      return textEditorRow(index);
    const auto safe = homeSafeArea();
    const auto header = homeHeader(safe);
    const int line = renderer.getLineHeight(UI_10_FONT_ID);
    const int height = line + 26;
    if (editor.panel() == EditorAddRemove::Panel::Name && mappedInput.hasTouch()) {
      const int keyboardHeight = safe.height * 45 / 100 < 250 ? safe.height * 45 / 100 : 250;
      const int top = header.y + header.height + line + 24;
      const int available = safe.y + safe.height - keyboardHeight - top - 16;
      const int rowHeight = available / 2 < 50 ? available / 2 : 50;
      if (index == 0) return Rect{safe.x + 24, top, safe.width - 48, rowHeight};
      const int width = (safe.width - 56) / 2;
      return Rect{safe.x + 24 + (index - 1) * (width + 8), top + rowHeight + 8, width, rowHeight};
    }
    if (editor.panel() == EditorAddRemove::Panel::Name) {
      const int top = header.y + header.height + line + 24;
      const int available = safe.y + safe.height - top - 16;
      const int rowHeight = available / 9 < 46 ? available / 9 : 46;
      if (index == 0) return Rect{safe.x + 24, top, safe.width - 48, rowHeight};
      if (index <= 10) {
        const int start = editor.focus() >= 8 ? 4 : 1;
        return Rect{safe.x + 24, top + (int(index) - start + 1) * rowHeight, safe.width - 48, rowHeight};
      }
      const int width = (safe.width - 56) / 2;
      return Rect{safe.x + 24 + (index - 11) * (width + 8), top + 8 * rowHeight, width, rowHeight};
    }
    const int top = header.y + header.height + line * 3 + 28;
    const int capacity = std::max(1, (safe.y + safe.height - 48 - top) / height);
    const int first = editor.firstVisibleRow(uint8_t(capacity));
    return Rect{safe.x + 24, top + (int(index) - first) * height, safe.width - 48, height};
  }
  Rect editorPageButton(uint8_t index) const {
    const auto safe = homeSafeArea();
    const int columns = mappedInput.hasTouch() ? 3 : 6;
    const int width = (safe.width - 16) / columns;
    const int height = mappedInput.hasTouch() ? 50 : renderer.getLineHeight(SMALL_FONT_ID) + 8;
    const int rows = mappedInput.hasTouch() ? 2 : 1;
    const int top = safe.y + safe.height - rows * (height + 8);
    return Rect{safe.x + 8 + (index % columns) * width, top + (index / columns) * (height + 8), width - 8, height};
  }
  bool pageActionEnabled(uint8_t index) const {
    const auto& page = widgets->page();
    if (index == 0 || index == 4) return page.page > 0;
    if (index == 1 || index == 5) return page.page + 1 < page.pages;
    return index != 2 || page.pages < 16;
  }
  void syncPageEntry() {
    const bool naming = editor.panel() == EditorAddRemove::Panel::Name;
    if (naming && !namingAttached) {
      if (!editor.pageName()[0]) editor.namePage(tr(STR_HOME));
#if CROSSINK_APP_CAP_TOUCH
      pageEntry.attach(editor.nameBuffer(), 81);
#endif
    }
    namingAttached = naming;
  }
  const char* pageNameOption(uint8_t index) const {
    const char* names[] = {tr(STR_HOME),
                           tr(STR_HOME_PAGE_READING),
                           tr(STR_LIBRARY),
                           tr(STR_HOME_PAGE_LISTS),
                           tr(STR_HOME_WANT_TO_READ),
                           tr(STR_HOME_PAGE_STATS),
                           tr(STR_HOME_PAGE_SHELVES),
                           tr(STR_HOME_SERIES),
                           tr(STR_HOME_PAGE_FAVOURITES)};
    if (index < 9) return names[index];
    std::snprintf(defaultPageName, sizeof(defaultPageName), tr(STR_HOME_PAGE_DEFAULT_FORMAT),
                  unsigned(widgets->page().page + 1));
    return defaultPageName;
  }
  void cyclePageName() {
    uint8_t current = 0;
    while (current < 10 && std::strcmp(editor.pageName(), pageNameOption(current))) ++current;
    editor.namePage(pageNameOption(current < 9 ? current + 1 : 0));
  }
  const char* firstWidgetPageName(uint8_t widget) const {
    if (widget >= 2) return widgetTitle(editor.editorAddKind(widget));
    return widget == 0 ? tr(STR_HOME_PAGE_READING) : widget == 1 ? tr(STR_HOME_RECENT) : tr(STR_LIBRARY);
  }
  void paintPageKeyboard() const {
#if CROSSINK_APP_CAP_TOUCH
    if (!mappedInput.hasTouch()) return;
    namespace fui = freeink::ui;
    const auto safe = homeSafeArea();
    fui::GfxRendererTarget target(renderer);
    target.setFont(fui::GfxRendererTarget::FONT_SMALL, UI_10_FONT_ID);
    target.setFont(fui::GfxRendererTarget::FONT_BODY, UI_12_FONT_ID);
    const auto device = target.deviceContext();
    const fui::InputSnapshot noInput{};
    pageKeys.beginPublishCycle();
    fui::Frame<56> frame(target, device, noInput, pageKeys);
    fui::QwertyKeyboardProps props;
    fui::applyEntry(props, pageEntry);
    props.keyAction = 1;
    props.shiftAction = 2;
    props.modeAction = 3;
    props.deleteAction = 4;
    props.okAction = 5;
    props.okLabel = tr(STR_SAVE);
    props.modeLabel = pageEntry.symbols ? tr(STR_KEY_MODE_ABC) : tr(STR_KEY_MODE_SYMBOLS);
    // Keyboard is docked at the usable bottom; field and actions stay above it.
    const int16_t height = safe.height * 45 / 100 < 250 ? safe.height * 45 / 100 : 250;
    fui::qwertyKeyboard(frame,
                        {static_cast<int16_t>(safe.x), static_cast<int16_t>(safe.y + safe.height - height),
                         static_cast<int16_t>(safe.width), height},
                        props);
    pageKeys.publish();
#endif
  }
  Rect editorMoveButton(uint8_t index) const {
    const auto safe = homeSafeArea();
    const int width = (safe.width - 16) / 7;
    return Rect{safe.x + 8 + index * width, safe.y + safe.height - 110,
                (index == 4 ? safe.width - 16 - index * width : width) - 2, 52};
  }
  void paintEditorMoveBar() const {
    auto f = BookSyncPresentation::frame(renderer, mappedInput.hasTouch(), false);
    f.surface = true;
    for (uint8_t i = 0; i < 5; ++i) {
      const auto r = editorMoveButton(i);
      TouchActionButtons::Layout layout;
      layout.count = 1;
      layout.container = layout.buttons[0] = r;
      char size[48]{};
      if (i == 4) {
        const auto& tile = editor.draftPage()->widgets[editor.selected()];
        std::snprintf(size, sizeof(size), tr(STR_HOME_EDIT_NEXT_SIZE_FORMAT), tile.w, tile.h, editor.nextWidth(),
                      editor.nextHeight());
      }
      const char* labels[] = {i < 4 ? "" : editor.nextWidth() ? size : tr(STR_HOME_EDIT_BLOCKED)};
      BookSyncPresentation::actionPills(renderer, f, layout, labels, -1,
                                        !mappedInput.hasTouch() && editor.focus() == i + 3 ? 0 : -1);
      if (i < 4) {
        const int dx = i == 0 ? -1 : i == 3 ? 1 : 0;
        const int dy = i == 1 ? -1 : i == 2 ? 1 : 0;
        const int cx = r.x + r.width / 2, cy = r.y + r.height / 2;
        renderer.drawLine(cx - dx * 10, cy - dy * 10, cx + dx * 10, cy + dy * 10, 2, true);
        renderer.drawLine(cx + dx * 10, cy + dy * 10, cx + dx * 3 + dy * 7, cy + dy * 3 + dx * 7, 2, true);
        renderer.drawLine(cx + dx * 10, cy + dy * 10, cx + dx * 3 - dy * 7, cy + dy * 3 - dx * 7, 2, true);
      }
    }
  }
  void paintEditor() const {
    using Panel = EditorAddRemove::Panel;
    const auto panel = editor.panel();
    // X3 uses only the Settings-list editor produced by Layout::project.
    if (!CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS && !textEditorLayout() &&
        (panel == Panel::Select || panel == Panel::Selected)) {
      // A labelled placement preview keeps all six grid rows visible between
      // control bands. It needs neither a scaled framebuffer nor hidden hit boxes.
      for (uint8_t i = 0; i < widgets->page().count; ++i) {
        const auto box = tileRect(i);
        const bool selected = panel == Panel::Select && editor.focus() == i;
        renderer.drawRoundedRect(box.x, box.y, box.width, box.height, selected ? 3 : 1, 9, true);
        paintFittedText(BOOKSYNC_LABEL_FONT_ID, box.x + 10, box.y + 10, widgetTitle(widgets->page().widgets[i].kind),
                        box.width - 20);
        const auto& placement = editor.draftPage() ? editor.draftPage()->widgets[i] : widgets->page().widgets[i];
        char size[32];
        std::snprintf(size, sizeof(size), tr(STR_HOME_EDIT_SIZE_FORMAT), placement.w, placement.h);
        paintFittedText(BOOKSYNC_VALUE_FONT_ID, box.x + 10, box.y + box.height - 26, size, box.width - 20);
      }
      for (uint8_t i = 0; i < 3; ++i) {
        const auto r = editorHeaderButton(i);
        const auto row = panel == Panel::Selected ? i : widgets->page().count + i;
        if (panel == Panel::Selected) {
          auto f = BookSyncPresentation::frame(renderer, mappedInput.hasTouch(), false);
          f.surface = true;
          TouchActionButtons::Layout layout;
          layout.count = 1;
          layout.container = layout.buttons[0] = r;
          const char* labels[] = {editorLabel(row)};
          BookSyncPresentation::actionPills(renderer, f, layout, labels, -1,
                                            !mappedInput.hasTouch() && editor.focus() == row ? 0 : -1);
          continue;
        }
        renderer.drawRect(r.x, r.y, r.width, r.height, panel == Panel::Select && editor.focus() == row ? 3 : 1, true);
        const int font = BOOKSYNC_VALUE_FONT_ID;
        paintFittedText(font, r.x + 8, r.y + (r.height - renderer.getTextHeight(font)) / 2, editorLabel(row),
                        r.width - 16);
      }
      if (panel == Panel::Select) {
        const auto safe = homeSafeArea();
        const auto header = homeHeader(safe);
        char number[24];
        std::snprintf(number, sizeof(number), tr(STR_HOME_PAGE_FORMAT), widgets->page().page + 1,
                      widgets->page().pages);
        paintFittedText(UI_10_FONT_ID, header.x + header.width - 72, header.y + 4, number, 68);
        for (uint8_t i = 0; i < 6; ++i) {
          const auto r = editorPageButton(i);
          const auto row = widgets->page().count + 3 + i;
          renderer.drawRect(r.x, r.y, r.width, r.height, editor.focus() == row ? 3 : 1, true);
          const int font = BOOKSYNC_VALUE_FONT_ID;
          const int labelY = r.y + (r.height - renderer.getTextHeight(font)) / 2;
          paintFittedText(font, r.x + 4, labelY, editorLabel(row), r.width - 8);
          if (!pageActionEnabled(i))
            renderer.drawLine(r.x + 4, r.y + r.height - 3, r.x + r.width - 4, r.y + r.height - 3, 1, true);
        }
      }
      if (panel == Panel::Selected) {
        paintEditorMoveBar();
        const auto& tile = editor.draftPage()->widgets[editor.selected()];
        char size[32];
        std::snprintf(size, sizeof(size), tr(STR_HOME_EDIT_SIZE_FORMAT), tile.w, tile.h);
        const auto box = tileRect(editor.selected());
        const char* tag = editor.blocked() ? tr(STR_HOME_EDIT_BLOCKED) : size;
        const int textWidth = renderer.getTextWidth(UI_10_FONT_ID, tag);
        const int tagWidth = textWidth + 12 < box.width - 12 ? textWidth + 12 : box.width - 12;
        const int tagX = box.x + box.width - tagWidth - 4;
        renderer.fillRect(tagX, box.y + box.height - 28, tagWidth, 26, false);
        renderer.drawRect(tagX, box.y + box.height - 28, tagWidth, 26, 1, true);
        paintFittedText(UI_10_FONT_ID, tagX + 6, box.y + box.height - 26, tag, tagWidth - 12);
      }
      return;
    }
    if (textEditorLayout() || panel == Panel::Reset || panel == Panel::Error || panel == Panel::Options) {
      paintTextEditor();
      return;
    }
    const auto safe = homeSafeArea();
    const auto header = homeHeader(safe);
    const char* title = panel == Panel::Name                                  ? tr(STR_HOME_PAGE_RENAME)
                        : panel == Panel::Paging                              ? tr(STR_HOME_EDIT_SAVING)
                        : panel == Panel::Add                                 ? ""
                        : panel == Panel::Reset                               ? tr(STR_HOME_RESET_CONFIRM)
                        : panel == Panel::Waiting                             ? tr(STR_HOME_EDIT_SAVING)
                        : panel == Panel::Options                             ? tr(STR_HOME_REMOVE_WIDGET)
                        : editor.editorFailure() == LayoutEditStatus::NoSpace ? tr(STR_HOME_EDIT_NO_SPACE)
                        : editor.editorFailure() == LayoutEditStatus::Stale   ? tr(STR_HOME_EDIT_STALE)
                                                                              : tr(STR_HOME_EDIT_FAILED);
    // Fixed line buffer; translated prompts wrap above the action rows.
    char lineText[128]{};
    unsigned offset = 0;
    const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
    for (unsigned row = 0; row < 3 && title[offset]; ++row) {
      unsigned n = 0, word = 0;
      while (title[offset + n] && n + 1 < sizeof(lineText)) {
        lineText[n] = title[offset + n];
        lineText[++n] = 0;
        if (title[offset + n - 1] == ' ') word = n;
        if ((static_cast<unsigned char>(title[offset + n]) & 0xc0) == 0x80) continue;
        if (renderer.getTextWidth(UI_10_FONT_ID, lineText) > safe.width - 48) {
          if (word)
            n = word;
          else
            do {
              --n;
            } while (n && (static_cast<unsigned char>(lineText[n]) & 0xc0) == 0x80);
          break;
        }
      }
      lineText[n] = 0;
      renderer.drawText(UI_10_FONT_ID, safe.x + 24, header.y + header.height + 20 + row * lineHeight, lineText);
      offset += n;
      while (title[offset] == ' ') ++offset;
    }
    if (panel == Panel::Waiting || panel == Panel::Paging) return;
    if (panel == Panel::Add)
      paragraph(tr(STR_HOME_ADD_EXPLAIN), safe.x + 24, header.y + header.height + lineHeight + 16, safe.width - 48, 2,
                false, BOOKSYNC_CAPTION_FONT_ID);
    for (uint8_t i = 0; i < editor.rows(); ++i) {
      if (panel == Panel::Name && !mappedInput.hasTouch() && i >= 1 && i <= 10) {
        const uint8_t start = editor.focus() >= 8 ? 4 : 1;
        if (i < start || i >= start + 7) continue;
      }
      const auto r = editorRow(i);
      if (panel == Panel::Add &&
          (r.y < header.y + header.height + lineHeight * 3 + 28 || r.y + r.height > safe.y + safe.height - 48))
        continue;
      renderer.drawRect(r.x, r.y, r.width, r.height, i == editor.focus() ? 3 : 1, true);
      paintFittedText(UI_10_FONT_ID, r.x + 12, r.y + 10, editorLabel(i), r.width - 24);
    }
    if (panel == Panel::Name) {
      paintPageKeyboard();
    }
  }
  bool editorInput() {
    using Panel = EditorAddRemove::Panel;
    if (!canEdit()) return false;
    const bool active = editor.panel() != Panel::Closed;
    int x = 0, y = 0;
    const bool tapped = mappedInput.wasScreenTapped(x, y);
    if (!active) {
      // The approved Home menu entry is reached with More / header tap.
      const auto safe = homeSafeArea();
      const auto header = homeHeader(safe);
      // Page markers own their taps before the broader Settings header target.
      if (tapped && compactHome() && y >= header.y + 25 && y < header.y + 51 && x >= header.x + header.width - 61 &&
          x < header.x + header.width - 1) {
        const int page = (x - (header.x + header.width - 61)) / 16;
        if (page < widgets->page().pages && page != widgets->page().page) {
          widgets->enter(page);
          focus = focusRow = 0;
          requestUpdate();
        }
        return true;
      }
      if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Right)) ||
          (tapped && x >= header.x + header.width - homeSettingsActionWidth() && y >= header.y &&
           y < header.y + header.height)) {
#if CROSSINK_APP_CAP_REMINDERS || CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
        openHomeSettings();
#else
        editor.enter();
#endif
        requestUpdate();
        return true;
      }
      return false;
    }
    const auto safe = homeSafeArea();
    const auto header = homeHeader(safe);
    const bool touchBack = tapped && editor.panel() != Panel::Select && editor.panel() != Panel::Selected &&
                           x >= header.x + header.width - 80 && x < header.x + header.width && y >= header.y &&
                           y < header.y + header.height;
#if CROSSINK_APP_CAP_TOUCH
    if (tapped && editor.panel() == Panel::Name && mappedInput.hasTouch()) {
      freeink::ui::InputSnapshot input{};
      input.touchReleased = true;
      input.touchX = x;
      input.touchY = y;
      const auto event = pageKeys.routePublished(input);
      if (event) {
        switch (event.action) {
          case 1:
            pageEntry.key(event.value);
            break;
          case 2:
            pageEntry.shift();
            break;
          case 3:
            pageEntry.mode();
            break;
          case 4:
            pageEntry.backspace();
            break;
          case 5:
            editor.chooseEditor(2);
            break;
        }
        syncPageEntry();
        requestUpdate();
        return true;
      }
    }
#endif
    if (touchBack || mappedInput.wasReleased(MappedInputManager::Button::Back))
      editor.back();
    else if (mappedInput.wasReleased(MappedInputManager::Button::Left))
      editor.stepEditor(-1);
    else if (mappedInput.wasReleased(MappedInputManager::Button::Right))
      editor.stepEditor(1);
    else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down)))
      editor.stepEditor(1);
    else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up)))
      editor.stepEditor(-1);
    else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      if (editor.panel() == Panel::Name && editor.focus() == 0)
        cyclePageName();
      else if (editor.panel() == Panel::Name && !mappedInput.hasTouch() && editor.focus() <= 10)
        editor.namePage(pageNameOption(editor.focus() - 1));
      else {
        if (editor.panel() == Panel::Add) editor.namePage(firstWidgetPageName(editor.focus()));
        editor.activateEditor();
      }
    } else if (editor.panel() == Panel::Add && mappedInput.wasSwipe() != MappedInputManager::SwipeDir::None) {
      const auto direction = mappedInput.wasSwipe();
      if (direction == MappedInputManager::SwipeDir::Up)
        editor.stepEditor(1);
      else if (direction == MappedInputManager::SwipeDir::Down)
        editor.stepEditor(-1);
    } else if (tapped) {
      if (editor.panel() == Panel::Select || editor.panel() == Panel::Selected) {
        if (editor.panel() == Panel::Selected) {
          static constexpr LayoutStep steps[] = {LayoutStep::Left, LayoutStep::Up, LayoutStep::Down, LayoutStep::Right,
                                                 LayoutStep::Size};
          for (uint8_t i = 0; i < 5; ++i) {
            const auto r = editorMoveButton(i);
            if (x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height) {
              editor.geometryStep(steps[i]);
              requestUpdate();
              return true;
            }
          }
        }
        const bool selected = editor.panel() == Panel::Selected;
        for (uint8_t i = 0; i < 3; ++i) {
          const auto r = editorHeaderButton(i);
          if (x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height) {
            editor.chooseEditor(selected ? i : widgets->page().count + i);
            break;
          }
        }
        if (editor.panel() == Panel::Select) {
          for (uint8_t i = 0; i < 6; ++i) {
            const auto r = editorPageButton(i);
            if (x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height && pageActionEnabled(i)) {
              editor.chooseEditor(widgets->page().count + 3 + i);
              syncPageEntry();
              requestUpdate();
              return true;
            }
          }
          if (x >= header.x && x < header.x + header.width - 80 && y >= header.y &&
              y < header.y + renderer.getLineHeight(BITTER_14_FONT_ID) + 8) {
            editor.chooseEditor(widgets->page().count + 6);
            syncPageEntry();
            requestUpdate();
            return true;
          }
        }
        if (editor.panel() == Panel::Select)
          for (uint8_t i = 0; i < widgets->page().count; ++i) {
            const auto r = tileRect(i);
            if (x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height) {
              editor.chooseEditor(i);
              break;
            }
          }
      } else
        for (uint8_t i = 0; i < editor.rows(); ++i) {
          const auto r = editorRow(i);
          if (editor.panel() == Panel::Add &&
              (r.y < header.y + header.height + renderer.getLineHeight(UI_10_FONT_ID) * 3 + 28 ||
               r.y + r.height > safe.y + safe.height - 48))
            continue;
          if (x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height) {
            if (editor.panel() == Panel::Add) editor.namePage(firstWidgetPageName(i));
            editor.chooseEditor(i);
            break;
          }
        }
    } else {
      return true;  // Consume the editor context without scheduling an idle repaint.
    }
    syncPageEntry();
    requestUpdate();
    return true;
  }
#else
  bool editorInput() { return false; }
#endif
 public:
#ifdef SIMULATOR

#endif
  ShellActivity(GfxRenderer& renderer, MappedInputManager& input, HalDisplay::RefreshMode refresh,
                Library& library = offlineLibrary(), bool editorOnly = false, bool reviewUpgrade = false)
      : Activity("Home", renderer, input),
        library(library),
        home(library),
        notice(library),
        editorOnly(editorOnly),
#if CROSSINK_APP_CAP_HOME_EDITOR
        editor(library, input.hasTouch()),
#endif
        initialRefresh(refresh) {
    if (reviewUpgrade) notice.review();
  }
#ifdef SIMULATOR
  void setSceneLayout(HomeSceneLayout layout) { widgetGridScene = layout == HomeSceneLayout::WidgetGrid; }
#endif
  bool networkCachesParked = false, childCachesParked = false;
#if FREEINK_FB_PSRAM
  unsigned long syncProgressAt = 0;
  uint32_t syncProgressDone = UINT32_MAX;
#endif
  uint8_t networkPage = 0;
  void parkNetworkCaches() override {
    if (networkCachesParked || !widgets) return;
    networkPage = widgets->page().page;
    widgets.reset();
    networkCachesParked = true;
  }
  void restoreNetworkCaches() override {
    if (!networkCachesParked || childCachesParked) return;
    widgets = makeUniqueNoThrow<WidgetHost>(library);
    if (!widgets) {
      LOG_ERR("BSH", "Cannot restore widget host");
      return;
    }
    widgets->enter(networkPage);
    networkCachesParked = false;
    requestUpdate();
  }
  void parkChildCaches() {
    RenderLock lock;
    childCachesParked = true;
    parkNetworkCaches();
    networkCachesParked = true;
  }
  void restoreChildCaches() {
    RenderLock lock;
    if (!childCachesParked) return;
    childCachesParked = false;
    if (!networkAdmission().busy()) restoreNetworkCaches();
  }
  bool isHomeActivity() const override { return !editorOnly; }
  bool allowsReminderOverlay() const override {
    if (editorOnly || notice.visible()) return false;
#if CROSSINK_APP_CAP_HOME_EDITOR
    return editor.panel() == EditorAddRemove::Panel::Closed;
#else
    return true;
#endif
  }
  void onEnter() override {
    Activity::onEnter();
#if CROSSINK_SCALABLE_FONTS
    // Reuse the reader's fallible built-in serif loader on S3. It prepares the
    // existing font family once, outside paint, and supplies its UI fallback on
    // allocation failure. C3 keeps its flash-resident bitmap family.
    ensureScalableBuiltinFamily(renderer, 1);
#endif
    enterLocalLibrary(&defaultServerAdapter());
    if (std::string_view(Layout::deviceClass()) != "x3") bindDeviceBridge(&deviceRuntime());
#if !BOOKSYNC_WIDGET_C3
    if (!editorOnly) library.requestDeviceStatus();  // Cached header publication; never sensor I/O from paint.
#endif
    setNetworkReading(editorOnly || !installNetworkMemory());
    bookPath = APP_STATE.openEpubPath;
    if (bookPath.empty()) {
      const auto& books = RECENT_BOOKS.getBooks();
      if (!books.empty()) bookPath = books.front().path;
    }
    // Entry-time validation only; no scans, writes or file I/O during paint.
    lastAvailable = !bookPath.empty() && Storage.exists(bookPath.c_str());
    const char* title = nullptr;
    for (const auto& book : RECENT_BOOKS.getBooks())
      if (book.path == bookPath) {
        title = book.title.c_str();
        break;
      }
    bindWordLookup(std::string_view(Layout::deviceClass()) != "x3");
    publishHomeBook(lastAvailable, title, bookPath);
    resumeSavedReadingAfterHomeEntry();

    widgets = makeUniqueNoThrow<WidgetHost>(library);
    if (widgets)
      widgets->enter();
    else
      LOG_ERR("BSH", "Cannot allocate widget host (%u bytes)", unsigned(sizeof(WidgetHost)));
#if CROSSINK_APP_CAP_HOME_EDITOR && !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
#ifdef SIMULATOR
    artworkCache.initArtworkCache(MemoryPool::None);
#else
    artworkCache.initArtworkCache(MemoryPool::Psram);
#endif
#endif
    requestUpdate();
  }
  void onExit() override {
    bindDeviceBridge(nullptr);
    retireDeviceRuntime();
    setNetworkReading(true);
#if CROSSINK_APP_CAP_HOME_EDITOR && !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
    artworkCache.resetArtworkCache();
#endif
    bindWordLookup(false);
    widgets.reset();
    leaveLocalLibrary();
    publishHomeBook(false);
    Activity::onExit();
  }
  void loop() override {
#if CROSSINK_APP_CAP_HOME_EDITOR
    if (!editorOnly && editor.panel() == EditorAddRemove::Panel::Closed) relockSettingsSecurity();
#else
    if (!editorOnly) relockSettingsSecurity();
#endif

    if (!networkDisplayReady()) return;
#if FREEINK_FB_PSRAM
    // C3 cannot repaint while the worker borrows its framebuffer; keep this
    // optional live-progress bookkeeping out of its retained Home owner.
    const auto refresh = libraryRefreshView();
    if (networkCachesParked && refresh.running && refresh.done != syncProgressDone &&
        millis() - syncProgressAt >= 5000) {
      syncProgressAt = millis();
      syncProgressDone = refresh.done;
      requestUpdate();
    }
#endif
    // An explicit Library reading request takes precedence over optional Home
    // notices. Entry already validated the saved path; consume the intent once.
    if (!editorOnly && takeHomeOpenRequest()) {
      activityManager.goToReader(bookPath);
      return;
    }

    const auto preparation = library.catalogPreparation();
    const auto bucket = preparation.preparingCatalog ? preparation.preparedBooks / 2048 : UINT32_MAX;
    if (bucket != preparedBucket) {
      preparedBucket = bucket;
      requestUpdate();
    }
    bool localWorked = false;
    // Keep the local index's SD work outside the admitted network worker phase.
    if (!networkAdmission().busy()) {
      RenderLock lock(RenderLock::Mode::Try);
      if (lock.ownsLock()) {
        // A child can return while a worker still owns storage. Pro keeps its
        // framebuffer, so no display-restore callback will retry this for us.
        restoreNetworkCaches();
        publishBatteryHistoryDirectory(batteryMeasurementDirectory());
        workLocalLibrary();
        localWorked = true;
      }
    }
    {
      RenderLock lock;
      if (deviceStatusWanted() && workDeviceRuntime({this, deviceNavigation})) notifyDevicePublication();
      workTimeWidgets(SETTINGS.clockFormat == 1, glyphFace, this);
      workDeviceWidgets();
#if !BOOKSYNC_WIDGET_C3
      if (compactHome() && homeEditorClosed()) {
        const auto clock = library.clockStatus();
        const auto battery = library.deviceStatus().battery;
        const auto minute = uint16_t(clock.local.hour * 60 + clock.local.minute);
        const auto percent = battery.percentKnown && battery.percent <= 100 ? battery.percent : UINT16_MAX;
        if (headerMinute != minute || headerTimeKnown != clock.hasDateTime() || headerPercent != percent) {
          headerMinute = minute;
          headerTimeKnown = clock.hasDateTime();
          headerPercent = percent;
          requestUpdate();
        }
      }
#endif
      if (widgets && widgets->pollWidgets()) {
        if (cardFirst >= widgets->page().count) cardFirst = 0;
        if (deviceHome() && (focus < cardFirst || focus >= cardFirst + visibleCards())) {
          focus = cardFirst;
          focusRow = 0;
        }
#if CROSSINK_APP_CAP_HOME_EDITOR && !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
        continuePainted = false;
        artworkCache.beginArtworkPublication();
        // The card Home draws no covers: retain nothing, decode nothing.
        for (uint8_t i = 0; !deviceHome() && i < widgets->page().count; ++i) {
          const auto view = widgets->view(i);
          if (view.viewState == WidgetState::Known && view.rows)
            for (uint16_t n = 0; n < view.count; ++n) artworkCache.retainArtworkKey(view.rows[n].key);
        }
        artworkCache.endArtworkPublication();
#endif
        if (focus >= widgets->page().count) focus = 0;
        if (focusRow >= (deviceHome() ? cardItems(focus) : focusRows(focus))) focusRow = 0;
        requestUpdate();
      }
#if CROSSINK_APP_CAP_HOME_EDITOR && !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
      if (!deviceHome()) pollContinueArtwork();
#endif
      if (prepareDustCover()) requestUpdate();
#if CROSSINK_APP_CAP_HOME_EDITOR
      if (editor.pollEditor()) {
        if (widgets) {
          const auto page = library.homePage().page;
          // The host already batches a changed revision on this page. Only a
          // reset from another page needs a new page request.
          if (widgets->page().page != page) {
            widgets->enter(page);
            widgets->pollWidgets();  // Adopt the reset page before the next draw.
          }
        }
        requestUpdate();
      }
#endif
#if CROSSINK_APP_CAP_HOME_EDITOR
      if (editorOnly && !editorStarted && !canEdit() && localWorked) {
        LOG_ERR("BSH", "Home editor unavailable; returning to Settings");
        finish();
        return;
      }
      if (editorOnly && !editorStarted && canEdit()) {
        editor.enter();
        editorStarted = true;
        requestUpdate();
      }
      if (editorOnly && editorStarted && editor.panel() == EditorAddRemove::Panel::Closed) {
        // A failed render-lock try must not discard an accepted edit on exit.
        if (!localWorked) return;
        finish();
        return;
      }
#endif
      if (!editorOnly && notice.pollNotice(ReadingGate::mayShow(
                             Presentation::Message, {false, activityManager.isCurrentActivity(this), false})))
        requestUpdate();
      if (noticeInput()) return;
      if (!editorOnly && !notice.visible() && activityManager.isCurrentActivity(this) &&
          !activityManager.isReaderActivity() && library.recoveryNoticePending()) {
        showRecovery(renderer, mappedInput, library, library.recoveryNotice());
        return;
      }
      if (refreshHoldInput()) return;
      if (homeGestureInput()) return;
      if (deviceHomeInput()) return;
#if CROSSINK_APP_CAP_HOME_EDITOR
      const auto beforeEditorPanel = editor.panel();
#endif
      const bool editorConsumed = deviceHome() ? false : editorInput();
#if CROSSINK_APP_CAP_HOME_EDITOR
      if (beforeEditorPanel != EditorAddRemove::Panel::Name && editor.panel() == EditorAddRemove::Panel::Name &&
          widgets && widgets->page().preset != HomePreset::Custom && !widgets->page().title[0]) {
        editor.namePage(pageLabel(widgets->page()));
        requestUpdate();
      }
#endif
      if (editorConsumed) return;
      // A valid empty page still owns navigation; Confirm cannot open a hidden book.
      if (!deviceHome() && widgets && widgets->page().revision) {
        const auto count = widgets->page().count;
        int step = 0;
        if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) step = 1;
        if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) step = -1;
        if (step) {
          if (step > 0 && focusRow + 1 < focusRows(focus))
            ++focusRow;
          else if (step < 0 && focusRow)
            --focusRow;
          else {
            const int next = focus + step;
            if (next >= 0 && next < count) {
              focus = next;
              focusRow = step < 0 ? focusRows(focus) - 1 : 0;
            } else {
              const auto& page = widgets->page();
              const int nextPage = page.page + step;
              if (nextPage >= 0 && nextPage < page.pages) {
                widgets->enter(nextPage);
                focus = focusRow = 0;
              }
            }
          }
          requestUpdate();
        }
        if (count && mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
          if (widgets->page().widgets[focus].kind == WidgetKind::YearAgo &&
              (widgetBox(focus).width < 180 || widgetBox(focus).height < 104))
            return;
          const bool retried = retryVisible(focus) && batteryRetryVisible(focus) && wordRetryVisible(focus) &&
                               buddyRetryVisible(focus) && routeRetryVisible(focus) && widgets->retryWidget(focus);
          if (!retried && focusRow < widgets->widgetRows(focus, widgetBox(focus)))
            widgets->dispatchWidget(focus, focusRow);
        }
        int x = 0, y = 0;
        if (mappedInput.wasScreenTapped(x, y)) {
          for (uint8_t i = 0; i < count; ++i) {
            const auto r = tileRect(i);
            if (x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height) {
              if (widgets->page().widgets[i].kind == WidgetKind::YearAgo) {
                if (widgets->hitWidgetRow(i, widgetBox(i), x - r.x, y - r.y) != 255) widgets->retryWidget(i);
                continue;
              }
              if ((isTimeWidget(widgets->page().widgets[i].kind) ||
                   widgets->page().widgets[i].kind == WidgetKind::Highlight ||
                   widgets->page().widgets[i].kind == WidgetKind::Achievements ||
                   widgets->page().widgets[i].kind == WidgetKind::Dust ||
                   widgets->page().widgets[i].kind == WidgetKind::Sync ||
                   widgets->page().widgets[i].kind == WidgetKind::Light ||
                   widgets->page().widgets[i].kind == WidgetKind::QuickControls) &&
                  widgets->hitWidgetRow(i, widgetBox(i), x - r.x, y - r.y) == 255)
                continue;
              if (widgets->page().widgets[i].kind == WidgetKind::Battery) {
                if (widgets->hitWidgetRow(i, widgetBox(i), x - r.x, y - r.y) != 255) widgets->retryWidget(i);
                continue;
              }
              if (widgets->page().widgets[i].kind == WidgetKind::Word &&
                  widgets->hitWidgetRow(i, widgetBox(i), x - r.x, y - r.y) == 255)
                continue;
              if (widgets->page().widgets[i].kind == WidgetKind::Buddy &&
                  widgets->hitWidgetRow(i, widgetBox(i), x - r.x, y - r.y) == 255)
                continue;
              if (widgets->page().widgets[i].kind == WidgetKind::NextStop) {
                const auto row = widgets->hitWidgetRow(i, widgetBox(i), x - r.x, y - r.y);
                if (row != 255) widgets->retryWidget(i);
                continue;
              }
              if (!widgets->retryWidget(i)) {
                const auto row = widgets->hitWidgetRow(i, widgetBox(i), x - r.x, y - r.y);
                if (row != 255) widgets->dispatchWidget(i, row);
              }
            }
          }
          const bool compactFooter = !widgets->page().textOnly;
          const auto safe = homeSafeArea();
          const int footerHeight = compactFooter ? 42 : 56;
          if (y >= safe.y + safe.height - footerHeight && y < safe.y + safe.height && x >= safe.x &&
              x < safe.x + safe.width) {
            const auto& page = widgets->page();
            int next = page.page;
            if (compactFooter)
              next = 0;  // The footer names this page; tapping it returns to the first page.
            else
              next += x < safe.x + safe.width / 2 ? -1 : 1;
            if (next != page.page && next >= 0 && next < page.pages) {
              widgets->enter(next);
              focus = focusRow = 0;
              requestUpdate();
            }
          }
        }
      } else if (!deviceHome() && mappedInput.wasReleased(MappedInputManager::Button::Confirm))
        home.submit();
    }
    CatalogRoute catalogRoute;
    if (takeCatalogBrowseRequest(catalogRoute)) {
      if (catalogRoute.source == WindowSource::NamedList && !catalogRoute.caption[0])
        std::snprintf(catalogRoute.caption.data(), catalogRoute.caption.size(), "%s", tr(STR_HOME_BOOK_LIST));
      auto destination = createCatalogScreen(renderer, mappedInput, library, catalogRoute);
      if (destination) {
        parkChildCaches();
        startActivityForResult(std::move(destination), [this](const ActivityResult&) { restoreChildCaches(); });
      }
    }
    WindowSource browseSource;
    if (takeSourceBrowseRequest(browseSource)) {
      CatalogRoute sourceRoute;
      sourceRoute.destination = CatalogDestination::BookList;
      sourceRoute.source = browseSource;
      std::snprintf(sourceRoute.caption.data(), sourceRoute.caption.size(), "%s", shelfTitle(browseSource));
      auto destination = createCatalogScreen(renderer, mappedInput, library, sourceRoute);
      if (destination) {
        parkChildCaches();
        startActivityForResult(std::move(destination), [this](const ActivityResult&) { restoreChildCaches(); });
      }
    }
    if (takeCatalogRequest()) {
      auto screen = createCatalogScreen(renderer, mappedInput, library);
      if (screen) {
        parkChildCaches();
        startActivityForResult(std::move(screen), [this](const ActivityResult&) { restoreChildCaches(); });
      }
      return;
    }
    BookKey detailKey;
    if (takeBookDetailRequest(detailKey)) {
      auto screen = createBookDetailScreen(renderer, mappedInput, library, detailKey);
      if (screen) {
        parkChildCaches();
        startActivityForResult(std::move(screen), [this](const ActivityResult&) { restoreChildCaches(); });
      }
      return;
    }
    std::string indexedPath;
    if (BOOKSYNC_WIDGET_WORD && wordLookupRequested()) {
      auto request = makeUniqueNoThrow<NativeWordRequest>();
      if (!request) {
        cancelWordLookupRequest();
        LOG_ERR("BSW", "Cannot allocate native word target (%u bytes)", unsigned(sizeof(NativeWordRequest)));
      } else if (takeWordLookupRequest(*request)) {
        auto lookup = createNativeWordLookup(renderer, mappedInput, std::move(request));
        if (lookup) activityManager.pushActivity(std::move(lookup));
      }
    }
    if (takeIndexedOpenRequest(indexedPath)) activityManager.goToReader(indexedPath);
  }
  bool skipLoopDelay() override { return library.catalogPreparation().preparingCatalog; }
  uint32_t preparedBucket = UINT32_MAX;
  void paintHomeFrame() {
#ifdef SIMULATOR
    struct AuditScope {
      GfxRenderer& renderer;
      explicit AuditScope(GfxRenderer& value) : renderer(value) {
        renderer.setWidgetTextAudit(std::getenv("BOOKSYNC_TEXT_CLIP_AUDIT") != nullptr);
      }
      ~AuditScope() { renderer.setWidgetTextAudit(false); }
    } audit(renderer);
#endif
    // Keep Settings visible until its child has a complete editor projection.
#if CROSSINK_APP_CAP_HOME_EDITOR
    if (editorOnly && (!editorStarted || editor.panel() == EditorAddRemove::Panel::Closed)) return;
#endif
#ifdef SIMULATOR
    ++scenePaints;
#endif
#if CROSSINK_APP_CAP_HOME_EDITOR && !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
    grayArtworkCount = 0;
#endif
    renderer.clearScreen();
    if (notice.visible()) {
      paintNotice();
      return;
    }
#ifdef SIMULATOR
    // Home keeps the full-screen frame (its own status row sits above the
    // top gap that notices and other screens use).
    BookSyncPresentation::auditFrame(BookSyncPresentation::frame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()));
#endif
    if (deviceHome()) {
      paintDeviceHome();
      return;
    }
    const auto safe = homeSafeArea();
    const auto header = homeHeader(safe);
    char pageIndicator[24]{};
#if CROSSINK_APP_CAP_HOME_EDITOR && defined(SIMULATOR)
    const bool editing = editor.panel() != EditorAddRemove::Panel::Closed;
#elif CROSSINK_APP_CAP_HOME_EDITOR
    // On a device the card Home returned above, so only the open editor
    // reaches the grid frame; the constant lets the old grid Home drop out.
    constexpr bool editing = true;
#else
    constexpr bool editing = false;
#endif
#if CROSSINK_APP_CAP_HOME_EDITOR
    char editorCaption[96]{};
#endif
    const char* title = editing && textEditorLayout() ? tr(STR_HOME_WIDGETS)
                        : widgets                     ? pageLabel(widgets->page())
                                                      : tr(STR_HOME);
#if CROSSINK_APP_CAP_HOME_EDITOR
    if (editing && !textEditorLayout() && editor.panel() != EditorAddRemove::Panel::Select) title = tr(STR_HOME_EDIT);
    if (editing && editor.draftPage()) {
      const auto kind = editor.draftPage()->widgets[editor.selected()].kind;
      title = widgetTitle(kind);
    }
    if (editing && (textEditorLayout() || editor.panel() == EditorAddRemove::Panel::Reset ||
                    editor.panel() == EditorAddRemove::Panel::Error || editor.panel() == EditorAddRemove::Panel::Add ||
                    editor.panel() == EditorAddRemove::Panel::Options))
      title = textEditorTitle(editorCaption);
#endif
    int titleWidth = header.width - 24;
#if CROSSINK_APP_CAP_HOME_EDITOR
    if (canEdit()) titleWidth -= editing ? 80 : homeSettingsActionWidth();
#endif
#if !BOOKSYNC_WIDGET_C3
    if (compactHome() && !editing) {
      const auto clock = library.clockStatus();
      const auto battery = library.deviceStatus().battery;
      char status[48];
      if (clock.hasDateTime())
        std::snprintf(status, sizeof(status), tr(STR_HOME_CLOCK_TIME_FORMAT), clock.local.hour, clock.local.minute);
      else
        std::snprintf(status, sizeof(status), "%s", I18N.get(homeClockUnknownCopy()));
      const int statusFont = BookSyncPresentation::widgetFont(BookSyncPresentation::Type::WidgetAction);
      const auto statusWeight = BookSyncPresentation::weight(BookSyncPresentation::Type::WidgetAction);
      const int timeWidth = std::min(130, renderer.getTextWidth(statusFont, status, statusWeight));
      const int timeTop = renderer.getTextVerticalBounds(statusFont, status, statusWeight).top;
      paintWidgetText(header.x + header.width / 2 - timeWidth / 2, header.y - timeTop, timeWidth, 16, status, true,
                      statusFont, 256, true);
      if (battery.percentKnown && battery.percent <= 100)
        std::snprintf(status, sizeof(status), tr(STR_HOME_HEADER_BATTERY_FORMAT), battery.percent);
      else
        std::snprintf(status, sizeof(status), "%s", tr(STR_HOME_UNAVAILABLE));
      const int batteryTop = renderer.getTextVerticalBounds(BOOKSYNC_CAPTION_FONT_ID, status).top;
      paintWidgetText(header.x + header.width - 120, header.y - batteryTop, 100, 16, status, true,
                      BOOKSYNC_CAPTION_FONT_ID, 256, false, true);
      const int ascender = renderer.getFontAscenderSize(UI_12_FONT_ID);
      const int titleTop = renderer.getTextVerticalBounds(UI_12_FONT_ID, title, EpdFontFamily::BOLD).top;
      const int titleOffset = ascender * 236 / 256 - (ascender - titleTop) * 236 / 256;
      paintWidgetText(header.x + 12, header.y + 27 - titleOffset, titleWidth, 30, title, true, UI_12_FONT_ID, 236,
                      true);
      if (battery.percentKnown && battery.percent <= 100)
        renderer.fillRect(header.x + header.width - 14, header.y + 5, 6, 3, Black);
      // Cell-centred circles keep a flat circular cap at this small size.
      // Integer-centred rounded rectangles produce pointed, diamond-like dots.
      static constexpr uint8_t filledDot[] = {0x3c, 0x7e, 0xff, 0xff, 0xff, 0xff, 0x7e, 0x3c};
      static constexpr uint8_t outlineDot[] = {0x3c, 0x42, 0x81, 0x81, 0x81, 0x81, 0x42, 0x3c};
      for (int dot = 0; dot < 3; ++dot) {
        const int x = header.x + header.width - 53 + dot * 16;
        const auto* rows = widgets && widgets->page().page == dot ? filledDot : outlineDot;
        for (int row = 0; row < 8; ++row)
          for (int col = 0; col < 8; ++col)
            if (rows[row] & (1u << col)) renderer.drawPixel(x + col, header.y + 33 + row);
      }
      renderer.drawLine(header.x, header.y + 54, header.x + header.width, header.y + 54);
    } else
#endif
        if (editing && textEditorLayout()) {
#if CROSSINK_APP_CAP_HOME_EDITOR
      const auto area = UITheme::getInstance().getScreenSafeArea(renderer, false, false);
      paintWidgetText(area.x + textEditorUnit(23), area.y + textEditorUnit(40), area.width - textEditorUnit(46),
                      textEditorUnit(28), title, true, UI_12_FONT_ID, textEditorUnit(256), true);
#endif
    } else {
      renderer.beginTextClip(header.x + 12, header.y, titleWidth, header.height);
      bool textFormTitle = editing && textEditorLayout();
#if CROSSINK_APP_CAP_HOME_EDITOR
      textFormTitle = editing && (textEditorLayout() || editor.panel() == EditorAddRemove::Panel::Reset ||
                                  editor.panel() == EditorAddRemove::Panel::Error ||
                                  editor.panel() == EditorAddRemove::Panel::Add ||
                                  editor.panel() == EditorAddRemove::Panel::Options);
#endif
      const int titleFont = textFormTitle ? UI_12_FONT_ID : BITTER_14_FONT_ID;
      renderer.drawText(titleFont, header.x + 12, header.y + 4, title, true, EpdFontFamily::BOLD);
      const CompactGrid headerGridLayout;
      const int offlineY =
          compactHome() ? headerGridLayout.statusTextTop(header.y + 42, renderer.getLineHeight(SMALL_FONT_ID), safe.y)
                        : header.y + renderer.getLineHeight(BITTER_14_FONT_ID) + 6;
      const auto preparation = library.catalogPreparation();
      if (preparation.preparingCatalog)
        std::snprintf(pageIndicator, sizeof(pageIndicator), "%s %u/%u", tr(STR_INDEXING),
                      unsigned(preparation.preparedBooks), unsigned(preparation.preparationBooks));
      renderer.drawText(compactHome() ? SMALL_FONT_ID : UI_10_FONT_ID, header.x + 12, offlineY,
                        editing                        ? ""
                        : preparation.preparingCatalog ? pageIndicator
                                                       : tr(STR_HOME_OFFLINE));
      renderer.endTextClip();
    }
#if CROSSINK_APP_CAP_HOME_EDITOR
    if (editing) {
      paintEditor();
    } else
#endif
        if (widgets && widgets->page().revision) {
      for (uint8_t i = 0; i < widgets->page().count; ++i) paintWidget(i);
      std::snprintf(pageIndicator, sizeof(pageIndicator), tr(STR_HOME_PAGE_FORMAT), widgets->page().page + 1,
                    widgets->page().pages);
      const auto footerArea =
          textEditorLayout() ? safe : UITheme::getInstance().getScreenSafeArea(renderer, false, false);
      if (textEditorLayout())
        renderer.drawText(UI_10_FONT_ID, footerArea.x + 12, footerArea.y + footerArea.height - 30, pageIndicator);
    } else {
      UITheme::drawCenteredText(renderer, safe, UI_12_FONT_ID, header.y + header.height + 24,
                                lastAvailable ? tr(STR_CONTINUE_READING) : tr(STR_NO_RECENT_BOOKS));
    }
    const char* action = lastAvailable && (!widgets || !widgets->page().revision) ? tr(STR_OPEN) : "";
    if (widgets && focus < widgets->page().count) {
      const auto state = widgets->view(focus).viewState;
      const auto kind = widgets->page().widgets[focus].kind;
      const auto* light = widgets->lightCard(focus);
      const auto* controls = widgets->controlsCard(focus);
      const bool focusedAction = focusRow < widgets->widgetRows(focus, widgetBox(focus));
      if (light && focusedAction && focusRow < 2 && (light->enabled & (1u << focusRow)) &&
          (state == WidgetState::Known || state == WidgetState::Off))
        action = focusRow ? tr(STR_HOME_LIGHT_INCREASE) : tr(STR_HOME_LIGHT_DECREASE);
      else if (controls && focusedAction && focusRow < 4 && (controls->enabled & (1u << focusRow)) &&
               state == WidgetState::Known)
        action = controlLabel(focusRow);
      else if (kind == WidgetKind::Sync && focusedAction) {
        const auto* sync = widgets->syncCard(focus);
        action = sync && (syncRetryAvailable(sync->issue)) ? tr(STR_RETRY) : tr(STR_HOME_SYNC_NOW);
      } else if (!isStatsWidget(kind) && state == WidgetState::Known && !light && !controls && focusedAction)
        action = kind == WidgetKind::Highlight ? tr(STR_HOME_OPEN_BOOK)
                 : kind == WidgetKind::Word    ? tr(STR_HOME_WORD_LOOKUP)
                 : kind == WidgetKind::Browse  ? tr(STR_HOME_BROWSE)
                                               : tr(STR_OPEN);
      else if ((state == WidgetState::Error || state == WidgetState::Oversize) && retryVisible(focus) &&
               batteryRetryVisible(focus) && wordRetryVisible(focus) && buddyRetryVisible(focus) &&
               routeRetryVisible(focus))
        action = tr(STR_RETRY);
    }
#if CROSSINK_APP_CAP_HOME_EDITOR
    if (canEdit() && !editing && !compactHome()) {
      const int actionWidth = homeSettingsActionWidth();
      paintFittedText(UI_10_FONT_ID, header.x + header.width - actionWidth + 8, header.y + 4,
                      CROSSINK_APP_CAP_REMINDERS || textEditorLayout() ? tr(STR_SETTINGS_TITLE) : tr(STR_EDIT),
                      actionWidth - 12);
    } else if (editing && mappedInput.hasTouch() && editor.panel() != EditorAddRemove::Panel::Select &&
               editor.panel() != EditorAddRemove::Panel::Selected) {
      paintFittedText(UI_10_FONT_ID, header.x + header.width - 72, header.y + 4, tr(STR_BACK), 68);
    }
#endif
    const char* firstHint = editing                                                     ? tr(STR_BACK)
                            : widgets && !textEditorLayout() && !mappedInput.hasTouch() ? pageIndicator
                                                                                        : "";
    const auto labels =
        mappedInput.mapLabels(firstHint, editing ? tr(STR_SELECT) : action, tr(STR_HOME_PREV), tr(STR_HOME_NEXT));
#if !BOOKSYNC_WIDGET_C3
    if (compactHome() && !editing) {
      const auto footer = UITheme::getInstance().getScreenSafeArea(renderer, false, false);
      const int top = footer.y + footer.height - 42;
      renderer.drawLine(footer.x, top + 3, footer.x + footer.width, top + 3);
      const auto slot = homeFooter();
      paintWidgetText(slot.home.x, slot.textY, slot.home.width + 1, 18,
                      widgets ? pageLabel(widgets->page()) : tr(STR_HOME), true, BOOKSYNC_CAPTION_FONT_ID, 256, true);

    } else
#endif
    {
#if CROSSINK_APP_CAP_HOME_EDITOR
      // The selection grid and naming keyboard already own their native
      // footer/control bands. Sheets and placement use the shared kit footer.
      const auto panel = editor.panel();
      if (editing &&
          (textEditorLayout() || (panel != EditorAddRemove::Panel::Select && panel != EditorAddRemove::Panel::Name))) {
        auto f = BookSyncPresentation::frame(renderer, mappedInput.hasTouch(), textEditorLayout());
        f.surface = true;
        BookSyncPresentation::footer(renderer, f, title,
                                     mappedInput.hasTouch() ? tr(STR_BOOKSYNC_FOOTER_HINT) : tr(STR_SERIES_BUTTON_HINT),
                                     tr(STR_HOME));
      } else
#endif
          if (!mappedInput.hasTouch())
        GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    }
  }
  void render(RenderLock&&) override {
    renderer.setRenderMode(GfxRenderer::BW);
    paintHomeFrame();
#if CROSSINK_APP_CAP_HOME_EDITOR && !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
    if (grayArtworkCount) {
      // The Library/reader base + LSB/MSB contract, with no extra framebuffer.
      renderer.displayGrayscaleBase(HalDisplay::HALF_REFRESH);
      for (const auto mode : {GfxRenderer::GRAYSCALE_LSB, GfxRenderer::GRAYSCALE_MSB}) {
        renderer.clearScreen(0x00);
        renderer.setRenderMode(mode);
        for (unsigned i = 0; i < grayArtworkCount; ++i) paintArtwork(grayArtwork[i]);
        if (mode == GfxRenderer::GRAYSCALE_LSB)
          renderer.copyGrayscaleLsbBuffers();
        else
          renderer.copyGrayscaleMsbBuffers();
      }
      renderer.displayGrayBuffer();
      renderer.setRenderMode(GfxRenderer::BW);
      paintHomeFrame();
      renderer.cleanupGrayscaleWithFrameBuffer();
    } else
#endif
      renderer.displayBuffer(initialRefresh);
    initialRefresh = HalDisplay::FAST_REFRESH;
  }
};
}  // namespace
void prepareUpgradeDetection() { priorReaderState = legacy::Activation::readerStatePresent(); }
bool priorReaderInstallation() { return priorReaderState; }
void initializeUpgrade() {
  // Process-lifetime native binding serves both Home and standalone Catalog.
  // Leaving Home must not remove another screen's cache identity resolver.
  bindNativeCoverRoot([](std::string_view path) -> std::string {
    if (!FsHelpers::hasEpubExtension(path)) return {};
    return Epub::resolveCachePathForFilePath(std::string(path), "/.crosspoint");
  });
  uint8_t hardwareKey[6]{};
#ifdef SIMULATOR
  hardwareKey[0] = 2;
  hardwareKey[5] = 1;  // Public synthetic fixture identity only.
  import::IdentityAudit identity;
  identity.status = import::IdentityStatus::Absent;
  if (std::getenv("BOOKSYNC_ACTIVATION_IDENTITY")) {
    identity.status = import::IdentityStatus::RetainedInPlace;
    identity.identityBlobs = 6;
    identity.joined = true;
    identity.fingerprint.fill(7);
    if (std::strcmp(std::getenv("BOOKSYNC_ACTIVATION_IDENTITY"), "changed") == 0) identity.fingerprint[0] ^= 1;
    if (std::strcmp(std::getenv("BOOKSYNC_ACTIVATION_IDENTITY"), "unreadable") == 0)
      identity.status = import::IdentityStatus::ReadError;
  }
#else
  if (esp_efuse_mac_get_default(hardwareKey) != ESP_OK) {
    LOG_ERR("BSA", "Hardware credential key unavailable; no import attempted");
    recoveryRequired = true;
    publishUpgradeState(false, true, dismissUpgradeNotice);
    return;
  }
  const auto identity = import::auditIdentity();
#endif
  // One reusable fallible <=20 KiB workspace only during boot, before Home or
  // reader allocations. Its destructor erases decoded credentials and the key.
  legacy::Credentials credentials(hardwareKey);
  eraseSecret(hardwareKey, sizeof(hardwareKey));
  bool restoreUnresolved = false;
  if (upgrade.boot(credentials, identity, priorReaderState) == legacy::ActivationResult::Active) {
    auto restore = [&](legacy::CredentialFamily family, Account& account, size_t index = 0) {
      if (!upgrade.hasLogin(family, index)) return;
      const auto result = upgrade.restore(credentials, family, account, index);
      LOG_INF("BSA", "Credential activation: %s", legacy::importOutcome(result));
      if (result != legacy::ImportResult::Restored) restoreUnresolved = true;
    };
    restore(legacy::CredentialFamily::LibrarySync, syncAccount);
    restore(legacy::CredentialFamily::NativeSync, nativeAccount);
    for (size_t i = 0; i < upgrade.acquisitionCount(); ++i)
      restore(legacy::CredentialFamily::Acquisition, acquisitionAccounts[i], i);
  }
  upgradeAdmitted.store(upgrade.ready(), std::memory_order_release);
  identityAdmitted.store(upgrade.identityReady(), std::memory_order_release);
  noticePending = upgrade.noticePending();
  recoveryRequired = upgrade.recoveryRequired() || restoreUnresolved;
  publishUpgradeState(noticePending, recoveryRequired, dismissUpgradeNotice);
  publishRetainedAccountView();
  initializeLibrarySync(syncAccount, defaultServerAdapter(), upgrade.hasLogin(legacy::CredentialFamily::LibrarySync));
}
AccountSnapshot retainedLoginSnapshot(unsigned scope) {
  if (scope == 0) return syncAccount.snapshot();
  if (scope == 1) return nativeAccount.snapshot();
  return scope < 10 ? acquisitionAccounts[scope - 2].snapshot() : AccountSnapshot{};
}
AuthError removeRetainedLogin(unsigned scope) {
  if (scope >= 10) return AuthError::Invalid;
  if (!drainLibrarySync()) return AuthError::Unavailable;
  auto& account = scope == 0 ? syncAccount : scope == 1 ? nativeAccount : acquisitionAccounts[scope - 2];
  const auto family = scope == 0   ? legacy::CredentialFamily::LibrarySync
                      : scope == 1 ? legacy::CredentialFamily::NativeSync
                                   : legacy::CredentialFamily::Acquisition;
  if (!upgrade.remove(family, scope < 2 ? 0 : scope - 2)) return AuthError::Unavailable;
  const auto result =
      account.removeLogin(scope < 2 ? LoginKind::Sync : LoginKind::Acquisition, account.snapshot().ticket);
  if (scope == 0) publishRetainedAccountView();
  return result;
}
bool retainedUpgradeReady() { return upgradeAdmitted.load(std::memory_order_acquire); }
bool retainedIdentityReady() { return identityAdmitted.load(std::memory_order_acquire); }
bool upgradeNoticePending() { return noticePending; }
bool upgradeRecoveryRequired() { return recoveryRequired; }
bool dismissUpgradeNotice() {
  const bool committed = upgrade.dismissNotice();
  noticePending = noticePending && upgrade.noticePending();
  publishUpgradeState(noticePending, recoveryRequired, dismissUpgradeNotice);
  return committed;
}
Library& homeLibrary() { return offlineLibrary(); }
void showUpgradeReview(GfxRenderer& renderer, MappedInputManager& input) {
  auto shell =
      makeUniqueNoThrow<ShellActivity>(renderer, input, HalDisplay::FULL_REFRESH, offlineLibrary(), false, true);
  if (!shell) {
    LOG_ERR("BSR", "Cannot allocate upgrade review");
    return;
  }
  activityManager.replaceActivity(std::move(shell));
}
void showHomeSettings(GfxRenderer& renderer, MappedInputManager& input) {
#if CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS || CROSSINK_APP_CAP_REMINDERS
  // One fallible <=512-byte activity allocation: ActivityManager owns it across
  // frames, so it cannot be stack-local. No task, payload buffer or framebuffer.
  auto settings = makeUniqueNoThrow<HomeSettingsActivity>(renderer, input);
  if (!settings) {
    LOG_ERR("BSH", "Cannot allocate Home settings");
    return;
  }
  activityManager.replaceActivity(std::move(settings));
#else
  (void)renderer;
  (void)input;
#endif
}
#ifdef SIMULATOR
bool selectHomeReminderEntryScene() {
#if CROSSINK_APP_CAP_REMINDERS || CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
  if (!homeSettingsScene) return false;
  homeSettingsScene->selectRemindersEntry();
  return true;
#else
  return false;
#endif
}
#endif
std::unique_ptr<Activity> createHomeEditor(GfxRenderer& renderer, MappedInputManager& input) {
#if CROSSINK_APP_CAP_HOME_EDITOR
  auto shell = makeUniqueNoThrow<ShellActivity>(renderer, input, HalDisplay::FULL_REFRESH, offlineLibrary(), true);
  if (!shell) LOG_ERR("BSH", "Cannot allocate Home editor");
  return shell;
#else
  return nullptr;
#endif
}
void showHome(GfxRenderer& renderer, MappedInputManager& input, HalDisplay::RefreshMode refresh) {
  refreshSettingsSecurity();
  relockSettingsSecurity();
  // Activity lifetime must outlive this call and is owned by ActivityManager.
  auto shell = makeUniqueNoThrow<ShellActivity>(renderer, input, refresh);
  if (!shell) {
    LOG_ERR("BOOKSYNC", "Cannot allocate Home shell");
    return;
  }
  activityManager.replaceActivity(std::move(shell));
}
#ifdef SIMULATOR
bool homeSettingsRowCenter(uint8_t index, int& x, int& y) {
  RenderLock lock;
  if (index >= kMenuTargetSlots || menuTargets[index].width <= 0) return false;
  x = menuTargets[index].x + menuTargets[index].width / 2;
  y = menuTargets[index].y + menuTargets[index].height / 2;
  return true;
}
bool noticeControlCenter(uint8_t index, int& x, int& y) {
  RenderLock lock;
  if (index >= 3 || noticeTargets[index].width <= 0) return false;
  const auto r = noticeTargets[index];
  x = r.x + r.width / 2;
  y = r.y + r.height / 2;
  return true;
}
uint32_t homeScenePaints() { return scenePaints; }
void showHomeScene(GfxRenderer& renderer, MappedInputManager& input, Library& library, bool edit,
                   HomeSceneLayout layout) {
  auto shell = makeUniqueNoThrow<ShellActivity>(renderer, input, HalDisplay::FULL_REFRESH, library, edit);
  if (!shell) {
    LOG_ERR("BSH", "Cannot allocate Home scene");
    return;
  }
  shell->setSceneLayout(layout);
  activityManager.replaceActivity(std::move(shell));
}
#endif
}  // namespace booksync
