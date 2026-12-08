// SPDX-License-Identifier: GPL-3.0-or-later
#include "DeviceIndex.h"

#include <Logging.h>
#include <Memory.h>
namespace booksync {
bool DeviceIndex::start(IndexSource source, Provenance provenance) {
  if (busy_ || !source.next) return false;
#if defined(ARDUINO_ARCH_ESP32) && FREEINK_FB_PSRAM && !defined(SIMULATOR)
  scratch_.init(MemoryPool::Psram);
#else
  scratch_ = makeUniqueNoThrow<storage::IndexRecord>();
#endif
  if (!scratch_) {
    LOG_ERR("BSI", "Cannot allocate scan record");
    return false;
  }
  if (!index_.begin(provenance)) {
    scratch_.reset();
    return false;
  }
  source_ = source;
  busy_ = true;
  return true;
}
bool DeviceIndex::tick() {
  lastWork_ = 0;
  if (!busy_) return true;
  for (; lastWork_ < Batch; ++lastWork_) {
    const auto step = source_.next(source_.context, *scratch_);
    if (step == ScanStep::End) {
      busy_ = false;
      source_ = {};
      scratch_.reset();
      if (!index_.commit()) return false;
      model_.invalidate(Invalidation::Generation);
      return true;
    }
    if (step == ScanStep::Error || (step == ScanStep::Record && !index_.append(*scratch_))) {
      LOG_ERR("BSI", "Scan stopped; published generation retained");
      cancel();
      return false;
    }
  }
  return true;
}
void DeviceIndex::cancel() {
  index_.cancel();
  busy_ = false;
  source_ = {};
  scratch_.reset();
}
}  // namespace booksync
