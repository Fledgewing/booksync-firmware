// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
namespace booksync {
enum class RefreshStep : uint8_t {
  Idle,
  Preparing,
  Inventory,
  Metadata,
  Reading,
  Finishing,
  Complete,
  Memory,
  Paused,
  Quarantined
};
class RefreshPreparation {
  uint32_t at_ = 0;
  bool restart_ = false, painted_ = false;

 public:
  enum class Action : uint8_t { Wait, Restart, Pause };
  void begin(bool restart, uint32_t now) {
    at_ = now;
    restart_ = restart;
    painted_ = false;
  }
  void painted() { painted_ = true; }
  Action tick(uint32_t now) const {
    return !painted_ || uint32_t(now - at_) < 750 ? Action::Wait : restart_ ? Action::Restart : Action::Pause;
  }
};
struct RefreshView {
  RefreshStep step = RefreshStep::Idle;
  uint32_t done = 0, total = 0, etaSeconds = 0;
  uint8_t percent = 0;
  bool running = false;
};
// Sole worker writes; main/render tasks read coherent scalars without borrowing
// worker state or allocating. Atomic seqlock avoids races on dual-core S3.
class RefreshProgress {
  std::atomic<uint32_t> serial{0}, step{0}, done{0}, total{0}, eta{0}, percent{0}, running{0};
  uint32_t at_ = 0, last_ = 0, total_ = 0;
  RefreshStep phase_ = RefreshStep::Idle;
  float rate_ = 0;
  uint32_t estimate_ = 0;
  uint8_t high_ = 0;

 public:
  void reset() {
    at_ = last_ = total_ = estimate_ = high_ = 0;
    rate_ = 0;
    phase_ = RefreshStep::Idle;
    publish({});
  }
  void seed(uint8_t p) { high_ = std::max(high_, p); }
  void publish(RefreshView value) {
    serial.fetch_add(1);
    step.store(uint32_t(value.step));
    done.store(value.done);
    total.store(value.total);
    eta.store(value.etaSeconds);
    percent.store(value.percent);
    running.store(value.running);
    serial.fetch_add(1);
  }
  void sample(RefreshStep phase, uint32_t n, uint32_t count, uint8_t overall, uint32_t now, bool active = true) {
    if (phase != phase_ || count != total_ || n < last_) {
      phase_ = phase;
      total_ = count;
      last_ = n;
      at_ = now;
      rate_ = 0;
      estimate_ = 0;
    } else if (n > last_ && uint32_t(now - at_) >= 1000) {
      const float next = float(n - last_) / uint32_t(now - at_);
      rate_ = rate_ ? rate_ * .75f + next * .25f : next;
      last_ = n;
      at_ = now;
      const double seconds = count > n && rate_ > 0 ? double(count - n) / rate_ / 1000. + 1 : 0;
      uint32_t remaining = seconds >= double(UINT32_MAX) ? UINT32_MAX : uint32_t(seconds);
      if (estimate_ && remaining > estimate_)
        remaining = std::min(remaining, uint32_t(std::min<uint64_t>(
                                            UINT32_MAX, uint64_t(estimate_) + std::max<uint32_t>(1, estimate_ / 10))));
      estimate_ = remaining;
    }
    high_ = std::max(high_, overall);
    publish({phase, n, count, estimate_, high_, active});
  }
  void catalogSample(uint8_t pass, bool metadata, uint32_t rows, uint32_t books, uint32_t now,
                     uint32_t publishedBooks = 0) {
    if (pass && !books) books = publishedBooks;
    static constexpr uint8_t starts[3][2] = {{0, 30}, {70, 74}, {85, 88}};
    static constexpr uint8_t ends[3][2] = {{30, 70}, {74, 83}, {88, 98}};
    pass = std::min<uint8_t>(pass, 2);
    const unsigned feed = metadata ? 1 : 0;
    const uint32_t fraction = books ? uint32_t(std::min<uint64_t>(100, uint64_t(rows) * 100 / books)) : 0;
    const uint8_t overall = starts[pass][feed] + fraction * (ends[pass][feed] - starts[pass][feed]) / 100;
    // The local-copy walk runs between the second and final catalog passes.
    const uint32_t done = pass ? (pass == 1 ? feed : 3 + feed) * books + rows : rows;
    sample(pass       ? RefreshStep::Finishing
           : metadata ? RefreshStep::Metadata
                      : RefreshStep::Inventory,
           done, pass ? books * 5 : books, overall, now);
    // One phase's throughput cannot predict TLS, delivery and later checks.
    // Omit an overall ETA until a whole-refresh calibration exists.
    auto value = read();
    value.etaSeconds = 0;
    publish(value);
  }
  void copySample(uint32_t rows, uint32_t books, uint32_t now) {
    rows = std::min(rows, books);
    const uint32_t fraction = books ? uint32_t(uint64_t(rows) * 100 / books) : 100;
    sample(RefreshStep::Finishing, books * 2 + rows, books * 5, 83 + fraction * 2 / 100, now);
    auto value = read();
    value.etaSeconds = 0;
    publish(value);
  }
  void finishRefresh(uint32_t books, uint32_t now) { sample(RefreshStep::Complete, books, books, 100, now, false); }
  RefreshView read() const {
    for (;;) {
      const auto before = serial.load();
      if (before & 1) continue;
      RefreshView v{RefreshStep(step.load()), done.load(),         total.load(), eta.load(),
                    uint8_t(percent.load()),  bool(running.load())};
      if (serial.load() == before) return v;
    }
  }
};
}  // namespace booksync
