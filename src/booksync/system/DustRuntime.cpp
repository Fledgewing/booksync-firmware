// SPDX-License-Identifier: GPL-3.0-or-later
#include "DustRuntime.h"

#include <AppCapabilities.h>
#if CROSSINK_APP_CAP_DUST_HISTORY
#include <DeviceSecret.h>
#include <Logging.h>
#include <Memory.h>

#include <cstring>
#include <optional>

#include "activities/RenderLock.h"
#include "booksync/reader/Capture.h"
#include "booksync/services/DownloadJobs.h"
#include "booksync/services/DustCapture.h"
#include "booksync/services/LocalLibrary.h"
#ifndef SIMULATOR
#include <esp_attr.h>
#include <esp_system.h>
#endif
namespace booksync {
namespace {
// Optional <=8 KiB cold capture scratch spans Home/reader lifetimes; the shared
// metadata writer stays Root-owned. No startup allocation, new task or PSRAM need.
std::unique_ptr<DustCapture> capture;
storage::LifecycleJournal acquisitions({"/.booksync/dust.journal", "/.booksync/dust.journal.tmp",
                                        "/.booksync/dust.journal.bak"});
DustProof continued{};
bool prepared = false;
#ifndef SIMULATOR
RTC_DATA_ATTR DustSleepProof retained{};
#endif
DustCapture* nativeDustCapture() {
  if (capture) return capture.get();
  std::optional<RenderLock> lock;
  if (!RenderLock::heldByCurrentTask()) lock.emplace();
  const auto recovered =
      Storage.ensureDirectoryExists("/.booksync") ? acquisitions.recover() : storage::JournalResult::IoError;
  capture = makeUniqueNoThrow<DustCapture>(
      acquisitions, [](void*, uint8_t* bytes, size_t n) { return secureRandomBytes(bytes, n); }, nullptr);
  if (!capture) {
    LOG_ERR("BSDU", "Cannot allocate acquisition capture scratch");
    return nullptr;
  }
  if (recovered != storage::JournalResult::Ok) capture->unavailable(recovered);
  if (recovered == storage::JournalResult::Ok && continued.known && !capture->restore(continued))
    LOG_ERR("BSDU", "Retained acquisition session rejected");
  continued = {};
  return capture.get();
}
void nativeOpening(std::string_view path) {
  // Cold untrusted history cannot qualify a file, so ordinary reader opens do
  // no extra I/O until a positive acquisition or trusted continuation exists.
  if (!capture && !continued.known) return;
  if (auto* source = nativeDustCapture()) {
    if (!source->opened(path)) LOG_ERR("BSDU", "Opening revokes local eligibility proof");
    invalidateLocalCapture();
  } else {
    continued.known = false;
    LOG_ERR("BSDU", "Opening could not retain eligibility metadata");
  }
}
void acquired(const DownloadSpec& spec) {
  if (auto* source = nativeDustCapture()) {
    if (!source->acquired(spec)) LOG_ERR("BSDU", "Local acquisition metadata unavailable; downloaded file retained");
    invalidateLocalCapture();
  }
}
}  // namespace
void prepareDustCaptureBoot() {
  if (prepared) return;
  prepared = true;
#ifndef SIMULATOR
  continued = consumeDustSleepProof(retained, esp_reset_reason() == ESP_RST_DEEPSLEEP);
#endif
  reader::nativeOpeningObserved = nativeOpening;
  // Install before reader resume, so even an early opening advances/revokes proof.
  reader::captureChanged = invalidateLocalCapture;
  bindDustSource(nativeDustCapture, nullptr);
  bindNativeAcquisitionCapture(acquired);
}
void captureDustSleep() {
#ifndef SIMULATOR
  retained.marker = 0;
  if (!RenderLock::heldByCurrentTask()) return;
  const auto proof = capture ? capture->proof() : continued;
  if (!proof.known) return;
  retained = makeDustSleepProof(proof);
#endif
}
}  // namespace booksync
#else
namespace booksync {
void prepareDustCaptureBoot() {}
void captureDustSleep() {}
}  // namespace booksync
#endif
