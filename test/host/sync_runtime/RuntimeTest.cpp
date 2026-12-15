#include <gtest/gtest.h>

#include "booksync/system/SyncRuntime.h"
using namespace booksync;
namespace {
struct Fixture : testing::Test {
  unsigned starts = 0, cancels = 0;
  bool admit = true;
  SyncCompletion completion = SyncCompletion::Pending;
  SyncContext state{{1, 1}, 100, true, true, true, false, false};
  SyncRuntime runtime{{this, start, cancel, poll}};
  static bool start(void* raw, const SyncContext&) {
    auto& f = *static_cast<Fixture*>(raw);
    ++f.starts;
    return f.admit;
  }
  static void cancel(void* raw) { ++static_cast<Fixture*>(raw)->cancels; }
  static SyncCompletion poll(void* raw) { return static_cast<Fixture*>(raw)->completion; }
};
}  // namespace
TEST_F(Fixture, SubmissionOnlyQueuesAndReadingDefersTheFirstOpportunity) {
  state.reading = true;
  runtime.observe(state);
  EXPECT_TRUE(runtime.request(state.owner));
  EXPECT_EQ(starts, 0);
  runtime.tick(state);
  EXPECT_EQ(starts, 0);
  state.reading = false;
  runtime.tick(state);
  EXPECT_EQ(starts, 1);
  EXPECT_TRUE(runtime.running());
}
TEST_F(Fixture, MissingChoiceCredentialsOrActivationNeverStarts) {
  for (unsigned i = 0; i < 3; ++i) {
    auto blocked = state;
    if (i == 0) blocked.selected = false;
    if (i == 1) blocked.credentials = false;
    if (i == 2) blocked.activated = false;
    runtime.tick(blocked);
    EXPECT_FALSE(runtime.request(blocked.owner));
  }
  EXPECT_EQ(starts, 0);
}
TEST_F(Fixture, PeriodicCadenceIsBoundedAndTheWorkersOwnConnectionDoesNotRetrigger) {
  runtime.tick(state);
  ASSERT_EQ(starts, 1);
  state.wifi = true;
  runtime.tick(state);
  completion = SyncCompletion::Complete;
  runtime.tick(state);
  completion = SyncCompletion::Pending;
  runtime.tick(state);
  EXPECT_EQ(starts, 1);
  state.now += SyncRuntime::PeriodMs - 1;
  runtime.tick(state);
  EXPECT_EQ(starts, 1);
  ++state.now;
  runtime.tick(state);
  EXPECT_EQ(starts, 2);
}
TEST_F(Fixture, ExternalWifiUpAndExplicitIntentEachQueueOneOpportunity) {
  runtime.tick(state);
  completion = SyncCompletion::Complete;
  runtime.tick(state);
  completion = SyncCompletion::Pending;
  state.wifi = true;
  runtime.tick(state);
  EXPECT_EQ(starts, 2);
  EXPECT_TRUE(runtime.request(state.owner));
  EXPECT_TRUE(runtime.request(state.owner));
  completion = SyncCompletion::Complete;
  runtime.tick(state);
  completion = SyncCompletion::Pending;
  runtime.tick(state);
  EXPECT_EQ(starts, 3);
}
TEST_F(Fixture, AccountSwitchCancelsAndWaitsForTheOldWorkerBeforeStartingNewScope) {
  runtime.tick(state);
  state.owner = {2, 2};
  runtime.tick(state);
  runtime.tick(state);
  EXPECT_EQ(cancels, 1);
  EXPECT_EQ(starts, 1);
  EXPECT_FALSE(runtime.request({1, 1}));
  completion = SyncCompletion::Complete;
  runtime.tick(state);
  completion = SyncCompletion::Pending;
  runtime.tick(state);
  EXPECT_EQ(starts, 2);
}
TEST_F(Fixture, AdmissionRetryAndContinuationAreThrottledAcrossClockWrap) {
  state.now = UINT32_MAX - 200;
  admit = false;
  runtime.tick(state);
  ASSERT_EQ(starts, 1);
  state.now += SyncRuntime::RetryMs - 1;
  runtime.tick(state);
  EXPECT_EQ(starts, 1);
  admit = true;
  ++state.now;
  runtime.tick(state);
  ASSERT_EQ(starts, 2);
  completion = SyncCompletion::More;
  runtime.tick(state);
  completion = SyncCompletion::Pending;
  runtime.tick(state);
  EXPECT_EQ(starts, 2);
  state.now += SyncRuntime::RetryMs;
  runtime.tick(state);
  EXPECT_EQ(starts, 3);
}
TEST_F(Fixture, ReadingOrRevocationCancelsOnlyOnceAndNeverStartsASecondWriter) {
  runtime.tick(state);
  state.reading = true;
  runtime.tick(state);
  runtime.tick(state);
  EXPECT_EQ(cancels, 1);
  completion = SyncCompletion::Complete;
  runtime.tick(state);
  completion = SyncCompletion::Pending;
  state.selected = false;
  state.reading = false;
  state.now += SyncRuntime::PeriodMs;
  runtime.tick(state);
  EXPECT_EQ(starts, 1);
}

TEST_F(Fixture, UnauthorizedStopsAutomaticManualAndWifiRetriesUntilNewLoginEpoch) {
  runtime.tick(state);
  completion = SyncCompletion::SignInRequired;
  runtime.tick(state);
  EXPECT_FALSE(runtime.request(state.owner));
  state.now += SyncRuntime::PeriodMs;
  state.wifi = true;
  runtime.tick(state);
  EXPECT_EQ(starts, 1);
  ++state.owner.epoch;
  completion = SyncCompletion::Pending;
  runtime.tick(state);
  EXPECT_EQ(starts, 2);
}
TEST_F(Fixture, RateLimitBacksOffAcrossWrapAndCannotBeBypassedByManualOrWifi) {
  state.now = UINT32_MAX - 200;
  runtime.tick(state);
  completion = SyncCompletion::RateLimited;
  runtime.tick(state);
  EXPECT_TRUE(runtime.request(state.owner));
  state.wifi = true;
  completion = SyncCompletion::Pending;
  state.now += SyncRuntime::BackoffMs - 1;
  runtime.tick(state);
  EXPECT_EQ(starts, 1);
  ++state.now;
  runtime.tick(state);
  EXPECT_EQ(starts, 2);
  completion = SyncCompletion::RateLimited;
  runtime.tick(state);
  state.now += SyncRuntime::BackoffMs - 1;
  runtime.tick(state);
  EXPECT_EQ(starts, 2);
}
TEST_F(Fixture, OldAccountUnauthorizedResultDoesNotBlockNewAccount) {
  runtime.tick(state);
  ++state.owner.epoch;
  completion = SyncCompletion::SignInRequired;
  runtime.tick(state);
  completion = SyncCompletion::Pending;
  runtime.tick(state);
  EXPECT_EQ(starts, 2);
}

TEST_F(Fixture, ChangingSelectionCannotResetAuthenticationFailureOrThrottle) {
  for (const auto failure : {SyncCompletion::SignInRequired, SyncCompletion::RateLimited}) {
    SyncRuntime isolated{{this, start, cancel, poll}};
    starts = 0;
    state.selected = true;
    isolated.tick(state);
    completion = failure;
    isolated.tick(state);
    state.selected = false;
    isolated.tick(state);
    state.selected = true;
    isolated.tick(state);
    EXPECT_EQ(starts, 1);
    EXPECT_EQ(isolated.request(state.owner), failure != SyncCompletion::SignInRequired);
    isolated.tick(state);
    EXPECT_EQ(starts, 1);
    completion = SyncCompletion::Pending;
  }
}
TEST_F(Fixture, ReadingCancellationCannotHideAConfirmedAuthFailureOrThrottle) {
  for (const auto failure : {SyncCompletion::SignInRequired, SyncCompletion::RateLimited}) {
    SyncRuntime isolated{{this, start, cancel, poll}};
    starts = 0;
    state.reading = false;
    isolated.tick(state);
    state.reading = true;
    completion = failure;
    isolated.tick(state);
    state.reading = false;
    completion = SyncCompletion::Pending;
    isolated.tick(state);
    EXPECT_EQ(starts, 1);
    EXPECT_EQ(isolated.request(state.owner), failure != SyncCompletion::SignInRequired);
    isolated.tick(state);
    EXPECT_EQ(starts, 1);
  }
}

TEST_F(Fixture, FailureRequiresExplicitRetryDespitePeriodicOrWifiTriggers) {
  runtime.tick(state);
  unsigned expected = 1;
  for (auto failure :
       {SyncCompletion::Unreachable, SyncCompletion::ServerBusy, SyncCompletion::Memory, SyncCompletion::Quarantined}) {
    completion = failure;
    runtime.tick(state);
    completion = SyncCompletion::Pending;
    for (unsigned i = 0; i < 25; ++i) {
      state.now += SyncRuntime::PeriodMs;
      state.wifi = !state.wifi;
      runtime.tick(state);
    }
    EXPECT_EQ(starts, expected);
    EXPECT_TRUE(runtime.request(state.owner));
    runtime.tick(state);
    EXPECT_EQ(starts, ++expected);
  }
}
TEST_F(Fixture, LocalDeferralKeepsTheExistingPeriodicSchedule) {
  runtime.tick(state);
  completion = SyncCompletion::Unavailable;
  runtime.tick(state);
  completion = SyncCompletion::Pending;
  state.now += SyncRuntime::PeriodMs;
  runtime.tick(state);
  EXPECT_EQ(starts, 2);
}

TEST_F(Fixture, SixMinuteWorkerWaitKeepsMainLoopAndReadingCancellationLive) {
  runtime.tick(state);
  for (unsigned i = 0; i < 3600; ++i) {
    state.now += 100;
    if (i == 1) state.reading = true;
    runtime.tick(state);
    EXPECT_TRUE(runtime.running());
  }
  EXPECT_EQ(starts, 1);
  EXPECT_EQ(cancels, 1);
  completion = SyncCompletion::Unavailable;
  runtime.tick(state);
  EXPECT_FALSE(runtime.running());
}

TEST_F(Fixture, ExplicitCancelBeforeAdmissionAndDuringWorkerRequiresNewIntent) {
  runtime.observe(state);
  ASSERT_TRUE(runtime.request(state.owner));
  runtime.cancelRequest();
  runtime.tick(state);
  EXPECT_EQ(starts, 0u);
  EXPECT_EQ(cancels, 0u);
  state.now += SyncRuntime::PeriodMs;
  state.wifi = true;
  runtime.tick(state);
  EXPECT_EQ(starts, 0u);
  ASSERT_TRUE(runtime.request(state.owner));
  runtime.tick(state);
  ASSERT_EQ(starts, 1u);
  runtime.cancelRequest();
  runtime.cancelRequest();
  EXPECT_EQ(cancels, 1u);
  completion = SyncCompletion::Memory;
  runtime.tick(state);
  EXPECT_FALSE(runtime.running());
  state.now += SyncRuntime::PeriodMs;
  runtime.tick(state);
  EXPECT_EQ(starts, 1u);
  ASSERT_TRUE(runtime.request(state.owner));
  runtime.tick(state);
  EXPECT_EQ(starts, 2u);
}
TEST_F(Fixture, EveryTerminalFailureSettlesAfterCancelWithoutStartingAnotherWorker) {
  for (const auto terminal : {SyncCompletion::Unavailable, SyncCompletion::Unreachable, SyncCompletion::ServerBusy,
                              SyncCompletion::Memory, SyncCompletion::Quarantined, SyncCompletion::SignInRequired,
                              SyncCompletion::RateLimited}) {
    SyncRuntime job{{this, start, cancel, poll}};
    completion = SyncCompletion::Pending;
    const auto before = starts;
    job.tick(state);
    ASSERT_TRUE(job.running());
    job.cancelRequest();
    job.tick(state);
    EXPECT_TRUE(job.running());  // Main loop keeps the live worker until joined.
    completion = terminal;
    job.tick(state);
    EXPECT_FALSE(job.running());
    job.tick(state);
    EXPECT_EQ(starts, before + 1);
  }
}
