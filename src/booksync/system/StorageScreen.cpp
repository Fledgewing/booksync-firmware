// SPDX-License-Identifier: GPL-3.0-or-later
#include "StorageScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>

#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "booksync/interface/Library.h"
#include "components/BookSyncPresentation.h"
namespace booksync {
namespace {
namespace kit = BookSyncPresentation;
#ifdef SIMULATOR
Rect backTarget{};
#endif
class StorageActivity final : public Activity {
  Library& library;
  StorageStatus cached{};

 public:
  StorageActivity(GfxRenderer& renderer, MappedInputManager& input, Library& library)
      : Activity("Storage", renderer, input), library(library) {}
  void onEnter() override {
    Activity::onEnter();
    // Main-loop read once per visit. Paint reads only this bounded snapshot.
    if (library.submit(Intent::OpenStorage) == CommandStatus::Accepted) cached = library.storageStatus();
    requestUpdate();
  }
#ifdef SIMULATOR
  void onExit() override {
    backTarget = Rect{};
    Activity::onExit();
  }
#endif
  bool blocksGlobalInput() const override { return true; }
  void loop() override {
    int x = 0, y = 0;
    const auto f = kit::settingsFrame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3());
    const auto back = f.back();
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
        (mappedInput.wasScreenTapped(x, y) && x >= back.x && x < back.x + back.width && y >= back.y &&
         y < back.y + back.height))
      finish();
  }
  void render(RenderLock&&) override {
    renderer.clearScreen();
    const auto f = kit::settingsFrame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3());
    const auto c = f.content();
    kit::header(renderer, f, tr(STR_SETTINGS_TITLE));
    kit::section(renderer, f, Rect{c.x, c.y, c.width, f.unit(16)},
                 I18N.get(cached.needsAttention ? StrId::STR_RECOVERY_EXPORT_FAILED_CAP : StrId::STR_ACCOUNT_READY));
    kit::paragraph(renderer, f, Rect{c.x, c.y + f.unit(26), c.width, f.unit(60)},
                   tr(STR_RECOVERY_EXPORT_FAILED_ACTION_1), kit::Type::Title);
    const auto card = cached.card == StorageCard::Ready     ? StrId::STR_STORAGE_CARD_READY
                      : cached.card == StorageCard::Missing ? StrId::STR_STORAGE_CARD_MISSING
                                                            : StrId::STR_RECOVERY_UNAVAILABLE;
    kit::row(renderer, f, f.row(c.y + f.unit(120)), tr(STR_STORAGE_CARD), I18N.get(card));
    char space[64];
    const char* value = tr(STR_HOME_STORAGE_UNKNOWN);
    if (cached.spaceKnown) {
      // Decimal GB, one fractional digit, without float printf or allocations.
      constexpr uint64_t gb = 1000000000;
      std::snprintf(space, sizeof(space), tr(STR_STORAGE_FREE_OF_TOTAL_FORMAT),
                    static_cast<unsigned long long>(cached.freeBytes / gb),
                    static_cast<unsigned long long>(cached.freeBytes % gb / (gb / 10)),
                    static_cast<unsigned long long>(cached.totalBytes / gb),
                    static_cast<unsigned long long>(cached.totalBytes % gb / (gb / 10)));
      value = space;
    } else if (cached.totalBytes) {
      constexpr uint64_t gb = 1000000000;
      std::snprintf(space, sizeof(space), tr(STR_STORAGE_UNKNOWN_FREE_OF_TOTAL_FORMAT), tr(STR_HOME_STORAGE_UNKNOWN),
                    static_cast<unsigned long long>(cached.totalBytes / gb),
                    static_cast<unsigned long long>(cached.totalBytes % gb / (gb / 10)));
      value = space;
    }
    // Give the complete free/total sentence the row width rather than the
    // usual half-width value column, which would truncate it on Classic.
    const auto capacity = f.row(c.y + f.unit(182));
    const int pad = f.unit(10);
    kit::row(renderer, f, capacity, "", "");
    kit::text(renderer, f, Rect{capacity.x + pad, capacity.y + f.unit(4), capacity.width - 2 * pad, f.unit(24)},
              tr(STR_STORAGE_FREE), kit::Type::Label);
    kit::text(renderer, f, Rect{capacity.x + pad, capacity.y + f.unit(30), capacity.width - 2 * pad, f.unit(28)}, value,
              kit::Type::Value);
    kit::footer(renderer, f, tr(STR_RECOVERY_EXPORT_FAILED_ACTION_1), tr(STR_BACK));
#ifdef SIMULATOR
    backTarget = f.back();
#endif
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  }
};
static_assert(sizeof(StorageActivity) <= 256);
}  // namespace
std::unique_ptr<Activity> createStorageScreen(GfxRenderer& renderer, MappedInputManager& input, Library& library) {
  if (activityManager.isReaderActivity() || activityManager.requiresExclusiveStorageLoop()) return nullptr;
  // ActivityManager owns <=256 bytes across loops; stack storage cannot outlive
  // this call. One fallible allocation per visit, no task/file/payload/framebuffer.
  auto screen = makeUniqueNoThrow<StorageActivity>(renderer, input, library);
  if (!screen) {
    LOG_ERR("BSS", "Cannot allocate storage screen");
    return nullptr;
  }
  return screen;
}
bool showStorage(GfxRenderer& renderer, MappedInputManager& input, Library& library) {
  auto screen = createStorageScreen(renderer, input, library);
  if (!screen) return false;
  activityManager.pushActivity(std::move(screen));
  return true;
}
#ifdef SIMULATOR
bool storageBackCenter(int& x, int& y) {
  RenderLock lock;
  if (backTarget.width <= 0) return false;
  x = backTarget.x + backTarget.width / 2;
  y = backTarget.y + backTarget.height / 2;
  return true;
}
#endif
}  // namespace booksync
