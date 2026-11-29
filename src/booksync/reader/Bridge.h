// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>

#include "Capture.h"
#include "PageCapture.h"
struct ReadingStatsDateTime;
namespace ReadingSessionJournal {
struct Record;
}
namespace booksync::reader {
using CaptureEntropy = bool (*)(uint8_t*, size_t, void*);
// Main-loop publication after account fencing/join. Empty scope disables binding.
void setCaptureContext(storage::ScopeView, CaptureEntropy = nullptr, void* = nullptr);
// Sole worker only, with readers excluded; returns the producer's exact object
// so its cached sequence/capacity cannot drift after archival retirement.
storage::LifecycleJournal* capturedJournal();
// Engine integration only. All methods run on the main task with rendering
// excluded. No subscriptions, network, native file mutations or presentation.
class Bridge {
 public:
  Bridge();
  ~Bridge();
  static uint32_t nativeCreationTime(std::string_view, std::string_view);
  static bool issueNativeIdentity(std::string_view, std::string_view, uint8_t*, size_t);
  uint64_t nativeOpen() const { return capture_.id(); }
  const Sample& lastObservation() const { return capture_.lastSample(); }
  void open(std::string_view path, uint16_t format);
  void startPage(const ReadingStatsDateTime&, uint8_t utcOffset, uint32_t spine, uint32_t page, uint32_t pages,
                 uint32_t fraction, uint32_t scale);
  bool needsPageLocation(uint32_t spine, uint32_t page, uint32_t pages) const {
    return pages_.needsLocation(spine, page, pages);
  }
  void locatePage(uint32_t spine, uint32_t page, uint32_t pages, uint32_t fraction, uint32_t scale, uint32_t offset = 0,
                  bool hasOffset = false) {
    pages_.locate(spine, page, pages, fraction, scale, offset, hasOffset);
  }
  void acceptPage(const ReadingStatsDateTime&, uint8_t utcOffset, uint32_t seconds);
  void observeSession(const ReadingSessionJournal::Record& record);
  // Sleep flushes native progress without necessarily changing live coordinates.
  // Refresh its two bounded raw slots even when the ordinary observation dedupes.
  void observe(Sample sample, const std::string& cache, bool closed = false, bool refreshNative = false);
  // Exact, bounded native artifact snapshot. Parts reference the first journal
  // ID; only a terminal part makes a complete snapshot. Native files stay owned
  // by CrossInk. Empty bytes are a deletion observation, never an empty import.
  static storage::JournalResult artifact(std::string_view kind, std::string_view book, const char* path,
                                         bool deleted = false);

 private:
  Capture capture_;
  PageCapture pages_;
  uint8_t pageOffset_ = 255;
  uint32_t pageBegin_ = 0;
  // All three native call sites pass their owned book's stable getPath() value.
  // The reader destroys this bridge before releasing that book object.
  std::string_view path_{};
};
}  // namespace booksync::reader
