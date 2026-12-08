// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <string>
#include <string_view>

#include "booksync/interface/BookStatus.h"
#include "booksync/interface/CardControls.h"
#include "booksync/interface/Commands.h"
#include "booksync/interface/Delivery.h"
#include "booksync/interface/FontAssets.h"
#include "booksync/interface/Models.h"
#include "booksync/interface/NativeOpen.h"
#include "booksync/interface/PersonalWidgets.h"
#include "booksync/interface/ReaderTools.h"
#include "booksync/interface/SettingsControls.h"
#include "booksync/interface/SettingsSecurity.h"
#include "booksync/interface/SyncWidget.h"
#include "booksync/services/Acquisition.h"
#include "booksync/services/widgets/BookList.h"
#include "booksync/services/widgets/Collections.h"
#include "booksync/storage/Identity.h"
namespace booksync {
class AccountSignIn;
// Borrowed main-loop controller. Unbind only after its admitted worker joins.
void bindLibraryAccountSignIn(AccountSignIn*, uint32_t (*monotonicMs)());

class Recovery;
struct StorageStatus;
// Foreground read-only HAL sampling, never called from snapshot/paint.
void bindStorageStatus(StorageStatus (*read)());
// Composition root borrows the tested recovery service; null keeps offline boots independent.
void bindRecovery(Recovery*);
struct ReaderToolAccess {
  void* context = nullptr;
  void (*read)(void*, ReaderToolsView&) = nullptr;
  CommandStatus (*action)(void*, ReaderToolRequest) = nullptr;
};
void bindReaderToolAccess(ReaderToolAccess);
void bindSettingsAuthorization(bool (*)());
struct FontAssetAccess {
  void* context = nullptr;
  FontAssetsView (*read)(void*) = nullptr;
  CommandStatus (*action)(void*, FontAssetRequest) = nullptr;
};
void bindFontAssetAccess(FontAssetAccess);
struct CardControlAccess {
  void* context = nullptr;
  CardView (*read)(void*) = nullptr;
  CommandStatus (*action)(void*, CardRequest) = nullptr;
};
void bindCardControlAccess(CardControlAccess);
struct SettingsSecurityAccess {
  void* context = nullptr;
  SecurityView (*read)(void*) = nullptr;
  CommandStatus (*action)(void*, SecurityRequest) = nullptr;
};
void bindSettingsSecurityAccess(SettingsSecurityAccess);
struct SettingsControlAccess {
  void* context = nullptr;
  SettingsControlView (*read)(void*) = nullptr;
  CommandStatus (*save)(void*, const SettingsControlRequest&) = nullptr;
  void (*retire)(void*, uint64_t) = nullptr;
};
void bindSettingsControlAccess(SettingsControlAccess);
struct CatalogRow;
namespace storage {
struct IndexRecord;
}
struct LibrarySyncPorts {
  void* context = nullptr;
  bool (*select)(void*, uint8_t) = nullptr;
  bool (*request)(void*, DeliveryTicket) = nullptr;
  SyncStatus (*status)(void*) = nullptr;
  bool (*quickRequest)(void*, DeliveryTicket) = nullptr;
};
// Main-loop composition only. Selection must persist before public adoption;
// request queues work and performs no transport or filesystem operation.
void bindLibrarySync(LibrarySyncPorts);
// Native composition resolves existing EPUB cache identity/migration. The worker
// borrows this function for cold intent setup only; no renderer/EPUB dependency.
using NativeCoverRoot = std::string (*)(std::string_view);
void bindNativeCoverRoot(NativeCoverRoot);
void bindLibraryAcquisition(Acquisition*);
bool libraryStatusHeld();
void retireLibraryStatus(DeliveryTicket, uint64_t foreground);
void retireLibraryRemoval(DeliveryTicket, uint64_t foreground);
bool savedBookStatus(const CatalogRow&, ReadingStatus&);
bool acquisitionSelection(BookKey, AcquisitionRequest&);
bool resolveSavedCopy(BookKey, storage::IndexRecord&);
void publishAcquisitionConnection(DeliveryTicket, bool);
// Main-loop adoption only after worker join, with rendering excluded. This
// recovers a stable scoped projection; paint reads cached values only.
void publishSyncCatalog(storage::ScopeView, DeliveryTicket, bool online, uint64_t lastCheckUtc = 0,
                        bool signInRequired = false);
// Main-loop memory-only status publication under RenderLock, also after cancellation.
void publishSyncProblem(DeliveryTicket, bool signInRequired);
class Connections;
void bindConnections(Connections*);
void publishSyncIssue(DeliveryTicket, SyncIssue);
class SavedChanges;
void bindSavedChanges(SavedChanges*);
class RemindersFacade;
void publishBatteryHistoryDirectory(std::string_view);
struct NativeWordRequest;
void bindWordLookup(bool);
bool takeWordLookupRequest(NativeWordRequest&);
bool wordLookupRequested();
void cancelWordLookupRequest();
struct ReminderActivity;
void bindReminderActivity(void (*)(ReminderActivity));
class DustCapture;
void bindDustSource(DustCapture* (*)(), void (*)());
class DeviceBridge;
void bindDeviceBridge(DeviceBridge*);
bool deviceStatusWanted();
void notifyDevicePublication();
void bindReminders(RemindersFacade&);
void bindReminderConnect(void (*)());
// Composition root publishes small cached values and a private checkpoint port.
// No storage access occurs through Library snapshot/paint.
void publishUpgradeState(bool pending, bool recovery, bool (*dismiss)());
// Main-loop composition root borrows frozen F39 values; clear before owner
// release. The existing capture owner remains the only sync writer.
bool bindHomeCollectionSources(const LibraryWidgetInput*, ListsWidgetSource, ReadingScope);
bool takeBookDetailRequest(BookKey&);
bool takeDetailSeriesRequest(std::array<char, 64>&);
bool takeCatalogRequest();
bool takeCatalogAccountRequest();
bool localLibraryActive();
class ServerAdapter;
void enterLocalLibrary(ServerAdapter* savedStatsSource = nullptr);
// Main-loop composition seam. Borrowed frozen data must outlive Home; clear it
// before owner retirement. Only the existing capture/sync owner registers it.
struct PersonalHomeSources {
  const PersonalWidgetValues* discover = nullptr;
  const PersonalWidgetValues* recommended = nullptr;
  ReadingScope scope{};
  BookListSource discoverList{};  // Same frozen ranking as the four-book projection.
  void* context = nullptr;
  CommandStatus (*another)(void*, ReadingScope) = nullptr;
};
bool bindHomePersonalSources(PersonalHomeSources);
bool bindHomeBookListSource(BookListSource, ReadingScope, uint16_t year);
void leaveLocalLibrary();
// Main loop under RenderLock, while the display is exclusively network-owned.
void parkLocalLibrary();
void restoreLocalLibrary();
void workLocalLibrary();
void reloadOwnedSettings();
// Pure main-loop values; safe while a network lease owns storage. Never paint.
using GlyphFaceProbe = bool (*)(uint32_t, void*);
void workTimeWidgets(bool twelveHour = false, GlyphFaceProbe = nullptr, void* context = nullptr);
void workDeviceWidgets();
void invalidateLocalCapture();
bool takeCatalogBrowseRequest(CatalogRoute& route);
bool takeSourceBrowseRequest(WindowSource& source);
bool takeIndexedOpenRequest(std::string& path);
// Main-loop native route completion; stale/account-retired requests are ignored.
void publishIndexedOpenResult(NativeOpenResult);
}  // namespace booksync
