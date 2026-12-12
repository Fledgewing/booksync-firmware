#include <gtest/gtest.h>

#include "booksync/system/SyncIssueMap.h"
using namespace booksync;
// X4 Pro 0.12 log: three attempts settled result=2 (Unavailable) and one
// ended in errno 118 over Tailscale; none told the user anything specific.
TEST(SyncIssueMap, TailscaleFailureNamesTailscale) {
  SyncAttemptFacts facts;
  facts.tunnelUnreachable = true;
  EXPECT_EQ(syncIssueFor(SyncWorkResult::Unreachable, facts), SyncIssue::TunnelUnreachable);
  // The worker turns a stopped HTTP transport into Unavailable; still visible.
  EXPECT_EQ(syncIssueFor(SyncWorkResult::Unavailable, facts), SyncIssue::TunnelUnreachable);
  EXPECT_TRUE(syncRetryAvailable(SyncIssue::TunnelUnreachable));
}
TEST(SyncIssueMap, WifiJoinFailureIsVisible) {
  SyncAttemptFacts facts;
  facts.wifiFailed = true;
  EXPECT_EQ(syncIssueFor(SyncWorkResult::Unreachable, facts), SyncIssue::WifiFailed);
  EXPECT_EQ(syncIssueFor(SyncWorkResult::Unavailable, facts), SyncIssue::WifiFailed);
  EXPECT_TRUE(syncRetryAvailable(SyncIssue::WifiFailed));
}
TEST(SyncIssueMap, UnavailableWithoutUserCancelIsNeverSilent) {
  EXPECT_EQ(syncIssueFor(SyncWorkResult::Unavailable, {}), SyncIssue::Interrupted);
  EXPECT_TRUE(syncRetryAvailable(SyncIssue::Interrupted));
  EXPECT_EQ(syncIssueFor(SyncWorkResult::Unreachable, {}), SyncIssue::Unreachable);
}
TEST(SyncIssueMap, UserCancelStaysQuiet) {
  SyncAttemptFacts facts;
  facts.userCanceled = true;
  facts.tunnelUnreachable = true;
  EXPECT_EQ(syncIssueFor(SyncWorkResult::Unavailable, facts), SyncIssue::NoIssue);
  EXPECT_EQ(syncIssueFor(SyncWorkResult::Unreachable, facts), SyncIssue::NoIssue);
}
TEST(SyncIssueMap, ForegroundTakeoverIsAPauseNotAFailure) {
  // emu012 settings-wifi: Settings took the network back mid-catalog (result=2
  // after 46 good requests). The runtime resumes; no failure message.
  SyncAttemptFacts facts;
  facts.withdrawn = true;
  EXPECT_EQ(syncIssueFor(SyncWorkResult::Unavailable, facts), SyncIssue::NoIssue);
  EXPECT_EQ(syncIssueFor(SyncWorkResult::Unreachable, facts), SyncIssue::Unreachable);
  // A real failure seen before the takeover still shows.
  facts.tunnelUnreachable = true;
  EXPECT_EQ(syncIssueFor(SyncWorkResult::Unavailable, facts), SyncIssue::TunnelUnreachable);
  facts.tunnelUnreachable = false;
  facts.wifiFailed = true;
  EXPECT_EQ(syncIssueFor(SyncWorkResult::Unavailable, facts), SyncIssue::WifiFailed);
}
TEST(SyncIssueMap, ServerAnswersKeepTheirOwnIssue) {
  SyncAttemptFacts facts;
  facts.tunnelUnreachable = facts.wifiFailed = true;
  EXPECT_EQ(syncIssueFor(SyncWorkResult::SignInRequired, facts), SyncIssue::SignInRequired);
  EXPECT_EQ(syncIssueFor(SyncWorkResult::ServerBusy, facts), SyncIssue::ServerBusy);
  EXPECT_EQ(syncIssueFor(SyncWorkResult::Memory, facts), SyncIssue::Memory);
  EXPECT_EQ(syncIssueFor(SyncWorkResult::Complete, facts), SyncIssue::NoIssue);
  EXPECT_EQ(syncIssueFor(SyncWorkResult::More, facts), SyncIssue::NoIssue);
  EXPECT_EQ(syncIssueFor(SyncWorkResult::RateLimited, facts), SyncIssue::NoIssue);
}
