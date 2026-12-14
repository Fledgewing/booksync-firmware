// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Library.h"
namespace booksync {
// A view of this Activity's own fixed row buffer, never a service-owned handle.
struct CatalogResultView : QueryResultInfo {
  struct CatalogVisibleRows {
    QueryEntry* data;
    size_t count;
    QueryEntry& operator[](size_t i) { return data[i]; }
    const QueryEntry& operator[](size_t i) const { return data[i]; }
    size_t size() const { return count; }
  } entries;
  template <size_t N>
  explicit CatalogResultView(std::array<QueryEntry, N>& rows) : entries{rows.data(), N} {}
  void clear() {
    for (size_t i = 0; i < entries.size(); ++i) entries[i].clear();
    clearInfo();
  }
};
// One foreground owner; input/poll under RenderLock, cached accessors during paint.
class CatalogSurface {
 public:
  enum class Panel : uint8_t { Closed, Dashboard, Browse, Books, Groups, Sources };
  enum class Dialog : uint8_t { None, Offline, Choices, TransferInfo, Login };
  enum class State : uint8_t { Loading, Ready, Empty, NotSaved, Unsupported, Error };

 private:
  struct Location {
    CatalogRoot root = CatalogRoot::All;
    Panel panel = Panel::Dashboard;
    uint32_t offset = 0;
    uint8_t focus = 0;
    std::array<char, 96> author{};
    std::array<char, 64> scope{}, series{}, title{};
    bool withoutSeries = false, withoutAuthor = false, seriesCards = false;
  };

 public:
  // Only navigation survives a covered child; no rows, thumbnails or queries.
  class ReturnState {
    friend class CatalogSurface;
    Location current{}, locations[4]{};
    CatalogRoute entry{};
    DeliveryTicket sourceAccount{};
    std::array<uint32_t, 16> sourceCursors{};
    uint32_t accountEpoch = 0;
    uint8_t sourceCursorCount = 0, depth = 0, focus = 0;
    Panel panel = Panel::Closed;
    bool textOnly = false;
  };
  auto saveCatalogReturn(ReturnState&) -> void;
  auto restoreCatalogReturn(const ReturnState&) -> bool;
  CatalogSurface(Library& library, QueryResult& catalogResult, LibraryWindow& covers)
      : library_(library), result_(catalogResult.entries), fullResult_(&catalogResult), covers_(&covers) {}
  // Text-only (C3) pages: a five-row result and no shelf window. Used by native
  // book lists and by the C3 Library hub, which shows only its browse rows.
  CatalogSurface(Library& library, CompactQueryResult& catalogResult)
      : library_(library), result_(catalogResult.entries), compactResult_(&catalogResult), covers_(nullptr) {}
  static constexpr size_t allocationBytes() {
    return sizeof(CatalogSurface) + sizeof(QueryResult) + sizeof(LibraryWindow);
  }
  auto enterCatalog(bool textOnly = false, CatalogRoute entry = {}) -> void;
  auto retireCatalog() -> void;
  auto suspendCatalogLookup() -> void;
  auto resumeCatalogLookup() -> void;
  auto pollCatalog() -> bool;
  // Compact grouping is used by Browse; the Library tile keeps its F36c cover cards.
  auto browseCatalog(CatalogRoot root, bool seriesCards = false) -> void;
  auto browseCatalogIndex() -> void;
  auto openCatalogShelf(uint8_t index) -> void;
  auto backCatalog() -> bool;
  auto stepCatalog(int direction) -> void;
  auto pageCatalog(int direction) -> bool;
  CommandStatus activateCatalog(bool fullRefresh = false);
  CommandStatus activateCatalogRow(uint8_t catalogRow);
  CommandStatus activateCatalogShelfBook(uint8_t index);
  CommandStatus activateCatalogGroupBook(uint8_t index);
  CommandStatus activateCatalogGroupPreview(uint8_t group, uint8_t item);
  CommandStatus chooseCatalogDownload(uint8_t choice);
  CommandStatus catalogDialogAction(uint8_t action);
  CommandStatus catalogDetails(uint8_t catalogRow);
  CommandStatus catalogSeries(uint8_t catalogRow);
  CommandStatus catalogFilter();
  void selectCatalogControl(uint8_t value) {
    if (value < catalogControls()) focus_ = value;
  }
  Panel catalogPanel() const { return panel_; }
  Dialog catalogDialog() const { return dialog_; }
  State catalogState() const { return state_; }
  uint8_t catalogFocus() const { return focus_; }
  auto catalogControls() const -> uint8_t;
  auto catalogVisibleRows() const -> uint8_t;
  uint8_t catalogPageRows() const {
    return panel_ == Panel::Sources               ? 3
           : panel_ == Panel::Groups              ? (catalogSeriesGroups() ? 2 : 3)
           : current_.root == CatalogRoot::OnCard ? 3
                                                  : 5;
  }
  static CatalogRoot catalogBrowseRoot(uint8_t index);
  CatalogCount catalogRootCount(CatalogRoot root) const;
  CatalogRoot catalogBrowseRootAt(uint8_t index) const;
  uint8_t catalogBrowseCount() const;
  const char* catalogEntryTitle() const { return entry_.caption.data(); }
  CatalogRoot catalogRoot() const { return current_.root; }
  const char* catalogScopeTitle() const { return current_.title.data(); }
  bool catalogScoped() const { return current_.scope[0] || current_.author[0] || current_.withoutAuthor; }
  uint32_t catalogOffset() const { return current_.offset; }
  uint64_t catalogRequestId() const { return request_.requestId; }
  const CatalogSummary& catalogSummaryValue() const { return summary_; }
  const CatalogResultView& catalogResult() const { return result_; }
  const CatalogSources& catalogSourcesValue() const { return sources_; }
  const LibraryWindow& catalogCovers() const { return *covers_; }
  // False for compact pages: the hub has no Discover/Recently added shelves.
  bool catalogShelves() const { return covers_ != nullptr; }
  const DownloadChoices& catalogChoices() const { return choices_; }
  const DownloadStatus& catalogTransferValue() const { return job_; }
  const BookRow& catalogSelectedBook() const { return selected_; }
  bool catalogSeriesGroups() const {
    return panel_ == Panel::Groups && current_.root == CatalogRoot::Series && current_.seriesCards;
  }
  uint8_t catalogGroupPreviewCount(uint8_t group) const { return group < 2 ? groupPreviewCounts_[group] : 0; }
  const BookRow& catalogGroupPreview(uint8_t group, uint8_t item) const {
    return group < 2 && item < groupPreviewCounts_[group] ? covers_->rows[group * 4 + item] : emptyPreview_;
  }
  uint8_t catalogGroupProgressCount(uint8_t group) const { return group < 2 ? groupProgressCounts_[group] : 0; }
  QueryShow catalogGroupProgress(uint8_t group, uint8_t item) const {
    return group < 2 && item < groupProgressCounts_[group] ? groupProgress_[group][item] : QueryShow::Unknown;
  }
  CoverReference catalogCover(uint8_t index) const { return references_[index]; }
  uint8_t catalogCoverCount() const { return bitmapCount_; }
  bool catalogAvailabilityUnknown() const { return availabilityUnknown_; }
  bool catalogPreparing() const { return preparing_ || connecting_; }
  DownloadError catalogInlineError() const { return inlineError_; }
  auto catalogTotal() const -> uint32_t;
  CatalogCount catalogPageCount() const;
  auto catalogHasMore() const -> bool;
  bool catalogLive() const { return panel_ != Panel::Closed; }
  static State catalogAvailabilityState(Availability, uint16_t rows);

 private:
  Location current_{}, history_[4]{};
  // One last-good visible page (not a second catalog/result window). It keeps
  // local rows usable after a same-owner read failure without retaining 24 rows.
  std::array<QueryEntry, 6> retained_{};
  Location retainedLocation_{};
  Provenance retainedProvenance_{};
  uint32_t retainedTotal_ = 0;
  uint8_t retainedCount_ = 0;
  bool retainedComplete_ = false;
  CatalogRoute entry_{};
  DeliveryTicket sourceAccount_{};
  std::array<uint32_t, 16> sourceCursors_{};
  uint8_t sourceCursorCount_ = 0;
  bool sourceOpenPending_ = false;
  Library& library_;
  CatalogSummary summary_{};
  QueryRequest request_{};  // Reused, never a multi-KiB task-stack temporary.
  CatalogResultView result_;
  QueryResult* fullResult_ = nullptr;
  CompactQueryResult* compactResult_ = nullptr;
  void readCatalogResult() {
    if (fullResult_) {
      library_.readQuery(*fullResult_);
      static_cast<QueryResultInfo&>(result_) = *fullResult_;
    } else if (compactResult_) {
      library_.readCompactQuery(*compactResult_);
      static_cast<QueryResultInfo&>(result_) = *compactResult_;
    } else {
      result_.clear();
      result_.availability = Availability::Unsupported;
    }
  }
  LibraryWindow* covers_;
  // Dashboard reuses the otherwise idle result entries for eight last-good
  // previews; these descriptors are the only additional cache storage.
  std::array<WindowSpan, 2> retainedShelves_{};
  Provenance retainedShelfProvenance_{};
  uint32_t retainedShelfBytes_ = 0;
  uint8_t retainedShelfRows_ = 0;
  CatalogSources sources_{};
  DownloadChoices choices_{};
  BookRow selected_{};
  DownloadStatus job_{};
  // Cached references only; the host allocates decoded thumbnails on S3 only.
  std::array<CoverReference, 8> references_{};
  // Reuse the idle dashboard window for eight previews and the last-good rows
  // for two group headers. Only bounded scalar progress is additional storage.
  inline static const BookRow emptyPreview_{};
  std::array<std::array<QueryShow, LibraryRows>, 2> groupProgress_{};
  std::array<uint8_t, 2> groupPreviewCounts_{}, groupProgressCounts_{};
  uint8_t groupPreviewIndex_ = 0;
  bool groupPreviewsStarted_ = false, groupPreviewPending_ = false, groupHasMore_ = false,
       groupRefreshOnReturn_ = false;
  uint32_t groupOptionTotal_ = 0;
  auto requestCatalogGroupPreview() -> void;
  auto pollCatalogGroupPreview() -> bool;
  auto restoreCatalogGroups() -> void;
  Subscription seen_{};
  uint64_t pagePublication_ = 0, expectedDownload_ = 0;
  Panel panel_ = Panel::Closed;
  Dialog dialog_ = Dialog::None;
  State state_ = State::Loading;
  uint32_t accountEpoch_ = 0;
  uint8_t requestedCovers_ = 0;
  bool coverChanged_ = false, preparing_ = false, availabilityUnknown_ = false;
  uint8_t returnFocus_ = 0, focus_ = 0, depth_ = 0, bitmapCount_ = 0;
  int8_t queuedPage_ = 0;  // swipe made while the page was still loading
  bool lookupSuspended_ = false;
  bool textOnly_ = false, pending_ = false, queryAccepted_ = false, autoOpen_ = false, connecting_ = false;
  DownloadError inlineError_ = DownloadError::None;
  // Keep this foreground domain separate from per-Series query counters, so
  // a late child reply cannot impersonate its parent's next group request.
  inline static uint64_t nextRequest_ = uint64_t{0x43} << 56;
  auto requestCatalogPage() -> void;
  auto pushCatalogLocation() -> bool;
  auto prepareCatalogChoices() -> void;
  auto loadCatalogCovers() -> void;
  auto catalogKeyValid(BookKey) const -> bool;
  auto catalogControlEnabled(uint8_t index) const -> bool;
  CommandStatus selectCatalogBook(const BookRow&, QueryTruth);
};
// Allocated once by the foreground activity and released before reader entry.
static_assert(sizeof(CatalogSurface) <= 12 * 1024);
static_assert(sizeof(CatalogSurface) + sizeof(CompactQueryResult) <= 12 * 1024);
static_assert(CatalogSurface::allocationBytes() <= 32 * 1024);
}  // namespace booksync
