// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Clock.h"
#include "LookupPool.h"
#include "widgets/Word.h"
namespace booksync {
struct NativeWordRequest {
  std::array<char, 385> word{};
};
class WordWorker {
 public:
  void begin(LookupPoolPorts, ClockStatus, bool lookupAvailable);
  bool tick();
  void retire() {
    pool_.retire();
    published_.clear();
  }
  const WordWidget& published() const { return published_; }
  bool resolveLookupTarget(uint64_t revision, NativeWordRequest& out) const;

 private:
  LookupPool pool_;
  WordWidget published_{};
  WordProjection options_{};
};
static_assert(sizeof(WordWorker) <= 1536);
}  // namespace booksync
