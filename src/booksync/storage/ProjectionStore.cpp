// SPDX-License-Identifier: GPL-3.0-or-later
#include "ProjectionStore.h"

#include <Logging.h>

#include <cstdio>
#include <cstring>
#include <limits>

#include "RefreshControl.h"
namespace booksync::storage {
namespace {
// Versioned, little-endian fixed records, with explicit fields and no C++ ABI
// padding. Aliases and transfer hints remain untrusted; never canonical IDs.
constexpr size_t FileBytes = 64 * 2 + 65 + 16 + 513 * 3 + 24 * 2 + 3 + 8;
constexpr size_t RowBytes =
    64 + 96 * 2 + 32 + 96 * 8 + 16 * 8 + FileBytes * 4 + 3 + 64 + 40 * 3 + 513 * 2 + 8 + 1 + 5 + 4;
constexpr size_t HeaderBytes = 288;
constexpr size_t TotalsBytes = 36;  // v4 trailer, covered by its own checksum.
constexpr uint32_t CacheEpoch = 1;  // Durable cache domain, never a process-local account epoch.
struct Codec {
  FsFile& file;
  bool writing, ok = true;
  uint32_t hash = 2166136261u;
  void bytes(void* p, size_t n) {
    if (!ok) return;
    ok = writing ? file.write(p, n) == n : file.read(p, n) == static_cast<int>(n);
    if (ok)
      for (size_t i = 0; i < n; ++i) hash = (hash ^ static_cast<uint8_t*>(p)[i]) * 16777619u;
  }
  void number(uint64_t& v, size_t n) {
    uint8_t b[8]{};
    if (writing)
      for (size_t i = 0; i < n; ++i) b[i] = static_cast<uint8_t>(v >> (8 * i));
    bytes(b, n);
    if (!writing) {
      v = 0;
      for (size_t i = 0; i < n; ++i) v |= uint64_t(b[i]) << (8 * i);
    }
  }
  template <size_t N>
  void text(std::array<char, N>& value) {
    bytes(value.data(), value.size());
    ok = ok && std::memchr(value.data(), 0, N);
  }
  void scopeText(const char* expected) {
    if (writing) {
      bytes(const_cast<char*>(expected), 129);  // Write never modifies the caller's immutable scope.
    } else {
      char actual[129]{};  // One bounded comparison buffer, reused for both scope fields.
      bytes(actual, sizeof(actual));
      ok = ok && !std::memcmp(actual, expected, sizeof(actual));
    }
  }
  void flag(bool& v) {
    uint64_t b = v;
    number(b, 1);
    ok = ok && b <= 1;
    if (!writing) v = b;
  }
};
bool rowCodec(FsFile& file, CatalogRow& row, bool writing, bool exactStatus = true) {
  Codec c{file, writing};
  c.text(row.alias);
  c.text(row.title);
  c.text(row.series);
  c.text(row.sequence);
  for (auto& a : row.authors) c.text(a);
  for (auto& f : row.formats) c.text(f);
  for (auto& f : row.files) {
    c.text(f.alias);
    c.text(f.version);
    c.text(f.digest);
    c.text(f.format);
    c.text(f.destination);
    c.text(f.acquisition);
    c.text(f.rendition);
    c.text(f.requestedRendition);
    c.text(f.selection);
    c.flag(f.sourceAudio);
    c.flag(f.playableAudio);
    c.number(f.bytes, 8);
    c.flag(f.sizeKnown);
  }
  uint64_t a = row.authorCount, f = row.formatCount, n = row.fileCount;
  c.number(a, 1);
  c.number(f, 1);
  c.number(n, 1);
  c.ok = c.ok && a <= row.authors.size() && f <= row.formats.size() && n <= row.files.size();
  if (!writing) {
    row.authorCount = a;
    row.formatCount = f;
    row.fileCount = n;
  }
  c.text(row.seriesAlias);
  c.text(row.added);
  c.text(row.updated);
  c.text(row.lastOpened);
  c.text(row.artwork);
  c.text(row.detail);
  uint64_t fraction = 0;
  static_assert(sizeof(fraction) == sizeof(row.fraction));
  if (writing) std::memcpy(&fraction, &row.fraction, 8);
  c.number(fraction, 8);
  if (!writing) std::memcpy(&row.fraction, &fraction, 8);
  uint64_t reading = static_cast<uint8_t>(row.reading);
  c.number(reading, 1);
  c.ok = c.ok && reading <= static_cast<uint8_t>(exactStatus ? CatalogReading::Abandoned : CatalogReading::Finished);
  if (!writing) row.reading = static_cast<CatalogReading>(reading);
  c.flag(row.fractionKnown);
  c.flag(row.artworkKnown);
  c.flag(row.artworkPresent);
  c.flag(row.titleTruncated);
  // Reserved byte for future neutral flags; must remain zero in version 1.
  uint64_t reserved = 0;
  c.number(reserved, 1);
  c.ok = c.ok && !reserved;
  uint64_t sum = c.hash, expected = sum;
  c.number(sum, 4);
  return c.ok && (writing || sum == expected);
}
bool header(FsFile& file, uint64_t namespaceId, const char* server, const char* account, uint32_t generation,
            bool writing, bool* exactStatus = nullptr, bool* hasTotals = nullptr) {
  Codec c{file, writing};
  uint64_t magic = 0x35504342, scope = namespaceId, g = generation, bytes = RowBytes;
  uint64_t serverLength = std::strlen(server), accountLength = std::strlen(account), reserved = 0;
  c.number(magic, 4);
  c.number(scope, 8);
  c.number(g, 4);
  c.number(bytes, 4);
  c.number(serverLength, 2);
  c.number(accountLength, 2);
  c.scopeText(server);
  c.scopeText(account);
  c.number(reserved, 2);
  uint64_t sum = c.hash, expected = sum;
  c.number(sum, 4);
  if (exactStatus) *exactStatus = magic == 0x33504342 || magic == 0x34504342 || magic == 0x35504342;
  if (hasTotals) *hasTotals = magic == 0x34504342 || magic == 0x35504342;
  return c.ok && (magic == 0x32504342 || magic == 0x33504342 || magic == 0x34504342 || magic == 0x35504342) &&
         scope == namespaceId && g == generation && bytes == RowBytes && serverLength == std::strlen(server) &&
         accountLength == std::strlen(account) && !reserved && (writing || sum == expected);
}
bool totalsCodec(FsFile& file, CatalogTotals& totals, bool writing) {
  Codec c{file, writing};
  for (auto* field : {&totals.books, &totals.authors, &totals.series, &totals.collections, &totals.libraries,
                      &totals.lists, &totals.reading}) {
    uint64_t n = *field;
    c.number(n, 4);
    if (!writing) *field = n;
  }
  uint64_t flags = totals.known;
  c.number(flags, 4);
  c.ok = c.ok && flags <= 1;
  if (!writing) totals.known = flags;
  uint64_t sum = c.hash, expected = sum;
  c.number(sum, 4);
  return c.ok && (writing || sum == expected);
}
bool token(std::string_view value) { return !value.empty() && value.size() <= 128 && value.find('\0') == value.npos; }
}  // namespace
ProjectionStore::ProjectionStore(uint32_t owner, uint64_t epoch, ScopeView scope)
    : ProjectionStore(owner, epoch, scope, {}) {}
ProjectionStore::ProjectionStore(uint32_t owner, uint64_t epoch, ScopeView scope, std::string_view domain)
    : owner_(owner),
      epoch_(epoch),
      index_({paths_[0].data(), paths_[1].data(), paths_[2].data()}, paths_[3].data(), paths_[4].data(), true) {
  scopeValid_ = token(scope.server) && token(scope.account) && domain.size() <= 32 && domain.find('\0') == domain.npos;
  if (!scopeValid_) return;
  std::memcpy(server_.data(), scope.server.data(), scope.server.size());
  std::memcpy(account_.data(), scope.account.data(), scope.account.size());
  // Only a bucket locator. Exact embedded tokens are checked before exposing
  // records or opening a writer; even a collision cannot adopt/overwrite a peer.
  namespace_ = 14695981039346656037ull;
  for (const auto* field : {server_.data(), account_.data()})
    for (size_t i = 0; i < server_.size(); ++i)
      namespace_ = (namespace_ ^ static_cast<uint8_t>(field[i])) * 1099511628211ull;
  if (!domain.empty()) {
    namespace_ = (namespace_ ^ 0xffu) * 1099511628211ull;
    for (const auto byte : domain) namespace_ = (namespace_ ^ static_cast<uint8_t>(byte)) * 1099511628211ull;
  }
  if (!namespace_) namespace_ = 1;
  static constexpr const char* suffix[] = {"index",  "index.tmp", "index.bak", "a",         "b",
                                           "rows-a", "rows-b",    "stage",     "stage.tmp", "stage.bak"};
  for (unsigned i = 0; i < paths_.size(); ++i)
    std::snprintf(paths_[i].data(), paths_[i].size(), "/.booksync/catalog-%016llx.%s",
                  static_cast<unsigned long long>(namespace_), suffix[i]);
}
bool ProjectionStore::accepts(ScopeView scope) const {
  return scopeValid_ && scope.server == server_.data() && scope.account == account_.data();
}
bool ProjectionStore::matches(DeliveryTicket ticket) const {
  return scopeValid_ && owner_ && epoch_ && ticket.owner == owner_ && ticket.epoch == epoch_;
}
bool ProjectionStore::recover() {
  if (!matches({owner_, epoch_})) {
    LOG_ERR("BSC", "Invalid catalog account lifetime");
    return false;
  }
  uint32_t flags;
  if (!RefreshControl::load(flags)) {
    index_.retire();
    return false;
  }
  if (flags & RefreshControl::Active) {
    index_.retire();
    return true;
  }
  const bool guarded = RefreshControl::guardBoot.load() || (flags & RefreshControl::Worker);
  if (guarded && !RefreshControl::enterDecode(namespace_)) return false;
  bool recovered = index_.recover();
  if (recovered && index_.ready() &&
      (index_.provenance().owner != namespace_ || index_.provenance().accountEpoch != CacheEpoch)) {
    LOG_ERR("BSC", "Projection scope mismatch; saved bytes retained");
    index_.retire();
    recovered = false;
  }
  if (recovered && index_.ready() && !validCatalog()) {
    index_.retire();
    recovered = false;
  }
  if (guarded && !RefreshControl::change(0, RefreshControl::Decode)) return false;
  return recovered;
}
bool ProjectionStore::openIndexWriter(Provenance value, bool resume, uint32_t count) {
  const auto flags = RefreshControl::flags();
  const bool guarded = RefreshControl::guardBoot.load() || (flags & RefreshControl::Worker);
  if (guarded && !RefreshControl::enterDecode(namespace_)) return false;
  const bool opened = resume ? index_.resume(value, count) : index_.begin(value);
  if (guarded && !RefreshControl::change(0, RefreshControl::Decode)) {
    index_.cancel();
    return false;
  }
  return opened;
}
bool ProjectionStore::begin() {
  if ((RefreshControl::flags() & RefreshControl::Active) || !recover()) return false;
  const auto generation = index_.ready() ? index_.provenance().generation : 0;
  if (generation == std::numeric_limits<uint32_t>::max()) {
    LOG_ERR("BSC", "Catalog generation exhausted");
    return false;
  }
  pendingGeneration_ = generation + 1;
  pendingCount_ = 0;
  failed_ = false;
  if (!openIndexWriter({pendingGeneration_, CacheEpoch, namespace_, 0}, false)) return false;
  catalog_ = Storage.open(paths_[5 + (pendingGeneration_ % 2)].data(), O_WRONLY | O_CREAT | O_TRUNC);
  if (!catalog_ || !header(catalog_, namespace_, server_.data(), account_.data(), pendingGeneration_, true)) {
    LOG_ERR("BSC", "Catalog record stream open/header failed");
    cancel();
    return false;
  }
  return true;
}
bool ProjectionStore::validStage(FsFile& file, void* raw) {
  auto& self = *static_cast<ProjectionStore*>(raw);
  auto& b = self.checkpointBytes_;
  return file.fileSize() == b.size() && file.read(b.data(), b.size()) == int(b.size()) &&
         !memcmp(b.data(), "BCS1", 4) && RefreshControl::get(b.data() + 4, 8) == self.namespace_ &&
         RefreshControl::get(b.data() + 12, 4) > 0 && RefreshControl::get(b.data() + 16, 4) <= Index::MaxBooks &&
         RefreshControl::get(b.data() + 20, 4) > 0 && RefreshControl::get(b.data() + 32, 4) <= Index::MaxBooks &&
         b[36] <= 1 && !memcmp(b.data() + 40, self.server_.data(), 129) &&
         !memcmp(b.data() + 169, self.account_.data(), 129) && memchr(b.data() + 298, 0, 1025) &&
         RefreshControl::get(b.data() + 1404, 4) == RefreshControl::sum(b.data(), 1404);
}
bool ProjectionStore::retireStage() {
  for (const auto* p : {stagePaths().current, stagePaths().staging, stagePaths().backup})
    if (Storage.exists(p) && !Storage.remove(p)) {
      LOG_ERR("BSC", "Stage retirement failed");
      return false;
    }
  return FilePublish::syncParent(stagePaths().current);
}
bool ProjectionStore::discardStage(bool activeToo) {
  cancel();
  if (!retireStage()) return false;
  if (activeToo) {
    // Caller already persisted Active bypass. Never decode a quarantined pointer.
    for (unsigned i = 0; i < 3; ++i)
      if (Storage.exists(paths_[i].data()) && !Storage.remove(paths_[i].data())) return false;
    if (!FilePublish::syncParent(paths_[0].data())) return false;
    index_.retire();
  }
  return true;
}
bool ProjectionStore::checkpoint(const CatalogCheckpoint& cp) {
  if (!catalog_ || failed_ || cp.rows != pendingCount_ || !memchr(cp.cursor.data(), 0, cp.cursor.size()) ||
      !catalog_.sync() || !index_.flush()) {
    LOG_ERR("BSC", "Checkpoint data flush failed");
    return false;
  }
  FilePublish out(stagePaths(), validStage, this);
  if (!out.begin(checkpointBytes_.size())) return false;
  auto& b = checkpointBytes_;
  b.fill(0);
  memcpy(b.data(), "BCS1", 4);
  RefreshControl::put(b.data() + 4, namespace_, 8);
  RefreshControl::put(b.data() + 12, pendingGeneration_, 4);
  RefreshControl::put(b.data() + 16, cp.rows, 4);
  RefreshControl::put(b.data() + 20, cp.page, 4);
  RefreshControl::put(b.data() + 24, cp.lastId, 8);
  RefreshControl::put(b.data() + 32, cp.total, 4);
  b[36] = cp.complete;
  memcpy(b.data() + 40, server_.data(), 129);
  memcpy(b.data() + 169, account_.data(), 129);
  memcpy(b.data() + 298, cp.cursor.data(), 1025);
  RefreshControl::put(b.data() + 1404, RefreshControl::sum(b.data(), 1404), 4);
  return out.write(b.data(), b.size()) && out.finish();
}
bool ProjectionStore::beginResume(CatalogCheckpoint& cp, CatalogRow& scratch) {
  cp = {};
  const auto flags = RefreshControl::flags();
  if (flags & (RefreshControl::Quarantine | RefreshControl::Active)) {
    LOG_ERR("BSC", "Stage decode bypassed by quarantine");
    return false;
  }
  if (!recover()) return false;
  const auto selected = FilePublish::select(stagePaths(), validStage, this);
  if (selected == PublishedFile::Missing) return begin();
  if (selected == PublishedFile::Unreadable) {
    RefreshControl::quarantine(false);
    LOG_ERR("BSC", "Stage checksum failed; quarantined");
    return false;
  }
  auto file = Storage.open(selected == PublishedFile::Current ? stagePaths().current : stagePaths().backup, O_RDONLY);
  const bool read = file && file.read(checkpointBytes_.data(), checkpointBytes_.size()) == int(checkpointBytes_.size());
  const bool closed = file.close();
  if (!read || !closed) return false;
  const auto* b = checkpointBytes_.data();
  pendingGeneration_ = RefreshControl::get(b + 12, 4);
  pendingCount_ = RefreshControl::get(b + 16, 4);
  cp.rows = pendingCount_;
  cp.page = RefreshControl::get(b + 20, 4);
  cp.lastId = RefreshControl::get(b + 24, 8);
  cp.total = RefreshControl::get(b + 32, 4);
  cp.complete = b[36];
  memcpy(cp.cursor.data(), b + 298, 1025);
  if (index_.ready() && pendingGeneration_ == index_.provenance().generation && cp.complete &&
      cp.rows == index_.count())
    return true;
  const uint32_t prior = index_.ready() ? index_.provenance().generation : 0;
  if (pendingGeneration_ != prior + 1 ||
      !openIndexWriter({pendingGeneration_, CacheEpoch, namespace_, 0}, true, pendingCount_)) {
    RefreshControl::quarantine(false);
    return false;
  }
  file = Storage.open(paths_[5 + (pendingGeneration_ % 2)].data(), O_RDONLY);
  bool exact = false;
  bool ok = file && header(file, namespace_, server_.data(), account_.data(), pendingGeneration_, false, &exact) &&
            file.fileSize() >= HeaderBytes + size_t(cp.rows) * RowBytes;
  for (uint32_t i = 0; ok && i < cp.rows; ++i) ok = rowCodec(file, scratch, false, exact);
  const bool done = file.close();
  if (!ok || !done) {
    index_.cancel();
    RefreshControl::quarantine(false);
    return false;
  }
  catalog_ = Storage.open(paths_[5 + (pendingGeneration_ % 2)].data(), O_WRONLY);
  if (!catalog_ || !catalog_.seekSet(HeaderBytes + size_t(cp.rows) * RowBytes)) {
    cancel();
    return false;
  }
  failed_ = false;
  return true;
}
bool ProjectionStore::append(const CatalogRow& row, const IndexRecord& record) {
  // Codec never changes values while writing. Avoid a second 10 KiB row copy.
  if (!catalog_ || !row.alias[0] || !rowCodec(catalog_, const_cast<CatalogRow&>(row), true) || !index_.append(record)) {
    LOG_ERR("BSC", "Catalog record publication failed");
    failed_ = true;
    return false;
  }
  ++pendingCount_;
  return true;
}
bool ProjectionStore::commit(CatalogTotals totals) {
  if (!catalog_ || failed_) {
    LOG_ERR("BSC", "Incomplete catalog stream cannot commit");
    cancel();
    return false;
  }
  if (totals.known && totals.books != pendingCount_) totals = {};
  const bool encoded = totalsCodec(catalog_, totals, true);
  const bool synced = encoded && catalog_.sync();
  // Inspect the length after flushing: native HAL implementations may use
  // buffered stdio, whose descriptor size can lag writes until sync().
  const bool complete = synced && catalog_.fileSize() >= HeaderBytes + size_t(pendingCount_) * RowBytes + TotalsBytes;
  const bool closed = catalog_.close();
  if (!synced || !complete || !closed) {
    LOG_ERR("BSC", "Catalog stream sync/close failed");
    index_.cancel();
    return false;
  }
  // F13's manifest is the sole commit pointer for BOTH streams. Raw records
  // have reached stable storage first; no second manifest can tear independently.
  const bool committed = index_.commit();
  if (committed) {
    exactStatus_ = true;
    totals_ = totals;
  }
  return committed;
}
void ProjectionStore::cancel() {
  if (catalog_ && !catalog_.close()) LOG_ERR("BSC", "Catalog close failed");
  index_.cancel();
}
bool ProjectionStore::validCatalog() {
  const auto p = index_.provenance();
  auto file = Storage.open(paths_[5 + (p.generation % 2)].data(), O_RDONLY);
  totals_ = {};
  bool hasTotals = false;
  const size_t end = HeaderBytes + size_t(index_.count()) * RowBytes;
  uint8_t magic[4]{};
  const bool modern = file && file.read(magic, 4) == 4 && magic[3] == '5';
  const bool rewound = file && file.seekSet(0);
  const bool valid =
      rewound &&
      header(file, namespace_, server_.data(), account_.data(), p.generation, false, &exactStatus_, &hasTotals) &&
      (modern ? file.fileSize() >= end + TotalsBytes : file.fileSize() == end + (hasTotals ? TotalsBytes : 0)) &&
      (!hasTotals ||
       (file.seekSet(end) && totalsCodec(file, totals_, false) && (!totals_.known || totals_.books == index_.count())));
  const bool closed = file.close();
  if (!valid || !closed) LOG_ERR("BSC", "Catalog stream integrity/scope failed; bytes retained");
  return valid && closed;
}
bool ProjectionStore::read(BookKey key, CatalogRow& row) {
  if (!index_.ready() || key.provenance.owner != namespace_ || key.provenance.accountEpoch != CacheEpoch ||
      key.provenance != index_.provenance() || key.ordinal >= index_.count())
    return false;
  auto file = Storage.open(paths_[5 + (key.provenance.generation % 2)].data(), O_RDONLY);
  bool exactStatus = false;
  const bool valid =
      file &&
      header(file, namespace_, server_.data(), account_.data(), key.provenance.generation, false, &exactStatus) &&
      file.seekSet(HeaderBytes + size_t(key.ordinal) * RowBytes) && rowCodec(file, row, false, exactStatus);
  const bool closed = file.close();
  if (!valid || !closed) LOG_ERR("BSC", "Catalog record read/integrity failed");
  return valid && closed;
}
bool ProjectionStore::findNumericAlias(std::string_view wanted, CatalogRow& row) {
  if (!index_.ready() || wanted.empty() || wanted.size() >= row.alias.size() || wanted.front() == '0') return false;
  for (const char c : wanted)
    if (c < '0' || c > '9') return false;
  const auto generation = index_.provenance().generation;
  auto file = Storage.open(paths_[5 + (generation % 2)].data(), O_RDONLY);
  bool exact = false;
  bool valid = file && header(file, namespace_, server_.data(), account_.data(), generation, false, &exact);
  bool found = false;
  uint32_t low = 0, high = index_.count();
  std::array<char, 64> alias{};
  while (valid && low < high) {
    const auto mid = low + (high - low) / 2;
    const size_t offset = HeaderBytes + size_t(mid) * RowBytes;
    valid = file.seekSet(offset) && file.read(alias.data(), alias.size()) == int(alias.size()) &&
            std::memchr(alias.data(), 0, alias.size());
    if (!valid) break;
    const std::string_view candidate(alias.data());
    const int order = candidate.size() == wanted.size()  ? candidate.compare(wanted)
                      : candidate.size() < wanted.size() ? -1
                                                         : 1;
    if (!order) {
      // Probes are only routing hints. Verify checksum AND alias on the selected
      // full row; corrupt search data can fail closed, never attach another book.
      found = file.seekSet(offset) && rowCodec(file, row, false, exact) && wanted == row.alias.data();
      break;
    }
    if (order < 0)
      low = mid + 1;
    else
      high = mid;
  }
  const bool closed = file.close();
  if (!valid || !found || !closed) LOG_ERR("BSC", "Inventory lookup failed; saved projection retained");
  return valid && found && closed;
}
}  // namespace booksync::storage
