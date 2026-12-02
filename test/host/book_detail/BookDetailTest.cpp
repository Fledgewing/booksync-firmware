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
      value.canOpen = value.canDownload = value.canStatus = value.canRemove = true;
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
  CommandStatus open(BookKey) override {
    ++opens;
    return accepted ? CommandStatus::Accepted : CommandStatus::Unavailable;
  }
  void publish(DetailScene scene) {
    value.scene = scene;
    ++value.revision;
    value.operation = last.operation;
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
TEST(Detail, FileChoiceUsesOpaqueTokenAndAllFiveControlsRemainReachable) {
  Fake f;
  BookDetailSurface s(f);
  s.enterDetail(key());
  f.value.fileCount = 4;
  f.value.files[2].choice = 0x123456789ULL;
  f.publish(DetailScene::Files);
  ASSERT_TRUE(s.pollDetail());
  ASSERT_EQ(s.count(), 5);
  s.selectDetail(2);
  s.activateDetail();
  EXPECT_EQ(f.last.choice, 0x123456789ULL);
  EXPECT_EQ(f.last.action, DetailAction::ChooseFile);
  s.selectDetail(4);
  s.activateDetail();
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

}  // namespace
