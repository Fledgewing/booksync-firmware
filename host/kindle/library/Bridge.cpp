// SPDX-License-Identifier: GPL-3.0-or-later
#include "Bridge.h"

#include <Logging.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "booksync/services/Clock.h"
namespace booksync::posix {
using wire::Id;
namespace {
bool textField(std::string_view s, char* p, size_t capacity) {
  if (s.size() >= capacity || s.find('\0') != s.npos) return false;
  memcpy(p, s.data(), s.size());
  p[s.size()] = 0;
  return true;
}
const char* status(CatalogReading r) {
  static constexpr const char* names[] = {"unknown", "unread",    "reading", "finished",
                                          "unread",  "rereading", "on-hold", "abandoned"};
  return names[unsigned(r)];
}
const char* rawStatus(CatalogReading r) {
  static constexpr const char* names[] = {"unknown",      "unread",    "reading", "read",
                                          "want_to_read", "rereading", "on_hold", "abandoned"};
  return names[unsigned(r)];
}
std::string randomId() {
  uint64_t n = 0;
  if (!entropy(reinterpret_cast<uint8_t*>(&n), sizeof(n), nullptr) || !n) return {};
  char out[17];
  snprintf(out, sizeof(out), "%016llx", static_cast<unsigned long long>(n));
  return out;
}
bool decimal(std::string_view s, uint64_t& n) {
  n = 0;
  if (s.empty() || s.size() > 20) return false;
  for (char c : s) {
    if (c < '0' || c > '9' || n > (UINT64_MAX - unsigned(c - '0')) / 10) return false;
    n = n * 10 + c - '0';
  }
  return true;
}
}  // namespace
Id Bridge::error(std::string_view value) {
  auto n = output_.object();
  output_.set(n, "error", output_.text(value));
  return n;
}
Id Bridge::freshness(bool saved) {
  auto n = output_.object();
  output_.set(n, "saved", output_.boolean(saved));
  if (saved) output_.set(n, "generation", output_.number(library_.catalogProvenance().generation));
  return n;
}
Id Bridge::account() {
  bool ready = library_.accountView().syncReady;
  auto n = output_.object();
  output_.set(n, "signedIn", output_.boolean(false));
  output_.set(n, "accountSignIn", output_.boolean(false));
  if (ready) output_.set(n, "owner", output_.text(library_.owner()));
  auto account = output_.object();
  output_.set(account, "set", output_.boolean(false));
  output_.set(n, "account", account);
  auto sync = output_.object();
  output_.set(sync, "set", output_.boolean(ready));
  output_.set(sync, "available", output_.boolean(ready));
  if (ready) output_.set(sync, "origin", output_.text("user"));
  output_.set(n, "sync", sync);
  auto opds = output_.object();
  output_.set(opds, "set", output_.boolean(false));
  output_.set(opds, "available", output_.boolean(false));
  output_.set(n, "opds", opds);
  auto catalog = output_.object();
  output_.set(catalog, "canWriteStatus", output_.boolean(false));
  output_.set(catalog, "cachedDetail", output_.boolean(ready));
  output_.set(catalog, "canRefresh", output_.boolean(ready));
  output_.set(n, "catalog", catalog);
  return n;
}
Id Bridge::capabilities() {
  auto n = output_.object();
  for (auto key : {"catalog", "detail", "download", "onDevice", "wantToRead", "battery"})
    output_.set(n, key, output_.boolean(true));
  for (auto key :
       {"collections", "readingStats", "customFields", "removeDownload", "retainedFinishedYears", "retainedSeriesNext"})
    output_.set(n, key, output_.boolean(false));
  auto lists = output_.object();
  output_.set(lists, "read", output_.boolean(false));
  output_.set(lists, "save", output_.boolean(false));
  output_.set(n, "lists", lists);
  auto progress = output_.object();
  for (auto k : {"read", "write", "syncCurrent"}) output_.set(progress, k, output_.boolean(true));
  output_.set(n, "progress", progress);
  for (auto k : {"status", "ratings"}) {
    auto sub = output_.object();
    output_.set(sub, "read", output_.boolean(std::string_view(k) == "status"));
    output_.set(sub, "write", output_.boolean(false));
    output_.set(n, k, sub);
  }
  auto series = output_.object();
  output_.set(series, "read", output_.boolean(false));
  output_.set(series, "downloadNext", output_.boolean(false));
  output_.set(n, "series", series);
  auto stats = output_.object();
  for (auto k :
       {"days", "streak", "hours", "sessions", "goal", "finished", "yearReview", "activityDetails", "celebrations"})
    output_.set(stats, k, output_.boolean(false));
  output_.set(n, "stats", stats);
  output_.set(n, "account", account());
  auto jobs = output_.object();
  output_.set(jobs, "refresh", output_.boolean(false));
  output_.set(n, "jobs", jobs);
  auto limits = output_.object();
  output_.set(limits, "rows", output_.number(24));
  output_.set(limits, "bytes", output_.number(16384));
  output_.set(limits, "batch", output_.number(16));
  output_.set(n, "limits", limits);
  return n;
}
Id Bridge::catalogState() {
  auto n = output_.object();
  bool saved = library_.catalogReady();
  output_.set(n, "running", output_.boolean(false));
  output_.set(n, "stopped", output_.boolean(stopped_));
  output_.set(n, "done", output_.number(library_.catalogCount()));
  output_.set(n, "total", output_.number(library_.catalogCount()));
  output_.set(n, "left", output_.number(0));
  output_.set(n, "pct", output_.number(saved ? 100 : 0));
  output_.set(n, "why", output_.text(stopped_ ? "stopped" : saved ? "finished" : "not-saved"));
  output_.set(n, "saved_label", output_.text(saved ? "Saved for offline" : "Not saved for offline yet"));
  output_.set(n, "notice_label", output_.text(stopped_ ? "Refresh paused" : ""));
  output_.set(n, "failures", output_.number(0));
  output_.set(n, "row_count", output_.number(1));
  return n;
}
Id Bridge::book(BookKey key, const CatalogRow& row, std::string_view localOverride) {
  auto n = output_.object();
  output_.set(n, "key", output_.text(ReaderLibrary::encodeKey(key)));
  output_.set(n, "title", output_.text(row.title.data()));
  auto authors = output_.array();
  for (unsigned i = 0; i < row.authorCount; ++i) output_.add(authors, output_.text(row.authors[i].data()));
  output_.set(n, "authors", authors);
  auto series = output_.array();
  if (row.series[0]) output_.add(series, output_.text(row.series.data()));
  output_.set(n, "series", series);
  if (row.sequence[0]) output_.set(n, "series_position", output_.text(row.sequence.data()));
  if (row.fractionKnown) output_.set(n, "progress", output_.number(std::clamp(row.fraction * 100, 0., 100.)));
  output_.set(n, "status", output_.text(status(row.reading)));
  output_.set(n, "status_raw", output_.text(rawStatus(row.reading)));
  output_.set(n, "want_to_read", output_.boolean(row.reading == CatalogReading::WantToRead));
  if (row.lastOpened[0]) output_.set(n, "last_read", output_.text(row.lastOpened.data()));
  if (row.added[0]) output_.set(n, "added", output_.text(row.added.data()));
  output_.set(n, "rank", output_.number(key.ordinal));
  auto formats = output_.array();
  for (unsigned i = 0; i < row.formatCount; ++i) output_.add(formats, output_.text(row.formats[i].data()));
  output_.set(n, "formats", formats);
  auto local = localOverride.empty() ? library_.localPath(key) : std::string(localOverride);
  auto available = output_.object();
  output_.set(available, "detail", output_.boolean(true));
  for (auto k : {"cover", "pages", "rating", "tags"}) output_.set(available, k, output_.boolean(false));
  output_.set(available, "local", output_.boolean(!local.empty()));
  output_.set(n, "available", available);
  if (!local.empty()) {
    output_.set(n, "local_path", output_.text(local));
    output_.set(n, "on_device", output_.boolean(true));
  }
  return n;
}
bool Bridge::query(Id args, QueryKind kind, uint16_t maxRows, std::string_view categoryOverride) {
  request_ = {};
  request_.kind = kind;
  request_.requestId = 1;
  auto offset = input_.num(input_.get(args, "offset"));
  auto limit = input_.num(input_.get(args, "limit"), 24);
  auto bytes = input_.num(input_.get(args, "bytes"), 16384);
  if (offset < 0 || offset > 10000 || floor(offset) != offset || limit < 1 || limit > 24 || floor(limit) != limit ||
      bytes < 1 || bytes > 16384)
    return false;
  request_.offset = offset;
  request_.limit = std::min<uint16_t>(limit, maxRows);
  request_.bytes = LibraryBytes;
  auto query = input_.get(args, "query");
  if (input_[query].type == wire::Type::Text) {
    if (!textField(input_.str(query), request_.filter.text.data(), request_.filter.text.size())) return false;
  } else if (query) {
    auto text = input_.str(input_.get(query, "text"));
    if (text.empty()) text = input_.str(input_.get(query, "search"));
    if (text.empty()) text = input_.str(input_.get(query, "q"));
    if (!textField(text, request_.filter.text.data(), request_.filter.text.size())) return false;
    auto sort = input_.str(input_.get(query, "sort"));
    if (sort == "title")
      request_.filter.sort = QuerySort::Title;
    else if (sort == "author")
      request_.filter.sort = QuerySort::Author;
    else if (sort == "last")
      request_.filter.sort = QuerySort::Last;
    else if (sort == "added")
      request_.filter.sort = QuerySort::Added;
    else if (sort == "match")
      request_.filter.sort = QuerySort::Match;
    else if (sort == "series")
      request_.filter.sort = QuerySort::Series;
    else if (!sort.empty() && sort != "order")
      return false;
    request_.filter.descending = input_.str(input_.get(query, "dir")) == "desc";
    auto show = input_.str(input_.get(query, "show"));
    if (show == "reading")
      request_.filter.show = QueryShow::Reading;
    else if (show == "finished")
      request_.filter.show = QueryShow::Finished;
    else if (show == "unread")
      request_.filter.show = QueryShow::Unread;
    else if (show == "rereading")
      request_.filter.show = QueryShow::Rereading;
    else if (show == "on-hold")
      request_.filter.show = QueryShow::OnHold;
    else if (show == "abandoned")
      request_.filter.show = QueryShow::Abandoned;
    else if (show == "unknown")
      request_.filter.show = QueryShow::Unknown;
    else if (show == "want-to-read")
      request_.filter.wantToRead = true;
    else if (!show.empty() && show != "all")
      return false;
    auto where = input_.str(input_.get(query, "where"));
    if (where == "on-device")
      request_.filter.where = QueryWhere::OnDevice;
    else if (where == "server-only")
      request_.filter.where = QueryWhere::ServerOnly;
    else if (!where.empty() && where != "anywhere")
      return false;
    request_.filter.wantToRead = request_.filter.wantToRead || input_.flag(input_.get(query, "wtr"));
    request_.filter.withoutSeries = input_.flag(input_.get(query, "without_series"));
    auto selection = [&](std::string_view key, QuerySelection& output) {
      auto values = input_.get(query, key);
      if (!values || input_[values].type == wire::Type::Null) return true;
      if (input_[values].type != wire::Type::Array) return false;
      for (auto value = input_[values].first; value; value = input_[value].next) {
        if (output.count == output.values.size() || input_[value].type != wire::Type::Text ||
            !textField(input_.str(value), output.values[output.count].data(), 96))
          return false;
        ++output.count;
      }
      return true;
    };
    if (!selection("author", request_.filter.authors) || !selection("series", request_.filter.series) ||
        !selection("tags", request_.filter.tags))
      return false;
    for (auto key : {"len", "rating", "added"})
      if (auto value = input_.get(query, key);
          value && input_[value].type != wire::Type::Null && !input_.str(value).empty() && input_.str(value) != "any")
        return false;
    auto grouping = input_.str(input_.get(query, "group"));
    if (!grouping.empty() && grouping != "none") return false;
  }
  auto source = input_.get(args, "source");
  auto name = input_.str(source);
  if (input_[source].type == wire::Type::Object) name = input_.str(input_.get(source, "kind"));
  if (name == "reading")
    request_.filter.show = QueryShow::Reading;
  else if (name == "finished")
    request_.filter.show = QueryShow::Finished;
  else if (name == "want-to-read")
    request_.filter.wantToRead = true;
  else if (name == "on-device")
    request_.filter.where = QueryWhere::OnDevice;
  else if (!name.empty() && name != "all" && name != "library/all" && name != "search" && name != "recently-added" &&
           name != "selection" && name != "author" && name != "series" && name != "library")
    return false;
  if (name == "recently-added") {
    request_.filter.sort = QuerySort::Added;
    request_.filter.descending = true;
  }
  if (name == "library" && input_.str(input_.get(source, "key")) != "basic") return false;
  // The connector's neutral selection envelope uses the same query worker.
  auto selection = input_.get(args, "selection");
  if (name == "selection") selection = input_.get(source, "selection");
  auto selectedText = input_.str(input_.get(selection, "search"));
  if (!selectedText.empty() && !textField(selectedText, request_.filter.text.data(), request_.filter.text.size()))
    return false;
  auto selectedStatus = input_.str(input_.get(selection, "status"));
  if (selectedStatus == "read")
    request_.filter.show = QueryShow::Finished;
  else if (selectedStatus == "reading")
    request_.filter.show = QueryShow::Reading;
  else if (selectedStatus == "unread")
    request_.filter.show = QueryShow::Unread;
  else if (selectedStatus == "rereading")
    request_.filter.show = QueryShow::Rereading;
  else if (selectedStatus == "on_hold")
    request_.filter.show = QueryShow::OnHold;
  else if (selectedStatus == "abandoned")
    request_.filter.show = QueryShow::Abandoned;
  else if (!selectedStatus.empty())
    return false;
  auto selectedAuthor = input_.str(input_.get(selection, "author"));
  if (name == "author") selectedAuthor = input_.str(input_.get(source, "key"));
  if (selectedAuthor.substr(0, 7) == "author:") selectedAuthor.remove_prefix(7);
  if (!selectedAuthor.empty()) {
    request_.filter.authors.count = 1;
    if (!textField(selectedAuthor, request_.filter.authors.values[0].data(), 96)) return false;
  }
  auto selectedSeries = input_.str(input_.get(selection, "series_name"));
  if (selectedSeries.empty()) selectedSeries = input_.str(input_.get(selection, "series"));
  if (name == "series") selectedSeries = input_.str(input_.get(source, "key"));
  if (selectedSeries.substr(0, 7) == "series:") selectedSeries.remove_prefix(7);
  if (!selectedSeries.empty()) {
    request_.filter.series.count = 1;
    if (!textField(selectedSeries, request_.filter.series.values[0].data(), 96)) return false;
  }
  if (input_.get(selection, "library") && input_.str(input_.get(selection, "library")) != "basic") return false;
  for (auto unsupported : {"collection", "list", "ids", "format", "section_filter"})
    if (input_.get(selection, unsupported)) return false;
  auto selectedSort = input_.str(input_.get(selection, "sort"));
  if (selectedSort == "title")
    request_.filter.sort = QuerySort::Title;
  else if (selectedSort == "author")
    request_.filter.sort = QuerySort::Author;
  else if (selectedSort == "last")
    request_.filter.sort = QuerySort::Last;
  else if (selectedSort == "added")
    request_.filter.sort = QuerySort::Added;
  else if (!selectedSort.empty() && selectedSort != "order")
    return false;
  if (input_.get(selection, "direction"))
    request_.filter.descending = input_.str(input_.get(selection, "direction")) == "desc";
  auto category = categoryOverride.empty() ? input_.str(input_.get(args, "category")) : categoryOverride;
  if (kind == QueryKind::Facets) request_.field = category == "authors" ? QueryFacet::Author : QueryFacet::Series;
  if (!library_.requestQuery(request_)) return false;
  library_.readQuery(query_);
  return query_.availability == Availability::Ready;
}
Id Bridge::window(Id args) {
  if (!query(args)) return error("unavailable");
  auto n = output_.object();
  auto items = output_.array();
  for (unsigned i = 0; i < query_.count; ++i) {
    auto key = query_.entries[i].book.key;
    if (!library_.catalogRow(key, row_)) return error("unavailable");
    output_.add(items, book(key, row_));
  }
  output_.set(n, "items", items);
  output_.set(n, "row_count", output_.number(query_.count));
  output_.set(n, "total", output_.number(query_.matchedBooks));
  output_.set(n, "offset", output_.number(request_.offset));
  if (query_.hasMore) output_.set(n, "next", output_.number(request_.offset + query_.count));
  output_.set(n, "more", output_.boolean(query_.hasMore));
  output_.set(n, "limit", output_.number(request_.limit));
  output_.set(n, "freshness", freshness(true));
  output_.set(n, "local_coverage", output_.text("partial"));
  if (!query_.count) output_.set(n, "empty", output_.text("No books"));
  return n;
}
Id Bridge::sources(Id args) {
  auto category = input_.str(input_.get(args, "category"));
  if (category.empty()) category = "builtin";
  bool connector = input_.str(input_.get(args, "op")) == "connector.catalog";
  auto n = output_.object(), items = output_.array();
  double offset = input_.num(input_.get(args, "offset"));
  if (offset < 0 || offset > 10000 || floor(offset) != offset) return error("invalid");
  unsigned limit = std::min<unsigned>(connector ? 24 : 6, input_.num(input_.get(args, "limit"), 6));
  if (category == "authors" || category == "series") {
    if (!query(args, QueryKind::Facets, limit)) return error("unavailable");
    for (unsigned i = 0; i < query_.count; ++i) {
      if (query_.entries[i].missing) continue;
      auto row = output_.object();
      auto title = std::string_view(query_.entries[i].label.data());
      auto reference = std::string(category == "authors" ? "author:" : "series:") + std::string(title);
      output_.set(row, "title", output_.text(title));
      output_.set(row, connector ? "reference" : "src", output_.text(reference));
      output_.set(row, "count", output_.number(query_.entries[i].books));
      output_.add(items, row);
    }
    output_.set(n, "total", output_.number(query_.optionTotal));
    if (query_.hasMore) output_.set(n, "next", output_.number(request_.offset + query_.count));
    if (connector) {
      output_.set(n, "more", output_.boolean(query_.hasMore));
      output_.set(n, "offset", output_.number(offset));
      output_.set(n, "limit", output_.number(limit));
    }
  } else if (category == "libraries") {
    if (offset == 0) {
      auto row = output_.object();
      output_.set(row, connector ? "reference" : "src", output_.text(connector ? "basic" : "library:basic"));
      output_.set(row, "title", output_.text("All books"));
      output_.set(row, "count", output_.number(library_.catalogCount()));
      output_.add(items, row);
    }
    output_.set(n, "total", output_.number(1));
  } else if (category == "lists" || category == "collections") {
    // Explicitly disabled later categories never advertise invented rows.
    output_.set(n, "total", output_.number(0));
  } else if (category == "builtin") {
    struct Definition {
      const char* src;
      const char* title;
      QueryShow show;
      QueryWhere where;
      bool wtr;
    };
    static constexpr Definition definitions[] = {
        {"custom", "Custom filter", QueryShow::All, QueryWhere::Anywhere, false},
        {"recent", "Recently added", QueryShow::All, QueryWhere::Anywhere, false},
        {"wtr", "Want to read", QueryShow::All, QueryWhere::Anywhere, true},
        {"reading", "Reading now", QueryShow::Reading, QueryWhere::Anywhere, false},
        {"finished", "All finished", QueryShow::Finished, QueryWhere::Anywhere, false},
        {"device", "On this device", QueryShow::All, QueryWhere::OnDevice, false}};
    unsigned ordinal = 0, shown = 0;
    for (const auto& definition : definitions) {
      if ((definition.wtr && !input_.flag(input_.get(args, "allow_wtr"), true)) ||
          (definition.where == QueryWhere::OnDevice && !input_.flag(input_.get(args, "allow_device"), true)))
        continue;
      if (ordinal++ < offset || shown == limit) continue;
      auto row = output_.object();
      output_.set(row, "src", output_.text(definition.src));
      output_.set(row, "title", output_.text(definition.title));
      request_ = {};
      request_.kind = QueryKind::Counts;
      request_.bytes = LibraryBytes;
      request_.limit = 1;
      request_.filter.show = definition.show;
      request_.filter.where = definition.where;
      request_.filter.wantToRead = definition.wtr;
      if (library_.requestQuery(request_)) {
        library_.readQuery(query_);
        if (query_.availability == Availability::Ready) output_.set(row, "count", output_.number(query_.matchedBooks));
      }
      output_.add(items, row);
      ++shown;
    }
    output_.set(n, "total", output_.number(ordinal));
    if (offset + shown < ordinal) output_.set(n, "next", output_.number(offset + shown));
  } else
    return error("invalid");
  output_.set(n, "items", items);
  output_.set(n, "freshness", freshness(library_.catalogReady()));
  return n;
}
Id Bridge::options(BookKey key) {
  if (!library_.catalogRow(key, row_)) return error("missing");
  for (auto& reference : fileReferences_) reference.clear();
  unsigned compatible = 0;
  prepared_ = key;
  selectionOwner_ = library_.owner();
  auto n = output_.object();
  auto items = output_.array();
  for (unsigned i = 0; i < row_.fileCount; ++i) {
    if (strcmp(row_.files[i].format.data(), "epub")) continue;
    ++compatible;
    fileReferences_[i] = randomId();
    if (fileReferences_[i].empty()) return error("unavailable");
    destinations_[i] = std::string(library_.managedRoot()) + "/book-" + fileReferences_[i] + ".epub";
    variants_[i] = row_.files[i].rendition[0] ? row_.files[i].rendition.data() : "original";
    auto choice = output_.object();
    output_.set(choice, "file_reference", output_.text(fileReferences_[i]));
    output_.set(choice, "variant", output_.text(variants_[i]));
    output_.set(choice, "destination", output_.text(destinations_[i]));
    output_.set(choice, "destination_label", output_.text(library_.managedRoot()));
    output_.set(choice, "label", output_.text(row_.files[i].format.data()));
    if (row_.files[i].sizeKnown) output_.set(choice, "bytes", output_.number(row_.files[i].bytes));
    output_.add(items, choice);
  }
  output_.set(n, "items", items);
  output_.set(n, "key", output_.text(ReaderLibrary::encodeKey(key)));
  output_.set(n, "root", output_.text(library_.managedRoot()));
  output_.set(n, "row_count", output_.number(compatible));
  return n;
}
Id Bridge::transfer(uint64_t id) {
  auto value = library_.downloadStatus(id);
  if (!value.id) return error("missing");
  if (value.state == DownloadState::Complete && library_.localPath(library_.transferKey()).empty()) {
    if (!library_.catalogRow(library_.transferKey(), row_)) return error("unavailable");
    // The transfer adapter already verified this normalized reader digest.
    bool linked = false;
    for (unsigned i = 0; i < row_.fileCount; ++i) {
      auto document = std::string(row_.files[i].digest.data());
      if (document.size() == 32 && progress_.observe(document, library_.downloadPath()) &&
          library_.rememberCopy(library_.transferKey(), library_.downloadPath(), document, progress_.source())) {
        linked = true;
        break;
      }
    }
    if (!linked) return error("link");
  }
  auto n = output_.object();
  output_.set(n, "id", output_.text(std::to_string(id)));
  output_.set(n, "key", output_.text(ReaderLibrary::encodeKey(library_.transferKey())));
  auto state = value.state == DownloadState::Complete   ? "complete"
               : value.state == DownloadState::Canceled ? "canceled"
               : value.state == DownloadState::Failed   ? "error"
                                                        : "running";
  if (value.state == DownloadState::Paused) state = "paused";
  if (value.state == DownloadState::Transferring && library_.cancelRequested()) state = "canceling";
  if (value.error == DownloadError::StorageFailure) state = "error";
  output_.set(n, "state", output_.text(state));
  output_.set(n, "received", output_.number(value.received));
  if (value.totalKnown) output_.set(n, "total", output_.number(value.total));
  output_.set(
      n, "progress_text",
      output_.text(value.state == DownloadState::Complete ? "Saved on this reader"
                                                          : std::to_string(value.received) + " bytes received"));
  if (value.state == DownloadState::Complete) output_.set(n, "local_path", output_.text(library_.downloadPath()));
  if (value.state == DownloadState::Failed || value.error == DownloadError::StorageFailure)
    output_.set(n, "error", output_.text(value.error == DownloadError::Edition ? "changed" : "retryable"));
  output_.set(n, "row_count", output_.number(1));
  return n;
}
Id Bridge::read(Id args) {
  auto op = input_.str(input_.get(args, "op"));
  if (op == "capabilities") return capabilities();
  if (op == "account.state") return account();
  if (op == "catalog.state") return catalogState();
  if (op == "window") return window(args);
  if (op == "connector.catalog") {
    auto view = input_.str(input_.get(args, "view"));
    if (view == "index") return sources(args);
    if (view == "books") return window(args);
    if (view != "book") return error("invalid");
  }
  if (op == "book" || op == "progress" || op == "status" || op == "connector.catalog") {
    BookKey key;
    auto encoded = input_.str(input_.get(args, op == "connector.catalog" ? "reference" : "key"));
    if (!library_.resolveKey(encoded, key) || !library_.catalogRow(key, row_)) return error("missing");
    auto n = output_.object();
    if (op == "progress") {
      output_.set(n, "key", output_.text(encoded));
      if (row_.fractionKnown) output_.set(n, "progress", output_.number(row_.fraction * 100));
      if (row_.lastOpened[0]) output_.set(n, "last_read", output_.text(row_.lastOpened.data()));
    } else if (op == "status") {
      output_.set(n, "key", output_.text(encoded));
      output_.set(n, "status", output_.text(status(row_.reading)));
      output_.set(n, "status_raw", output_.text(rawStatus(row_.reading)));
    } else {
      auto items = output_.array();
      auto b = book(key, row_);
      auto files = output_.array();
      for (unsigned i = 0; i < row_.fileCount; ++i) {
        auto f = output_.object();
        output_.set(f, "format", output_.text(row_.files[i].format.data()));
        if (row_.files[i].sizeKnown) output_.set(f, "bytes", output_.number(row_.files[i].bytes));
        output_.add(files, f);
      }
      output_.set(b, "files", files);
      output_.add(items, b);
      output_.set(n, "items", items);
      output_.set(n, "row_count", output_.number(1));
    }
    output_.set(n, "freshness", freshness(true));
    return n;
  }
  if (op == "reader") {
    auto n = output_.object();
    auto items = output_.array();
    BookKey localKey;
    if (library_.localBook(input_.str(input_.get(args, "path")), input_.str(input_.get(args, "native_md5")),
                           localKey) &&
        library_.catalogRow(localKey, row_))
      output_.add(items, book(localKey, row_, input_.str(input_.get(args, "path"))));
    output_.set(n, "items", items);
    output_.set(n, "freshness", freshness(output_[items].first != 0));
    return n;
  }
  if (op == "sources") return sources(args);
  if (op == "counts") {
    if (!query(args, QueryKind::Counts)) return error("unavailable");
    auto n = output_.object();
    output_.set(n, "total", output_.number(query_.matchedBooks));
    auto statuses = output_.object();
    static constexpr const char* names[] = {"all",       "want-to-read", "unread",    "reading", "finished",
                                            "rereading", "on-hold",      "abandoned", "unknown"};
    for (unsigned i = 0; i < query_.statuses.size(); ++i)
      output_.set(statuses, names[i], output_.number(query_.statuses[i]));
    output_.set(n, "statuses", statuses);
    output_.set(n, "freshness", freshness(true));
    return n;
  }
  if (op == "library.summary") {
    auto n = output_.object();
    output_.set(n, "total", output_.number(library_.catalogCount()));
    if (query(args, QueryKind::Counts))
      output_.set(n, "in_progress",
                  output_.number(query_.statuses[unsigned(QueryShow::Reading)] +
                                 query_.statuses[unsigned(QueryShow::Rereading)]));
    auto browse = output_.object();
    output_.set(browse, "complete", output_.boolean(library_.catalogReady()));
    output_.set(browse, "libraries", output_.number(library_.catalogReady() ? 1 : 0));
    output_.set(n, "browse", browse);
    output_.set(n, "coverage", output_.text("partial"));
    output_.set(n, "freshness", freshness(library_.catalogReady()));
    return n;
  }
  if (op == "connector.root") {
    auto n = output_.object();
    auto items = output_.array();
    auto row = output_.object();
    output_.set(row, "kind", output_.text("books"));
    output_.set(row, "title", output_.text("Books"));
    output_.set(row, "count", output_.number(library_.catalogCount()));
    output_.add(items, row);
    output_.set(n, "items", items);
    output_.set(n, "freshness", freshness(library_.catalogReady()));
    return n;
  }
  if (op == "connector.home") {
    auto n = output_.object(), shelves = output_.object(), names = output_.object();
    unsigned rows = 1, shelfCount = 0, nameCount = 0;
    unsigned rowBudget = std::clamp(input_.num(input_.get(args, "limit"), 24), 1., 24.);
    auto requested = input_.get(args, "shelves");
    for (auto shelf = input_[requested].first; shelf; shelf = input_[shelf].next) {
      auto slot = input_.str(input_.get(shelf, "slot"));
      if (slot.empty() || slot.size() > 100 || ++shelfCount > 6) return error("invalid");
      if (rows == rowBudget) break;
      if (!query(shelf, QueryKind::Books, std::min<unsigned>(4, rowBudget - rows))) return error("unavailable");
      auto items = output_.array();
      for (unsigned i = 0; i < query_.count; ++i) {
        auto key = query_.entries[i].book.key;
        if (!library_.catalogRow(key, row_)) return error("unavailable");
        output_.add(items, book(key, row_));
        ++rows;
      }
      output_.set(shelves, slot, items);
    }
    auto requestedNames = input_.get(args, "names");
    for (auto name = input_[requestedNames].first; name; name = input_[name].next) {
      if (++nameCount > 2) return error("invalid");
      if (rows == rowBudget) break;
      auto category = input_.str(name);
      if (category != "authors" && category != "series") return error("unavailable");
      if (!query(args, QueryKind::Facets, std::min<unsigned>(4, rowBudget - rows), category))
        return error("unavailable");
      auto labels = output_.array();
      for (unsigned i = 0; i < query_.count; ++i) {
        if (query_.entries[i].missing) continue;
        output_.add(labels, output_.text(query_.entries[i].label.data()));
        ++rows;
      }
      output_.set(names, category, labels);
    }
    output_.set(n, "shelves", shelves);
    output_.set(n, "names", names);
    output_.set(n, "stats", output_.object());
    output_.set(n, "total", output_.number(library_.catalogCount()));
    for (auto key : {"goal", "streak", "activity"}) output_.set(n, key, output_.object());
    output_.set(n, "row_count", output_.number(rows));
    output_.set(n, "freshness", freshness(library_.catalogReady()));
    return n;
  }
  if (op == "local.light") {
    auto native = input_.get(args, "native");
    double level = input_.num(input_.get(native, "level"), -1);
    bool ready = input_.flag(input_.get(native, "supported")) && level >= 0 && level <= 100;
    auto n = output_.object();
    output_.set(n, "state", output_.text(ready ? "ready" : "unavailable"));
    output_.set(
        n, "line",
        output_.text(ready ? "Light · " + std::to_string(int(level)) + "%" : "Frontlight unavailable on this reader"));
    if (ready) output_.set(n, "level", output_.number(level));
    return n;
  }
  if (op == "battery") {
    auto n = output_.object();
    output_.set(n, "state", output_.text("not-saved"));
    output_.set(n, "freshness", freshness(false));
    return n;
  }
  if (op == "device.clock") {
    auto now = time(nullptr);
    tm local{};
    if (now <= 0 || !localtime_r(&now, &local)) return error("unavailable");
    ClockDateTime civil{uint16_t(local.tm_year + 1900), uint8_t(local.tm_mon + 1), uint8_t(local.tm_mday),
                        uint8_t(local.tm_wday),         uint8_t(local.tm_hour),    uint8_t(local.tm_min),
                        uint8_t(local.tm_sec)};
    if (!projectClock(ClockEvidence::LiveRtc, now, civil).known()) return error("unavailable");
    auto n = output_.object();
    output_.set(n, "state", output_.text("ready"));
    output_.set(n, "freshness", freshness(true));
    char text[96];
    strftime(text, sizeof(text), input_.flag(input_.get(args, "twelve_hour")) ? "%I:%M %p" : "%H:%M", &local);
    output_.set(n, "time", output_.text(text));
    strftime(text, sizeof(text), "%A", &local);
    output_.set(n, "weekday", output_.text(text));
    strftime(text, sizeof(text), "%e %B", &local);
    output_.set(n, "date", output_.text(text));
    output_.set(n, "battery", output_.text("Battery ›"));
    auto days = output_.array();
    local.tm_mday -= (local.tm_wday + 6) % 7;
    for (unsigned i = 0; i < 7; ++i) {
      mktime(&local);
      auto day = output_.object();
      strftime(text, sizeof(text), "%a", &local);
      output_.set(day, "label", output_.text(std::string_view(text, 1)));
      output_.set(day, "date", output_.text(std::to_string(local.tm_mday)));
      output_.set(day, "today",
                  output_.boolean(local.tm_year == ([](time_t t) {
                                    tm v{};
                                    localtime_r(&t, &v);
                                    return v.tm_year;
                                  })(now) &&
                                  local.tm_yday == ([](time_t t) {
                                    tm v{};
                                    localtime_r(&t, &v);
                                    return v.tm_yday;
                                  })(now)));
      output_.add(days, day);
      ++local.tm_mday;
    }
    output_.set(n, "days", days);
    return n;
  }
  return error("unsupported");
}
Id Bridge::action(std::string_view op, Id args) {
  if (op == "initialize") {
    auto n = output_.object();
    output_.set(n, "ok", output_.boolean(true));
    output_.set(n, "status_pending", output_.boolean(false));
    return n;
  }
  BookKey key;
  if (op == "download.prepare") {
    if (!library_.resolveKey(input_.str(input_.get(args, "key")), key)) return error("missing");
    return options(key);
  }
  if (op == "download.status" || op == "download.cancel" || op == "download.resume") {
    uint64_t id;
    if (!decimal(input_.str(input_.get(args, "id")), id)) return error("invalid");
    if (op == "download.cancel" && library_.downloadStatus(id).state == DownloadState::Transferring)
      if (library_.cancelDownload(id) != CommandStatus::Accepted) return error("storage");
    if (op == "download.resume" && !library_.resumeTransfer(id)) return error("unavailable");
    return transfer(op == "download.resume" ? library_.transferId() : id);
  }
  if (op == "download.start" || op == "finish.download") {
    auto encoded = input_.str(input_.get(args, "key"));
    if (encoded.empty()) encoded = input_.str(input_.get(args, "reference"));
    if (!library_.resolveKey(encoded, key)) return error("missing");
    auto reference = input_.str(input_.get(args, "file_reference"));
    auto variant = input_.str(input_.get(args, "variant"));
    auto destination = input_.str(input_.get(args, "destination"));
    auto root = input_.str(input_.get(args, "root"));
    if (!root.empty() && root != library_.managedRoot()) return error("invalid");
    if (key != prepared_ || selectionOwner_ != library_.owner()) {
      if (op != "finish.download" || !reference.empty()) return error("changed");
      auto prepared = options(key);
      if (output_.get(prepared, "error")) return prepared;
    }
    int chosen = -1;
    for (unsigned i = 0; i < fileReferences_.size(); ++i) {
      if (fileReferences_[i].empty()) continue;
      if (!reference.empty() && reference != fileReferences_[i]) continue;
      if (!variant.empty() && variant != variants_[i]) continue;
      if (!destination.empty() && destination != destinations_[i]) continue;
      if (chosen >= 0) return error("choice");
      chosen = i;
    }
    if (chosen < 0 && op == "finish.download" && reference.empty() && !destination.empty()) {
      for (unsigned i = 0; i < fileReferences_.size(); ++i)
        if (!fileReferences_[i].empty() && (variant.empty() || variant == variants_[i])) {
          if (chosen >= 0) return error("choice");
          chosen = i;
        }
      if (chosen >= 0) destinations_[chosen] = destination;
    }
    if (chosen < 0 || (op == "download.start" && (reference.empty() || variant.empty() || destination.empty())))
      return error("changed");
    bool existing = key == library_.transferKey() && destinations_[chosen] == library_.currentDestination() &&
                    library_.transferId();
    if (!existing &&
        (!library_.destination(destinations_[chosen]) || library_.download(key, chosen) != CommandStatus::Accepted))
      return error("unavailable");
    if (op == "download.start") return transfer(library_.transferId());
    if (input_.flag(input_.get(args, "later"))) {
      auto result = output_.object();
      output_.set(result, "ok", output_.boolean(true));
      output_.set(result, "status_pending", output_.boolean(true));
      return result;
    }
    if (!library_.waitDownload()) return error("unavailable");
    auto linked = transfer(library_.transferId());
    if (output_.get(linked, "error")) return linked;
    auto result = output_.object();
    output_.set(result, "local_path", output_.text(library_.downloadPath()));
    return result;
  }
  if (op == "local.observe") {
    if (!library_.resolveKey(input_.str(input_.get(args, "reference")), key)) return error("missing");
    auto path = input_.str(input_.get(args, "path")), document = input_.str(input_.get(args, "document"));
    if (!progress_.observe(document, path) || !library_.rememberCopy(key, path, document, progress_.source()))
      return error("source-unavailable");
    auto result = output_.object();
    output_.set(result, "ok", output_.boolean(true));
    output_.set(result, "status_pending", output_.boolean(false));
    return result;
  }
  return error("unsupported");
}
Id Bridge::command(std::string_view op, Id args) {
  if (op == "network.pair" || op == "network.status") return tailnet_.command(op, output_);
  if (op == "login.save") {
    if (input_.str(input_.get(args, "kind")) != "sync") return error("unsupported");
    AccountEntry entry;
    bool valid = textField(input_.str(input_.get(args, "server")), entry.server.data(), entry.server.size()) &&
                 textField(input_.str(input_.get(args, "username")), entry.user.data(), entry.user.size()) &&
                 textField(input_.str(input_.get(args, "password")), entry.password.data(), entry.password.size());
    if (!valid) {
      wipe(&entry, sizeof(entry));
      return error("invalid");
    }
    if (library_.submitAccount({}, entry) != CommandStatus::Accepted) {
      wipe(&entry, sizeof(entry));
      return error("unavailable");
    }
    auto n = output_.object();
    output_.set(n, "state", account());
    return n;
  }
  if (op == "login.remove") {
    if (input_.str(input_.get(args, "kind")) != "sync") return error("unsupported");
    if (!library_.signOut()) return error("storage");
    auto n = output_.object();
    output_.set(n, "state", account());
    return n;
  }
  if (op.substr(0, 5) == "sync.") return progress_.command(op, input_, args, output_);
  if (op == "catalog.control") {
    auto owner = input_.str(input_.get(args, "owner"));
    if (owner != library_.owner() || owner.empty()) return error("stale-owner");
    auto action = input_.str(input_.get(args, "action"));
    if (action == "stop")
      stopped_ = true;
    else if (action == "full" || action == "refresh" || action == "resume") {
      stopped_ = false;
      if (!library_.refreshCatalog()) return error("unavailable");
      progress_.retry();
    } else
      return error("unsupported");
    return catalogState();
  }
  if (op == "catalog.action") {
    if (input_.str(input_.get(args, "owner")) != library_.owner() || library_.owner().empty())
      return error("stale-owner");
    return action(input_.str(input_.get(args, "action")), args);
  }
  if (op == "catalog.window") {
    double page = input_.num(input_.get(args, "page"), 1), limit = input_.num(input_.get(args, "limit"), 24);
    if (page < 1 || page > 10000 || floor(page) != page || limit < 1 || limit > 24) return error("invalid");
    if (!input_.get(args, "offset")) input_.set(args, "offset", input_.number((page - 1) * limit));
    if (!query(args)) return error("unavailable");
    auto n = output_.object(), items = output_.array();
    for (unsigned i = 0; i < query_.count; ++i) {
      auto key = query_.entries[i].book.key;
      if (!library_.catalogRow(key, row_)) return error("unavailable");
      auto row = book(key, row_);
      output_.set(row, "downloadable", output_.boolean(row_.fileCount > 0));
      output_.add(items, row);
    }
    output_.set(n, "items", items);
    if (query_.hasMore) output_.set(n, "next", output_.number(page + 1));
    output_.set(n, "freshness", freshness(true));
    return n;
  }
  if (op == "downloads.start") {
    BookKey key;
    if (!library_.resolveKey(input_.str(input_.get(args, "key")), key) || !library_.catalogRow(key, row_))
      return error("missing");
    auto destination = input_.str(input_.get(args, "destination"));
    int choice = -1;
    if (selectionOwner_ == library_.owner() && key == prepared_) {
      for (unsigned i = 0; i < fileReferences_.size(); ++i)
        if (!fileReferences_[i].empty() && destination == destinations_[i]) choice = i;
    }
    if (choice < 0)
      for (unsigned i = 0; i < row_.fileCount; ++i)
        if (!strcmp(row_.files[i].format.data(), "epub")) {
          if (choice >= 0) return error("choice");
          choice = i;
        }
    if (choice < 0) return error("unsupported");
    bool existing =
        key == library_.transferKey() && destination == library_.currentDestination() && library_.transferId();
    if (!existing && (!library_.destination(destination) || library_.download(key, choice) != CommandStatus::Accepted))
      return error("unavailable");
    if (!library_.waitDownload()) return error("unavailable");
    auto linked = transfer(library_.transferId());
    if (output_.get(linked, "error")) return linked;
    auto result = output_.object();
    output_.set(result, "local_path", output_.text(library_.downloadPath()));
    return result;
  }
  return error("unsupported");
}
bool Bridge::exchange(std::string_view bytes, std::vector<uint8_t>& response) {
  struct Clear {
    wire::Value& a;
    wire::Value& b;
    ~Clear() {
      a.clear();
      b.clear();
    }
  } clear{input_, output_};
  auto root = input_.parse(bytes);
  response.clear();
  output_.clear();
  if (!root || input_[root].type != wire::Type::Object) {
    input_.clear();
    return false;
  }
  auto kind = input_.str(input_.get(root, "kind"));
  std::string encoded;
  if (kind == "read") {
    auto requests = input_.get(root, "requests");
    if (input_[requests].type != wire::Type::Array) return false;
    unsigned count = 0;
    for (auto n = input_[requests].first; n; n = input_[n].next) ++count;
    if (!count || count > 16) return false;
    response.reserve(128 * 1024);
    response.push_back(count & 255);
    response.push_back(count >> 8);
    for (auto n = input_[requests].first; n; n = input_[n].next) {
      double requestedRows = input_.num(input_.get(n, "limit"), 24),
             requestedBytes = input_.num(input_.get(n, "bytes"), 16384);
      if (input_[n].type != wire::Type::Object || input_.str(input_.get(n, "op")).empty() || requestedRows < 1 ||
          requestedRows > 24 || floor(requestedRows) != requestedRows || requestedBytes < 1 || requestedBytes > 16384 ||
          floor(requestedBytes) != requestedBytes)
        return false;
      output_.clear();
      auto value = read(n);
      auto failure = output_.str(output_.get(value, "error"));
      if (!failure.empty() && failure != "unsupported") {
        output_.set(value, "freshness", freshness(false));
        output_.set(value, "items", output_.array());
        output_.set(value, "row_count", output_.number(1));
      }
      size_t limit = std::clamp(input_.num(input_.get(n, "bytes"), 16384), 1., 16384.);
      if (!output_.encode(value, encoded, true, limit)) {
        output_.clear();
        value = error("budget");
        if (!output_.encode(value, encoded, true, limit)) return false;
      }
      if (response.size() + 4 + encoded.size() > 128 * 1024) return false;
      for (unsigned i = 0; i < 4; ++i) response.push_back(uint8_t(encoded.size() >> (8 * i)));
      response.insert(response.end(), encoded.begin(), encoded.end());
    }
  } else {
    if (kind == "command" && input_[input_.get(root, "args")].type != wire::Type::Object) return false;
    auto value = kind == "state"     ? account()
                 : kind == "command" ? command(input_.str(input_.get(root, "op")), input_.get(root, "args"))
                                     : error("invalid");
    if (!output_.encode(value, encoded, true, 16384)) return false;
    response.assign(encoded.begin(), encoded.end());
  }
  input_.clear();
  output_.clear();
  return true;
}
bool Bridge::bootstrap(std::string_view product, std::string& literal) {
  output_.clear();
  auto wrapper = output_.object();
  output_.set(wrapper, "version", output_.text(product));
  output_.set(wrapper, "plan", library_.adapter().bootstrapPlan(output_));
  bool ok = output_.encode(wrapper, literal, true, 16384);
  output_.clear();
  return ok;
}
void Bridge::dispatch(void* raw, const ipc::Message& input, ipc::Message& output) {
  if (input.command != ipc::Command::Library) {
    output.result = ipc::Result::Unavailable;
    return;
  }
  auto& bridge = *static_cast<Bridge*>(raw);
  output.result = bridge.exchange({reinterpret_cast<const char*>(input.body.data()), input.body.size()}, output.body)
                      ? ipc::Result::Ok
                      : ipc::Result::Invalid;
}
}  // namespace booksync::posix
