#include <gtest/gtest.h>

#include "booksync/ui/BookDetail.h"
using namespace booksync;
namespace {
struct Fake : Library {
  BookDetail value{};
  DetailRequest last{};
  DeliveryTicket owner{7, 3};
  uint32_t reads = 0, actions = 0, opens = 0, retires = 0, releases = 0, openRetires = 0;
  bool accepted = true;
  mutable DownloadStatus sharedJob{};
  NativeOpenResult opened{};
  uint32_t connects = 0, downloads = 0, cancels = 0, resumes = 0;
  uint8_t ordinal = 0;
  bool publicChoices = false, downloadLogin = true;
  CatalogSummary catalogSummary() const override {
    CatalogSummary summary;
    summary.online = value.online;
    summary.downloadLogin = downloadLogin;
    return summary;
  }
  CommandStatus connectForDownload(BookKey) override {
    ++connects;
    last.action = DetailAction::Connect;
    return accepted ? CommandStatus::Accepted : CommandStatus::Unavailable;
  }
  void readDownloadChoices(BookKey key, DownloadChoices& choices) const override {
    choices = {};
    choices.key = key;
    choices.availability = publicChoices ? Availability::Ready : Availability::NotSaved;
    choices.count = value.fileCount;
    for (unsigned i = 0; i < choices.count && i < 4; ++i) {
      choices.rows[i].ordinal = uint8_t(value.files[i].choice);
      for (unsigned n = 0; n < choices.rows[i].label.size(); ++n) choices.rows[i].label[n] = value.files[i].label[n];
    }
  }
  DownloadStatus bookDownloadStatus(BookKey) const override { return sharedJob; }
  CommandStatus download(BookKey, uint8_t choice) override {
    ++downloads;
    ordinal = choice;
    last.action = DetailAction::ChooseFile;
    last.choice = choice;
    return accepted ? CommandStatus::Accepted : CommandStatus::Unavailable;
  }
  CommandStatus cancelDownload(uint64_t id) override {
    ++cancels;
    last.action = DetailAction::CancelDownload;
    return accepted && id == sharedJob.id ? CommandStatus::Accepted : CommandStatus::Unavailable;
  }
  CommandStatus resumeDownload(uint64_t id) override {
    ++resumes;
    last.action = DetailAction::Retry;
    return accepted && id == sharedJob.id ? CommandStatus::Accepted : CommandStatus::Unavailable;
  }
  NativeOpenResult nativeOpenResult() const override { return opened; }
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  AccountView accountView() const override {
    AccountView out;
    out.ticket = owner;
    return out;
  }
  CommandStatus submit(Intent) override { return CommandStatus::Unsupported; }
  CommandStatus detailAction(DetailRequest request) override {
    last = request;
    ++actions;
    if (request.action == DetailAction::ReleaseUndo) ++releases;
    if (!accepted) return CommandStatus::Unavailable;
    if (request.action == DetailAction::Begin) {
      value = {};
      value.book.key = request.book;
      value.owner = request.owner;
      value.request = request.request;
      value.operation = request.operation;
      value.revision = 1;
      value.availability = Availability::Ready;
      value.canOpen = value.canDownload = value.canStatus = value.canRemove = value.canUndo = true;
      value.status = QueryShow::Reading;
      value.scene = DetailScene::Local;
    }
    return CommandStatus::Accepted;
  }
  DetailCore detailCore() const override { return value; }
  BookRow detailBookRow() const override { return value.book; }
  DetailFile detailFile(uint8_t i) const override { return i < 4 ? value.files[i] : DetailFile{}; }
  DetailTextSlice detailText(DetailTextField field, uint8_t part) const override {
    DetailTextSlice out;
    const auto& v = *(&value);
    const char* data = nullptr;
    unsigned size = 0;
    switch (field) {
      case DetailTextField::Author:
        data = v.author.data();
        size = v.author.size();
        break;
      case DetailTextField::Series:
        data = v.series.data();
        size = v.series.size();
        break;
      case DetailTextField::SeriesKey:
        data = v.seriesKey.data();
        size = v.seriesKey.size();
        break;
      case DetailTextField::Sequence:
        data = v.sequence.data();
        size = v.sequence.size();
        break;
      case DetailTextField::Description:
        data = v.description.data();
        size = v.description.size();
        break;
    }
    for (unsigned i = 0; i < out.text.size() && part * 128u + i < size; ++i) out.text[i] = data[part * 128u + i];
    return out;
  }

  void retireBookDetail(uint64_t) override { ++retires; }
  void retireOpen(BookKey) override { ++openRetires; }
  CommandStatus open(BookKey book) override {
    ++opens;
    opened = {book, owner, uint64_t(opens), NativeOpenState::Pending};
    return accepted ? CommandStatus::Accepted : CommandStatus::Unavailable;
  }
  void publish(DetailScene scene) {
    value.scene = scene;
    ++value.revision;
    value.operation = last.operation;
    if (scene == DetailScene::Download || scene == DetailScene::DownloadUnknown || scene == DetailScene::Ready ||
        scene == DetailScene::Canceled || scene == DetailScene::DownloadError) {
      sharedJob.id = 99;
      ++sharedJob.sequence;
      sharedJob.state = scene == DetailScene::Ready           ? DownloadState::Complete
                        : scene == DetailScene::Canceled      ? DownloadState::Canceled
                        : scene == DetailScene::DownloadError ? DownloadState::Failed
                                                              : DownloadState::Transferring;
      sharedJob.totalKnown = scene != DetailScene::DownloadUnknown;
    }
  }
};
BookKey key() {
  BookKey key;
  key.ordinal = 4;
  key.provenance.accountEpoch = 3;
  return key;
}
TEST(Detail, FocusAndCallerRestored) {
  Fake f;
  BookDetailSurface s(f);
  ASSERT_TRUE(s.enterDetail(key()));
  EXPECT_EQ(s.detailButton(s.focus()).action, DetailControl::LocalOpen);
  s.selectDetail(1);
  s.activateDetail();
  EXPECT_EQ(s.scene(), DetailScene::Menu);
  s.backDetail();
  EXPECT_EQ(s.scene(), DetailScene::Local);
  EXPECT_EQ(s.focus(), 1);
  s.backDetail();
  EXPECT_FALSE(s.live());
  EXPECT_EQ(f.retires, 1);
}
TEST(Detail, ConsentIsExplicitAndCancelFocused) {
  Fake f;
  BookDetailSurface s(f);
  s.enterDetail(key());
  f.value.canOpen = false;
  f.publish(DetailScene::OfflineRemote);
  s.pollDetail();
  const auto actions = f.actions;
  s.activateDetail();
  EXPECT_EQ(f.actions, actions);
  EXPECT_EQ(s.scene(), DetailScene::Consent);
  EXPECT_EQ(s.detailButton(s.focus()).action, DetailControl::Cancel);
  s.activateDetail();
  EXPECT_EQ(s.scene(), DetailScene::OfflineRemote);
  s.activateDetail();
  s.selectDetail(0);
  s.activateDetail();
  EXPECT_EQ(f.last.action, DetailAction::Connect);
}
TEST(Detail, AllErrorInitialFocusAndBack) {
  for (auto scene :
       {DetailScene::ConnectError, DetailScene::DownloadError, DetailScene::AuthError, DetailScene::SpaceError,
        DetailScene::VerifyError, DetailScene::LinkError, DetailScene::Missing, DetailScene::OpenError,
        DetailScene::StatusError, DetailScene::UndoStale, DetailScene::RemoveBlocked, DetailScene::RemoveError}) {
    Fake f;
    BookDetailSurface s(f);
    s.enterDetail(key());
    f.publish(scene);
    ASSERT_TRUE(s.pollDetail());
    const auto expected = scene == DetailScene::Missing ? DetailControl::Download
                          : scene == DetailScene::ConnectError || scene == DetailScene::DownloadError ||
                                  scene == DetailScene::LinkError || scene == DetailScene::StatusError
                              ? DetailControl::Retry
                              : DetailControl::Back;
    EXPECT_EQ(s.detailButton(s.focus()).action, expected) << int(scene);
    s.backDetail();
    if (scene == DetailScene::RemoveError)
      EXPECT_EQ(f.last.action, DetailAction::PreviewRemoval);
    else
      EXPECT_EQ(s.scene(), DetailScene::Local);
    EXPECT_TRUE(s.live());
  }
}
TEST(Detail, LateResultCannotReopenClosedChildOrNewOwner) {
  Fake f;
  BookDetailSurface s(f);
  s.enterDetail(key());
  f.value.canOpen = false;
  f.publish(DetailScene::OfflineRemote);
  s.pollDetail();
  s.activateDetail();
  s.selectDetail(0);
  s.activateDetail();
  const auto old = f.last;
  s.backDetail();
  f.publish(DetailScene::Files);
  EXPECT_FALSE(s.pollDetail());
  s.leaveDetail();
  s.enterDetail(key());
  f.value.request = old.request;
  f.value.operation = old.operation;
  f.value.revision = 90;
  EXPECT_FALSE(s.pollDetail());
  EXPECT_EQ(s.scene(), DetailScene::Local);
}
TEST(Detail, AccountAToBToANeverAdoptsOldAnswer) {
  Fake f;
  BookDetailSurface s(f);
  s.enterDetail(key());
  auto answer = f.value;
  f.owner = {8, 4};
  s.pollDetail();
  EXPECT_FALSE(s.live());
  f.owner = {7, 5};
  s.enterDetail(key());
  f.value = answer;
  EXPECT_FALSE(s.pollDetail());
  EXPECT_TRUE(s.live());
}
TEST(Detail, CancelCommitRaceKeepsCopyWithoutOpening) {
  Fake f;
  BookDetailSurface s(f);
  s.enterDetail(key());
  f.publish(DetailScene::Download);
  s.pollDetail();
  s.activateDetail();
  EXPECT_EQ(s.scene(), DetailScene::Canceling);
  f.publish(DetailScene::Download);
  EXPECT_FALSE(s.pollDetail());
  f.publish(DetailScene::Ready);
  EXPECT_TRUE(s.pollDetail());
  EXPECT_EQ(s.scene(), DetailScene::Canceled);
  EXPECT_EQ(f.opens, 0);
}
TEST(Detail, DownloadBackRetiresIntentAndNeverOpensOnLateCompletion) {
  Fake f;
  BookDetailSurface s(f);
  s.enterDetail(key());
  auto old = f.value;
  f.publish(DetailScene::DownloadUnknown);
  s.pollDetail();
  s.backDetail();
  EXPECT_TRUE(s.live());
  EXPECT_EQ(s.scene(), DetailScene::Local);
  EXPECT_EQ(f.retires, 1);
  f.value = old;
  f.value.scene = DetailScene::Ready;
  f.value.revision = 99;
  EXPECT_FALSE(s.pollDetail());
  EXPECT_EQ(f.opens, 0);
}
TEST(Detail, StatusIsHeldUntilDoneOrBackAndUndoUsesToken) {
  Fake f;
  BookDetailSurface s(f);
  s.enterDetail(key());
  f.value.token = 42;
  f.publish(DetailScene::Status);
  s.pollDetail();
  EXPECT_EQ(s.detailButton(s.focus()).action, DetailControl::Undo);
  s.activateDetail();
  EXPECT_EQ(f.last.action, DetailAction::Undo);
  EXPECT_EQ(f.last.token, 42);
  f.publish(DetailScene::UndoStale);
  s.pollDetail();
  s.backDetail();
  EXPECT_EQ(s.scene(), DetailScene::Local);
  EXPECT_EQ(f.releases, 1);
}
TEST(Detail, RemovalKeepsFileUntilExplicitTokenConfirmation) {
  Fake f;
  BookDetailSurface s(f);
  s.enterDetail(key());
  f.value.token = 79;
  f.publish(DetailScene::Remove);
  s.pollDetail();
  EXPECT_EQ(s.detailButton(s.focus()).action, DetailControl::Keep);
  s.activateDetail();
  EXPECT_EQ(f.last.action, DetailAction::Close);
  s.leaveDetail();
  s.enterDetail(key());
  f.value.token = 79;
  f.publish(DetailScene::Remove);
  s.pollDetail();
  s.selectDetail(1);
  s.activateDetail();
  EXPECT_EQ(f.last.action, DetailAction::Remove);
  EXPECT_EQ(f.last.token, 79);
}
TEST(Detail, UnknownCapabilitiesAndStatusNeverEnableMutations) {
  Fake f;
  BookDetailSurface s(f);
  s.enterDetail(key());
  f.value.canStatus = f.value.canRemove = f.value.canDownload = false;
  f.value.status = QueryShow::Unknown;
  f.publish(DetailScene::Offline);
  s.pollDetail();
  s.selectDetail(1);
  s.activateDetail();
  EXPECT_EQ(s.scene(), DetailScene::Limited);
  ASSERT_EQ(s.count(), 2);
  EXPECT_EQ(s.detailButton(0).action, DetailControl::LocalOpen);
  EXPECT_EQ(s.detailButton(1).action, DetailControl::Back);
}
TEST(Detail, MalformedAndOutOfOrderPagesAreRejected) {
  Fake f;
  BookDetailSurface s(f);
  s.enterDetail(key());
  f.publish(DetailScene::Files);
  f.value.fileCount = 5;
  EXPECT_FALSE(s.pollDetail());
  f.value.fileCount = 2;
  f.value.pages = 0;
  EXPECT_FALSE(s.pollDetail());
  f.value.pages = 1;
  f.value.revision = 0;
  EXPECT_FALSE(s.pollDetail());
}
TEST(Detail, RejectedConnectionAndOpenAreErrors) {
  Fake f;
  BookDetailSurface s(f);
  s.enterDetail(key());
  f.accepted = false;
  s.activateDetail();
  EXPECT_EQ(s.scene(), DetailScene::OpenError);
  s.leaveDetail();
  f.accepted = true;
  s.enterDetail(key());
  f.accepted = false;
  f.value.canOpen = false;
  f.publish(DetailScene::OfflineRemote);
  s.pollDetail();
  s.activateDetail();
  s.selectDetail(0);
  s.activateDetail();
  EXPECT_EQ(s.scene(), DetailScene::ConnectError);
}
TEST(Detail, FileChoiceUsesPublicManifestOrdinalAndAllFiveControlsRemainReachable) {
  Fake f;
  BookDetailSurface s(f);
  s.enterDetail(key());
  f.value.fileCount = 4;
  f.value.files[2].choice = 213;
  f.publish(DetailScene::Files);
  ASSERT_TRUE(s.pollDetail());
  ASSERT_EQ(s.count(), 5);
  s.selectDetail(2);
  s.activateDetail();
  EXPECT_EQ(f.ordinal, 213);
  EXPECT_EQ(f.downloads, 1);
  EXPECT_EQ(f.last.action, DetailAction::ChooseFile);
  s.backDetail();
  EXPECT_EQ(s.scene(), DetailScene::Local);
}
TEST(Detail, RejectedOrRetiredProjectionRestoresCaller) {
  Fake f;
  BookDetailSurface s(f);
  s.enterDetail(key());
  f.value.availability = Availability::Unavailable;
  ++f.value.revision;
  EXPECT_TRUE(s.pollDetail());
  EXPECT_FALSE(s.live());
  EXPECT_EQ(f.retires, 1);
}

TEST(Detail, MetadataPreviousUsesThePreviousBoundedPage) {
  Fake f;
  BookDetailSurface s(f);
  s.enterDetail(key());
  f.value.page = 1;
  f.value.pages = 2;
  f.publish(DetailScene::Metadata);
  ASSERT_TRUE(s.pollDetail());
  s.activateDetail();
  EXPECT_EQ(f.last.action, DetailAction::Metadata);
  EXPECT_EQ(f.last.page, 0);
}

TEST(Detail, CachedRefreshDoesNotCloseAnActiveMenu) {
  Fake f;
  BookDetailSurface s(f);
  s.enterDetail(key());
  s.selectDetail(1);
  s.activateDetail();
  ASSERT_EQ(s.scene(), DetailScene::Menu);
  s.selectDetail(2);
  ++f.value.revision;
  EXPECT_TRUE(s.pollDetail());
  EXPECT_EQ(s.scene(), DetailScene::Menu);
  EXPECT_EQ(s.focus(), 2);
  s.backDetail();
  EXPECT_EQ(f.last.action, DetailAction::Close);
}

TEST(Detail, ChoosingAnotherActionRetiresPendingNativeOpen) {
  Fake f;
  BookDetailSurface s(f);
  s.enterDetail(key());
  s.activateDetail();
  ASSERT_EQ(f.opens, 1);
  s.selectDetail(1);
  s.activateDetail();
  EXPECT_EQ(f.openRetires, 1);
  Fake series;
  BookDetailSurface seriesSurface(series);
  seriesSurface.enterDetail(key());
  series.value.seriesKey[0] = 's';
  series.publish(DetailScene::Local);
  ASSERT_TRUE(seriesSurface.pollDetail());
  seriesSurface.activateDetail();
  seriesSurface.selectDetail(2);
  seriesSurface.activateDetail();
  EXPECT_EQ(series.openRetires, 1);
}

TEST(Detail, PublicTransferChoicesProgressRetryAndCancelAreSharedWithLibrary) {
  Fake f;
  BookDetailSurface s(f);
  ASSERT_TRUE(s.enterDetail(key()));
  f.value.canOpen = false;
  f.value.online = true;
  f.value.fileCount = 2;
  f.value.files[0].choice = 7;
  f.value.files[1].choice = 29;
  f.publicChoices = true;
  f.publish(DetailScene::Remote);
  ASSERT_TRUE(s.pollDetail());
  s.activateDetail();
  ASSERT_TRUE(s.pollDetail());
  ASSERT_EQ(s.scene(), DetailScene::Files);
  s.selectDetail(1);
  s.activateDetail();
  EXPECT_EQ(f.ordinal, 29);
  EXPECT_EQ(f.downloads, 1);
  f.sharedJob = {55, 1, 640, 0, DownloadState::Transferring, DownloadError::None, false};
  ASSERT_TRUE(s.pollDetail());
  EXPECT_EQ(s.scene(), DetailScene::DownloadUnknown);
  f.sharedJob.sequence = 2;
  f.sharedJob.total = 1000;
  f.sharedJob.totalKnown = true;
  ASSERT_TRUE(s.pollDetail());
  EXPECT_EQ(s.scene(), DetailScene::Download);
  f.sharedJob.sequence = 3;
  f.sharedJob.state = DownloadState::Failed;
  f.sharedJob.error = DownloadError::NoSpace;
  ASSERT_TRUE(s.pollDetail());
  EXPECT_EQ(s.scene(), DetailScene::SpaceError);
  EXPECT_EQ(s.detailButton(s.focus()).action, DetailControl::Back);
  s.selectDetail(0);
  s.activateDetail();
  EXPECT_EQ(f.resumes, 1);
  s.activateDetail();
  EXPECT_EQ(f.cancels, 1);
  EXPECT_EQ(s.scene(), DetailScene::Canceling);
  f.sharedJob.sequence = 4;
  f.sharedJob.state = DownloadState::Complete;
  ASSERT_TRUE(s.pollDetail());
  EXPECT_EQ(s.scene(), DetailScene::Canceled);
  EXPECT_EQ(f.opens, 0);
}
TEST(Detail, NativeOpenReportsMissingAndParseFailureButRejectsRetiredRequests) {
  for (auto outcome : {NativeOpenState::Missing, NativeOpenState::Failed}) {
    Fake f;
    BookDetailSurface s(f);
    ASSERT_TRUE(s.enterDetail(key()));
    s.activateDetail();
    f.opened.state = outcome;
    const auto report = f.opened;
    ++f.opened.sequence;
    EXPECT_FALSE(s.pollDetail());
    f.opened = report;
    ASSERT_TRUE(s.pollDetail());
    EXPECT_EQ(s.scene(), outcome == NativeOpenState::Missing ? DetailScene::Missing : DetailScene::OpenError);
    s.leaveDetail();
    s.enterDetail(key());
    EXPECT_FALSE(s.pollDetail());
    EXPECT_EQ(s.scene(), DetailScene::Local);
  }
}
TEST(Detail, BothMetadataPageDirectionsAreBoundedAndOwnerScoped) {
  Fake f;
  BookDetailSurface s(f);
  ASSERT_TRUE(s.enterDetail(key()));
  EXPECT_FALSE(s.pageDetail(-1));
  EXPECT_FALSE(s.pageDetail(1));
  f.value.pages = 2;
  f.publish(DetailScene::Local);
  ASSERT_TRUE(s.pollDetail());
  ASSERT_TRUE(s.pageDetail(1));
  EXPECT_EQ(f.last.page, 1);
  f.value.page = 1;
  f.publish(DetailScene::Metadata);
  ASSERT_TRUE(s.pollDetail());
  EXPECT_FALSE(s.pageDetail(1));
  ASSERT_TRUE(s.pageDetail(-1));
  EXPECT_EQ(f.last.page, 0);
  f.owner.epoch++;
  EXPECT_FALSE(s.pageDetail(1));
}
TEST(Detail, InvalidOpaqueFileChoiceIsNeverTruncatedToAPublicOrdinal) {
  Fake f;
  BookDetailSurface s(f);
  ASSERT_TRUE(s.enterDetail(key()));
  f.value.fileCount = 1;
  f.value.files[0].choice = 0x123456789ULL;
  f.publish(DetailScene::Files);
  ASSERT_TRUE(s.pollDetail());
  s.activateDetail();
  EXPECT_EQ(f.downloads, 0);
  EXPECT_EQ(s.scene(), DetailScene::DownloadError);
}

TEST(Detail, SharedTransferErrorsRetainTheContractRecoveryFocus) {
  for (const auto error :
       {DownloadError::NoSpace, DownloadError::Digest, DownloadError::Edition, DownloadError::StorageFailure}) {
    Fake f;
    BookDetailSurface surface(f);
    ASSERT_TRUE(surface.enterDetail(key()));
    f.value.canOpen = false;
    f.value.online = true;
    f.publish(DetailScene::Remote);
    ASSERT_TRUE(surface.pollDetail());
    f.sharedJob = {55, 1, 10, 100, DownloadState::Transferring, DownloadError::None, true};
    surface.activateDetail();
    f.sharedJob.sequence = 2;
    f.sharedJob.state = DownloadState::Failed;
    f.sharedJob.error = error;
    ASSERT_TRUE(surface.pollDetail());
    const auto expected = error == DownloadError::NoSpace          ? DetailScene::SpaceError
                          : error == DownloadError::StorageFailure ? DetailScene::DownloadError
                                                                   : DetailScene::VerifyError;
    EXPECT_EQ(surface.scene(), expected);
    EXPECT_EQ(surface.detailButton(surface.focus()).action,
              expected == DetailScene::DownloadError ? DetailControl::Retry : DetailControl::Back);
  }
  Fake f;
  BookDetailSurface surface(f);
  ASSERT_TRUE(surface.enterDetail(key()));
  f.value.canOpen = false;
  f.value.online = true;
  f.publish(DetailScene::Remote);
  surface.pollDetail();
  f.sharedJob = {77, 1, 100, 100, DownloadState::Linking, DownloadError::StorageFailure, true};
  surface.activateDetail();
  EXPECT_EQ(surface.scene(), DetailScene::LinkError);
  EXPECT_EQ(f.opens, 0);
}
TEST(Detail, SharedTransferRejectsForeignJobAndOldSequenceAndNeverReopensAfterBack) {
  Fake f;
  BookDetailSurface surface(f);
  ASSERT_TRUE(surface.enterDetail(key()));
  f.value.canOpen = false;
  f.value.online = true;
  f.publish(DetailScene::Remote);
  surface.pollDetail();
  f.sharedJob = {55, 4, 400, 1000, DownloadState::Transferring, DownloadError::None, true};
  surface.activateDetail();
  EXPECT_EQ(surface.scene(), DetailScene::Download);
  f.sharedJob = {56, 5, 1000, 1000, DownloadState::Complete, DownloadError::None, true};
  EXPECT_FALSE(surface.pollDetail());
  f.sharedJob.id = 55;
  f.sharedJob.sequence = 3;
  EXPECT_FALSE(surface.pollDetail());
  surface.backDetail();
  f.sharedJob.sequence = 5;
  surface.pollDetail();
  EXPECT_EQ(surface.scene(), DetailScene::Local);
  EXPECT_EQ(f.opens, 0);
}
TEST(Detail, RejectedCancelDoesNotSuppressTheRealCompletion) {
  Fake f;
  BookDetailSurface surface(f);
  ASSERT_TRUE(surface.enterDetail(key()));
  f.publish(DetailScene::Download);
  surface.pollDetail();
  f.accepted = false;
  surface.activateDetail();
  EXPECT_EQ(surface.scene(), DetailScene::Download);
  f.sharedJob.state = DownloadState::Complete;
  ++f.sharedJob.sequence;
  ASSERT_TRUE(surface.pollDetail());
  EXPECT_EQ(surface.scene(), DetailScene::Ready);
  EXPECT_EQ(f.opens, 0);
}

TEST(Detail, NativeParsingReleasesPublisherScratchAndFailureRefreshKeepsTheError) {
  Fake f;
  BookDetailSurface surface(f);
  ASSERT_TRUE(surface.enterDetail(key()));
  const auto oldRequest = f.last.request;
  surface.activateDetail();
  surface.suspendDetailLookup();
  EXPECT_EQ(f.retires, 1);
  f.opened.state = NativeOpenState::Failed;
  ASSERT_TRUE(surface.pollDetail());
  EXPECT_EQ(surface.scene(), DetailScene::OpenError);
  EXPECT_GT(f.last.request, oldRequest);
  ASSERT_TRUE(surface.pollDetail());
  EXPECT_EQ(surface.scene(), DetailScene::OpenError);
  EXPECT_EQ(surface.detailButton(surface.focus()).action, DetailControl::Back);
}

TEST(Detail, AdmittedConnectionFailurePublishesTypedRecoveryInsteadOfWaitingForever) {
  for (auto error : {DownloadError::Connection, DownloadError::Authentication}) {
    Fake f;
    BookDetailSurface surface(f);
    surface.enterDetail(key());
    f.value.canOpen = false;
    f.publish(DetailScene::OfflineRemote);
    surface.pollDetail();
    surface.activateDetail();
    surface.selectDetail(0);
    surface.activateDetail();
    EXPECT_EQ(f.connects, 1u);
    f.sharedJob = {0, 1, 0, 0, DownloadState::Failed, error};
    EXPECT_TRUE(surface.pollDetail());
    EXPECT_EQ(surface.scene(),
              error == DownloadError::Authentication ? DetailScene::AuthError : DetailScene::ConnectError);
  }
}
TEST(Detail, StatusWithoutAnUndoCapabilityOffersOnlyDone) {
  Fake f;
  BookDetailSurface surface(f);
  surface.enterDetail(key());
  f.value.canUndo = false;
  f.publish(DetailScene::Status);
  ASSERT_TRUE(surface.pollDetail());
  ASSERT_EQ(surface.count(), 1);
  EXPECT_EQ(surface.detailButton(0).action, DetailControl::Done);
}
}  // namespace
