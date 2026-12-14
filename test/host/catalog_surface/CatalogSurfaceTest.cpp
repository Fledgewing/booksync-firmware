#include <gtest/gtest.h>

#include <algorithm>
#include <memory>

#include "booksync/ui/Catalog.h"

namespace {
using namespace booksync;
// Native tests own the same buffers as CatalogActivity, without hardware
// allocation policy leaking into the portable UI controller.
struct CatalogTestBuffers {
  QueryResult result;
  LibraryWindow covers;
};
class TestCatalogSurface : private CatalogTestBuffers, public CatalogSurface {
 public:
  explicit TestCatalogSurface(Library& library)
      : CatalogTestBuffers(), CatalogSurface(library, CatalogTestBuffers::result, CatalogTestBuffers::covers) {}
};
// The C3 (text-only) hub: a five-row page and no shelf window.
class CompactCatalogSurface : private CompactQueryResult, public CatalogSurface {
 public:
  explicit CompactCatalogSurface(Library& library)
      : CompactQueryResult(), CatalogSurface(library, static_cast<CompactQueryResult&>(*this)) {}
};
class Fixture : public Library {
 public:
  Fixture() {
    summary.provenance.accountEpoch = owner.accountEpoch;
    summary.downloadLogin = true;
  }
  Snapshot owner{};
  CatalogSummary summary{};
  QueryResult result{};
  QueryRequest wanted{};
  CatalogSources sources{};
  DownloadChoices choices{};
  DownloadStatus job{};
  unsigned retires = 0;
  uint64_t retiredId = 0;
  void retireQuery(uint64_t id) override {
    ++retires;
    retiredId = id;
  }
  unsigned queries = 0, batches = 0, opens = 0, starts = 0, cancels = 0, connects = 0, syncs = 0, fullSyncs = 0;
  mutable unsigned reads = 0;
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override {
    ++reads;
    return owner;
  }
  bool browsedOnDevice = false;
  CommandStatus submit(Intent intent) override {
    if (intent == Intent::BrowseOnDevice) browsedOnDevice = true;
    if (intent == Intent::QuickSync) ++syncs;
    if (intent == Intent::Sync) ++fullSyncs;
    return CommandStatus::Accepted;
  }
  CatalogSummary catalogSummary() const override {
    ++reads;
    return summary;
  }
  bool requestQuery(const QueryRequest& q) override {
    ++queries;
    wanted = q;
    result.requestId = q.requestId;
    return true;
  }
  void readQuery(QueryResult& out) const override {
    ++reads;
    out = result;
  }
  void readCompactQuery(CompactQueryResult& out) const override {
    ++reads;
    out.clear();
    static_cast<QueryResultInfo&>(out) = result;
    for (uint16_t i = 0; i < result.count && i < out.entries.size(); ++i) out.entries[i] = result.entries[i];
  }
  bool requestBatch(WindowBatchRequest) override {
    ++batches;
    return true;
  }
  bool requestCatalogSources(CatalogSourceRequest) override { return true; }
  void readCatalogSources(CatalogSources& out) const override { out = sources; }
  void readDownloadChoices(BookKey, DownloadChoices& out) const override { out = choices; }
  DownloadStatus bookDownloadStatus(BookKey) const override { return job; }
  CommandStatus connectForDownload(BookKey) override {
    ++connects;
    return CommandStatus::Accepted;
  }
  CommandStatus download(BookKey, uint8_t) override {
    ++starts;
    return CommandStatus::Accepted;
  }
  CommandStatus open(BookKey) override {
    ++opens;
    return CommandStatus::Accepted;
  }
  CommandStatus cancelDownload(uint64_t) override {
    ++cancels;
    return CommandStatus::Accepted;
  }
  void ready(QueryTruth local = QueryTruth::Yes) {
    result.provenance.accountEpoch = owner.accountEpoch;
    result.requestId = wanted.requestId;
    result.availability = Availability::Ready;
    result.count = 1;
    result.bytes = sizeof(QueryEntry);
    result.matchedBooks = 3;
    result.entries[0].onDevice = local;
    result.entries[0].book.title[0] = 'A';
    result.entries[0].book.key.provenance.accountEpoch = owner.accountEpoch;
  }
};
TEST(CatalogSurface, CoveredChildReleasesPresentationAndRestoresOnlySameOwnerNavigation) {
  static_assert(sizeof(CatalogSurface::ReturnState) < 2048);
  Fixture f;
  CatalogSurface::ReturnState saved;
  auto ui = std::make_unique<TestCatalogSurface>(f);
  ui->enterCatalog();
  ui->browseCatalog(CatalogRoot::OnCard);
  f.ready();
  f.result.matchedBooks = 30;
  f.result.hasMore = true;
  ui->pollCatalog();
  ASSERT_TRUE(ui->pageCatalog(1));
  const auto offset = ui->catalogOffset();
  const auto id = f.wanted.requestId;
  ui->selectCatalogControl(1);
  const auto focus = ui->catalogFocus();
  ui->saveCatalogReturn(saved);
  EXPECT_FALSE(ui->catalogLive());
  EXPECT_EQ(f.retiredId, id);
  ui.reset();  // The activity releases all 26 KiB while its child is visible.
  f.result.clear();
  ui = std::make_unique<TestCatalogSurface>(f);
  ASSERT_TRUE(ui->restoreCatalogReturn(saved));
  EXPECT_GT(f.wanted.requestId, id);
  EXPECT_EQ(ui->catalogRoot(), CatalogRoot::OnCard);
  EXPECT_EQ(ui->catalogOffset(), offset);
  EXPECT_EQ(ui->catalogFocus(), focus);
  EXPECT_EQ(ui->catalogState(), CatalogSurface::State::Loading);
  f.ready();
  ui->pollCatalog();
  EXPECT_STREQ(ui->catalogResult().entries[0].book.title.data(), "A");
  ui->saveCatalogReturn(saved);
  ui.reset();
  ++f.owner.accountEpoch;
  ui = std::make_unique<TestCatalogSurface>(f);
  EXPECT_FALSE(ui->restoreCatalogReturn(saved));
  EXPECT_FALSE(ui->catalogLive());
}
TEST(CatalogSurface, CoveredDetailRetiresOnlyLookupAndResumesSamePageWithFreshIdentity) {
  Fixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::OnCard);
  f.ready();
  ui.pollCatalog();
  const auto id = f.wanted.requestId;
  const auto panel = ui.catalogPanel();
  const auto offset = ui.catalogOffset();
  ui.suspendCatalogLookup();
  EXPECT_EQ(f.retiredId, id);
  EXPECT_EQ(f.retires, 1u);
  ui.suspendCatalogLookup();
  EXPECT_EQ(f.retires, 1u);
  const auto reads = f.reads;
  f.result.clear();  // The production facade has destroyed its query worker.
  EXPECT_FALSE(ui.pollCatalog());
  EXPECT_EQ(f.reads, reads);
  EXPECT_EQ(ui.catalogPanel(), panel);
  ui.resumeCatalogLookup();
  EXPECT_GT(f.wanted.requestId, id);
  EXPECT_EQ(ui.catalogRoot(), CatalogRoot::OnCard);
  EXPECT_EQ(ui.catalogOffset(), offset);
  const auto queries = f.queries;
  ui.resumeCatalogLookup();
  EXPECT_EQ(f.queries, queries);
  f.ready();
  EXPECT_TRUE(ui.pollCatalog());
  EXPECT_STREQ(ui.catalogResult().entries[0].book.title.data(), "A");
  ui.suspendCatalogLookup();
  ++f.owner.accountEpoch;
  ui.resumeCatalogLookup();
  EXPECT_FALSE(ui.catalogLive());
}
TEST(CatalogSurface, EntryIsCachedAndNeverConnects) {
  Fixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Dashboard);
  EXPECT_EQ(f.batches, 1u);
  EXPECT_EQ(f.connects, 0u);
  EXPECT_EQ(f.queries, 0u);
  const auto reads = f.reads;
  (void)ui.catalogSummaryValue();
  (void)ui.catalogResult();
  (void)ui.catalogControls();
  EXPECT_EQ(f.reads, reads);
}
TEST(CatalogSurface, LocalBookOpensWithoutDownload) {
  Fixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::OnCard);
  f.ready();
  ui.pollCatalog();
  EXPECT_EQ(ui.activateCatalogRow(0), CommandStatus::Accepted);
  EXPECT_EQ(f.opens, 1u);
  EXPECT_EQ(f.starts, 0u);
}
TEST(CatalogSurface, OfflineCancelStartsNothing) {
  Fixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::All);
  f.ready(QueryTruth::No);
  ui.pollCatalog();
  ui.activateCatalogRow(0);
  EXPECT_EQ(ui.catalogDialog(), CatalogSurface::Dialog::Offline);
  ui.backCatalog();
  EXPECT_EQ(f.starts, 0u);
  EXPECT_EQ(f.connects, 0u);
  EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Books);
}
TEST(CatalogSurface, RetiredControllerNeverReadsOrOpens) {
  Fixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.retireCatalog();
  const auto reads = f.reads;
  EXPECT_FALSE(ui.pollCatalog());
  EXPECT_EQ(f.reads, reads);
  EXPECT_EQ(ui.activateCatalogRow(0), CommandStatus::Unavailable);
  EXPECT_EQ(f.opens, 0u);
}
}  // namespace

#include "SceneFixture.h"
namespace {
class CatalogApprovedScenes : public testing::TestWithParam<unsigned> {};
TEST_P(CatalogApprovedScenes, CachedStateAndNoImplicitConnection) {
  catalogFixture::SceneLibrary library;
  library.configureScene(GetParam());
  TestCatalogSurface ui(library);
  ui.enterCatalog();
  catalogFixture::arrange(ui, library);
  EXPECT_TRUE(ui.catalogLive());
  EXPECT_EQ(library.connects, 0u);
  const auto reads = library.reads;
  (void)ui.catalogPanel();
  (void)ui.catalogState();
  (void)ui.catalogSummaryValue();
  (void)ui.catalogResult();
  (void)ui.catalogCovers();
  (void)ui.catalogSourcesValue();
  EXPECT_EQ(library.reads, reads) << "paint accessors must not call Library";
  const auto scene = GetParam();
  if (scene < 6 && scene != 1) EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Dashboard);
  if (scene == 6 || scene == 7 || scene == 15) EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Groups);
  if (scene == 13) EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Empty);
  if (scene == 14) EXPECT_EQ(ui.catalogState(), CatalogSurface::State::NotSaved);
  if (scene == 16) EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Error);
  if (scene == 17) EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Unsupported);
  if (scene == 18) EXPECT_EQ(ui.catalogDialog(), CatalogSurface::Dialog::Choices);
  if (scene == 19) EXPECT_EQ(ui.catalogDialog(), CatalogSurface::Dialog::Offline);
  if (scene == 20) EXPECT_TRUE(ui.catalogPreparing());
  if (scene >= 21 && scene <= 24) EXPECT_EQ(ui.catalogDialog(), CatalogSurface::Dialog::TransferInfo);
  if (scene == 26) EXPECT_EQ(ui.catalogDialog(), CatalogSurface::Dialog::Login);
  if (scene == 27) EXPECT_EQ(ui.catalogInlineError(), DownloadError::NoSpace);
  if (scene == 29) {
    EXPECT_EQ(ui.catalogDialog(), CatalogSurface::Dialog::None);
    EXPECT_EQ(ui.catalogResult().entries[1].onDevice, QueryTruth::Yes);
    EXPECT_EQ(library.opens, 0u);
  }
}
INSTANTIATE_TEST_SUITE_P(Approved, CatalogApprovedScenes, testing::Range(0u, 30u),
                         [](const testing::TestParamInfo<unsigned>& info) {
                           std::string name = catalogFixture::names[info.param];
                           for (char& c : name)
                             if (c == '-') c = '_';
                           return name;
                         });
TEST(CatalogStateMachine, CancelConnectAndAccountChangeDoNotResurrect) {
  catalogFixture::SceneLibrary f;
  f.configureScene(19);
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  catalogFixture::arrange(ui, f);
  ui.backCatalog();
  EXPECT_EQ(f.connects, 0u);
  EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Books);
  ui.activateCatalogRow(1);
  ui.catalogDialogAction(0);
  EXPECT_EQ(f.connects, 1u);
  ui.backCatalog();
  f.summary.online = true;
  ++f.summary.publication;
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogDialog(), CatalogSurface::Dialog::None);
  EXPECT_EQ(f.starts, 0u);
  ++f.owner.accountEpoch;
  ui.pollCatalog();
  EXPECT_FALSE(ui.catalogLive());
  const auto reads = f.reads;
  ui.pollCatalog();
  EXPECT_EQ(f.reads, reads);
}
TEST(CatalogStateMachine, CoveredPresentationRestoresNestedSourceHistory) {
  catalogFixture::SceneLibrary f;
  f.configureScene(12);
  CatalogSurface::ReturnState saved;
  auto ui = std::make_unique<TestCatalogSurface>(f);
  ui->enterCatalog();
  catalogFixture::arrange(*ui, f);
  ASSERT_EQ(ui->catalogOffset(), 5u);
  ui->saveCatalogReturn(saved);
  ui.reset();
  ui = std::make_unique<TestCatalogSurface>(f);
  ASSERT_TRUE(ui->restoreCatalogReturn(saved));
  EXPECT_EQ(ui->catalogOffset(), 5u);
  EXPECT_STREQ(ui->catalogScopeTitle(), "Short reads");
  ui->backCatalog();
  ui->pollCatalog();
  EXPECT_EQ(ui->catalogPanel(), CatalogSurface::Panel::Sources);
  EXPECT_EQ(ui->catalogFocus(), 0u);
  ui->backCatalog();
  EXPECT_EQ(ui->catalogPanel(), CatalogSurface::Panel::Dashboard);
}
TEST(CatalogStateMachine, NestedBackRestoresScopeCursorAndFocus) {
  catalogFixture::SceneLibrary f;
  f.configureScene(12);
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  catalogFixture::arrange(ui, f);
  EXPECT_EQ(ui.catalogOffset(), 5u);
  EXPECT_STREQ(ui.catalogScopeTitle(), "Short reads");
  ui.backCatalog();
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Sources);
  EXPECT_EQ(ui.catalogFocus(), 0u);  // The approved fixture entered the first saved list.
  ui.backCatalog();
  EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Dashboard);
}
TEST(CatalogStateMachine, RetiredOpenIntentCannotOpenCompletedDownload) {
  catalogFixture::SceneLibrary f;
  f.configureScene(18);
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  catalogFixture::arrange(ui, f);
  ui.chooseCatalogDownload(1);
  EXPECT_EQ(f.starts, 1u);
  ui.backCatalog();
  f.status.sequence = ++f.sequence;
  f.status.state = DownloadState::Complete;
  f.status.id = 8;
  ui.pollCatalog();
  EXPECT_EQ(f.opens, 0u);
}
TEST(CatalogStateMachine, ActiveVerifiedCompletionOpensOnce) {
  catalogFixture::SceneLibrary f;
  f.configureScene(18);
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  catalogFixture::arrange(ui, f);
  ui.chooseCatalogDownload(1);
  f.status.sequence = ++f.sequence;
  f.status.state = DownloadState::Complete;
  f.status.id = 8;
  ui.pollCatalog();
  ui.pollCatalog();
  EXPECT_EQ(f.opens, 1u);
}
TEST(CatalogStateMachine, OversizeAndUnterminatedValuesDoNotBecomeActions) {
  Fixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::All);
  f.ready();
  f.result.entries[0].book.title.fill('x');
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Error);
  EXPECT_EQ(ui.activateCatalogRow(0), CommandStatus::Unavailable);
  ui.retireCatalog();
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::All);
  f.ready();
  f.result.bytes = LibraryBytes + 1;
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Error);
}
}  // namespace

namespace {
TEST(CatalogStateMachine, DashboardFileTruthDoesNotComeFromCoverIdentity) {
  catalogFixture::SceneLibrary f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.pollCatalog();
  EXPECT_EQ(ui.activateCatalogShelfBook(0), CommandStatus::Accepted);
  EXPECT_EQ(f.opens, 1u);
  f.window.fileAvailability[0] = FileAvailability::Unknown;
  ++f.sequence;
  ui.pollCatalog();
  EXPECT_EQ(ui.activateCatalogShelfBook(0), CommandStatus::Unavailable);
  EXPECT_TRUE(ui.catalogAvailabilityUnknown());
  EXPECT_EQ(f.opens, 1u);
  EXPECT_EQ(f.starts, 0u);
}
TEST(CatalogStateMachine, BusyAndMissingRemainDifferent) {
  Fixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::All);
  f.result.pending = true;
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Loading);
}
TEST(CatalogStateMachine, PreviousPageIsNotADeadFocusStop) {
  catalogFixture::SceneLibrary f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::All);
  ui.pollCatalog();
  ui.selectCatalogControl(ui.catalogVisibleRows());
  ui.stepCatalog(1);
  EXPECT_EQ(ui.catalogFocus(), ui.catalogVisibleRows() + 2);
}
TEST(CatalogStateMachine, NestedQueryOwnerRestoresTheParentRequest) {
  catalogFixture::SceneLibrary f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::All);
  ui.pollCatalog();
  const auto before = f.wanted.requestId;
  f.result.requestId = before + 100;
  ++f.sequence;
  ui.pollCatalog();
  EXPECT_GT(f.wanted.requestId, before);
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Ready);
}
TEST(CatalogStateMachine, TransferDialogBackRestoresTheSelectedRow) {
  catalogFixture::SceneLibrary f;
  f.configureScene(19);
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  catalogFixture::arrange(ui, f);
  EXPECT_EQ(ui.catalogFocus(), 0);
  ui.backCatalog();
  EXPECT_EQ(ui.catalogFocus(), 1);
}
}  // namespace

namespace {
TEST(CatalogStateMachine, ReadFailureKeepsLastGoodLocalRowsWithoutRemoteActions) {
  catalogFixture::SceneLibrary f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::All);
  ui.pollCatalog();
  f.result.availability = Availability::Unavailable;
  f.result.count = 0;
  ++f.sequence;
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Error);
  ASSERT_EQ(ui.catalogVisibleRows(), 5);
  EXPECT_EQ(ui.activateCatalogRow(0), CommandStatus::Accepted);
  EXPECT_EQ(f.opens, 1u);
  EXPECT_EQ(ui.activateCatalogRow(1), CommandStatus::Unavailable);
  EXPECT_EQ(f.starts, 0u);
}
}  // namespace

namespace {
TEST(CatalogStateMachine, CoverRequestsYieldAtFourAndX3RequestsNone) {
  catalogFixture::SceneLibrary f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.pollCatalog();
  EXPECT_EQ(f.coverRequests, 4u);
  ui.pollCatalog();
  EXPECT_EQ(f.coverRequests, 8u);
  ui.retireCatalog();
  f.coverRequests = 0;
  ui.enterCatalog(true);
  ui.pollCatalog();
  EXPECT_EQ(f.coverRequests, 0u);
}
TEST(CatalogStateMachine, TextOnlyHubShowsOnlyBrowseRowsWithoutShelfWorkspace) {
  // After a boot sync a C3 keeps ~12 KiB above its heap floor. The hub's
  // Discover/Recently added shelves needed a 6.6 KiB window plus up to 8 KiB of
  // shelf and 9.4 KiB of scan workspace and dropped the C3 below its floors.
  // The text-only hub requests no shelves and still browses its four roots.
  Fixture f;
  f.summary.books = {10020, Availability::Ready};
  CompactCatalogSurface ui(f);
  ui.enterCatalog(true);
  ASSERT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Dashboard);
  ASSERT_EQ(f.batches, 0u);
  EXPECT_FALSE(ui.catalogShelves());
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Ready);
  // Focus starts on Catalog and never steps back onto a missing shelf control.
  EXPECT_EQ(ui.catalogFocus(), 10u);
  ui.stepCatalog(-1);
  EXPECT_EQ(ui.catalogFocus(), 10u);
  ui.selectCatalogControl(0);
  EXPECT_EQ(ui.activateCatalog(), CommandStatus::Unavailable);
  EXPECT_EQ(ui.activateCatalogShelfBook(0), CommandStatus::Unavailable);
  EXPECT_EQ(ui.catalogDetails(1), CommandStatus::Unavailable);
  for (const uint8_t control : {uint8_t(11), uint8_t(12)}) {
    ui.selectCatalogControl(control);
    ASSERT_EQ(ui.catalogFocus(), control);
    EXPECT_EQ(ui.activateCatalog(), CommandStatus::Accepted);
    EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Groups);
    EXPECT_LE(f.wanted.limit, 5u);
    f.ready();
    ui.pollCatalog();
    EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Ready);
    EXPECT_EQ(ui.catalogResult().count, 1u);
    EXPECT_EQ(ui.backCatalog(), true);
    ui.pollCatalog();
    EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Dashboard);
  }
  EXPECT_EQ(f.batches, 0u);
}
TEST(CatalogStateMachine, TextOnlyOnCardTileOpensACompactListInsteadOfGrowingTheHub) {
  // The C3 hub holds full-size query blocks; opening On card inside it took the
  // X3 below its internal heap floor. Text-only hubs hand On card to a compact
  // book-list child; the S3 hub keeps browsing in place.
  for (const bool textOnly : {true, false}) {
    Fixture f;
    TestCatalogSurface ui(f);
    ui.enterCatalog(textOnly);
    ui.pollCatalog();
    ui.selectCatalogControl(13);
    ASSERT_EQ(ui.catalogFocus(), 13u);
    const unsigned queries = f.queries;
    EXPECT_EQ(ui.activateCatalog(), CommandStatus::Accepted);
    if (textOnly) {
      EXPECT_TRUE(f.browsedOnDevice);
      EXPECT_EQ(f.queries, queries);
      EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Dashboard);
    } else {
      EXPECT_FALSE(f.browsedOnDevice);
      EXPECT_EQ(ui.catalogRoot(), CatalogRoot::OnCard);
    }
  }
}
TEST(CatalogStateMachine, GroupBookAndAllLinkHaveDifferentActions) {
  catalogFixture::SceneLibrary f;
  f.configureScene(6);
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  catalogFixture::arrange(ui, f);
  ui.selectCatalogControl(0);
  EXPECT_EQ(ui.activateCatalog(), CommandStatus::Accepted);
  EXPECT_EQ(f.opens, 1u);
  ui.selectCatalogControl(ui.catalogVisibleRows() + 3);
  EXPECT_EQ(ui.activateCatalog(), CommandStatus::Accepted);
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Books);
  EXPECT_EQ(f.wanted.filter.authors.count, 1u);
}
}  // namespace

namespace {
TEST(CatalogStateMachine, ForeignJobCompletionCannotUseTheOriginalOpenIntent) {
  catalogFixture::SceneLibrary f;
  f.configureScene(18);
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  catalogFixture::arrange(ui, f);
  ui.chooseCatalogDownload(0);
  f.status.id = 8;
  f.status.sequence = 1;
  f.status.state = DownloadState::Transferring;
  ui.pollCatalog();
  f.status.id = 9;
  f.status.sequence = 2;
  f.status.state = DownloadState::Complete;
  ui.pollCatalog();
  EXPECT_EQ(f.opens, 0u);
}
TEST(CatalogStateMachine, ChunkProgressOnlyRedrawsCoarseSteps) {
  catalogFixture::SceneLibrary f;
  f.configureScene(21);
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  catalogFixture::arrange(ui, f);
  ++f.status.sequence;
  ++f.status.received;
  EXPECT_FALSE(ui.pollCatalog());
  ++f.status.sequence;
  f.status.received += 200000;
  EXPECT_TRUE(ui.pollCatalog());
}
}  // namespace

TEST(CatalogStateMachine, FailedShelfRetryStaysInLibraryAndRequiresExplicitInput) {
  catalogFixture::SceneLibrary library;
  library.configureScene(5);
  TestCatalogSurface ui(library);
  ui.enterCatalog();
  ui.pollCatalog();
  const auto batches = library.batches;
  ui.pollCatalog();
  EXPECT_EQ(library.batches, batches);
  ui.selectCatalogControl(0);
  EXPECT_EQ(ui.activateCatalog(), CommandStatus::Accepted);
  EXPECT_EQ(library.batches, batches + 1);
  EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Dashboard);
  EXPECT_EQ(library.connects, 0u);
}

TEST(CatalogStateMachine, LibraryFailureKeepsSameAccountCachedLocalPreviews) {
  catalogFixture::SceneLibrary library;
  TestCatalogSurface ui(library);
  ui.enterCatalog();
  library.window.fileAvailability[1] = FileAvailability::ServerOnly;
  ui.pollCatalog();
  const auto first = ui.catalogCovers().rows[0].key;
  library.window.count = 0;
  for (unsigned n = 0; n < 2; ++n) {
    library.window.windows[n].availability = Availability::Unavailable;
    library.window.windows[n].count = 0;
    library.window.windows[n].first = 0;
    library.window.windows[n].bytes = sizeof(WindowSpan);
  }
  library.window.publication = ++library.sequence;
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Error);
  ASSERT_EQ(ui.catalogCovers().count, 8);
  EXPECT_TRUE(ui.catalogCovers().rows[0].key == first);
  EXPECT_EQ(ui.activateCatalogShelfBook(0), CommandStatus::Accepted);
  EXPECT_EQ(library.opens, 1u);
  EXPECT_EQ(ui.activateCatalogShelfBook(1), CommandStatus::Unavailable);
  EXPECT_EQ(library.starts, 0u);
  ++library.owner.accountEpoch;
  ui.pollCatalog();
  EXPECT_FALSE(ui.catalogLive());
}

TEST(CatalogStateMachine, BrowseUsesPublishedCountsAndOmitsOnlyUnsupportedRoots) {
  catalogFixture::SceneLibrary library;
  library.summary.libraries.availability = Availability::Unsupported;
  library.summary.collections.availability = Availability::Unsupported;
  TestCatalogSurface ui(library);
  ui.enterCatalog();
  ui.pollCatalog();
  ui.browseCatalogIndex();
  ui.pollCatalog();
  ASSERT_EQ(ui.catalogControls(), 7);
  EXPECT_EQ(ui.catalogRootCount(CatalogRoot::All).value, 10020u);
  EXPECT_EQ(ui.catalogBrowseRootAt(4), CatalogRoot::Authors);
  EXPECT_EQ(ui.catalogBrowseRootAt(5), CatalogRoot::Series);
  EXPECT_EQ(ui.catalogBrowseRootAt(6), CatalogRoot::Lists);
  ui.selectCatalogControl(6);
  EXPECT_EQ(ui.activateCatalog(), CommandStatus::Accepted);
  EXPECT_EQ(ui.catalogRoot(), CatalogRoot::Lists);
}

TEST(CatalogStateMachine, ForeignAccountSummaryNeverPublishesCountsOrDownloadCapabilities) {
  catalogFixture::SceneLibrary library;
  ++library.summary.provenance.accountEpoch;
  TestCatalogSurface ui(library);
  ui.enterCatalog();
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogSummaryValue().books.availability, Availability::NotSaved);
  EXPECT_FALSE(ui.catalogSummaryValue().online);
  EXPECT_FALSE(ui.catalogSummaryValue().downloadLogin);
  EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Error);
}
TEST(CatalogStateMachine, ForeignLateSummaryKeepsOnlyLastOwnAccountCounts) {
  catalogFixture::SceneLibrary library;
  TestCatalogSurface ui(library);
  ui.enterCatalog();
  ui.pollCatalog();
  ++library.summary.provenance.accountEpoch;
  ++library.summary.publication;
  library.summary.books.value = 99999;
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogSummaryValue().books.value, 10020u);
  EXPECT_TRUE(ui.catalogSummaryValue().stale);
  EXPECT_FALSE(ui.catalogSummaryValue().online);
  EXPECT_FALSE(ui.catalogSummaryValue().downloadLogin);
}
TEST(CatalogStateMachine, EmptyForeignWindowCannotPublishItsShelfTotals) {
  catalogFixture::SceneLibrary library;
  TestCatalogSurface ui(library);
  ui.enterCatalog();
  ui.pollCatalog();
  ++library.window.provenance.accountEpoch;
  library.window.count = 0;
  for (unsigned n = 0; n < 2; ++n) {
    library.window.windows[n].first = library.window.windows[n].count = 0;
    library.window.windows[n].bytes = sizeof(WindowSpan);
    library.window.windows[n].total = 99999;
  }
  library.window.publication = ++library.sequence;
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Error);
  EXPECT_EQ(ui.catalogCovers().windowCount, 0);
}

TEST(CatalogStateMachine, SelectingLocalBookRetiresPreviousDownloadAutoOpen) {
  catalogFixture::SceneLibrary library;
  TestCatalogSurface ui(library);
  ui.enterCatalog();
  ui.pollCatalog();
  ui.browseCatalog(CatalogRoot::All);
  ui.pollCatalog();
  ASSERT_EQ(ui.activateCatalogRow(1), CommandStatus::Accepted);
  ASSERT_EQ(ui.chooseCatalogDownload(0), CommandStatus::Accepted);
  library.status.id = 8;
  library.status.state = DownloadState::Transferring;
  library.status.sequence = ++library.sequence;
  ui.pollCatalog();
  ASSERT_EQ(ui.activateCatalogRow(0), CommandStatus::Accepted);
  ASSERT_EQ(library.opens, 1u);
  library.status.state = DownloadState::Complete;
  library.status.sequence = ++library.sequence;
  ui.pollCatalog();
  EXPECT_EQ(library.opens, 1u);
}

TEST(CatalogStateMachine, UnknownAuthorAllUsesMissingMembershipAndRestoresParent) {
  catalogFixture::SceneLibrary library;
  TestCatalogSurface ui(library);
  ui.enterCatalog();
  ui.pollCatalog();
  ui.browseCatalog(CatalogRoot::Authors);
  ui.pollCatalog();
  ASSERT_TRUE(ui.catalogResult().entries[2].missing);
  ASSERT_EQ(ui.activateCatalogRow(2), CommandStatus::Accepted);
  EXPECT_TRUE(library.wanted.filter.withoutAuthor);
  EXPECT_EQ(library.wanted.filter.authors.count, 0);
  ui.pollCatalog();
  EXPECT_TRUE(ui.backCatalog());
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Groups);
  EXPECT_FALSE(library.wanted.filter.withoutAuthor);
}

TEST(CatalogStateMachine, DashboardDetailsUsesDisplayedCoverWithoutCatalogQuery) {
  catalogFixture::SceneLibrary library;
  TestCatalogSurface ui(library);
  ui.enterCatalog();
  ui.pollCatalog();
  ASSERT_EQ(ui.catalogDetails(6), CommandStatus::Accepted);
  EXPECT_TRUE(library.lastDetails == ui.catalogCovers().rows[4].key);
  EXPECT_EQ(library.queries, 0u);
  EXPECT_EQ(library.opens, 0u);
}
TEST(CatalogStateMachine, SourceRootsCannotReuseStaleBookDetailEntries) {
  catalogFixture::SceneLibrary library;
  TestCatalogSurface ui(library);
  ui.enterCatalog();
  ui.pollCatalog();
  ui.browseCatalog(CatalogRoot::All);
  ui.pollCatalog();
  ui.browseCatalog(CatalogRoot::Lists);
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogDetails(0), CommandStatus::Unavailable);
  EXPECT_EQ(library.detailsCalls, 0u);
}
TEST(CatalogStateMachine, DetailsRetiresPendingManifestPresentation) {
  catalogFixture::SceneLibrary library;
  library.configureScene(20);
  TestCatalogSurface ui(library);
  ui.enterCatalog();
  ui.pollCatalog();
  catalogFixture::arrange(ui, library);
  ASSERT_TRUE(ui.catalogPreparing());
  ASSERT_EQ(ui.catalogDetails(1), CommandStatus::Accepted);
  library.choices.availability = Availability::Ready;
  ++library.sequence;
  ui.pollCatalog();
  EXPECT_FALSE(ui.catalogPreparing());
  EXPECT_EQ(ui.catalogDialog(), CatalogSurface::Dialog::None);
  EXPECT_EQ(library.starts, 0u);
}

TEST(CatalogStateMachine, IncompleteZeroRowsDoNotClaimCompleteEmptyMembership) {
  catalogFixture::SceneLibrary library;
  library.configureScene(15);
  TestCatalogSurface ui(library);
  ui.enterCatalog();
  ui.pollCatalog();
  ui.browseCatalog(CatalogRoot::Series);
  ui.pollCatalog();
  library.result.count = 0;
  library.result.bytes = 0;
  library.result.publication = ++library.sequence;
  ui.pollCatalog();
  EXPECT_FALSE(ui.catalogResult().membershipComplete);
  EXPECT_EQ(ui.catalogVisibleRows(), 0);
  EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Ready);
}

TEST(CatalogStateMachine, RemovingGroupingRequeriesBooksWithoutOpeningAnotherSurface) {
  catalogFixture::SceneLibrary f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::Authors);
  ui.pollCatalog();
  ui.selectCatalogControl(ui.catalogVisibleRows() * 2 + 3);
  ASSERT_EQ(ui.activateCatalog(), CommandStatus::Accepted);
  EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Books);
  EXPECT_EQ(f.wanted.filter.group, QueryGroup::None);
  EXPECT_EQ(f.wanted.offset, 0u);
  EXPECT_EQ(f.opens, 0u);
}
TEST(CatalogStateMachine, ApprovedTextRowsAndSourcePagesRemainBounded) {
  catalogFixture::SceneLibrary f;
  TestCatalogSurface ui(f);
  ui.enterCatalog(true);
  ui.browseCatalog(CatalogRoot::All);
  EXPECT_EQ(f.wanted.limit, 5u);
  ui.browseCatalog(CatalogRoot::OnCard);
  EXPECT_EQ(f.wanted.limit, 3u);
  ui.browseCatalog(CatalogRoot::Lists);
  ui.pollCatalog();
  ASSERT_EQ(ui.catalogVisibleRows(), 3u);
  ASSERT_TRUE(ui.pageCatalog(1));
  EXPECT_EQ(ui.catalogOffset(), 3u);
}

// A list whose search index is still being prepared answers "pending". A
// swipe made then must turn the page once the index is ready, not vanish.
void holdQueryForIndex(catalogFixture::SceneLibrary& f) {
  f.result.pending = true;
  f.result.count = 0;
  f.result.hasMore = false;
  f.result.publication = ++f.sequence;
}
void finishIndex(catalogFixture::SceneLibrary& f) {
  const auto queries = f.queries;
  f.requestQuery(f.wanted);  // the same request, now answered with rows
  f.queries = queries;
}
TEST(CatalogStateMachine, SwipeDuringIndexPreparationTurnsThePageWhenReady) {
  catalogFixture::SceneLibrary f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::All);
  holdQueryForIndex(f);
  ui.pollCatalog();
  ASSERT_EQ(ui.catalogState(), CatalogSurface::State::Loading);
  const uint32_t rows = f.wanted.limit;
  const auto queries = f.queries;
  ui.pageCatalog(1);
  EXPECT_EQ(ui.catalogOffset(), 0u);
  EXPECT_EQ(f.queries, queries);
  finishIndex(f);
  EXPECT_TRUE(ui.pollCatalog());
  EXPECT_EQ(ui.catalogOffset(), rows);
  EXPECT_EQ(f.wanted.offset, rows);
  EXPECT_EQ(f.queries, queries + 1);

  holdQueryForIndex(f);
  ui.pollCatalog();
  ASSERT_EQ(ui.catalogState(), CatalogSurface::State::Loading);
  ui.pageCatalog(-1);
  EXPECT_EQ(ui.catalogOffset(), rows);
  finishIndex(f);
  EXPECT_TRUE(ui.pollCatalog());
  EXPECT_EQ(ui.catalogOffset(), 0u);
  EXPECT_EQ(f.wanted.offset, 0u);
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Ready);
}
TEST(CatalogStateMachine, SwipeQueuedDuringIndexDoesNotFollowANewList) {
  catalogFixture::SceneLibrary f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::All);
  holdQueryForIndex(f);
  ui.pollCatalog();
  ui.pageCatalog(1);
  ui.browseCatalog(CatalogRoot::OnCard);
  ui.pollCatalog();
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogOffset(), 0u);
  EXPECT_EQ(f.wanted.offset, 0u);
}

TEST(CatalogStateMachine, MissingListKeepsFilterAndRetryAsSeparateActions) {
  catalogFixture::SceneLibrary f;
  f.configureScene(14);
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  catalogFixture::arrange(ui, f);
  ASSERT_EQ(ui.catalogState(), CatalogSurface::State::NotSaved);
  const auto before = f.queries;
  ui.selectCatalogControl(ui.catalogVisibleRows());
  ASSERT_EQ(ui.activateCatalog(), CommandStatus::Accepted);
  EXPECT_EQ(f.filterCalls, 1u);
  EXPECT_EQ(f.queries, before);
  ui.selectCatalogControl(ui.catalogVisibleRows() + 3);
  ASSERT_EQ(ui.activateCatalog(), CommandStatus::Accepted);
  EXPECT_GT(f.queries, before);
}

TEST(CatalogStateMachine, CompleteSixSourcePublicationStillPagesAllThreeRowWindows) {
  catalogFixture::SceneLibrary f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::Lists);
  ui.pollCatalog();
  f.sources.count = 6;
  f.sources.hasMore = false;
  f.sources.total = 6;
  f.sources.publication = ++f.sequence;
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogVisibleRows(), 3u);
  EXPECT_TRUE(ui.catalogHasMore());
  ASSERT_TRUE(ui.pageCatalog(1));
  EXPECT_EQ(ui.catalogOffset(), 3u);
}

TEST(CatalogStateMachine, SavedSourceFocusSkipsTheAbsentRefineControl) {
  catalogFixture::SceneLibrary f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::Lists);
  ui.pollCatalog();
  ui.selectCatalogControl(2);
  ui.stepCatalog(1);
  EXPECT_EQ(ui.catalogFocus(), ui.catalogVisibleRows() + 2);
  ASSERT_EQ(ui.activateCatalog(), CommandStatus::Accepted);
  EXPECT_EQ(ui.catalogOffset(), 3u);
}

TEST(CatalogStateMachine, PagingRetiresInlinePresentationWithoutCancelingDurableWork) {
  catalogFixture::SceneLibrary f;
  f.configureScene(20);
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  catalogFixture::arrange(ui, f);
  ASSERT_TRUE(ui.catalogPreparing());
  ASSERT_TRUE(ui.pageCatalog(1));
  EXPECT_FALSE(ui.catalogPreparing());
  EXPECT_EQ(ui.catalogSelectedBook().title[0], 0);
  EXPECT_EQ(f.cancelCalls, 0u);
  ui.pollCatalog();
  EXPECT_EQ(f.connects, 0u);
  EXPECT_EQ(f.opens, 0u);
}

namespace {
class SeriesGroupsFixture final : public Fixture {
 public:
  bool previewFailure = false, foreignPreview = false, pendingPreview = false;
  unsigned retired = 0, seriesCalls = 0;
  SeriesGroupsFixture() { owner.generation = summary.provenance.generation = 1; }
  bool requestQuery(const QueryRequest& q) override {
    Fixture::requestQuery(q);
    result.clear();
    result.requestId = q.requestId;
    result.publication = q.requestId;
    result.provenance = summary.provenance;
    result.availability = Availability::Ready;
    if (q.kind == QueryKind::Groups) {
      result.count = 2;
      result.matchedBooks = 14;
      for (unsigned i = 0; i < 2; ++i) {
        auto& r = result.entries[i];
        r.books = i ? 6 : 8;
        r.book.key = {result.provenance, i * 4};
        std::snprintf(r.label.data(), r.label.size(), "Group %u", i);
        std::snprintf(r.groupKey.data(), r.groupKey.size(), "group-%u", i);
      }
    } else {
      const unsigned group = q.seriesKey[6] == '1';
      result.matchedBooks = group ? 6 : 8;
      result.count = std::min<uint16_t>(q.limit, result.matchedBooks);
      for (unsigned i = 0; i < result.count; ++i) {
        auto& r = result.entries[i];
        r.book.key = {result.provenance, group * 8 + i};
        r.onDevice = QueryTruth::Yes;
        std::snprintf(r.book.title.data(), r.book.title.size(), "Preview %u-%u", group, i);
        r.status = i == 0 ? QueryShow::Finished : i == 1 ? QueryShow::Reading : QueryShow::Unread;
      }
      result.pending = pendingPreview;
      if (previewFailure) result.availability = Availability::Unavailable;
      if (foreignPreview) ++result.provenance.accountEpoch;
    }
    result.bytes = result.count * sizeof(QueryEntry);
    return true;
  }
  void retireQuery(uint64_t) override { ++retired; }
  CommandStatus showCatalogSeries(std::array<char, 64>) override {
    ++seriesCalls;
    return CommandStatus::Accepted;
  }
};
TEST(SeriesGroupPreviews, CachesTwoFourBookWindowsAndProgressWithoutPaintReads) {
  SeriesGroupsFixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::Series, true);
  EXPECT_EQ(f.wanted.limit, 2);
  for (unsigned i = 0; i < 5; ++i) ui.pollCatalog();
  ASSERT_EQ(ui.catalogResult().count, 2);
  EXPECT_EQ(ui.catalogControls(), 7);
  EXPECT_EQ(ui.catalogGroupPreviewCount(0), 4);
  EXPECT_EQ(ui.catalogGroupPreviewCount(1), 4);
  EXPECT_STREQ(ui.catalogGroupPreview(1, 3).title.data(), "Preview 1-3");
  EXPECT_EQ(ui.catalogGroupProgressCount(0), 8);
  EXPECT_EQ(ui.catalogGroupProgress(0, 1), QueryShow::Reading);
  const auto reads = f.reads;
  (void)ui.catalogGroupPreview(0, 0);
  (void)ui.catalogGroupProgress(0, 0);
  EXPECT_EQ(f.reads, reads);
  EXPECT_EQ(f.opens, 0u);
  EXPECT_EQ(f.connects, 0u);
  EXPECT_EQ(ui.activateCatalog(), CommandStatus::Accepted);
  EXPECT_EQ(f.seriesCalls, 1u);
  EXPECT_GT(f.retired, 0u);
  EXPECT_EQ(f.opens, 0u);
}
TEST(SeriesGroupPreviews, FailedOrForeignPreviewDoesNotInventBooks) {
  for (bool foreign : {false, true}) {
    SeriesGroupsFixture f;
    f.previewFailure = !foreign;
    f.foreignPreview = foreign;
    TestCatalogSurface ui(f);
    ui.enterCatalog();
    ui.browseCatalog(CatalogRoot::Series, true);
    for (unsigned i = 0; i < 5; ++i) ui.pollCatalog();
    EXPECT_EQ(ui.catalogGroupPreviewCount(0), 0);
    EXPECT_EQ(ui.catalogGroupPreviewCount(1), 0);
    EXPECT_EQ(ui.catalogResult().count, 2);
    EXPECT_EQ(f.opens, 0u);
  }
}
TEST(SeriesGroupPreviews, PendingReplyAndDepartureRetireTheScopedRequest) {
  SeriesGroupsFixture f;
  f.pendingPreview = true;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::Series, true);
  ui.pollCatalog();
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogGroupPreviewCount(0), 0);
  ui.retireCatalog();
  EXPECT_GT(f.retired, 0u);
  EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Closed);
}
}  // namespace

namespace {
TEST(SeriesGroupPreviews, ExplicitBookOpenAndAllRemainSeparateFromHeaderEntry) {
  SeriesGroupsFixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::Series, true);
  for (unsigned i = 0; i < 5; ++i) ui.pollCatalog();
  EXPECT_EQ(ui.activateCatalogGroupPreview(1, 3), CommandStatus::Accepted);
  EXPECT_EQ(f.opens, 1u);
  EXPECT_EQ(ui.activateCatalogRow(0), CommandStatus::Accepted);
  EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Books);
  EXPECT_STREQ(f.wanted.seriesKey.data(), "group-0");
  EXPECT_EQ(f.seriesCalls, 0u);
}
TEST(SeriesGroupPreviews, ReturnFromSeriesRefreshesTheSameGroupAndFocus) {
  SeriesGroupsFixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::Series, true);
  for (unsigned i = 0; i < 5; ++i) ui.pollCatalog();
  ui.selectCatalogControl(1);
  EXPECT_EQ(ui.activateCatalog(), CommandStatus::Accepted);
  const auto queries = f.queries;
  ui.pollCatalog();
  EXPECT_GT(f.queries, queries);
  EXPECT_EQ(f.wanted.kind, QueryKind::Groups);
  for (unsigned i = 0; i < 5; ++i) ui.pollCatalog();
  EXPECT_EQ(ui.catalogFocus(), 1);
  EXPECT_EQ(ui.catalogGroupPreviewCount(1), 4);
  EXPECT_EQ(f.opens, 0u);
}
TEST(SeriesGroupPreviews, CatalogGenerationChangeRebuildsTheScopedPreviews) {
  SeriesGroupsFixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::Series, true);
  for (unsigned i = 0; i < 5; ++i) ui.pollCatalog();
  ++f.owner.generation;
  f.summary.provenance.generation = f.owner.generation;
  ui.pollCatalog();
  EXPECT_EQ(f.wanted.kind, QueryKind::Groups);
  EXPECT_EQ(ui.catalogGroupPreviewCount(0), 0);
  for (unsigned i = 0; i < 5; ++i) ui.pollCatalog();
  EXPECT_EQ(ui.catalogGroupPreview(0, 0).key.provenance.generation, f.owner.generation);
}
}  // namespace

namespace {
TEST(SeriesGroupPreviews, UnknownSnapshotGenerationDoesNotLoopOnSavedPreviews) {
  SeriesGroupsFixture f;
  f.owner.generation = 0;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::Series, true);
  for (unsigned i = 0; i < 8; ++i) ui.pollCatalog();
  EXPECT_EQ(f.queries, 3u);
  EXPECT_EQ(ui.catalogGroupPreviewCount(0), 4);
  EXPECT_EQ(ui.catalogGroupPreviewCount(1), 4);
}
}  // namespace

namespace {
TEST(SeriesGroupPreviews, LateChildReplyCannotBecomeAParentGroupHeader) {
  SeriesGroupsFixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::Series, true);
  for (unsigned i = 0; i < 5; ++i) ui.pollCatalog();
  ui.activateCatalog();
  for (unsigned i = 0; i < 5; ++i) ui.pollCatalog();
  ui.activateCatalog();
  ui.pollCatalog();
  f.result.requestId = 7;  // A later page from the child's independent Series counter.
  std::snprintf(f.result.entries[0].label.data(), f.result.entries[0].label.size(), "Foreign child row");
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogVisibleRows(), 0);
  for (unsigned i = 0; i < 5; ++i) ui.pollCatalog();
  ASSERT_EQ(ui.catalogVisibleRows(), 2);
  EXPECT_STREQ(ui.catalogResult().entries[0].label.data(), "Group 0");
}
}  // namespace

TEST(CatalogWidgetEntry, SavedSourceUsesApprovedFiveRowBooksAndPreservesItsOrder) {
  catalogFixture::SceneLibrary library;
  TestCatalogSurface ui(library);
  CatalogRoute route;
  route.destination = CatalogDestination::BookList;
  route.source = WindowSource::WantToRead;
  ui.enterCatalog(false, route);
  ASSERT_TRUE(ui.pollCatalog());
  EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Books);
  EXPECT_EQ(ui.catalogPageRows(), 5);
  EXPECT_EQ(library.queries, 0u);
  EXPECT_EQ(ui.catalogTotal(), 24u);
  ASSERT_EQ(ui.catalogVisibleRows(), 4);
  EXPECT_EQ(ui.catalogResult().entries[0].book.key, library.window.rows[0].key);
  ASSERT_TRUE(ui.pageCatalog(1));
  ASSERT_TRUE(ui.pollCatalog());
  EXPECT_EQ(library.window.windows[0].request.offset, 4u);
  EXPECT_EQ(library.window.windows[0].request.source, WindowSource::WantToRead);
  EXPECT_EQ(ui.catalogOffset(), 4u);
}
TEST(CatalogWidgetEntry, CompactSourceBorrowsWindowAndOwnsOnlyItsFiveRows) {
  for (bool damaged : {false, true}) {
    catalogFixture::SceneLibrary library;
    CompactQueryResult rows;
    CatalogSurface ui(library, rows);
    CatalogRoute route;
    route.destination = CatalogDestination::BookList;
    route.source = WindowSource::OnDevice;
    ui.enterCatalog(true, route);
    if (damaged) library.window.bytes = LibraryBytes + 1;
    ASSERT_TRUE(ui.pollCatalog());
    if (damaged) {
      EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Error);
      EXPECT_EQ(ui.catalogVisibleRows(), 0);
    } else {
      EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Ready);
      EXPECT_EQ(ui.catalogTotal(), 24u);
      EXPECT_EQ(ui.catalogVisibleRows(), 4);
      EXPECT_EQ(ui.catalogResult().entries[0].book.key, library.window.rows[0].key);
      ASSERT_TRUE(ui.pageCatalog(1));
      ASSERT_TRUE(ui.pollCatalog());
      EXPECT_EQ(ui.catalogOffset(), 4u);
      ASSERT_TRUE(ui.pageCatalog(-1));
      ASSERT_TRUE(ui.pollCatalog());
      EXPECT_EQ(ui.catalogOffset(), 0u);
    }
  }
}

TEST(CatalogWidgetEntry, SourceMismatchAndOversizeCannotLeakUnrelatedRows) {
  for (bool oversize : {false, true}) {
    catalogFixture::SceneLibrary library;
    TestCatalogSurface ui(library);
    CatalogRoute route;
    route.destination = CatalogDestination::BookList;
    route.source = WindowSource::Recent;
    ui.enterCatalog(false, route);
    if (oversize)
      library.window.bytes = LibraryBytes + 1;
    else
      library.window.windows[0].request.source = WindowSource::WantToRead;
    ASSERT_TRUE(ui.pollCatalog());
    EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Error);
    EXPECT_EQ(ui.catalogVisibleRows(), 0);
  }
}
TEST(CatalogWidgetEntry, RetiredAccountClosesSavedSourceBeforeOpen) {
  catalogFixture::SceneLibrary library;
  TestCatalogSurface ui(library);
  CatalogRoute route;
  route.destination = CatalogDestination::BookList;
  route.source = WindowSource::OnDevice;
  ui.enterCatalog(false, route);
  ASSERT_TRUE(ui.pollCatalog());
  ++library.owner.accountEpoch;
  ASSERT_TRUE(ui.pollCatalog());
  EXPECT_FALSE(ui.catalogLive());
  EXPECT_EQ(ui.activateCatalogRow(0), CommandStatus::Unavailable);
  EXPECT_EQ(library.opens, 0u);
}

TEST(CatalogWidgetEntry, BackRetiresPendingSavedSourceOpen) {
  catalogFixture::SceneLibrary library;
  TestCatalogSurface ui(library);
  CatalogRoute route;
  route.destination = CatalogDestination::BookList;
  route.source = WindowSource::OnDevice;
  ui.enterCatalog(false, route);
  ASSERT_TRUE(ui.pollCatalog());
  EXPECT_EQ(ui.activateCatalogRow(0), CommandStatus::Accepted);
  EXPECT_EQ(library.opens, 1u);
  ASSERT_TRUE(ui.backCatalog());
  EXPECT_EQ(library.retiredOpenCalls, 1u);
  EXPECT_FALSE(ui.catalogLive());
}
TEST(CatalogWidgetEntry, PreviousRestoresExactPartialPageCursor) {
  catalogFixture::SceneLibrary library;
  TestCatalogSurface ui(library);
  CatalogRoute route;
  route.destination = CatalogDestination::BookList;
  route.source = WindowSource::Recent;
  ui.enterCatalog(false, route);
  ASSERT_TRUE(ui.pollCatalog());
  ASSERT_TRUE(ui.pageCatalog(1));
  ASSERT_TRUE(ui.pollCatalog());
  ASSERT_EQ(ui.catalogOffset(), 4u);
  ASSERT_TRUE(ui.pageCatalog(-1));
  ASSERT_TRUE(ui.pollCatalog());
  EXPECT_EQ(ui.catalogOffset(), 0u);
  EXPECT_EQ(library.window.windows[0].request.offset, 0u);
}

TEST(CatalogWidgetEntry, AccountSourceUsesItsTicketEpochIndependentlyOfNativeIndexAndRetiresOnChange) {
  for (bool changeOwner : {false, true}) {
    catalogFixture::SceneLibrary library;
    library.savedAccount.ticket = {17, 4};
    TestCatalogSurface ui(library);
    CatalogRoute route;
    route.destination = CatalogDestination::BookList;
    route.source = WindowSource::Recent;
    ui.enterCatalog(false, route);
    library.window.provenance = {7, 4, 17, 0};
    for (uint16_t i = 0; i < library.window.count; ++i)
      library.window.rows[i].key.provenance = library.window.provenance;
    ASSERT_TRUE(ui.pollCatalog());
    EXPECT_EQ(ui.catalogState(), CatalogSurface::State::Ready);
    EXPECT_EQ(ui.catalogVisibleRows(), 4);
    if (changeOwner)
      ++library.savedAccount.ticket.owner;
    else
      ++library.savedAccount.ticket.epoch;
    ASSERT_TRUE(ui.pollCatalog());
    EXPECT_FALSE(ui.catalogLive());
    EXPECT_EQ(ui.activateCatalogRow(0), CommandStatus::Unavailable);
  }
}

TEST(CatalogCollectionEntry, AuthorAndSeriesEnterGroupsWithoutDashboardAcquisition) {
  for (const auto destination : {CatalogDestination::Authors, CatalogDestination::Series}) {
    catalogFixture::SceneLibrary library;
    TestCatalogSurface ui(library);
    ui.enterCatalog(false, {destination});
    EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Groups);
    EXPECT_EQ(ui.catalogRoot(),
              destination == CatalogDestination::Authors ? CatalogRoot::Authors : CatalogRoot::Series);
    EXPECT_EQ(library.batches, 0u);
    EXPECT_EQ(library.queries, 1u);
    EXPECT_EQ(library.wanted.kind, QueryKind::Groups);
  }
}
TEST(CatalogCollectionEntry, CollectionsAndListsEnterSourcesWithoutDashboardAcquisition) {
  for (const auto destination : {CatalogDestination::Collections, CatalogDestination::Lists}) {
    catalogFixture::SceneLibrary library;
    TestCatalogSurface ui(library);
    ui.enterCatalog(false, {destination});
    EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Sources);
    EXPECT_EQ(ui.catalogRoot(),
              destination == CatalogDestination::Collections ? CatalogRoot::Collections : CatalogRoot::Lists);
    EXPECT_EQ(library.batches, 0u);
    EXPECT_EQ(library.queries, 0u);
    EXPECT_GT(library.sources.publication, 0u);
  }
}
TEST(CatalogCollectionEntry, SavedListPassesExactOpaqueKeyToItsOwnBookQuery) {
  catalogFixture::SceneLibrary library;
  TestCatalogSurface ui(library);
  const ListKey key{{91, 1, 17, 3}, 42};
  ui.enterCatalog(false, {CatalogDestination::SavedList, key});
  EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Books);
  EXPECT_EQ(library.batches, 0u);
  EXPECT_EQ(library.listQueries, 1u);
  EXPECT_EQ(library.requestedList, key);
}

TEST(CatalogSurface, PublishedAuthorTotalsDeterminePagesWhenQueryTotalIsAbsent) {
  Fixture f;
  f.summary.authors = {24, Availability::Ready};
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::Authors);
  f.ready();
  f.result.hasMore = true;
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogPageCount().availability, Availability::Ready);
  EXPECT_EQ(ui.catalogPageCount().value, 8u);
}
TEST(CatalogSurface, UnknownGroupTotalStaysUnknownUntilACompleteLastPage) {
  Fixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::Authors);
  f.ready();
  f.result.hasMore = true;
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogPageCount().availability, Availability::NotSaved);
  f.result.hasMore = false;
  ui.backCatalog();
  ui.browseCatalog(CatalogRoot::Authors);
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogPageCount().value, 1u);
}
TEST(CatalogSurface, ABookWithoutATitleStillOpensThroughItsVerifiedKey) {
  Fixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::OnCard);
  f.ready();
  f.result.entries[0].book.title.fill(0);
  ui.pollCatalog();
  EXPECT_EQ(ui.activateCatalogRow(0), CommandStatus::Accepted);
  EXPECT_EQ(f.opens, 1u);
}

TEST(CatalogStateMachine, CompactSeriesRetainsThreeGroupsAndIncompleteCounts) {
  for (unsigned scene : {7u, 15u}) {
    catalogFixture::SceneLibrary library;
    library.configureScene(scene);
    TestCatalogSurface ui(library);
    ui.enterCatalog();
    catalogFixture::arrange(ui, library);
    ASSERT_EQ(ui.catalogVisibleRows(), 3);
    EXPECT_FALSE(ui.catalogSeriesGroups());
    EXPECT_EQ(ui.catalogResult().membershipComplete, scene == 7);
    EXPECT_STREQ(ui.catalogResult().entries[2].label.data(), "Not in a series");
    EXPECT_EQ(library.queries, 1u);
    ui.selectCatalogControl(ui.catalogVisibleRows() * 2 + 3);
    EXPECT_EQ(ui.activateCatalog(), CommandStatus::Accepted);
    EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Books);
    EXPECT_EQ(ui.catalogRoot(), CatalogRoot::All);
  }
}

TEST(CatalogStateMachine, ApprovedFixtureFooterTotalsUseTheOrdinaryPager) {
  for (const unsigned scene : {10u, 11u, 12u}) {
    catalogFixture::SceneLibrary library;
    library.configureScene(scene);
    TestCatalogSurface ui(library);
    ui.enterCatalog();
    catalogFixture::arrange(ui, library);
    EXPECT_EQ(ui.catalogPageCount().value, scene == 11 ? 806u : 28u);
    EXPECT_EQ(ui.catalogOffset(), scene == 10 ? 0u : 5u);
  }
}

TEST(CatalogSurface, FailedServerExposesAnExplicitSyncRetryWithoutChangingSavedNavigation) {
  for (auto issue : {SyncIssue::Unreachable, SyncIssue::ServerBusy}) {
    Fixture f;
    f.summary.syncIssue = issue;
    TestCatalogSurface ui(f);
    ui.enterCatalog();
    ASSERT_EQ(ui.catalogControls(), 15);
    EXPECT_EQ(f.syncs, 0);
    ui.selectCatalogControl(14);
    EXPECT_EQ(ui.activateCatalog(), CommandStatus::Accepted);
    EXPECT_EQ(f.syncs, 1);
    EXPECT_EQ(f.fullSyncs, 0);
    EXPECT_EQ(ui.activateCatalog(true), CommandStatus::Accepted);
    EXPECT_EQ(f.fullSyncs, 1);
    EXPECT_EQ(ui.catalogPanel(), CatalogSurface::Panel::Dashboard);
  }
}

TEST(CatalogSurface, AChangedFailureRepaintsOnceEvenWithoutANewCatalogGeneration) {
  Fixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.pollCatalog();
  f.summary.syncIssue = SyncIssue::Unreachable;
  EXPECT_TRUE(ui.pollCatalog());
  EXPECT_EQ(ui.catalogSummaryValue().syncIssue, SyncIssue::Unreachable);
  for (unsigned tick = 0; tick < 200; ++tick) EXPECT_FALSE(ui.pollCatalog());
  f.summary.syncIssue = SyncIssue::ServerBusy;
  EXPECT_TRUE(ui.pollCatalog());
  for (unsigned tick = 0; tick < 200; ++tick) EXPECT_FALSE(ui.pollCatalog());
  EXPECT_EQ(f.syncs, 0);
}

TEST(CatalogSurface, FailureAgeChangesOnceAndUnknownDoesNotInventAClock) {
  Fixture library;
  TestCatalogSurface ui(library);
  ui.enterCatalog();
  ui.pollCatalog();
  library.summary.syncIssue = SyncIssue::Unreachable;
  library.summary.checkedAgeMinutes = UINT32_MAX;
  EXPECT_TRUE(ui.pollCatalog());
  EXPECT_EQ(ui.catalogSummaryValue().checkedAgeMinutes, UINT32_MAX);
  library.summary.checkedAgeMinutes = 360;
  EXPECT_TRUE(ui.pollCatalog());
  EXPECT_EQ(ui.catalogSummaryValue().checkedAgeMinutes, 360u);
  for (unsigned i = 0; i < 400; ++i) EXPECT_FALSE(ui.pollCatalog());
}

TEST(CatalogSurface, UnknownBookTotalCannotClaimTheLastPageWhileMoreRemain) {
  Fixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::OnCard);
  f.ready();
  f.result.matchedBooks = 0;
  f.result.hasMore = true;
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogPageCount().availability, Availability::NotSaved);
}
TEST(CatalogSurface, KnownBookTotalIsStableFromFirstPage) {
  Fixture f;
  TestCatalogSurface ui(f);
  ui.enterCatalog();
  ui.browseCatalog(CatalogRoot::OnCard);
  f.ready();
  f.result.matchedBooks = 10020;
  f.result.hasMore = true;
  ui.pollCatalog();
  EXPECT_EQ(ui.catalogPageCount().availability, Availability::Ready);
  EXPECT_EQ(ui.catalogPageCount().value, (10020u + ui.catalogPageRows() - 1) / ui.catalogPageRows());
}
