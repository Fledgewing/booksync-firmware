#include <HalStorage.h>
#include <gtest/gtest.h>

#include "booksync/services/PositionPolicy.h"
#include "booksync/services/ProgressView.h"
using namespace booksync;
namespace {
struct ProgressViewTest : testing::Test {
  storage::ScopeView scope{"source", "account"};
  storage::SourceIdentity source;
  storage::SourcePaths paths;
  ProgressView view;
  storage::PositionRecord record;
  BookRow row;
  void SetUp() override {
    card = {};
    source.book.bytes[0] = 1;
    source.edition.bytes[0] = 2;
    source.revision.bytes[0] = 3;
    record.scope = scope;
    record.source = source;
    record.remote = {true, true, .2, 200, 0x101, 1, "remote", "device"};
    ASSERT_TRUE(paths.set(scope, source, ".position"));
    row.readingKnown = true;
    row.page = 90;
    row.pages = 100;
    bindCompletionReader(nullptr);
  }
  void save() {
    storage::PositionStore store(paths.paths());
    ASSERT_TRUE(store.save(record));
  }
};
}  // namespace
TEST_F(ProgressViewTest, NewerLowerRemotePercentageDoesNotMoveNativePosition) {
  save();
  card.files["/progress.bin"] = "unchanged native bytes";
  view.apply(scope, source, "/book.epub", row, 100);
  EXPECT_TRUE(row.progressKnown);
  EXPECT_EQ(row.progressPercent, 20);
  EXPECT_EQ(row.page, 90u);
  EXPECT_EQ(row.pages, 100u);
  EXPECT_EQ(card.files["/progress.bin"], "unchanged native bytes");
}
TEST_F(ProgressViewTest, OlderRemoteAndUnknownLocalTimeKeepLocalPercentage) {
  save();
  view.apply(scope, source, "/book.epub", row, 300);
  EXPECT_FALSE(row.progressKnown);
  view.apply(scope, source, "/book.epub", row, 0);
  EXPECT_FALSE(row.progressKnown);
}
TEST_F(ProgressViewTest, MarkerRedatingAndPendingOverrideAreNotNewerMovement) {
  record.marker = record.remote;
  record.marker.at = 300;
  save();
  view.apply(scope, source, "/book.epub", row, 100);
  EXPECT_FALSE(row.progressKnown);
  record.marker = {};
  record.remote.redated = true;
  save();
  view.apply(scope, source, "/book.epub", row, 100);
  EXPECT_FALSE(row.progressKnown);
  record.remote.redated = false;
  record.overridePlace = record.remote;
  record.overridePlace.at = 250;
  save();
  view.apply(scope, source, "/book.epub", row, 100);
  EXPECT_FALSE(row.progressKnown);
}
TEST_F(ProgressViewTest, ExactScopeEditionRevisionAndNativeObservationAreRequired) {
  save();
  auto other = source;
  other.revision.bytes[1] = 9;
  view.apply(scope, other, "/book.epub", row, 100);
  EXPECT_FALSE(row.progressKnown);
  view.apply({"source", "other"}, source, "/book.epub", row, 100);
  EXPECT_FALSE(row.progressKnown);
  storage::LocalReading latest;
  ASSERT_TRUE(latest.save(scope, source, {300, 95, 100, 12, true}));
  view.apply(scope, source, "/book.epub", row);
  EXPECT_FALSE(row.progressKnown);
  EXPECT_EQ(row.page, 95u);
}
TEST_F(ProgressViewTest, MissingProgressRetainsLocalAndFinishedIsIndependent) {
  bindCompletionReader([](std::string_view) { return true; });
  view.apply(scope, source, "/book.epub", row, 100);
  EXPECT_TRUE(row.finished);
  EXPECT_FALSE(row.progressKnown);
  bindCompletionReader(nullptr);
}

TEST_F(ProgressViewTest, SmallOwnerHandlesMissingThenGrowingAndShrinkingRecords) {
  static_assert(sizeof(ProgressView) < 2048, "Empty Home must not retain a maximum position payload");
  view.apply(scope, source, "/book.epub", row, 100);
  EXPECT_FALSE(row.progressKnown);
  EXPECT_EQ(row.page, 90u);
  save();
  view.apply(scope, source, "/book.epub", row, 100);
  EXPECT_TRUE(row.progressKnown);
  EXPECT_EQ(row.progressPercent, 20);
  const std::string large(storage::PositionStore::MaxRaw, 'x');
  record.remote.raw = large;
  record.remote.percentage = .7;
  save();
  view.apply(scope, source, "/book.epub", row, 100);
  EXPECT_TRUE(row.progressKnown);
  EXPECT_EQ(row.progressPercent, 70);
  record.remote.raw = "small";
  record.remote.percentage = .3;
  save();
  view.apply(scope, source, "/book.epub", row, 100);
  EXPECT_TRUE(row.progressKnown);
  EXPECT_EQ(row.progressPercent, 30);
}
