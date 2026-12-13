// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/Catalog.h"

namespace booksync {
namespace {
template <typename Text>
bool catalogTextValid(const Text& value) {
  for (char c : value)
    if (!c) return true;
  return false;
}
}  // namespace
CatalogSurface::State CatalogSurface::catalogAvailabilityState(Availability value, uint16_t rows) {
  if (value == Availability::NotSaved) return State::NotSaved;
  if (value == Availability::Unsupported || value == Availability::Off) return State::Unsupported;
  if (value == Availability::Unavailable) return State::Error;
  return rows ? State::Ready : State::Empty;
}
void CatalogSurface::enterCatalog(bool textOnly, CatalogRoute entry) {
  lookupSuspended_ = false;
  sourceAccount_ = library_.accountView().ticket;
  sourceCursorCount_ = 0;
  sourceOpenPending_ = false;
  entry_ = entry;
  entry_.caption.back() = 0;
  accountEpoch_ = library_.snapshot().accountEpoch;
  textOnly_ = textOnly;
  depth_ = retainedCount_ = retainedShelfRows_ = 0;
  focus_ = 10;
  current_ = {};
  panel_ = Panel::Dashboard;
  dialog_ = Dialog::None;
  summary_ = library_.catalogSummary();
  if (summary_.provenance.accountEpoch != accountEpoch_) {
    summary_ = {};
    summary_.provenance.accountEpoch = accountEpoch_;
    summary_.stale = true;
  }
  summary_.sourceLabel.back() = 0;
  if (entry_.destination != CatalogDestination::Library) {
    current_.root = entry_.destination == CatalogDestination::BookList      ? CatalogRoot::All
                    : entry_.destination == CatalogDestination::Authors     ? CatalogRoot::Authors
                    : entry_.destination == CatalogDestination::Series      ? CatalogRoot::Series
                    : entry_.destination == CatalogDestination::Collections ? CatalogRoot::Collections
                                                                            : CatalogRoot::Lists;
    panel_ =
        entry_.destination == CatalogDestination::Authors || entry_.destination == CatalogDestination::Series
            ? Panel::Groups
        : (entry_.destination == CatalogDestination::SavedList || entry_.destination == CatalogDestination::BookList)
            ? Panel::Books
            : Panel::Sources;
    focus_ = 0;
  }
  current_.seriesCards = entry_.destination == CatalogDestination::Series && covers_;
  requestCatalogPage();
}
void CatalogSurface::retireCatalog() {
  lookupSuspended_ = false;
  if (sourceOpenPending_) library_.retireOpen(selected_.key);
  sourceOpenPending_ = false;
  if (catalogLive() && request_.requestId) library_.retireQuery(request_.requestId);
  entry_ = {};
  panel_ = Panel::Closed;
  dialog_ = Dialog::None;
  autoOpen_ = connecting_ = preparing_ = false;
  groupPreviewsStarted_ = groupPreviewPending_ = groupRefreshOnReturn_ = false;
  groupPreviewCounts_.fill(0);
  groupProgressCounts_.fill(0);
  selected_ = {};
  references_.fill({});
  bitmapCount_ = 0;
}
void CatalogSurface::saveCatalogReturn(ReturnState& saved) {
  saved.current = current_;
  for (unsigned i = 0; i < 4; ++i) saved.locations[i] = history_[i];
  saved.entry = entry_;
  saved.sourceAccount = sourceAccount_;
  saved.sourceCursors = sourceCursors_;
  saved.sourceCursorCount = sourceCursorCount_;
  saved.accountEpoch = accountEpoch_;
  saved.depth = depth_;
  saved.focus = focus_;
  saved.panel = panel_;
  saved.textOnly = textOnly_;
  retireCatalog();
}
bool CatalogSurface::restoreCatalogReturn(const ReturnState& saved) {
  const auto owner = library_.accountView().ticket;
  if (saved.panel == Panel::Closed || library_.snapshot().accountEpoch != saved.accountEpoch ||
      (saved.entry.destination == CatalogDestination::BookList &&
       (owner.owner != saved.sourceAccount.owner || owner.epoch != saved.sourceAccount.epoch))) {
    retireCatalog();
    return false;
  }
  current_ = saved.current;
  for (unsigned i = 0; i < 4; ++i) history_[i] = saved.locations[i];
  entry_ = saved.entry;
  sourceAccount_ = saved.sourceAccount;
  sourceCursors_ = saved.sourceCursors;
  sourceCursorCount_ = saved.sourceCursorCount;
  accountEpoch_ = saved.accountEpoch;
  depth_ = saved.depth;
  focus_ = saved.focus;
  panel_ = saved.panel;
  textOnly_ = saved.textOnly;
  summary_ = library_.catalogSummary();
  if (summary_.provenance.accountEpoch != accountEpoch_) {
    summary_ = {};
    summary_.provenance.accountEpoch = accountEpoch_;
    summary_.stale = true;
  }
  summary_.sourceLabel.back() = 0;
  lookupSuspended_ = false;
  requestCatalogPage();
  return true;
}
void CatalogSurface::suspendCatalogLookup() {
  if (!catalogLive() || lookupSuspended_) return;
  lookupSuspended_ = true;
  if (request_.requestId) library_.retireQuery(request_.requestId);
}
void CatalogSurface::resumeCatalogLookup() {
  if (!catalogLive() || !lookupSuspended_) return;
  lookupSuspended_ = false;
  const auto owner = library_.accountView().ticket;
  if (library_.snapshot().accountEpoch != accountEpoch_ ||
      (entry_.destination == CatalogDestination::BookList &&
       (owner.owner != sourceAccount_.owner || owner.epoch != sourceAccount_.epoch))) {
    retireCatalog();
    return;
  }
  requestCatalogPage();  // Fresh request identity; preserve location/history/focus.
}
bool CatalogSurface::catalogKeyValid(BookKey key) const {
  if (!catalogLive()) return false;
  if (entry_.destination == CatalogDestination::BookList && key.provenance.owner)
    return key.provenance.owner == sourceAccount_.owner && key.provenance.accountEpoch == sourceAccount_.epoch;
  return key.provenance.accountEpoch == accountEpoch_;
}
bool CatalogSurface::pushCatalogLocation() {
  if (depth_ == 4) return false;
  current_.panel = panel_;
  current_.focus = focus_;
  history_[depth_++] = current_;
  return true;
}
void CatalogSurface::requestCatalogPage() {
  if (sourceOpenPending_) library_.retireOpen(selected_.key);
  sourceOpenPending_ = false;
  // A new foreground window retires only presentation ownership. Durable jobs
  // stay with Library; a late completion cannot label or open the new page.
  autoOpen_ = connecting_ = preparing_ = availabilityUnknown_ = false;
  selected_ = {};
  job_ = {};
  expectedDownload_ = 0;
  choices_.count = 0;
  if (groupPreviewsStarted_ && request_.requestId) library_.retireQuery(request_.requestId);
  groupPreviewsStarted_ = groupPreviewPending_ = groupRefreshOnReturn_ = false;
  groupPreviewIndex_ = 0;
  groupPreviewCounts_.fill(0);
  groupProgressCounts_.fill(0);
  pending_ = true;
  queryAccepted_ = false;
  queuedPage_ = 0;  // a new location never inherits the old list's swipe
  state_ = State::Loading;
  seen_ = library_.subscribe();
  inlineError_ = DownloadError::None;
  bitmapCount_ = requestedCovers_ = 0;
  references_.fill({});
  if (panel_ == Panel::Dashboard && !covers_) {
    // A shelf-less (C3) hub shows only its summary and browse rows.
    queryAccepted_ = true;
  } else if (panel_ == Panel::Dashboard) {
    // 264 bytes of bounded descriptors, no catalogRow payload on the task stack.
    WindowBatchRequest windowRequest;
    windowRequest.count = 2;
    windowRequest.windows[0].source = WindowSource::Random;
    windowRequest.windows[1].source = WindowSource::Recent;
    windowRequest.windows[0].limit = windowRequest.windows[1].limit = 4;
    queryAccepted_ = library_.requestBatch(windowRequest);
    covers_->windowCount = covers_->count = 0;
  } else if (panel_ == Panel::Sources) {
    request_.requestId = ++nextRequest_;
    sources_.count = 0;
    queryAccepted_ = library_.requestCatalogSources({request_.requestId, current_.offset, current_.root});
  } else if (panel_ == Panel::Browse) {
    queryAccepted_ = true;
  } else {
    request_.filter.authors = {};
    request_.filter.series = {};
    request_.filter.tags = {};
    request_.filter.text.fill(0);
    request_.filter.withoutSeries = current_.withoutSeries;
    request_.filter.withoutAuthor = current_.withoutAuthor;
    request_.filter.group = panel_ == Panel::Groups
                                ? (current_.root == CatalogRoot::Authors ? QueryGroup::Author : QueryGroup::Series)
                                : QueryGroup::None;
    request_.filter.sort = QuerySort::Order;
    request_.filter.where = current_.root == CatalogRoot::OnCard ? QueryWhere::OnDevice : QueryWhere::Anywhere;
    request_.filter.show = current_.root == CatalogRoot::Reading ? QueryShow::Reading : QueryShow::All;
    if (current_.root == CatalogRoot::Recent) request_.filter.sort = QuerySort::Added;
    if (current_.author[0]) {
      request_.filter.authors.values[0] = current_.author;
      request_.filter.authors.count = 1;
    }
    request_.scope = current_.scope;
    request_.seriesKey = current_.series;
    if (current_.series[0]) request_.filter.sort = QuerySort::Series;
    request_.offset = current_.offset;
    request_.requestId = ++nextRequest_;
    request_.limit = catalogPageRows();
    request_.kind = panel_ == Panel::Groups ? QueryKind::Groups : QueryKind::Books;
    request_.includeCounts = false;
    result_.clear();
    if (entry_.destination == CatalogDestination::BookList) {
      WindowRequest sourceRequest;
      sourceRequest.source = entry_.source;
#if BOOKSYNC_WIDGET_NAMED_LIST
      sourceRequest.scopeId = entry_.scopeId;
#endif
      sourceRequest.offset = current_.offset;
      sourceRequest.limit = catalogPageRows();
      queryAccepted_ = library_.requestWindow(sourceRequest);
      if (!queryAccepted_) {
        pending_ = false;
        state_ = State::Unsupported;
      }
      return;
    }
    queryAccepted_ = entry_.destination == CatalogDestination::SavedList
                         ? library_.requestListBooks(request_, entry_.list)
                         : library_.requestQuery(request_);
  }
  if (!queryAccepted_) {
    pending_ = false;
    state_ = State::Unsupported;
  }
}
void CatalogSurface::browseCatalog(CatalogRoot root, bool seriesCards) {
  if (!catalogLive() || !pushCatalogLocation()) return;
  retainedShelfRows_ = 0;
  current_ = {};
  current_.root = root;
  // Series cards preview books through the shelf window; without it, groups.
  current_.seriesCards = root == CatalogRoot::Series && seriesCards && covers_;
  panel_ = root == CatalogRoot::Authors || root == CatalogRoot::Series ? Panel::Groups
           : root == CatalogRoot::Lists || root == CatalogRoot::Collections || root == CatalogRoot::Libraries
               ? Panel::Sources
               : Panel::Books;
  focus_ = 0;
  dialog_ = Dialog::None;
  autoOpen_ = false;
  requestCatalogPage();
}
void CatalogSurface::browseCatalogIndex() {
  if (!catalogLive() || !pushCatalogLocation()) return;
  retainedShelfRows_ = 0;
  current_ = {};
  panel_ = Panel::Browse;
  focus_ = 0;
  requestCatalogPage();
}
void CatalogSurface::openCatalogShelf(uint8_t index) {
  if (index == 1)
    browseCatalog(CatalogRoot::Recent);
  else
    browseCatalog(CatalogRoot::All);
}
bool CatalogSurface::backCatalog() {
  if (!catalogLive()) return false;
  autoOpen_ = connecting_ = preparing_ = false;
  if (dialog_ != Dialog::None) {
    dialog_ = Dialog::None;
    focus_ = returnFocus_;
    return true;
  }
  if (!depth_) {
    retireCatalog();
    return true;
  }
  current_ = history_[--depth_];
  panel_ = current_.panel;
  focus_ = current_.focus;
  requestCatalogPage();
  return true;
}
uint8_t CatalogSurface::catalogVisibleRows() const {
  if (panel_ == Panel::Sources)
    return sources_.count <= CatalogSourceRows
               ? (sources_.count > catalogPageRows() ? catalogPageRows() : sources_.count)
               : 0;
  if (panel_ == Panel::Books || panel_ == Panel::Groups) return result_.count <= catalogPageRows() ? result_.count : 0;
  return 0;
}
CatalogRoot CatalogSurface::catalogBrowseRoot(uint8_t index) {
  static constexpr CatalogRoot roots[] = {CatalogRoot::All,     CatalogRoot::Reading,   CatalogRoot::Recent,
                                          CatalogRoot::OnCard,  CatalogRoot::Libraries, CatalogRoot::Collections,
                                          CatalogRoot::Authors, CatalogRoot::Series,    CatalogRoot::Lists};
  return index < 9 ? roots[index] : CatalogRoot::All;
}
CatalogCount CatalogSurface::catalogRootCount(CatalogRoot root) const {
  switch (root) {
    case CatalogRoot::Authors:
      return summary_.authors;
    case CatalogRoot::Series:
      return summary_.series;
    case CatalogRoot::OnCard:
      return summary_.onCard;
    case CatalogRoot::Lists:
      return summary_.lists;
    case CatalogRoot::Libraries:
      return summary_.libraries;
    case CatalogRoot::Collections:
      return summary_.collections;
    case CatalogRoot::Reading:
      return summary_.reading;
    default:
      return summary_.books;
  }
}
uint8_t CatalogSurface::catalogBrowseCount() const {
  uint8_t count = 0;
  for (uint8_t i = 0; i < 9; ++i)
    if (catalogRootCount(catalogBrowseRoot(i)).availability != Availability::Unsupported) ++count;
  return count;
}
CatalogRoot CatalogSurface::catalogBrowseRootAt(uint8_t index) const {
  for (uint8_t i = 0; i < 9; ++i) {
    const auto root = catalogBrowseRoot(i);
    if (catalogRootCount(root).availability == Availability::Unsupported) continue;
    if (!index--) return root;
  }
  return CatalogRoot::All;
}
uint8_t CatalogSurface::catalogControls() const {
  if (!catalogLive()) return 0;
  if (dialog_ == Dialog::Choices) return choices_.count + 1;
  if (dialog_ != Dialog::None) return 2;
  if (panel_ == Panel::Dashboard)
    return syncRetryAvailable(summary_.syncIssue) ? 15 : 14;  // Shelf headers/books and four compact tiles.
  if (panel_ == Panel::Browse) return catalogBrowseCount();
  if (panel_ == Panel::Groups) return catalogVisibleRows() * 2 + (catalogSeriesGroups() ? 3 : 4);
  if (panel_ == Panel::Sources && (state_ == State::Unsupported || state_ == State::Empty)) return 0;
  if (state_ == State::Error || state_ == State::NotSaved || state_ == State::Empty ||
      inlineError_ == DownloadError::NoSpace)
    return catalogVisibleRows() + 4;
  return catalogVisibleRows() + (catalogHasMore() ? 3
                                 : current_.offset
                                     ? 2
                                     : 1);  // Filter/retry, previous, catalogNext; stable exits even when empty.
}
bool CatalogSurface::catalogControlEnabled(uint8_t index) const {
  if (index >= catalogControls()) return false;
  if (dialog_ != Dialog::None) return true;
  if (panel_ == Panel::Sources && index == catalogVisibleRows()) return false;
  if (panel_ == Panel::Dashboard && index < 10 && !covers_) return false;
  if (panel_ == Panel::Dashboard && index > 0 && index < 10 && index != 5) {
    const uint8_t shelf = index > 5 ? 1 : 0;
    const uint8_t item = shelf ? index - 6 : index - 1;
    return shelf < covers_->windowCount && item < covers_->windows[shelf].count;
  }
  if (panel_ == Panel::Groups && !catalogSeriesGroups() && index == catalogVisibleRows() * 2 + 3) return true;
  if (panel_ == Panel::Groups && index >= catalogVisibleRows() + 3) {
    const auto group = index - catalogVisibleRows() - 3;
    return group < result_.count && result_.membershipComplete && result_.entries[group].books > 1;
  }
  if (panel_ != Panel::Dashboard && panel_ != Panel::Browse && index == catalogVisibleRows() + 1 && !current_.offset)
    return false;
  if (panel_ != Panel::Dashboard && panel_ != Panel::Browse && index == catalogVisibleRows() + 2 && !catalogHasMore())
    return false;
  return true;
}
void CatalogSurface::stepCatalog(int direction) {
  if (!direction) return;
  int candidate = int(focus_) + (direction > 0 ? 1 : -1);
  while (candidate >= 0 && candidate < catalogControls()) {
    if (catalogControlEnabled(uint8_t(candidate))) {
      focus_ = uint8_t(candidate);
      return;
    }
    candidate += direction > 0 ? 1 : -1;
  }
}
uint32_t CatalogSurface::catalogTotal() const {
  return panel_ == Panel::Sources ? sources_.total : result_.matchedBooks;
}
CatalogCount CatalogSurface::catalogPageCount() const {
  uint32_t total = catalogTotal();
  if (panel_ == Panel::Groups) {
    total = result_.optionTotal;
    if (!total && result_.availability == Availability::Ready && !result_.hasMore)
      total = current_.offset + result_.count;
    else if (!total) {
      if (catalogScoped()) return {};
      const auto rootCountValue = catalogRootCount(current_.root);
      if (rootCountValue.availability != Availability::Ready) return {};
      total = rootCountValue.value;
    }
  }
  // A lower bound cannot identify the last page. Keep the footer unknown
  // while the producer explicitly says more rows follow that bound.
  if (catalogHasMore() && total <= current_.offset + catalogVisibleRows()) return {};
  const auto rows = catalogPageRows();
  return {std::max<uint32_t>(1, total / rows + (total % rows != 0)), Availability::Ready};
}
bool CatalogSurface::catalogHasMore() const {
  return panel_ == Panel::Sources ? sources_.hasMore || sources_.count > catalogPageRows() : result_.hasMore;
}
bool CatalogSurface::pageCatalog(int direction) {
  if (!catalogLive() || dialog_ != Dialog::None ||
      (panel_ != Panel::Sources && panel_ != Panel::Books && panel_ != Panel::Groups))
    return false;
  if (state_ == State::Loading) {
    // The page under the finger is still being prepared (for example the
    // search index after a refresh), so its cursor is not known yet. Keep the
    // latest swipe and apply it once that page settles instead of dropping it.
    queuedPage_ = direction > 0 ? 1 : -1;
    return false;
  }
  queuedPage_ = 0;
  if (entry_.destination == CatalogDestination::BookList) {
    if (direction > 0) {
      if (!catalogHasMore() || !result_.count || current_.offset > UINT32_MAX - result_.count) return false;
      if (sourceCursorCount_ == sourceCursors_.size()) {
        for (uint8_t i = 1; i < sourceCursorCount_; ++i) sourceCursors_[i - 1] = sourceCursors_[i];
        --sourceCursorCount_;
      }
      sourceCursors_[sourceCursorCount_++] = current_.offset;
      current_.offset += result_.count;
    } else {
      if (!sourceCursorCount_) return false;
      current_.offset = sourceCursors_[--sourceCursorCount_];
    }
    focus_ = 0;
    requestCatalogPage();
    return true;
  }
  const uint32_t limit = catalogPageRows();
  if (direction > 0) {
    if (!catalogHasMore() || current_.offset > UINT32_MAX - limit) return false;
    current_.offset += limit;
  } else {
    if (!current_.offset) return false;
    current_.offset = current_.offset > limit ? current_.offset - limit : 0;
  }
  focus_ = 0;
  autoOpen_ = false;
  requestCatalogPage();
  return true;
}
void CatalogSurface::loadCatalogCovers() {
  coverChanged_ = false;
  if (textOnly_) return;
  const auto count = (panel_ == Panel::Dashboard || catalogSeriesGroups()) ? covers_->count
                     : (panel_ == Panel::Books || panel_ == Panel::Groups) ? result_.count
                                                                           : 0;
  bitmapCount_ = count > 8 ? 8 : uint8_t(count);
  uint8_t admitted = 0;
  for (uint8_t i = 0; i < bitmapCount_; ++i) {
    const auto key =
        (panel_ == Panel::Dashboard || catalogSeriesGroups()) ? covers_->rows[i].key : result_.entries[i].book.key;
    if (!catalogKeyValid(key)) continue;
    if (i >= requestedCovers_ && admitted < 4) {
      library_.requestCover(key);
      requestedCovers_ = i + 1;
      ++admitted;
    }
    const auto catalogReference = library_.coverReference(key);
    if (!(references_[i] == catalogReference)) {
      references_[i] = catalogReference;
      coverChanged_ = true;
    }
  }
}
bool CatalogSurface::pollCatalog() {
  if (!catalogLive() || lookupSuspended_) return false;
  const auto currentSourceAccount = library_.accountView().ticket;
  if (library_.snapshot().accountEpoch != accountEpoch_ ||
      (entry_.destination == CatalogDestination::BookList &&
       (currentSourceAccount.owner != sourceAccount_.owner || currentSourceAccount.epoch != sourceAccount_.epoch))) {
    retireCatalog();
    return true;
  }
  if (groupRefreshOnReturn_) {
    requestCatalogPage();
    return true;
  }
  bool changed = false;
  const auto nextSummary = library_.catalogSummary();
  if (nextSummary.provenance.accountEpoch != accountEpoch_) {
    changed = summary_.online || summary_.downloadLogin || !summary_.stale;
    summary_.online = summary_.downloadLogin = false;
    summary_.stale = true;
  } else if (nextSummary.publication != summary_.publication || nextSummary.online != summary_.online ||
             nextSummary.downloadLogin != summary_.downloadLogin || nextSummary.stale != summary_.stale ||
             nextSummary.syncIssue != summary_.syncIssue || nextSummary.signInRequired != summary_.signInRequired ||
             ((syncRetryAvailable(nextSummary.syncIssue)) &&
              nextSummary.checkedAgeMinutes != summary_.checkedAgeMinutes)) {
    summary_ = nextSummary;
    summary_.sourceLabel.back() = 0;
    changed = true;
  }
  if (groupPreviewsStarted_) {
    const auto currentGeneration = library_.snapshot().generation;
    if (currentGeneration && currentGeneration != retainedProvenance_.generation) {
      requestCatalogPage();
      return true;
    }
  }
  const auto catalogNext = library_.subscribe();
  if (queryAccepted_ && !groupPreviewsStarted_ &&
      (pending_ || catalogNext.sequence != seen_.sequence || catalogNext.lifetime != seen_.lifetime)) {
    seen_ = catalogNext;
    const auto priorState = state_;
    const bool wasPending = pending_;
    pending_ = false;
    if (panel_ == Panel::Dashboard && !covers_) {
      state_ = State::Ready;
    } else if (panel_ == Panel::Dashboard) {
      library_.readWindow(*covers_);
      bool catalogValidWindow = covers_->count <= 8 && covers_->windowCount <= 2 && covers_->bytes <= LibraryBytes &&
                                (!covers_->windowCount || covers_->provenance.accountEpoch == accountEpoch_);
      for (uint8_t n = 0; catalogValidWindow && n < covers_->windowCount; ++n) {
        const auto& span = covers_->windows[n];
        catalogValidWindow = span.count <= 4 && span.first <= covers_->count &&
                             span.count <= covers_->count - span.first && span.bytes <= LibraryBytes &&
                             span.bytes >= sizeof(WindowSpan) + span.count * sizeof(BookRow);
      }
      for (uint16_t n = 0; catalogValidWindow && n < covers_->count; ++n)
        catalogValidWindow = catalogTextValid(covers_->rows[n].title) && catalogKeyValid(covers_->rows[n].key);
      if (!catalogValidWindow) {
        covers_->count = covers_->windowCount = 0;
        state_ = State::Error;
      } else {
        state_ = covers_->windowCount ? State::Ready : State::Loading;
        for (uint8_t n = 0; n < covers_->windowCount; ++n)
          if (covers_->windows[n].availability == Availability::Unavailable) state_ = State::Error;
        if (state_ == State::Ready && covers_->windowCount == 2 &&
            covers_->windows[0].availability == Availability::Ready &&
            covers_->windows[1].availability == Availability::Ready) {
          retainedShelfRows_ = uint8_t(covers_->count);
          retainedShelfProvenance_ = covers_->provenance;
          retainedShelfBytes_ = covers_->bytes;
          for (uint8_t n = 0; n < 2; ++n) retainedShelves_[n] = covers_->windows[n];
          for (uint8_t n = 0; n < retainedShelfRows_; ++n) {
            result_.entries[n].book = covers_->rows[n];
            result_.entries[n].onDevice = covers_->fileAvailability[n] == FileAvailability::OnCard ? QueryTruth::Yes
                                          : covers_->fileAvailability[n] == FileAvailability::ServerOnly
                                              ? QueryTruth::No
                                              : QueryTruth::Unknown;
          }
        } else if (state_ == State::Error && retainedShelfRows_ &&
                   retainedShelfProvenance_.accountEpoch == accountEpoch_) {
          covers_->count = retainedShelfRows_;
          covers_->windowCount = 2;
          covers_->provenance = retainedShelfProvenance_;
          covers_->bytes = retainedShelfBytes_;
          covers_->stale = true;
          for (uint8_t n = 0; n < 2; ++n) covers_->windows[n] = retainedShelves_[n];
          for (uint8_t n = 0; n < retainedShelfRows_; ++n) {
            covers_->rows[n] = result_.entries[n].book;
            covers_->fileAvailability[n] = result_.entries[n].onDevice == QueryTruth::Yes ? FileAvailability::OnCard
                                           : result_.entries[n].onDevice == QueryTruth::No
                                               ? FileAvailability::ServerOnly
                                               : FileAvailability::Unknown;
          }
        }
      }
    } else if (panel_ == Panel::Sources) {
      library_.readCatalogSources(sources_);
      if (sources_.requestId != request_.requestId) {
        pending_ = true;
        return changed;
      }
      if (sources_.count > CatalogSourceRows ||
          (sources_.availability == Availability::Ready && sources_.provenance.accountEpoch != accountEpoch_)) {
        sources_.count = 0;
        state_ = State::Error;
      } else {
        state_ = catalogAvailabilityState(sources_.availability, sources_.count);
        for (uint8_t i = 0; i < sources_.count; ++i)
          if (!catalogTextValid(sources_.rows[i].title) || !catalogTextValid(sources_.rows[i].key)) {
            sources_.count = 0;
            state_ = State::Error;
            break;
          }
      }
    } else if (panel_ == Panel::Browse)
      state_ = State::Ready;
    else {
      if (state_ == State::Ready && result_.count <= 6) {
        retainedLocation_ = current_;
        retainedProvenance_ = result_.provenance;
        retainedTotal_ = result_.matchedBooks;
        retainedComplete_ = result_.membershipComplete;
        retainedCount_ = uint8_t(result_.count);
        for (uint8_t i = 0; i < retainedCount_; ++i) retained_[i] = result_.entries[i];
      }
      if (entry_.destination == CatalogDestination::BookList) {
        // Reuse the existing dashboard window, then feed the approved book-list
        // renderer. Saved ordering and membership remain Library-owned.
        if (compactResult_) {
          WindowRequest sourceRequest;
          sourceRequest.source = entry_.source;
          sourceRequest.offset = current_.offset;
          sourceRequest.limit = catalogPageRows();
#if BOOKSYNC_WIDGET_NAMED_LIST
          sourceRequest.scopeId = entry_.scopeId;
#endif
          library_.readBookList(sourceRequest, request_.requestId, *compactResult_);
          static_cast<QueryResultInfo&>(result_) = *compactResult_;
        } else {
          const LibraryWindow* sourceWindow = covers_;
          library_.readWindow(*covers_);
          result_.clear();
          result_.requestId = request_.requestId;
          result_.publication = sourceWindow->publication;
          if (sourceWindow && sourceWindow->windowCount == 1) {
            const auto& sourceSpan = sourceWindow->windows[0];
            const bool sourceValid =
                sourceSpan.request.source == entry_.source &&
#if BOOKSYNC_WIDGET_NAMED_LIST
                sourceSpan.request.scopeId == entry_.scopeId &&
#endif
                sourceSpan.request.presentation == WindowPresentation::Full &&
                sourceSpan.request.offset == current_.offset && sourceSpan.request.limit == catalogPageRows() &&
                sourceSpan.count <= catalogPageRows() && sourceSpan.count <= result_.entries.size() &&
                sourceSpan.first <= sourceWindow->count && sourceSpan.count <= sourceWindow->count - sourceSpan.first &&
                sourceWindow->count <= LibraryRows && sourceWindow->bytes <= LibraryBytes &&
                sourceSpan.bytes <= LibraryBytes;
            result_.availability = sourceValid ? sourceSpan.availability : Availability::Unavailable;
            result_.provenance = sourceWindow->provenance;
            result_.matchedBooks = sourceSpan.total;
            if (sourceValid && sourceSpan.availability == Availability::Ready) {
              result_.count = sourceSpan.count;
              result_.bytes = result_.count * sizeof(QueryEntry);
              result_.hasMore =
                  current_.offset < sourceSpan.total && result_.count < sourceSpan.total - current_.offset;
              for (uint16_t i = 0; i < result_.count; ++i) {
                result_.entries[i].book = sourceWindow->rows[sourceSpan.first + i];
                const auto local = sourceWindow->fileAvailability[sourceSpan.first + i];
                result_.entries[i].onDevice = local == FileAvailability::OnCard       ? QueryTruth::Yes
                                              : local == FileAvailability::ServerOnly ? QueryTruth::No
                                                                                      : QueryTruth::Unknown;
              }
            }
          }
        }
      } else
        readCatalogResult();
      if (result_.requestId != request_.requestId) {
        // A nested owner used the one worker window. Never paint its rows
        // while restoring this parent's exact query/cursor on return.
        result_.clear();
        request_.requestId = ++nextRequest_;
        queryAccepted_ = library_.requestQuery(request_);
        pending_ = queryAccepted_;
        state_ = queryAccepted_ ? State::Loading : State::Error;
        return true;
      }
      if ((result_.availability == Availability::Ready && !catalogKeyValid({result_.provenance, 0})) ||
          result_.count > catalogPageRows() || result_.bytes > LibraryBytes ||
          result_.bytes < result_.count * sizeof(QueryEntry)) {
        result_.count = 0;
        state_ = State::Error;
      } else {
        state_ = result_.pending ? State::Loading
                 : result_.availability == Availability::Ready && !result_.membershipComplete
                     ? State::Ready
                     : catalogAvailabilityState(result_.availability, result_.count);
        for (uint16_t i = 0; i < result_.count; ++i)
          if (!catalogTextValid(result_.entries[i].book.title) || !catalogTextValid(result_.entries[i].label) ||
              !catalogTextValid(result_.entries[i].groupKey) ||
              (panel_ == Panel::Books && !catalogKeyValid(result_.entries[i].book.key))) {
            result_.count = 0;
            state_ = State::Error;
            break;
          }
      }
    }
    if (state_ == State::Error && retainedCount_ && catalogKeyValid({retainedProvenance_, 0}) &&
        current_.root == retainedLocation_.root && current_.seriesCards == retainedLocation_.seriesCards &&
        current_.offset == retainedLocation_.offset && current_.scope == retainedLocation_.scope &&
        current_.author == retainedLocation_.author && current_.series == retainedLocation_.series &&
        current_.withoutSeries == retainedLocation_.withoutSeries &&
        current_.withoutAuthor == retainedLocation_.withoutAuthor) {
      result_.count = retainedCount_;
      result_.matchedBooks = retainedTotal_;
      result_.membershipComplete = retainedComplete_;
      result_.provenance = retainedProvenance_;
      for (uint8_t i = 0; i < retainedCount_; ++i) result_.entries[i] = retained_[i];
    }
    const uint64_t publication = panel_ == Panel::Dashboard ? (covers_ ? covers_->publication : summary_.publication)
                                 : panel_ == Panel::Sources ? sources_.publication
                                                            : result_.publication;
    const bool contentChanged = wasPending || state_ != priorState || publication != pagePublication_;
    pagePublication_ = publication;
    if (contentChanged) requestedCovers_ = 0;
    changed = changed || contentChanged;
    if (catalogSeriesGroups() && state_ == State::Ready && result_.membershipComplete && result_.count) {
      retainedLocation_ = current_;
      retainedProvenance_ = result_.provenance;
      retainedTotal_ = result_.matchedBooks;
      retainedComplete_ = result_.membershipComplete;
      retainedCount_ = uint8_t(result_.count);
      for (uint8_t i = 0; i < retainedCount_; ++i) retained_[i] = result_.entries[i];
      covers_->count = 8;
      for (uint8_t i = 0; i < 8; ++i) covers_->rows[i] = {};
      groupHasMore_ = result_.hasMore;
      groupOptionTotal_ = result_.optionTotal;
      groupPreviewsStarted_ = true;
      groupPreviewIndex_ = 0;
      requestCatalogGroupPreview();
    }
  }
  if (queuedPage_ && state_ != State::Loading && !groupPreviewsStarted_) {
    const int direction = queuedPage_;
    queuedPage_ = 0;
    if (pageCatalog(direction)) return true;
  }
  if (groupPreviewPending_) changed = pollCatalogGroupPreview() || changed;
  if (preparing_) {
    prepareCatalogChoices();
    changed = !preparing_ || changed;
  }
  if (connecting_ && summary_.online) {
    connecting_ = false;
    prepareCatalogChoices();
    changed = true;
  }
  if (selected_.key.provenance.accountEpoch && catalogKeyValid(selected_.key)) {
    const auto status = library_.bookDownloadStatus(selected_.key);
    if (status.sequence != job_.sequence || status.state != job_.state || status.id != job_.id) {
      const uint64_t unit = status.totalKnown && status.total ? status.total / 20 + 1 : 256 * 1024;
      const bool redraw = status.id != job_.id || status.state != job_.state || status.error != job_.error ||
                          status.totalKnown != job_.totalKnown || status.total != job_.total ||
                          status.received / unit != job_.received / unit;
      job_ = status;
      if (status.state == DownloadState::Failed) inlineError_ = status.error;
      changed = changed || redraw;
      if (autoOpen_ && status.id) {
        if (!expectedDownload_)
          expectedDownload_ = status.id;
        else if (expectedDownload_ != status.id)
          autoOpen_ = false;
      }
      if (status.id && status.state == DownloadState::Complete) {
        for (uint16_t i = 0; i < result_.count; ++i)
          if (result_.entries[i].book.key == selected_.key) result_.entries[i].onDevice = QueryTruth::Yes;
        if (catalogSeriesGroups())
          for (uint8_t i = 0; i < 8; ++i)
            if (covers_->rows[i].key == selected_.key) covers_->fileAvailability[i] = FileAvailability::OnCard;
      }
      if (autoOpen_ && expectedDownload_ && status.id == expectedDownload_ && dialog_ == Dialog::None &&
          status.state == DownloadState::Complete) {
        autoOpen_ = false;
        library_.open(selected_.key);
      }
    }
  }
  loadCatalogCovers();
  changed = changed || coverChanged_;
  if (focus_ >= catalogControls()) focus_ = 0;
  return changed;
}
void CatalogSurface::restoreCatalogGroups() {
  result_.clear();
  result_.count = retainedCount_;
  result_.matchedBooks = retainedTotal_;
  result_.optionTotal = groupOptionTotal_;
  result_.hasMore = groupHasMore_;
  result_.provenance = retainedProvenance_;
  result_.membershipComplete = retainedComplete_;
  result_.availability = Availability::Ready;
  result_.bytes = retainedCount_ * sizeof(QueryEntry);
  for (uint8_t i = 0; i < retainedCount_; ++i) result_.entries[i] = retained_[i];
}
void CatalogSurface::requestCatalogGroupPreview() {
  groupPreviewPending_ = false;
  while (groupPreviewIndex_ < retainedCount_ && groupPreviewIndex_ < 2) {
    const auto& group = retained_[groupPreviewIndex_];
    if (!group.missing && !group.groupKey[0]) {
      ++groupPreviewIndex_;
      continue;
    }
    request_.kind = QueryKind::Books;
    request_.filter.group = QueryGroup::None;
    request_.filter.sort = QuerySort::Series;
    request_.seriesKey = group.missing ? std::array<char, 64>{} : group.groupKey;
    request_.filter.withoutSeries = group.missing;
    request_.offset = 0;
    request_.limit = LibraryRows;
    request_.requestId = ++nextRequest_;
    if (library_.requestQuery(request_)) {
      groupPreviewPending_ = true;
      return;
    }
    ++groupPreviewIndex_;
  }
}
bool CatalogSurface::pollCatalogGroupPreview() {
  readCatalogResult();
  if (result_.requestId != request_.requestId || result_.pending) {
    restoreCatalogGroups();
    return false;
  }
  bool catalogPreviewValid = result_.availability == Availability::Ready && result_.membershipComplete &&
                             result_.provenance == retainedProvenance_ && result_.count <= LibraryRows &&
                             result_.bytes <= LibraryBytes && result_.bytes >= result_.count * sizeof(QueryEntry);
  for (uint16_t i = 0; catalogPreviewValid && i < result_.count; ++i)
    catalogPreviewValid = result_.entries[i].book.key.provenance == retainedProvenance_ &&
                          catalogTextValid(result_.entries[i].book.title);
  if (catalogPreviewValid) {
    const auto group = groupPreviewIndex_;
    groupPreviewCounts_[group] = uint8_t(result_.count < 4 ? result_.count : 4);
    groupProgressCounts_[group] = uint8_t(result_.count);
    for (uint8_t i = 0; i < groupProgressCounts_[group]; ++i) {
      groupProgress_[group][i] = result_.entries[i].status;
      if (i < 4) {
        covers_->rows[group * 4 + i] = result_.entries[i].book;
        covers_->fileAvailability[group * 4 + i] =
            result_.entries[i].onDevice == QueryTruth::Yes  ? FileAvailability::OnCard
            : result_.entries[i].onDevice == QueryTruth::No ? FileAvailability::ServerOnly
                                                            : FileAvailability::Unknown;
      }
    }
  }
  restoreCatalogGroups();
  ++groupPreviewIndex_;
  requestedCovers_ = 0;
  requestCatalogGroupPreview();
  return true;
}
CommandStatus CatalogSurface::activateCatalogGroupPreview(uint8_t group, uint8_t item) {
  if (!catalogSeriesGroups() || group >= 2 || item >= groupPreviewCounts_[group]) return CommandStatus::Unavailable;
  const auto index = group * 4 + item;
  const auto truth = covers_->fileAvailability[index];
  return selectCatalogBook(covers_->rows[index], truth == FileAvailability::OnCard       ? QueryTruth::Yes
                                                 : truth == FileAvailability::ServerOnly ? QueryTruth::No
                                                                                         : QueryTruth::Unknown);
}
void CatalogSurface::prepareCatalogChoices() {
  library_.readDownloadChoices(selected_.key, choices_);
  preparing_ = choices_.availability == Availability::NotSaved;
  if (preparing_) {
    dialog_ = Dialog::None;
    return;
  }
  if (!(choices_.key == selected_.key) || choices_.count > DownloadChoiceRows ||
      !catalogTextValid(choices_.destination)) {
    choices_.count = 0;
    inlineError_ = DownloadError::Invalid;
    dialog_ = Dialog::None;
    return;
  }
  for (uint8_t i = 0; i < choices_.count; ++i)
    if (!catalogTextValid(choices_.rows[i].label)) {
      choices_.count = 0;
      inlineError_ = DownloadError::Invalid;
      dialog_ = Dialog::None;
      return;
    }
  if (choices_.availability != Availability::Ready || !choices_.count) {
    inlineError_ = DownloadError::Unavailable;
    dialog_ = Dialog::None;
    return;
  }
  dialog_ = Dialog::Choices;
  focus_ = 0;
}
CommandStatus CatalogSurface::activateCatalogRow(uint8_t catalogRow) {
  if (!catalogLive() || dialog_ != Dialog::None || catalogRow >= catalogVisibleRows() ||
      (state_ != State::Ready && state_ != State::Error))
    return CommandStatus::Unavailable;
  if (state_ == State::Error && panel_ == Panel::Books && result_.entries[catalogRow].onDevice != QueryTruth::Yes)
    return CommandStatus::Unavailable;
  if (panel_ == Panel::Sources) {
    focus_ = catalogRow;
    if (!pushCatalogLocation()) return CommandStatus::Unavailable;
    current_.scope = sources_.rows[catalogRow].key;
    current_.title = sources_.rows[catalogRow].title;
    current_.offset = focus_ = 0;
    panel_ = Panel::Books;
    requestCatalogPage();
    return CommandStatus::Accepted;
  }
  if (panel_ == Panel::Groups) {
    focus_ = catalogVisibleRows() + 3 + catalogRow;
    if (!pushCatalogLocation()) return CommandStatus::Unavailable;
    const auto& entry = result_.entries[catalogRow];
    if (current_.root == CatalogRoot::Authors) {
      if (entry.missing)
        current_.withoutAuthor = true;
      else
        current_.author = entry.label;
    } else {
      current_.series = entry.groupKey;
      current_.withoutSeries = entry.missing;
    }
    panel_ = Panel::Books;
    current_.offset = focus_ = 0;
    requestCatalogPage();
    return CommandStatus::Accepted;
  }
  focus_ = catalogRow;
  return selectCatalogBook(result_.entries[catalogRow].book, result_.entries[catalogRow].onDevice);
}
CommandStatus CatalogSurface::activateCatalogGroupBook(uint8_t index) {
  if (!catalogLive() || panel_ != Panel::Groups || index >= result_.count ||
      (state_ != State::Ready && state_ != State::Error))
    return CommandStatus::Unavailable;
  if (state_ == State::Error && result_.entries[index].onDevice != QueryTruth::Yes) return CommandStatus::Unavailable;
  focus_ = index;
  return selectCatalogBook(result_.entries[index].book, result_.entries[index].onDevice);
}
CommandStatus CatalogSurface::activateCatalogShelfBook(uint8_t index) {
  if (!catalogLive() || panel_ != Panel::Dashboard || index >= 8 || !covers_) return CommandStatus::Unavailable;
  const uint8_t shelf = index / 4, item = index % 4;
  if (shelf >= covers_->windowCount || item >= covers_->windows[shelf].count) return CommandStatus::Unavailable;
  const auto actual = covers_->windows[shelf].first + item;
  if (actual >= covers_->count) return CommandStatus::Unavailable;
  const auto& book = covers_->rows[actual];
  const auto catalogFileTruth = covers_->fileAvailability[actual];
  if (state_ == State::Error && catalogFileTruth != FileAvailability::OnCard) return CommandStatus::Unavailable;
  return selectCatalogBook(book, catalogFileTruth == FileAvailability::Unknown  ? QueryTruth::Unknown
                                 : catalogFileTruth == FileAvailability::OnCard ? QueryTruth::Yes
                                                                                : QueryTruth::No);
}
CommandStatus CatalogSurface::selectCatalogBook(const BookRow& book, QueryTruth localState) {
  if (!catalogKeyValid(book.key)) return CommandStatus::Unavailable;
  autoOpen_ = connecting_ = preparing_ = false;
  if (sourceOpenPending_) library_.retireOpen(selected_.key);
  sourceOpenPending_ = false;
  selected_ = book;
  availabilityUnknown_ = localState == QueryTruth::Unknown;
  if (availabilityUnknown_) {
    selected_ = book;
    return CommandStatus::Unavailable;
  }
  if (localState == QueryTruth::Yes) {
    if (sourceOpenPending_) library_.retireOpen(selected_.key);
    const auto status = library_.open(book.key);
    sourceOpenPending_ = entry_.destination == CatalogDestination::BookList && status == CommandStatus::Accepted;
    return status;
  }
  returnFocus_ = focus_;
  selected_ = book;
  job_ = library_.bookDownloadStatus(selected_.key);
  autoOpen_ = false;
  inlineError_ = DownloadError::None;
  if (job_.id && job_.state != DownloadState::Complete && job_.state != DownloadState::Missing)
    dialog_ = Dialog::TransferInfo;
  else if (!summary_.downloadLogin)
    dialog_ = Dialog::Login;
  else if (!summary_.online)
    dialog_ = Dialog::Offline;
  else
    prepareCatalogChoices();
  if (dialog_ != Dialog::None) focus_ = 0;
  return CommandStatus::Accepted;
}
CommandStatus CatalogSurface::chooseCatalogDownload(uint8_t index) {
  if (!catalogLive() || dialog_ != Dialog::Choices || index >= choices_.count || !catalogKeyValid(selected_.key))
    return CommandStatus::Unavailable;
  const auto status = library_.download(selected_.key, choices_.rows[index].ordinal);
  if (status == CommandStatus::Accepted) {
    dialog_ = Dialog::None;
    focus_ = returnFocus_;
    autoOpen_ = true;
    expectedDownload_ = 0;
  } else {
    dialog_ = Dialog::None;
    inlineError_ = DownloadError::Unavailable;
  }
  return status;
}
CommandStatus CatalogSurface::catalogDialogAction(uint8_t action) {
  if (!catalogLive() || dialog_ == Dialog::None) return CommandStatus::Unavailable;
  if (dialog_ == Dialog::Choices) {
    if (action < choices_.count) return chooseCatalogDownload(action);
    backCatalog();
    return CommandStatus::Accepted;
  }
  if (dialog_ == Dialog::Login) {
    if (action == 1) {
      dialog_ = Dialog::None;
      return library_.showDownloadAccount();
    }
    backCatalog();
    return CommandStatus::Accepted;
  }
  if (action == 1) {
    backCatalog();
    return CommandStatus::Accepted;
  }
  if (dialog_ == Dialog::Offline) {
    const auto status = library_.connectForDownload(selected_.key);
    dialog_ = Dialog::None;
    connecting_ = status == CommandStatus::Accepted;
    if (!connecting_) inlineError_ = DownloadError::Unavailable;
    return status;
  }
  autoOpen_ = false;
  return job_.state == DownloadState::Failed || job_.state == DownloadState::Paused ||
                 job_.state == DownloadState::Canceled
             ? library_.resumeDownload(job_.id)
             : library_.cancelDownload(job_.id);
}
CommandStatus CatalogSurface::activateCatalog(bool fullRefresh) {
  if (!catalogLive() || !catalogControlEnabled(focus_)) return CommandStatus::Unavailable;
  if (dialog_ != Dialog::None) return catalogDialogAction(focus_);
  if (panel_ == Panel::Dashboard) {
    if (focus_ == 14) return library_.submit(refreshIntent(fullRefresh));
    if (focus_ == 0 || focus_ == 5) {
      const uint8_t shelf = focus_ == 5 ? 1 : 0;
      if ((state_ != State::Ready && state_ != State::Empty) ||
          (shelf < covers_->windowCount && covers_->windows[shelf].availability == Availability::Unavailable))
        requestCatalogPage();
      else
        openCatalogShelf(shelf);
    } else if (focus_ < 5)
      return activateCatalogShelfBook(focus_ - 1);
    else if (focus_ < 10)
      return activateCatalogShelfBook(focus_ - 2);
    else if (focus_ == 10)
      browseCatalogIndex();
    else if (focus_ == 13 && textOnly_)
      // Text-only (C3) hubs open the cards' books as their own compact list,
      // so the hub's full-size query blocks are released while it is shown.
      return library_.submit(Intent::BrowseOnDevice);
    else if (focus_ < 14)
      browseCatalog(focus_ == 11   ? CatalogRoot::Authors
                    : focus_ == 12 ? CatalogRoot::Series
                                   : CatalogRoot::OnCard,
                    true);
    return CommandStatus::Accepted;
  }
  if (panel_ == Panel::Browse) {
    if (focus_ >= catalogBrowseCount()) return CommandStatus::Unavailable;
    browseCatalog(catalogBrowseRootAt(focus_));
    return CommandStatus::Accepted;
  }
  if (panel_ == Panel::Groups && !catalogSeriesGroups() && focus_ == catalogVisibleRows() * 2 + 3) {
    panel_ = Panel::Books;
    current_.root = CatalogRoot::All;
    current_.offset = focus_ = 0;
    requestCatalogPage();
    return CommandStatus::Accepted;
  }
  if (panel_ == Panel::Groups && focus_ >= catalogVisibleRows() + 3)
    return activateCatalogRow(focus_ - catalogVisibleRows() - 3);
  if (focus_ < catalogVisibleRows())
    return catalogSeriesGroups()     ? catalogSeries(focus_)
           : panel_ == Panel::Groups ? activateCatalogGroupBook(focus_)
                                     : activateCatalogRow(focus_);
  if (focus_ == catalogVisibleRows()) return catalogFilter();
  if (panel_ != Panel::Groups && focus_ == catalogVisibleRows() + 3) {
    if (state_ == State::Empty) return catalogFilter();
    if (inlineError_ == DownloadError::NoSpace) return selectCatalogBook(selected_, QueryTruth::No);
    requestCatalogPage();
    return CommandStatus::Accepted;
  }
  return pageCatalog(focus_ == catalogVisibleRows() + 1 ? -1 : 1) ? CommandStatus::Accepted
                                                                  : CommandStatus::Unavailable;
}
CommandStatus CatalogSurface::catalogDetails(uint8_t catalogRow) {
  autoOpen_ = connecting_ = preparing_ = false;
  if (!catalogLive()) return CommandStatus::Unavailable;
  if (panel_ == Panel::Dashboard) {
    if (!catalogRow || catalogRow == 5 || catalogRow >= 10 || !covers_) return CommandStatus::Unavailable;
    const uint8_t shelf = catalogRow > 5 ? 1 : 0;
    const uint8_t item = shelf ? catalogRow - 6 : catalogRow - 1;
    if (shelf >= covers_->windowCount || item >= covers_->windows[shelf].count) return CommandStatus::Unavailable;
    const auto actual = covers_->windows[shelf].first + item;
    if (actual >= covers_->count || !catalogKeyValid(covers_->rows[actual].key)) return CommandStatus::Unavailable;
    focus_ = catalogRow;
    return library_.showBookDetails(covers_->rows[actual].key);
  }
  if ((panel_ != Panel::Books && panel_ != Panel::Groups) || catalogRow >= result_.count ||
      !catalogKeyValid(result_.entries[catalogRow].book.key))
    return CommandStatus::Unavailable;
  focus_ = catalogRow;
  return library_.showBookDetails(result_.entries[catalogRow].book.key);
}
CommandStatus CatalogSurface::catalogSeries(uint8_t catalogRow) {
  autoOpen_ = connecting_ = preparing_ = false;
  if (catalogRow < result_.count) focus_ = catalogRow;
  const auto status = catalogLive() && panel_ == Panel::Groups && current_.root == CatalogRoot::Series &&
                              catalogRow < result_.count && !result_.entries[catalogRow].missing
                          ? library_.showCatalogSeries(result_.entries[catalogRow].groupKey)
                          : CommandStatus::Unavailable;
  if (status == CommandStatus::Accepted) {
    library_.retireQuery(request_.requestId);
    request_.requestId = 0;
    groupPreviewPending_ = false;
    groupRefreshOnReturn_ = true;
  }
  return status;
}
CommandStatus CatalogSurface::catalogFilter() {
  autoOpen_ = connecting_ = preparing_ = false;
  return catalogLive() ? library_.showCatalogFilter() : CommandStatus::Unavailable;
}
}  // namespace booksync
