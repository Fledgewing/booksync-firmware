// SPDX-License-Identifier: GPL-3.0-or-later
#include "WordWorker.h"
namespace booksync {
void WordWorker::begin(LookupPoolPorts ports, ClockStatus status, bool lookupAvailable) {
  retire();
  options_ = {};
  options_.lookupAvailable = lookupAvailable;
  const auto clock = projectClock(status.evidence, status.utcSeconds, status.local);
  options_.dateKnown = clock.hasDateTime();
  if (!options_.dateKnown) return;
  pool_.begin(ports, (clock.utcSeconds + clock.utcOffsetSeconds) / 86400);
  if (!pool_.busy()) projectWordWidget(pool_.result(), options_, published_);
}
bool WordWorker::tick() {
  if (!pool_.busy() || !pool_.tick()) return false;
  projectWordWidget(pool_.result(), options_, published_);
  return true;
}
bool WordWorker::resolveLookupTarget(uint64_t revision, NativeWordRequest& out) const {
  out.word.fill(0);
  if (pool_.busy() || !published_.canLookup || published_.state != StatsCardState::Ready || !revision ||
      revision != published_.revision)
    return false;
  out.word = published_.word;
  return true;
}
}  // namespace booksync
