// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>

#include <cinttypes>

#include "../../../../lib/hal/HalTransferMetrics.h"

namespace booksync::server {
// One current-phase snapshot, not a library-sized or per-phase RAM table.
// Inclusive HAL time can overlap HTTP/CPU and must not be added to them.
class RefreshLedger {
#if BOOKSYNC_REFRESH_PROFILE
  hal_transfer_metrics::Snapshot before_{};
  uint64_t at_ = 0;
  uint32_t cpuAt_ = 0;
  unsigned phase_ = 0;
  bool active_ = false;
  static uint32_t cpuNow() { return hal_transfer_metrics::taskCpuMicros(); }
  void report() {
    using namespace hal_transfer_metrics;
    const auto after = snapshot();
    const auto cpu = cpuNow();
    LOG_INF("BSS", "R012 phase=%u us=%" PRIu64 " cpuUs=%u httpUs=%" PRIu64 " requests=%" PRIu64 " received=%" PRIu64,
            phase_, now() - at_, uint32_t(cpu - cpuAt_), after.httpUs - before_.httpUs,
            after.calls[unsigned(Kind::Http)] - before_.calls[unsigned(Kind::Http)],
            after.receivedBytes - before_.receivedBytes);
    LOG_INF("BSS", "RHT12 phase=%u connections=%" PRIu64 " handshakes=%" PRIu64, phase_,
            after.connections - before_.connections, after.handshakes - before_.handshakes);
    LOG_INF("BSS",
            "RIO12 phase=%u halUs=%" PRIu64 " reads=%" PRIu64 " readBytes=%" PRIu64 " writes=%" PRIu64
            " writeBytes=%" PRIu64,
            phase_, after.storageUs - before_.storageUs,
            after.calls[unsigned(Kind::Read)] - before_.calls[unsigned(Kind::Read)],
            after.readBytes - before_.readBytes,
            after.calls[unsigned(Kind::Write)] - before_.calls[unsigned(Kind::Write)],
            after.writeBytes - before_.writeBytes);
    LOG_INF("BSS",
            "RFS12 phase=%u opens=%" PRIu64 " metadata=%" PRIu64 " seeks=%" PRIu64 " closes=%" PRIu64 " syncs=%" PRIu64,
            phase_, after.calls[unsigned(Kind::Open)] - before_.calls[unsigned(Kind::Open)],
            after.calls[unsigned(Kind::Metadata)] - before_.calls[unsigned(Kind::Metadata)],
            after.calls[unsigned(Kind::Seek)] - before_.calls[unsigned(Kind::Seek)],
            after.calls[unsigned(Kind::Close)] - before_.calls[unsigned(Kind::Close)],
            after.calls[unsigned(Kind::Sync)] - before_.calls[unsigned(Kind::Sync)]);
  }
#endif
 public:
  void begin() {
#if BOOKSYNC_REFRESH_PROFILE
    before_ = hal_transfer_metrics::snapshot();
    at_ = hal_transfer_metrics::now();
    cpuAt_ = cpuNow();
    phase_ = 0;
    active_ = true;
#endif
  }
  void phase(unsigned next) {
#if BOOKSYNC_REFRESH_PROFILE
    if (active_ && phase_ == next) return;
    if (active_) report();
    before_ = hal_transfer_metrics::snapshot();
    at_ = hal_transfer_metrics::now();
    cpuAt_ = cpuNow();
    phase_ = next;
#else
    (void)next;
#endif
  }
  void finish() {
#if BOOKSYNC_REFRESH_PROFILE
    if (active_) report();
    active_ = false;
#endif
  }
};
}  // namespace booksync::server
