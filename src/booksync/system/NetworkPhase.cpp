// SPDX-License-Identifier: GPL-3.0-or-later
#include "NetworkPhase.h"

#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <Logging.h>
#include <WiFi.h>

#include "Worker.h"
#include "activities/Activity.h"
#include "booksync/services/LocalLibrary.h"
#ifndef SIMULATOR
#include <HalSyncNetwork.h>

#include "Tailnet.h"
#endif
extern FontCacheManager fontCacheManager;
extern GfxRenderer renderer;
namespace booksync {
namespace {
unsigned foregroundOwners = 0;
MemorySnapshot memory(void*) { return memorySnapshot(); }
bool park(void*) {
  RenderLock lock;
#ifdef SIMULATOR
  // The pinned emulator supplies its own HAL; keep its storage and test faults
  // through AdmissionPorts rather than editing the simulator dependency.
  return true;
#else
  reportMemory("display before park");
  // C3 cannot render while the worker borrows its sole framebuffer. Retaining
  // regenerable glyph caches through that interval only competes with I/O.
  fontCacheManager.releaseSdFontCaches();
  activityManager.parkNetworkCaches();
  parkLocalLibrary();
  // Shared TCP/IP/event tasks survive Wi-Fi OFF. Allocate them before releasing
  // the framebuffer, so they cannot split its otherwise reusable heap block.
  if (!HalSyncNetwork::prepareControl()) {
    restoreLocalLibrary();
    activityManager.restoreNetworkCaches();
    LOG_ERR("ADMISSION", "Network control preparation failed");
    return false;
  }
  // The first radio session after boot leaves small driver controls alive past
  // Wi-Fi OFF. Created inside the lent framebuffer extent they split it, and
  // the returning framebuffer can leave Home below the contiguous floor.
  // Create them now, through the prepared lease's named warm-up path, so they
  // land outside the extent. Only network sessions reach here; once per boot.
  const auto warmup = tailnet_service_begin_warmup();
  const bool warmed = warmup.epoch && HalSyncNetwork::warmRadioControls();
  tailnet_service_end_warmup(warmup);
  if (!warmed) {
    restoreLocalLibrary();
    activityManager.restoreNetworkCaches();
    LOG_ERR("ADMISSION", "Radio control warm-up failed");
    return false;
  }
  // A later lazy-worker admission can be the first Tailnet flag lookup.
  // Prime its persistent NVS controls while the framebuffer still owns its
  // extent; an unrelated Wi-Fi event must not move that first use into it.
  (void)tailnet_enabled();
  (void)tailnet_joined();
  const bool released = display.releaseNetworkBuffers();
  if (released) renderer.detachFrameBufferBinding();
  if (!released) {
    restoreLocalLibrary();
    activityManager.restoreNetworkCaches();
  }
  reportMemory("display parked");
  return released;
#endif
}
bool restore(void*) {
  RenderLock lock;
  bool deferred = false;
#ifdef SIMULATOR
  display.clearScreen();
  const bool ready = true;
#else
  size_t reserve = 0;
  bool lent = false;
#if !FREEINK_FB_PSRAM
  // Wi-Fi OFF can return before deferred socket/radio frees coalesce. Taking
  // the framebuffer from that temporary extent can strand Home's next owner
  // below the existing contiguous-memory floor. Reserve that separate extent
  // during frame placement; never require both to fit in the same free block.
  if (!display.getFrameBuffer()) {
    lent = true;
    const auto heap = memorySnapshot();
    const size_t frame = display.getBufferSize();
    reserve = Admission::minimumLargest;
    if (heap.internalFree < frame + Admission::minimumFree + reserve || heap.internalLargest < frame) return false;
  }
#endif
  // The extent was lent after prepareControl started lwIP; its cyclic timers
  // must not be inside it when the frame is placed again.
  const auto reclaim = [&] { return display.restoreNetworkBuffers(reserve, &deferred); };
  const bool restored = lent ? HalSyncNetwork::reclaimOutsideTimers(reclaim) : reclaim();
  const bool ready = restored && renderer.restoreFrameBufferBinding();
#endif
  if (ready) {
    reportMemory("display restored");
    restoreLocalLibrary();
    activityManager.restoreNetworkCaches();
    activityManager.requestUpdate();
  } else if (!deferred)
    LOG_ERR("ADMISSION", "Framebuffer restore deferred; display remains leased");
  return ready;
}
bool stop(void*) {
  if (!pollNetworkWorker()) return false;
#ifndef SIMULATOR
  if (!tailnet_service_stop_and_wait(100)) return false;
#endif
  // No Wi-Fi teardown under live MicroLink tasks. The esp_wifi_stop wrap also
  // checks transport shutdown; false leaves phase/display ownership intact.
  if (!WiFi.mode(WIFI_OFF)) {
    LOG_ERR("ADMISSION", "Wi-Fi teardown incomplete");
    return false;
  }
#ifdef SIMULATOR
  return true;
#else
  // Dead TCP state and its timer must be gone before the frame is reclaimed.
  return HalSyncNetwork::releaseTcp();
#endif
}
}  // namespace
Admission& networkAdmission() {
#if FREEINK_FB_PSRAM
  constexpr bool needsDisplay = false;
#else
  constexpr bool needsDisplay = true;
#endif
  static Admission admission({nullptr, memory, park, restore, stop}, needsDisplay);
  return admission;
}
bool acquireForegroundNetwork(tailnet_service_job_t job) {
  auto& admission = networkAdmission();
  if (foregroundOwners) {
    if (!admission.permitted() || admission.finishing()) {
      LOG_ERR("ADMISSION", "Foreground service %u cannot share a revoked/draining lease", unsigned(job));
      return false;
    }
  } else {
    const auto result = admission.begin(job, false);
    if (result != AdmissionResult::Admitted) {
      LOG_ERR("ADMISSION", "Foreground service %u refused: %u", unsigned(job), unsigned(result));
      return false;
    }
  }
  ++foregroundOwners;
  return true;
}
void releaseForegroundNetwork() {
  if (foregroundOwners && --foregroundOwners == 0) networkAdmission().finish();
}
bool foregroundNetworkActive() { return foregroundOwners != 0; }
void setNetworkReading(bool reading) { networkAdmission().setReading(reading); }
bool networkTunnelConnecting() {
#ifdef SIMULATOR
  return false;
#else
  return tailnet_session_connecting();
#endif
}
bool prepareNetworkServer(const char* origin) {
#ifdef SIMULATOR
  return origin && *origin && networkAdmission().permitted();
#else
  return networkAdmission().permitted() && tailnet_prepare_http(origin) && networkAdmission().permitted();
#endif
}
uint32_t networkTunnelUnreachable() {
#ifdef SIMULATOR
  return 0;
#else
  return tailnet_unreachable_count();
#endif
}
bool networkDisplayReady() { return networkAdmission().displayReady(); }
void networkAdmissionTick() {
  pollNetworkWorker();
  if (networkAdmission().finishing()) networkAdmission().finish();
}
}  // namespace booksync
