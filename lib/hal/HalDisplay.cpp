#include <HalDisplay.h>
#include <HalGPIO.h>
#include <Logging.h>
#include <Memory.h>
#include <XteinkDetect.h>

#include "HalSpiBus.h"
#include "LentRange.h"

namespace {
// Some SDK revisions omit the optional Quick Resume baseline restore API.
// Keep this check dependent on the display type so those revisions still build.
template <typename Display>
bool restoreVisibleFrameIfSupported(Display& display) {
  if constexpr (requires { display.restoreVisibleFrame(); }) {
    return display.restoreVisibleFrame();
  }
  // Older SDK revisions rely on the normal wake refresh instead.
  return false;
}

template <typename Display>
void setReaderRefreshIfSupported(Display& display, bool reading) {
  if constexpr (requires { display.setReaderRefresh(reading); }) display.setReaderRefresh(reading);
}

template <typename Display>
bool retainedGrayscaleOverlayIfSupported(Display& display, uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                                         bool restore) {
  if constexpr (requires { display.displayRetainedGrayscaleOverlay(x, y, width, height, restore); }) {
    return display.displayRetainedGrayscaleOverlay(x, y, width, height, restore);
  }
  return false;
}
}  // namespace

// Global HalDisplay instance
HalDisplay display;

#define SD_SPI_MISO 7

HalDisplay::HalDisplay() : einkDisplay(EPD_SCLK, EPD_MOSI, EPD_CS, EPD_DC, EPD_RST, EPD_BUSY) {}

HalDisplay::~HalDisplay() {}

void HalDisplay::startBegin() {
#if !defined(SIMULATOR) && FREEINK_DEVICE_X4PRO
  if (hardwareReady || beginDone) return;
  beginDone = xSemaphoreCreateBinaryStatic(&beginDoneStorage);
  // Initialization uses a temporary 6 KiB stack; it is returned before rendering.
  if (xTaskCreate(
          [](void* context) {
            auto* self = static_cast<HalDisplay*>(context);
            self->beginHardware();
            xSemaphoreGive(self->beginDone);
            vTaskDelete(nullptr);
          },
          "displayInit", 6144, this, 1, nullptr) != pdPASS) {
    beginDone = nullptr;
    LOG_ERR("HAL", "Display init task unavailable; using synchronous startup");
  }
#endif
}

void HalDisplay::beginHardware() {
  HalSpiBus::Lock spiLock;
#if !defined(SIMULATOR) && !FREEINK_MCU_C3
  freeink::applyXteinkDisplayController();
#endif
  if (gpio.deviceIsX3()) einkDisplay.setDisplayX3();
  einkDisplay.begin();
  hardwareReady = true;
}

void HalDisplay::begin(bool seamless) {
#ifndef SIMULATOR
  if (beginDone) {
    xSemaphoreTake(beginDone, portMAX_DELAY);
    beginDone = nullptr;
  }
#endif
  if (!hardwareReady) beginHardware();
  HalSpiBus::Lock spiLock;
  if (seamless) {
    // Defuse the SDK's X3 _x3InitialFullSyncsRemaining counter (no-op on X4)
    // so the first paint isn't promoted to FULL (~770ms). Skips the wakeup-
    // gated requestResync() below for the same reason.
    einkDisplay.skipInitialResync();
    return;
  }
  // Request resync after specific wakeup events to ensure clean display state.
  const auto wakeupReason = gpio.getWakeupReason();
  if (wakeupReason == HalGPIO::WakeupReason::PowerButton || wakeupReason == HalGPIO::WakeupReason::AfterFlash ||
      wakeupReason == HalGPIO::WakeupReason::Other) {
    einkDisplay.requestResync();
  }
}

void HalDisplay::clearScreen(uint8_t color) const { einkDisplay.clearScreen(color); }

void HalDisplay::drawImage(const uint8_t* imageData, uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                           bool fromProgmem) const {
  einkDisplay.drawImage(imageData, x, y, w, h, fromProgmem);
}

void HalDisplay::drawImageTransparent(const uint8_t* imageData, uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                                      bool fromProgmem) const {
  einkDisplay.drawImageTransparent(imageData, x, y, w, h, fromProgmem);
}

EInkDisplay::RefreshMode convertRefreshMode(HalDisplay::RefreshMode mode) {
  switch (mode) {
    case HalDisplay::FULL_REFRESH:
      return EInkDisplay::FULL_REFRESH;
    case HalDisplay::HALF_REFRESH:
      return EInkDisplay::HALF_REFRESH;
    case HalDisplay::FAST_REFRESH:
    default:
      return EInkDisplay::FAST_REFRESH;
  }
}

HalDisplay::PanelClock HalDisplay::panelClock;

namespace {
// Times one blocking panel call. The bus lock is taken inside the scope so
// time spent waiting for SD/radio users of the shared bus is reported too.
class PanelCall {
 public:
  PanelCall() : started(millis()) {}
  void busAcquired() { HalDisplay::panelClock.busWaitMs.fetch_add(millis() - started, std::memory_order_relaxed); }
  ~PanelCall() {
    HalDisplay::panelClock.calls.fetch_add(1, std::memory_order_relaxed);
    HalDisplay::panelClock.ms.fetch_add(millis() - started, std::memory_order_relaxed);
  }

 private:
  uint32_t started;
};
}  // namespace

void HalDisplay::displayBuffer(HalDisplay::RefreshMode mode, bool turnOffScreen) {
  PanelCall clock;
  HalSpiBus::Lock spiLock;
  clock.busAcquired();

  if (gpio.deviceIsX3() && mode == RefreshMode::HALF_REFRESH) {
    einkDisplay.requestResync(1);
  }

  einkDisplay.displayBuffer(convertRefreshMode(mode), turnOffScreen);
}

void HalDisplay::setInverted(bool inverted) {
  HalSpiBus::Lock spiLock;
  einkDisplay.setInverted(inverted);
}

bool HalDisplay::restoreVisibleFrame() {
#ifdef SIMULATOR
  return false;
#else
  HalSpiBus::Lock spiLock;
  return restoreVisibleFrameIfSupported(einkDisplay);
#endif
}

void HalDisplay::displayBufferAsync(HalDisplay::RefreshMode mode) {
  if (gpio.deviceIsX3() && mode == RefreshMode::HALF_REFRESH) {
    einkDisplay.requestResync(1);
  }

  einkDisplay.displayBufferAsyncNoShadow(convertRefreshMode(mode));
}

void HalDisplay::waitRefreshComplete() {
  PanelCall clock;
  einkDisplay.waitRefreshComplete();
}
#if FREEINK_DEVICE_PICCO
void HalDisplay::powerOffBetweenFrames() { einkDisplay.powerOffBetweenFrames(); }
#endif

bool HalDisplay::supportsAsyncRefresh() const { return einkDisplay.supportsAsyncRefresh(); }

HalDisplay::GrayscaleCapabilities HalDisplay::grayscaleCapabilities(GrayscaleMode mode) const {
  return einkDisplay.grayscaleCapabilities(mode);
}

bool HalDisplay::supportsAsyncGrayscaleBase() const { return grayscaleCapabilities().asyncBase; }

bool HalDisplay::displayGrayscaleBase(GrayscaleMode mode, RefreshMode fallback, bool turnOffScreen) {
  PanelCall clock;
  HalSpiBus::Lock spiLock;
  clock.busAcquired();
  if (gpio.deviceIsX3() && fallback == HALF_REFRESH) einkDisplay.requestResync(1);
  return einkDisplay.displayGrayscaleBase(mode, convertRefreshMode(fallback), turnOffScreen);
}

void HalDisplay::refreshDisplay(HalDisplay::RefreshMode mode, bool turnOffScreen) {
  PanelCall clock;
  HalSpiBus::Lock spiLock;
  clock.busAcquired();

  if (gpio.deviceIsX3() && mode == RefreshMode::HALF_REFRESH) {
    einkDisplay.requestResync(1);
  }

  einkDisplay.refreshDisplay(convertRefreshMode(mode), turnOffScreen);
}

void HalDisplay::setReaderRefresh(bool reading) {
#ifndef SIMULATOR
  // Drivers without reader-specific waveforms ignore the hint.
  setReaderRefreshIfSupported(einkDisplay, reading);
#else
  (void)reading;
#endif
}

void HalDisplay::setOverlayFullTone(bool fullTone) { einkDisplay.setOverlayFullTone(fullTone); }

bool HalDisplay::displayRetainedGrayscaleOverlay(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                                                 bool restore) {
  HalSpiBus::Lock spiLock;
  return retainedGrayscaleOverlayIfSupported(einkDisplay, x, y, width, height, restore);
}

bool HalDisplay::isInverted() const { return einkDisplay.isInverted(); }

void HalDisplay::deepSleep() {
  HalSpiBus::Lock spiLock;
  einkDisplay.deepSleep();
}

uint8_t* HalDisplay::getFrameBuffer() const { return einkDisplay.getFrameBuffer(); }

uint8_t* HalDisplay::lendFrameBufferStorage(uint32_t* sizeOut) { return einkDisplay.lendBuildStorage(sizeOut); }

void HalDisplay::returnFrameBufferStorage() { einkDisplay.returnBuildStorage(); }

void HalDisplay::copyGrayscaleBuffers(const uint8_t* lsbBuffer, const uint8_t* msbBuffer) {
  einkDisplay.copyGrayscaleBuffers(lsbBuffer, msbBuffer);
}

void HalDisplay::displayGrayscaleBase(RefreshMode fallback, bool turnOffScreen) {
  // X3: a HALF or FULL fallback means the caller wants a clean base (e.g. the
  // sleep cover, a full-screen swap from arbitrary prior content). Without
  // this, the X3 grayscale base takes its gentle differential happy path and
  // the prior home/reader frame ghosts through the soft aa_pre_bw_mid
  // waveform. Forcing a resync makes displayGrayscaleBase clear first,
  // matching displayBuffer(HALF)/displayBuffer(FULL).
  PanelCall clock;
  if (gpio.deviceIsX3() && fallback != RefreshMode::FAST_REFRESH) {
    einkDisplay.requestResync(1);
  }

  einkDisplay.displayGrayscaleBase(convertRefreshMode(fallback), turnOffScreen);
}

void HalDisplay::preconditionGrayscale() { einkDisplay.preconditionGrayscale(); }

void HalDisplay::preconditionGrayscale(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
  einkDisplay.preconditionGrayscale(x, y, w, h);
}

void HalDisplay::copyGrayscaleLsbBuffers(const uint8_t* lsbBuffer) { einkDisplay.copyGrayscaleLsbBuffers(lsbBuffer); }

void HalDisplay::copyGrayscaleMsbBuffers(const uint8_t* msbBuffer) { einkDisplay.copyGrayscaleMsbBuffers(msbBuffer); }

void HalDisplay::cleanupGrayscaleBuffers(const uint8_t* bwBuffer) { einkDisplay.cleanupGrayscaleBuffers(bwBuffer); }

void HalDisplay::displayGrayBuffer(bool turnOffScreen) {
  PanelCall clock;
  HalSpiBus::Lock spiLock;
  clock.busAcquired();
  einkDisplay.displayGrayBuffer(turnOffScreen);
}

void HalDisplay::writeGrayscalePlaneStrip(bool lsbPlane, const uint8_t* rows, uint16_t yStart, uint16_t numRows) {
  HalSpiBus::Lock spiLock;
  einkDisplay.writeGrayscalePlaneStrip(lsbPlane ? EInkDisplay::GRAY_PLANE_LSB : EInkDisplay::GRAY_PLANE_MSB, rows,
                                       yStart, numRows);
}

bool HalDisplay::shouldSkipImageBlanking() const {
  // CrossInk's extra white-image pass is redundant on UC8179. Its driver
  // always supports async display; the existing query also excludes inverted
  // output, a pending inversion transition, and an uninitialized driver.
  return BoardConfig::ACTIVE.displayController == BoardConfig::DisplayController::UC8179 &&
         einkDisplay.supportsAsyncRefresh();
}

bool HalDisplay::supportsStripGrayscale() const { return einkDisplay.supportsStripGrayscale(); }

const char* HalDisplay::getControllerName() const { return einkDisplay.getControllerName(); }

const char* HalDisplay::getPanelName() const { return einkDisplay.getPanelName(); }

uint16_t HalDisplay::getDisplayWidth() const { return einkDisplay.getDisplayWidth(); }

uint16_t HalDisplay::getDisplayHeight() const { return einkDisplay.getDisplayHeight(); }

uint16_t HalDisplay::getDisplayWidthBytes() const { return einkDisplay.getDisplayWidthBytes(); }

uint32_t HalDisplay::getBufferSize() const { return einkDisplay.getBufferSize(); }

bool HalDisplay::supportsDeferredGrayscaleBase() const {
#ifdef SIMULATOR
  return false;
#else
  return einkDisplay.supportsDeferredGrayscaleBase();
#endif
}

bool HalDisplay::displayGrayscaleBaseAsync(RefreshMode fallback) {
#ifdef SIMULATOR
  displayGrayscaleBase(fallback);
  return false;
#else
  HalSpiBus::Lock spiLock;
  return einkDisplay.displayGrayscaleBaseAsync(convertRefreshMode(fallback));
#endif
}

void HalDisplay::controllerIdle() {
#ifndef SIMULATOR
  HalSpiBus::Lock spiLock;
  einkDisplay.controllerIdle();
#endif
}

// C3 admission uses the pinned SDK's existing buffer lifecycle, never a second
// framebuffer. A native simulator retains its stub buffer; faults use fake HAL.
bool HalDisplay::releaseNetworkBuffers() {
#ifndef SIMULATOR
  HalSpiBus::Lock spiLock;
  if (!einkDisplay.getFrameBuffer()) {
    LOG_ERR("DISPLAY", "Network phase cannot claim an unavailable framebuffer");
    return false;
  }
  einkDisplay.waitRefreshComplete();
#if !FREEINK_FB_PSRAM
  // Remember the extent so its return can prove nothing outlived the session.
  LentRange::lend(einkDisplay.getFrameBuffer(), einkDisplay.getBufferSize());
#endif
  einkDisplay.releaseBuffers();
  return einkDisplay.getFrameBuffer() == nullptr;
#else
  return true;
#endif
}
bool HalDisplay::restoreNetworkBuffers(size_t reserveInternalBytes, bool* deferred) {
  if (deferred) *deferred = false;
#ifndef SIMULATOR
  HalSpiBus::Lock spiLock;
#if !FREEINK_FB_PSRAM
  // Every network-session owner has freed or was created before the lend:
  // the freed framebuffer extent must still be one free block. Checked before
  // the temporary reserve below can take part of it. A survivor is logged by
  // address and size; the frame is still restored.
  if (!einkDisplay.getFrameBuffer()) (void)LentRange::verifyReturn();
  HeapByteBuffer reserve;
  if (!einkDisplay.getFrameBuffer() && reserveInternalBytes) {
    // A heap reservation proves two separate extents can coexist. Requiring
    // frame + reserve in one block unnecessarily rejects fragmented heaps.
    // This short-lived owner is not another frame or payload buffer; stack or
    // static storage cannot reserve the internal heap used by foreground owners.
    if (byteHeapSnapshot(MemoryPool::Internal).largest < reserveInternalBytes) {
      if (deferred) *deferred = true;
      return false;
    }
    reserve = makeInternalByteBufferNoThrow(reserveInternalBytes);
    if (!reserve) {
      LOG_ERR("DISPLAY", "Foreground heap reservation failed");
      return false;
    }
    if (byteHeapSnapshot(MemoryPool::Internal).largest < getBufferSize()) {
      if (deferred) *deferred = true;
      return false;
    }
  }
#else
  (void)reserveInternalBytes;
#endif
  const bool restored = einkDisplay.reallocBuffers();
  if (restored) LentRange::forget();
  return restored;
#else
  (void)reserveInternalBytes;
  clearScreen();
  return true;
#endif
}
