#include <gtest/gtest.h>

#include "booksync/services/Acquisition.h"
using namespace booksync;
namespace {
AcquisitionRequest selection() {
  AcquisitionRequest value;
  value.owner = {3, 7};
  value.book = {{1, 2, 3, 0}, 4};
  value.server[0] = 's';
  value.account[0] = 'a';
  value.action = AcquisitionAction::Start;
  return value;
}
TEST(Acquisition, ConsentIsExplicitAndSelectionDoesNotRunTheWorker) {
  Acquisition port;
  auto value = selection();
  value.action = AcquisitionAction::Connect;
  EXPECT_FALSE(port.busy());
  EXPECT_EQ(port.request(value), CommandStatus::Accepted);
  EXPECT_EQ(port.status(value.book, value.owner).id, 0u);
  EXPECT_TRUE(port.take(value));
  EXPECT_FALSE(port.take(value));
  port.settled({0, 1, 0, 0, DownloadState::Complete});
  EXPECT_FALSE(port.busy());
}
TEST(Acquisition, PublicHandleExistsBeforeAdmissionAndCancelBeforeFirstByteIsObserved) {
  Acquisition port;
  auto value = selection();
  ASSERT_EQ(port.request(value), CommandStatus::Accepted);
  const auto id = port.status(value.book, value.owner).id;
  ASSERT_NE(id, 0u);
  ASSERT_EQ(port.cancel(id, value.owner), CommandStatus::Accepted);
  ASSERT_TRUE(port.take(value));
  const auto observer = port.observer();
  EXPECT_TRUE(observer.cancel(observer.context));
  port.settled({0, 1, 0, 0, DownloadState::Canceled});
  EXPECT_EQ(port.status(id, value.owner).state, DownloadState::Canceled);
}
TEST(Acquisition, CompletionRacingCancelRetainsVerifiedSuccessWithoutNavigation) {
  Acquisition port;
  auto value = selection();
  ASSERT_EQ(port.request(value), CommandStatus::Accepted);
  ASSERT_TRUE(port.take(value));
  const auto id = port.status(value.book, value.owner).id;
  ASSERT_EQ(port.cancel(id, value.owner), CommandStatus::Accepted);
  port.settled({19, 3, 100, 100, DownloadState::Complete});
  EXPECT_EQ(port.status(id, value.owner).state, DownloadState::Complete);
  EXPECT_EQ(port.cancel(id, value.owner), CommandStatus::Unavailable);
}
TEST(Acquisition, MailboxIsOwnerIsolatedAndNewAttemptsRejectOldHandles) {
  Acquisition port;
  auto value = selection();
  ASSERT_EQ(port.request(value), CommandStatus::Accepted);
  ASSERT_TRUE(port.take(value));
  const auto id = port.status(value.book, value.owner).id;
  const auto observer = port.observer();
  observer.publish(observer.context, {900, 1, 42, 0, DownloadState::Transferring});
  EXPECT_EQ(port.status(id, {3, 8}).id, 0u);
  EXPECT_EQ(port.status(id, value.owner).received, 42u);
  port.settled({900, 2, 42, 0, DownloadState::Failed, DownloadError::Connection});
  ASSERT_EQ(port.request(selection()), CommandStatus::Accepted);
  EXPECT_EQ(port.status(id, value.owner).id, 0u);
  EXPECT_EQ(port.cancel(id, value.owner), CommandStatus::Unavailable);
}
TEST(Acquisition, ResumeUsesDurableJobHandleAndSameSelection) {
  Acquisition port;
  auto value = selection();
  ASSERT_EQ(port.request(value), CommandStatus::Accepted);
  ASSERT_TRUE(port.take(value));
  const auto id = port.status(value.book, value.owner).id;
  port.settled({900, 1, 42, 0, DownloadState::Linking, DownloadError::StorageFailure});
  value.action = AcquisitionAction::Resume;
  value.job = id;
  auto stale = value;
  stale.owner.epoch++;
  EXPECT_EQ(port.request(stale), CommandStatus::Unavailable);
  ASSERT_EQ(port.request(value), CommandStatus::Accepted);
  ASSERT_TRUE(port.take(value));
  EXPECT_EQ(value.job, 900u);
}
TEST(Acquisition, AdmissionErrorsRemainObservableEvenWithoutANativeJob) {
  for (const auto error : {DownloadError::Connection, DownloadError::Authentication, DownloadError::NoSpace,
                           DownloadError::Digest, DownloadError::StorageFailure}) {
    Acquisition port;
    auto value = selection();
    ASSERT_EQ(port.request(value), CommandStatus::Accepted);
    ASSERT_TRUE(port.take(value));
    port.settled({0, 1, 0, 0, DownloadState::Failed, error});
    const auto result = port.status(value.book, value.owner);
    EXPECT_NE(result.id, 0u);
    EXPECT_EQ(result.error, error);
  }
}
TEST(Acquisition, RestoredJobsGetNewPublicHandlesAndRetainExactNativeResume) {
  Acquisition port;
  auto value = selection();
  ASSERT_TRUE(port.restore(value, {72, 1, 42, 100, DownloadState::Paused}));
  const auto id = port.status(value.book, value.owner).id;
  EXPECT_NE(id, 0u);
  value.action = AcquisitionAction::Resume;
  value.job = id;
  ASSERT_EQ(port.request(value), CommandStatus::Accepted);
  ASSERT_TRUE(port.take(value));
  EXPECT_EQ(value.job, 72u);
  port.settled({72, 2, 100, 100, DownloadState::Complete});
  value.owner.epoch++;
  ASSERT_TRUE(port.restore(value, {72, 1, 100, 100, DownloadState::Paused}));
  EXPECT_EQ(port.status(id, value.owner).id, 0u);
}
}  // namespace
