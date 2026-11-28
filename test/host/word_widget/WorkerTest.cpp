// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "booksync/services/WordWorker.h"
using namespace booksync;
namespace {
struct Source {
  unsigned reads = 0;
  bool live = true;
  static LookupStep next(void* p, LookupEntry& out) {
    auto& s = *static_cast<Source*>(p);
    if (s.reads++ == 0) {
      out = {};
      std::snprintf(out.word.data(), out.word.size(), "luminous");
      return LookupStep::Record;
    }
    return LookupStep::End;
  }
  static bool valid(void* p) { return static_cast<Source*>(p)->live; }
  LookupPoolPorts ports() { return {this, next, valid}; }
};
ClockStatus clockValue() { return projectClock(ClockEvidence::LiveRtc, 1795824000, {2026, 11, 28, 0, 0, 0, 0}); }
void finish(WordWorker& worker) {
  for (unsigned i = 0; i < 10; ++i) worker.tick();
}
}  // namespace
TEST(WordWorker, UnknownClockDoesNotTouchHistoryOrExposeThePriorWord) {
  Source source;
  WordWorker worker;
  worker.begin(source.ports(), clockValue(), true);
  finish(worker);
  ASSERT_EQ(worker.published().state, StatsCardState::Ready);
  const auto count = source.reads;
  worker.begin(source.ports(), {}, true);
  finish(worker);
  EXPECT_EQ(source.reads, count);
  EXPECT_EQ(worker.published().state, StatsCardState::NotSaved);
}
TEST(WordWorker, LookupIsRevisionBoundAndNeverReadsOrWritesHistory) {
  Source source;
  WordWorker worker;
  worker.begin(source.ports(), clockValue(), true);
  finish(worker);
  NativeWordRequest request;
  const auto count = source.reads;
  EXPECT_FALSE(worker.lookup(worker.published().revision + 1, request));
  EXPECT_TRUE(worker.lookup(worker.published().revision, request));
  EXPECT_STREQ(request.word.data(), "luminous");
  EXPECT_EQ(source.reads, count);
  worker.retire();
  EXPECT_FALSE(worker.lookup(1, request));
  EXPECT_EQ(request.word[0], 0);
}
TEST(WordWorker, UnboundLookupAndRetiredSourceCannotCreateACommand) {
  Source source;
  WordWorker worker;
  worker.begin(source.ports(), clockValue(), false);
  finish(worker);
  NativeWordRequest request;
  EXPECT_FALSE(worker.lookup(worker.published().revision, request));
  source.live = false;
  worker.begin(source.ports(), clockValue(), true);
  finish(worker);
  EXPECT_EQ(worker.published().state, StatsCardState::Unavailable);
  EXPECT_FALSE(worker.lookup(worker.published().revision, request));
}
