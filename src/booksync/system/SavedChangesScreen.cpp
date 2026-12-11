// SPDX-License-Identifier: GPL-3.0-or-later
#include "SavedChangesScreen.h"

#include <BitmapHelpers.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>

#include "AccountScreen.h"
#include "CatalogScreen.h"
#include "NetworkPhase.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "booksync/system/Memory.h"
#include "components/BookSyncPresentation.h"
namespace booksync {
namespace {
namespace kit = BookSyncPresentation;
#ifdef SIMULATOR
uint32_t paints = 0;
Rect targets[3];
SavedChangesScene paintedScene{};
#endif
StrId title(SavedChangesScene s) {
  switch (s) {
    case SavedChangesScene::ResetConfirm:
      return StrId::STR_SAVED_RESET_CONFIRM;
    case SavedChangesScene::ResetDone:
      return StrId::STR_SAVED_RESET_DONE;
    case SavedChangesScene::ResetFailed:
      return StrId::STR_SAVED_RESET_FAILED;
    case SavedChangesScene::Near:
      return StrId::STR_SAVED_NEAR;
    case SavedChangesScene::Full:
      return StrId::STR_SAVED_FULL;
    case SavedChangesScene::Checking:
      return StrId::STR_SAVED_CHECKING;
    case SavedChangesScene::Downgrade:
      return StrId::STR_SAVED_DOWNGRADE;
    case SavedChangesScene::Recovered:
      return StrId::STR_SAVED_RECOVERED;
    default:
      return StrId::STR_SAVED_CHANGES;
  }
}
StrId body(SavedChangesScene s) {
  switch (s) {
    case SavedChangesScene::ResetConfirm:
      return StrId::STR_SAVED_RESET_BODY;
    case SavedChangesScene::ResetDone:
      return StrId::STR_SAVED_RESET_DONE_BODY;
    case SavedChangesScene::ResetFailed:
      return StrId::STR_SAVED_RESET_FAILED_BODY;
    case SavedChangesScene::Near:
      return StrId::STR_SAVED_NEAR_BODY;
    case SavedChangesScene::Full:
      return StrId::STR_SAVED_FULL_BODY;
    case SavedChangesScene::Checking:
      return StrId::STR_SAVED_CHECKING_BODY;
    case SavedChangesScene::Downgrade:
      return StrId::STR_SAVED_DOWNGRADE_BODY;
    case SavedChangesScene::Recovered:
      return StrId::STR_SAVED_RECOVERED_BODY;
    default:
      return StrId::STR_SAVED_CHANGES_BODY;
  }
}
StrId label(SavedChangesScene s, uint8_t i) {
  switch (s) {
    case SavedChangesScene::ResetConfirm:
      return i ? StrId::STR_SAVED_RESET_ACTION : StrId::STR_SAVED_KEEP;
    case SavedChangesScene::ResetDone:
      return StrId::STR_DONE;
    case SavedChangesScene::ResetFailed:
      return i ? StrId::STR_CANCEL : StrId::STR_SAVED_TRY_AGAIN;
    case SavedChangesScene::Near:
      return i ? StrId::STR_BACK : StrId::STR_SAVED_CONNECT;
    case SavedChangesScene::Full:
      return i ? StrId::STR_SAVED_USE_BOOKS : StrId::STR_SAVED_VIEW_RECOVERY;
    case SavedChangesScene::Checking:
      return StrId::STR_BACK;
    case SavedChangesScene::Downgrade:
      return i ? StrId::STR_SAVED_VIEW_RECOVERY : StrId::STR_SAVED_STAY;
    case SavedChangesScene::Recovered:
      return StrId::STR_DONE;
    default:
      return i ? StrId::STR_SAVED_REVIEW : StrId::STR_HOME_SYNC_NOW;
  }
}
StrId caption(SavedChangesScene s) {
  switch (s) {
    case SavedChangesScene::ResetConfirm:
      return StrId::STR_SAVED_YOUR_CHOICE;
    case SavedChangesScene::ResetFailed:
      return StrId::STR_SAVED_ATTENTION;
    case SavedChangesScene::Near:
    case SavedChangesScene::Downgrade:
      return StrId::STR_SAVED_BEFORE;
    case SavedChangesScene::Full:
      return StrId::STR_SAVED_ATTENTION;
    case SavedChangesScene::Checking:
      return StrId::STR_SAVED_NEXT_STEPS;
    default:
      return StrId::STR_ACCOUNT_READY;
  }
}
class SavedChangesActivity final : public Activity {
  Library& library;
  SavedChangesController controller;
  SavedChangesScene initial;
  uint8_t focus = 0;
  bool wasReading = true, savedBooksOpened = false;
  kit::Frame frame() const { return kit::settingsFrame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()); }
  kit::Flow savedFlow() const {
    return kit::flow(renderer, frame(), I18N.get(title(controller.scene())), I18N.get(body(controller.scene())),
                     rows());
  }
  int titleTop() const { return savedFlow().titleY; }
  int bodyTop() const { return savedFlow().bodyY; }
  int rowsTop() const { return savedFlow().rowsY; }
  int rows() const {
    return controller.scene() == SavedChangesScene::Status      ? 2
           : controller.scene() == SavedChangesScene::Recovered ? 1
                                                                : 0;
  }
  TouchActionButtons::Layout actionLayout() const {
    const auto f = frame();
    return f.actions(savedFlow().actionsY, controller.actions());
  }

 public:
  SavedChangesActivity(GfxRenderer& renderer, MappedInputManager& input, Library& library, SavedChangesScene initial)
      : Activity("SavedChanges", renderer, input), library(library), controller(library), initial(initial) {}
  void onEnter() override {
    Activity::onEnter();
    // Reuse #112's non-reading ownership after X3 replaces Home. Never
    // admit over a retained reader anywhere on the ActivityManager stack.
    wasReading = networkAdmission().isReading();
    setNetworkReading(activityManager.isReaderActivity() || !installNetworkMemory());
    controller.enterSaved(initial);
    // A deferred request can already be Checking when the panel reopens.
    // Finish that paint before the next main loop can readmit its worker.
    if (controller.scene() == SavedChangesScene::Checking)
      activityManager.requestUpdateAndWait();
    else
      requestUpdate();
  }
  void onExit() override {
    controller.back();
    setNetworkReading(wasReading);
#ifdef SIMULATOR
    for (auto& target : targets) target = Rect{};
#endif
    Activity::onExit();
  }
  void loop() override {
    if (!networkDisplayReady()) {
      // Retire now; ActivityManager retains navigation until the admitted
      // worker has drained and C3's sole framebuffer is restored.
      if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
        RenderLock lock;
        controller.back();
        activityManager.popActivity();
      }
      return;
    }
    RenderLock lock;
    const auto previous = controller.scene();
    bool changed = controller.pollSaved();
    if (previous != controller.scene()) focus = 0;
    if (controller.takeSavedAccount()) {
      showServiceChoice(renderer, mappedInput, library);
      return;
    }
    if (focus >= controller.actions()) focus = 0;
    int x = 0, y = 0;
    const bool tapped = mappedInput.wasScreenTapped(x, y);
    const auto back = frame().back();
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
        (tapped && x >= back.x && x < back.x + back.width && y >= back.y && y < back.y + back.height))
      controller.back();
    else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down)) ||
             mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
      focus = (focus + 1) % controller.actions();
      changed = true;
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      controller.activateSaved(focus);
      changed = true;
    } else if (tapped) {
      const int choice = TouchActionButtons::indexAt(actionLayout(), x, y);
      if (choice >= 0) {
        controller.activateSaved(choice);
        changed = true;
      }
    }
    if (!controller.live() && controller.savedBooksRequested() && !savedBooksOpened) {
      CatalogRoute route;
      route.destination = CatalogDestination::BookList;
      route.source = WindowSource::OnDevice;
      std::snprintf(route.caption.data(), route.caption.size(), "%s", tr(STR_SAVED_USE_BOOKS));
      auto books = createCatalogScreen(renderer, mappedInput, library, route);
      if (books) {
        savedBooksOpened = true;
        activityManager.pushActivity(std::move(books));
      } else {
        LOG_ERR("BSQ", "Cannot open saved books");
        activityManager.popActivity();
      }
    } else if (!controller.live())
      activityManager.popActivity();
    else if (changed) {
      if (controller.scene() == SavedChangesScene::Checking) {
        // Paint before next main-loop admission can lend C3's only framebuffer.
        lock.unlock();
        activityManager.requestUpdateAndWait();
      } else
        requestUpdate();
    }
  }
  void paintFrame() {
    renderer.clearScreen();
    const auto f = frame();
    const auto c = f.content();
    const auto scene = controller.scene();
    kit::header(renderer, f, tr(STR_SAVED_SUBTITLE));
    kit::section(renderer, f, Rect{c.x, c.y, c.width, f.unit(16)}, I18N.get(caption(scene)));
    kit::paragraph(renderer, f, Rect{c.x, titleTop(), c.width, f.unit(150)}, I18N.get(title(scene)), kit::Type::Title);
    kit::paragraph(renderer, f, Rect{c.x, bodyTop(), c.width, f.unit(180)}, I18N.get(body(scene)));
    for (int i = 0; i < rows(); ++i) {
      char count[16];
      if (controller.view().state == SavedChangesState::Unavailable)
        std::snprintf(count, sizeof(count), "%s", tr(STR_HOME_UNAVAILABLE));
      else
        std::snprintf(count, sizeof(count), "%lu",
                      static_cast<unsigned long>(i ? controller.view().review : controller.view().waiting));
      const char* text = I18N.get(i ? StrId::STR_SAVED_NEEDS_REVIEW : StrId::STR_SAVED_WAITING);
      char numbered[96];
      if (f.textDevice) {
        std::snprintf(numbered, sizeof(numbered), tr(STR_REMINDER_NUMBERED_FORMAT), i + 1, text);
        text = numbered;
      }
      kit::row(renderer, f, f.row(rowsTop() + i * f.unit(62)), text, count);
    }
    const char* labels[] = {I18N.get(label(scene, 0)), I18N.get(label(scene, 1))};
    const auto controls = actionLayout();
    kit::drawActions(renderer, f, controls, labels, 0, mappedInput.hasTouch() ? -1 : focus,
                     kit::ActionAlignment::DeviceDefault, true);
    kit::footer(renderer, f, tr(STR_SAVED_CHANGES), f.touch ? nullptr : tr(STR_SAVED_BUTTON_HINT));
#ifdef SIMULATOR
    ++paints;
    paintedScene = scene;
    targets[0] = f.back();
    for (uint8_t i = 0; i < controller.actions(); ++i) targets[i + 1] = controls.buttons[i];
#endif
  }
  void render(RenderLock&&) override {
    if (!controller.live()) return;
    renderer.setRenderMode(GfxRenderer::BW);
    paintFrame();
    if (!rows() || !renderer.supportsTextGrayscale()) {
      renderer.displayBuffer(HalDisplay::FAST_REFRESH);
      return;
    }
    // Lighten only the existing row rules through the renderer's native gray
    // overlay contract. Replay the cheap BW scene; no second framebuffer,
    // payload scratch, task or heap allocation is introduced.
    renderer.displayGrayscaleBase(HalDisplay::HALF_REFRESH);
    const auto f = frame();
    for (const auto mode : {GfxRenderer::GRAYSCALE_LSB, GfxRenderer::GRAYSCALE_MSB}) {
      renderer.clearScreen(0x00);
      renderer.setRenderMode(mode);
      const auto pixel = grayPlanePixel(2, mode == GfxRenderer::GRAYSCALE_MSB, renderer.grayPlanesAreAbsolute());
      if (pixel.write)
        for (int i = 0; i < rows(); ++i) {
          const auto r = f.row(rowsTop() + i * f.unit(62));
          renderer.drawLine(r.x, r.y + r.height - 1, r.x + r.width - 1, r.y + r.height - 1, pixel.black);
        }
      if (mode == GfxRenderer::GRAYSCALE_LSB)
        renderer.copyGrayscaleLsbBuffers();
      else
        renderer.copyGrayscaleMsbBuffers();
    }
    renderer.displayGrayBuffer();
    renderer.setRenderMode(GfxRenderer::BW);
    paintFrame();
    renderer.cleanupGrayscaleWithFrameBuffer();
  }
};
static_assert(sizeof(SavedChangesActivity) <= 384);
}  // namespace
void showSavedChanges(GfxRenderer& renderer, MappedInputManager& input, Library& library, SavedChangesScene initial) {
  // ActivityManager owns one bounded screen/controller allocation, no task,
  // payload scratch or framebuffer; stack lifetime cannot span activity changes.
  auto screen = makeUniqueNoThrow<SavedChangesActivity>(renderer, input, library, initial);
  if (!screen) {
    LOG_ERR("BSQ", "Cannot allocate saved changes screen (%u bytes)", unsigned(sizeof(SavedChangesActivity)));
    return;
  }
  activityManager.pushActivity(std::move(screen));
}
#ifdef SIMULATOR
uint32_t savedChangesPaints() { return paints; }
SavedChangesScene savedChangesScene() { return paintedScene; }
bool savedChangesControlCenter(uint8_t i, int& x, int& y) {
  RenderLock lock;
  if (i >= 3 || targets[i].width <= 0) return false;
  x = targets[i].x + targets[i].width / 2;
  y = targets[i].y + targets[i].height / 2;
  return true;
}
#endif
}  // namespace booksync
