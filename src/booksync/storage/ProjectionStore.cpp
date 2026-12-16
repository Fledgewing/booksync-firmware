// SPDX-License-Identifier: GPL-3.0-or-later
#include "ProjectionStore.h"

#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>
#if defined(ARDUINO) && !defined(SIMULATOR)
#include <Arduino.h>
#include <mbedtls/sha256.h>
#elif defined(__APPLE__)
#include <CommonCrypto/CommonDigest.h>
#else
#include <openssl/evp.h>
#endif

#include "RefreshControl.h"
namespace booksync::storage {
namespace {
// Versioned, little-endian fixed records, with explicit fields and no C++ ABI
// padding. Aliases and transfer hints remain untrusted; never canonical IDs.
constexpr size_t FileBytes = 64 * 2 + 65 + 16 + 513 * 3 + 24 * 2 + 3 + 8;
constexpr size_t RowBytes =
    64 + 96 * 2 + 32 + 96 * 8 + 16 * 8 + FileBytes * 4 + 3 + 64 + 40 * 3 + 513 * 2 + 8 + 1 + 5 + 4;
constexpr size_t HeaderBytes = 288;
constexpr size_t TotalsBytes = 36;
constexpr size_t DeltaTotalsBytes = TotalsBytes + 8;  // Checksummed watermark trailer.
constexpr uint32_t CacheEpoch = 1;                    // Durable cache domain, never a process-local account epoch.
// A record's independently checked sections share one caller-owned read buffer.
// This control state is local; no heap allocation or durable encoding changes.
struct ReadWindow {
  uint8_t* buffer;
  size_t buffered = 0, readAt = 0;
  size_t capacity = 512;
  uint64_t limit = 0;
};
static_assert(sizeof(ReadWindow) <= 4 * sizeof(size_t) + sizeof(uint64_t));
bool finishReadWindow(FsFile& file, size_t buffered, size_t readAt) {
  if (readAt > buffered) {
    LOG_ERR("BSC", "Invalid compact read cursor");
    return false;
  }
  if (readAt == buffered) return true;
  const auto end = file.position();
  const size_t unused = buffered - readAt;
  if (end < unused || !file.seekSet(end - unused)) {
    LOG_ERR("BSC", "Compact read cursor restore failed");
    return false;
  }
  return true;
}
bool readWindowEndsAt(FsFile& file, const ReadWindow* window, uint64_t expected) {
  const auto physical = file.position();
  if (!window) return physical == expected;
  if (window->readAt > window->buffered) {
    LOG_ERR("BSC", "Invalid compact read cursor");
    return false;
  }
  const size_t unused = window->buffered - window->readAt;
  // This read-only handle always seeks before decoding another record. Check
  // its logical extent directly; comparison/writer cursors still retire below.
  return physical >= unused && physical - unused == expected;
}
struct FingerprintHash {
#if defined(ARDUINO) && !defined(SIMULATOR)
  mbedtls_sha256_context state;
  FingerprintHash() { mbedtls_sha256_init(&state); }
  ~FingerprintHash() { mbedtls_sha256_free(&state); }
  bool begin() { return mbedtls_sha256_starts(&state, 0) == 0; }
  bool add(const void* p, size_t n) { return mbedtls_sha256_update(&state, static_cast<const uint8_t*>(p), n) == 0; }
  bool finish(uint8_t* p) { return mbedtls_sha256_finish(&state, p) == 0; }
#elif defined(__APPLE__)
  CC_SHA256_CTX state{};
  bool begin() { return CC_SHA256_Init(&state) == 1; }
  bool add(const void* p, size_t n) { return CC_SHA256_Update(&state, p, static_cast<CC_LONG>(n)) == 1; }
  bool finish(uint8_t* p) { return CC_SHA256_Final(p, &state) == 1; }
#else
  // Native-only opaque OpenSSL ownership is reused per serialized thread;
  // no allocation occurs per book. Embedded contexts use <=256 stack bytes.
  struct Native {
    EVP_MD_CTX* state = EVP_MD_CTX_new();
    ~Native() { EVP_MD_CTX_free(state); }
  };
  static EVP_MD_CTX* native() {
    thread_local Native owner;
    return owner.state;
  }
  bool begin() { return native() && EVP_DigestInit_ex(native(), EVP_sha256(), nullptr) == 1; }
  bool add(const void* p, size_t n) { return native() && EVP_DigestUpdate(native(), p, n) == 1; }
  bool finish(uint8_t* p) {
    unsigned n = 0;
    return native() && EVP_DigestFinal_ex(native(), p, &n) == 1 && n == 32;
  }
#endif
};
static_assert(sizeof(FingerprintHash) <= 256);
#if !defined(ARDUINO) || FREEINK_FB_PSRAM || defined(SIMULATOR)
bool extendMetadataSignature(std::array<uint8_t, 32>& value, const IndexReference& ref) {
  bool known = false;
  for (const auto byte : ref.fingerprints.metadata) known = known || byte;
  if (!known) return false;
  static constexpr char domain[] = "BSGI metadata v1";
  uint8_t alias[8];
  RefreshControl::put(alias, ref.alias, sizeof(alias));
  FingerprintHash digest;
  const bool ok = digest.begin() && digest.add(domain, sizeof(domain) - 1) && digest.add(value.data(), value.size()) &&
                  digest.add(alias, sizeof(alias)) &&
                  digest.add(ref.fingerprints.metadata.data(), ref.fingerprints.metadata.size()) &&
                  digest.finish(value.data());
  if (!ok) LOG_ERR("BSGI", "Metadata signature hashing unavailable");
  return ok;
}
#endif

struct Codec {
  FsFile& file;
  bool writing, compact = false, measure = false, compare = false, ok = true;
  uint32_t hash = 2166136261u;
  size_t count = 0;
  uint8_t* buffer = nullptr;
  size_t buffered = 0, readAt = 0;
  ReadWindow* shared = nullptr;
  FingerprintHash* digest = nullptr;
  void flush() {
    if (ok && buffered) ok = file.write(buffer, buffered) == buffered;
    buffered = 0;
  }
  bool readBytes(void* p, size_t n) {
    if (!buffer) return file.read(p, n) == int(n);
    auto& available = shared ? shared->buffered : buffered;
    auto& cursor = shared ? shared->readAt : readAt;
    size_t at = 0;
    while (ok && at < n) {
      if (cursor == available) {
        size_t wanted = shared ? shared->capacity : 512;
        if (shared && shared->limit) {
          const auto position = file.position();
          if (position >= shared->limit) {
            ok = false;
            break;
          }
          wanted = static_cast<size_t>(std::min<uint64_t>(wanted, shared->limit - position));
        }
        const int got = file.read(buffer, wanted);
        ok = got > 0 && size_t(got) <= wanted;
        available = ok ? size_t(got) : 0;
        cursor = 0;
      }
      const auto size = std::min(n - at, available - cursor);
      if (size) memcpy(static_cast<uint8_t*>(p) + at, buffer + cursor, size);
      cursor += size;
      at += size;
    }
    return ok;
  }
  void bytes(void* p, size_t n) {
    if (!ok) return;
    if (!measure) {
      if (compare) {
        uint8_t chunk[64];
        size_t at = 0;
        while (ok && at < n) {
          const size_t size = std::min(sizeof(chunk), n - at);
          ok = readBytes(chunk, size) && !memcmp(chunk, static_cast<uint8_t*>(p) + at, size);
          at += size;
        }
      } else if (!writing && buffer) {
        ok = readBytes(p, n);
      } else if (writing && buffer) {
        size_t at = 0;
        while (ok && at < n) {
          const auto size = std::min(size_t(512) - buffered, n - at);
          memcpy(buffer + buffered, static_cast<uint8_t*>(p) + at, size);
          buffered += size;
          at += size;
          if (buffered == 512) flush();
        }
      } else
        ok = writing ? file.write(p, n) == n : file.read(p, n) == int(n);
    }
    if (ok) {
      if (digest && !digest->add(p, n)) {
        ok = false;
        return;
      }
      for (size_t i = 0; i < n; ++i) hash = (hash ^ static_cast<uint8_t*>(p)[i]) * 16777619u;
      count += n;
    }
  }
  void number(uint64_t& v, size_t n) {
    uint8_t b[8]{};
    if (writing)
      for (size_t i = 0; i < n; ++i) b[i] = uint8_t(v >> (8 * i));
    bytes(b, n);
    if (!writing) {
      v = 0;
      for (size_t i = 0; i < n; ++i) v |= uint64_t(b[i]) << (8 * i);
    }
  }
  // Share the bounded wire decoder across field capacities, retaining exactly
  // the same lengths, zero fill and checksum inputs without template copies.
  __attribute__((noinline)) void text(char* value, size_t capacity) {
    if (!compact) {
      bytes(value, capacity);
      ok = ok && memchr(value, 0, capacity);
      return;
    }
    uint64_t n = writing ? strnlen(value, capacity) : 0;
    number(n, 2);
    ok = ok && n < capacity;
    if (!ok) return;
    if (!writing) memset(value, 0, capacity);
    bytes(value, size_t(n));
    ok = ok && (writing || !memchr(value, 0, size_t(n)));
  }
  template <size_t N>
  void text(std::array<char, N>& value) {
    text(value.data(), N);
  }
  void skipText(size_t bound) {
    uint64_t n = compact ? 0 : bound;
    if (compact) number(n, 2);
    if (compact && n >= bound) {
      ok = false;
      return;
    }
    bool terminated = false;
    uint8_t chunk[64];
    while (ok && n) {
      const size_t size = std::min<uint64_t>(n, sizeof(chunk));
      bytes(chunk, size);
      if (!ok) return;
      const bool zero = memchr(chunk, 0, size);
      terminated = terminated || zero;
      if (compact && zero) ok = false;
      n -= size;
    }
    ok = ok && (compact || terminated);
  }
  void scopeText(const char* expected) {
    if (writing)
      bytes(const_cast<char*>(expected), 129);
    else {
      char actual[129]{};
      bytes(actual, sizeof(actual));
      ok = ok && !memcmp(actual, expected, sizeof(actual));
    }
  }
  void flag(bool& v) {
    uint64_t b = v;
    number(b, 1);
    ok = ok && b <= 1;
    if (!writing) v = b;
  }
  bool finish(uint32_t* sumOut = nullptr, size_t* bytesOut = nullptr) {
    uint64_t expected = hash, sum = hash;
    number(sum, 4);
    if (sumOut) *sumOut = uint32_t(expected);
    if (bytesOut) *bytesOut = count;
    if (writing && !compare)
      flush();  // Logical offsets are physical before the caller appends a reference.
    else if (buffer && !shared) {
      // Standalone codecs retire their window here. A complete compact record
      // retires its shared window only after both independent checksums pass.
      ok = ok && finishReadWindow(file, buffered, readAt);
    }
    return ok && (writing || sum == expected);
  }
};
bool rowCodecCore(FsFile& file, CatalogMetadata& row, std::array<CatalogFile, 4>* files, uint8_t& fileCount,
                  bool writing, bool exactStatus = true, bool compact = false, bool measure = false,
                  bool compare = false, uint32_t* sumOut = nullptr, size_t* bytesOut = nullptr,
                  uint8_t* buffer = nullptr, ReadWindow* shared = nullptr, bool inventoryOnly = false,
                  bool metadataOnly = false, FingerprintHash* digest = nullptr) {
  if (shared && (measure || (writing && !compare) || !buffer || shared->buffer != buffer)) {
    LOG_ERR("BSC", "Invalid shared compact read window");
    return false;
  }
  Codec c{file, writing, compact, measure, compare};
  c.buffer = buffer;
  c.shared = shared;
  c.digest = digest;
  uint64_t a = row.authorCount, f = row.formatCount, n = metadataOnly ? 0 : fileCount;
  if (compact) {
    c.number(a, 1);
    c.number(f, 1);
    c.number(n, 1);
  }
  c.ok = c.ok && a <= row.authors.size() && f <= row.formats.size() && n <= 4;
  if (!c.ok) return false;
  if (!writing && compact) {
    row.authorCount = a;
    row.formatCount = f;
    fileCount = n;
    for (auto& value : row.authors) value.fill(0);
    for (auto& value : row.formats) value.fill(0);
    static_assert(std::is_trivially_copyable_v<CatalogFile>);
    // Plain byte arrays, flags and integers: clear in place, without a large aggregate temporary.
    if (files) memset(static_cast<void*>(files->data()), 0, sizeof(*files));
  }
  c.text(row.alias);
  c.text(row.title);
  c.text(row.series);
  c.text(row.sequence);
  for (size_t i = 0; i < (compact ? a : row.authors.size()); ++i) c.text(row.authors[i]);
  for (size_t i = 0; i < (compact ? f : row.formats.size()); ++i) c.text(row.formats[i]);
  for (size_t i = 0; i < (compact ? n : 4); ++i) {
    if (files) {
      auto& f = (*files)[i];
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
    } else {
      // Metadata queries still validate every inventory byte and checksum,
      // without retaining four large URL/path records in the C3 heap.
      c.skipText(sizeof(CatalogFile::alias));
      c.skipText(sizeof(CatalogFile::version));
      c.skipText(sizeof(CatalogFile::digest));
      c.skipText(sizeof(CatalogFile::format));
      c.skipText(sizeof(CatalogFile::destination));
      c.skipText(sizeof(CatalogFile::acquisition));
      c.skipText(sizeof(CatalogFile::rendition));
      c.skipText(sizeof(CatalogFile::requestedRendition));
      c.skipText(sizeof(CatalogFile::selection));
      bool flag = false;
      uint64_t bytes = 0;
      c.flag(flag);
      c.flag(flag);
      c.number(bytes, 8);
      c.flag(flag);
    }
  }
  if (inventoryOnly) return c.ok;  // Exact manifest prefix; retained metadata follows it.
  if (!compact) {
    c.number(a, 1);
    c.number(f, 1);
    c.number(n, 1);
  }
  c.ok = c.ok && a <= row.authors.size() && f <= row.formats.size() && n <= 4;
  if (!writing) {
    row.authorCount = a;
    row.formatCount = f;
    fileCount = n;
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
  return c.finish(sumOut, bytesOut);
}
bool rowCodec(FsFile& file, CatalogRow& row, bool writing, bool exactStatus = true, bool compact = false,
              bool measure = false, bool compare = false, uint32_t* sumOut = nullptr, size_t* bytesOut = nullptr,
              uint8_t* buffer = nullptr, ReadWindow* shared = nullptr, bool inventoryOnly = false,
              bool metadataOnly = false, FingerprintHash* digest = nullptr) {
  return rowCodecCore(file, row, &row.files, row.fileCount, writing, exactStatus, compact, measure, compare, sumOut,
                      bytesOut, buffer, shared, inventoryOnly, metadataOnly, digest);
}

bool header(FsFile& file, uint64_t namespaceId, const char* server, const char* account, uint32_t generation,
            bool writing, bool* exactStatus = nullptr, bool* hasTotals = nullptr, int* compactSlot = nullptr,
            bool writeCompact = false, uint8_t slot = 0, bool* hasWatermark = nullptr) {
  Codec c{file, writing};
  uint64_t magic = writeCompact ? 0x37504342 : 0x35504342, scope = namespaceId, g = generation,
           bytes = writeCompact ? slot : RowBytes;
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
  if (hasWatermark) *hasWatermark = magic == 0x37504342;
  if (compactSlot) *compactSlot = (magic == 0x36504342 || magic == 0x37504342) && bytes <= 1 ? int(bytes) : -1;
  if (exactStatus)
    *exactStatus =
        magic == 0x37504342 || magic == 0x36504342 || magic == 0x33504342 || magic == 0x34504342 || magic == 0x35504342;
  if (hasTotals) *hasTotals = magic == 0x37504342 || magic == 0x36504342 || magic == 0x34504342 || magic == 0x35504342;
  return c.ok &&
         (magic == 0x32504342 || magic == 0x33504342 || magic == 0x34504342 || magic == 0x35504342 ||
          magic == 0x36504342 || magic == 0x37504342) &&
         scope == namespaceId && g == generation &&
         ((magic == 0x36504342 || magic == 0x37504342) ? bytes <= 1 : bytes == RowBytes) &&
         serverLength == std::strlen(server) && accountLength == std::strlen(account) && !reserved &&
         (writing || sum == expected);
}
bool totalsCodec(FsFile& file, CatalogTotals& totals, bool writing, bool watermark = false) {
  Codec c{file, writing};
  for (auto* field : {&totals.books, &totals.authors, &totals.series, &totals.collections, &totals.libraries,
                      &totals.lists, &totals.reading}) {
    uint64_t n = *field;
    c.number(n, 4);
    if (!writing) *field = n;
  }
  if (watermark)
    c.number(totals.updatedThrough, 8);
  else if (!writing)
    totals.updatedThrough = 0;
  uint64_t flags = totals.known;
  c.number(flags, 4);
  c.ok = c.ok && flags <= 1;
  if (!writing) totals.known = flags;
  uint64_t sum = c.hash, expected = sum;
  c.number(sum, 4);
  return c.ok && (writing || sum == expected);
}
bool compactIndexCodec(FsFile& file, IndexRecord* record, bool writing, bool measure = false, bool compare = false,
                       uint32_t* sumOut = nullptr, size_t* bytesOut = nullptr, uint8_t* buffer = nullptr,
                       ReadWindow* shared = nullptr) {
  if (shared && (measure || (writing && !compare) || !buffer || shared->buffer != buffer)) {
    LOG_ERR("BSC", "Invalid shared compact read window");
    return false;
  }
  Codec c{file, writing, true, measure, compare};
  c.buffer = buffer;
  c.shared = shared;
  if (record) {
    c.bytes(record->source.book.bytes.data(), 16);
    c.bytes(record->source.edition.bytes.data(), 16);
    c.bytes(record->source.revision.bytes.data(), 32);
    c.text(record->path);
    c.text(record->title);
    for (auto* field : {&record->page, &record->pages, &record->seconds}) {
      uint64_t v = *field;
      c.number(v, 4);
      if (!writing) *field = uint32_t(v);
    }
    c.flag(record->readingKnown);
    c.flag(record->statsKnown);
    c.flag(record->titleTruncated);
  } else {
    uint8_t bytes[64];
    c.bytes(bytes, sizeof(bytes));
    c.skipText(1025);
    c.skipText(96);
    uint64_t value = 0;
    for (unsigned i = 0; i < 3; ++i) c.number(value, 4);
    for (unsigned i = 0; i < 3; ++i) {
      c.number(value, 1);
      c.ok = c.ok && value <= 1;
    }
  }
  if (record) c.ok = c.ok && record->title[0] && (!record->path[0] || record->path[0] == '/');
  return c.finish(sumOut, bytesOut);
}
uint64_t numericAlias(std::string_view value) {
  if (value.empty() || value.front() == '0') return 0;
  uint64_t n = 0;
  for (char ch : value) {
    if (ch < '0' || ch > '9' || n > (UINT64_MAX - uint64_t(ch - '0')) / 10) return 0;
    n = n * 10 + uint64_t(ch - '0');
  }
  return n;
}
bool token(std::string_view value) { return !value.empty() && value.size() <= 128 && value.find('\0') == value.npos; }
}  // namespace
ProjectionStore::ProjectionStore(uint32_t owner, uint64_t epoch, ScopeView scope)
    : ProjectionStore(owner, epoch, scope, {}) {}
ProjectionStore::ProjectionStore(uint32_t owner, uint64_t epoch, ScopeView scope, std::string_view domain,
                                 ProjectionCheckpointScratch* checkpointScratch)
    : owner_(owner),
      epoch_(epoch),
      index_({paths_[0].data(), paths_[1].data(), paths_[2].data()}, paths_[3].data(), paths_[4].data(), true),
      checkpointScratch_(checkpointScratch) {
  index_.compactReader(readCompactIndex, this);
  inventoryOnly_ = domain == "inventory-v1";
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
  static constexpr const char* suffix[] = {"index",  "index.tmp", "index.bak", "a",         "b",      "rows-a",
                                           "rows-b", "stage",     "stage.tmp", "stage.bak", "pack-a", "pack-b"};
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
bool ProjectionStore::closeReads() {
  readingSlot_ = 2;
  return !reading_ || reading_.close();
}
bool ProjectionStore::retainReads(bool enabled) {
  const bool closed = enabled || closeReads();
  if (!closed) LOG_ERR("BSC", "Catalog reader retirement failed");
  retainReads_ = enabled;
  const bool indexClosed = index_.retainReads(enabled);
  return closed && indexClosed;
}
FsFile& ProjectionStore::packFile(uint8_t slot, FsFile& local) {
  // A writer owns its payload path exclusively. Leases are only for immutable,
  // committed packs; generation transitions retire them before any mutation.
  const bool retained = retainReads_ && !payload_ && !catalog_;
  if (retained && reading_ && readingSlot_ != slot && !closeReads()) return local;
  auto& file = retained ? reading_ : local;
  if (!file) {
    file = Storage.open(paths_[10 + slot].data(), O_RDONLY);
    int selected = -1;
    const bool valid =
        file && header(file, namespace_, server_.data(), account_.data(), 0, false, nullptr, nullptr, &selected) &&
        selected == slot;
    if (!valid) {
      if (!file.close()) LOG_ERR("BSC", "Invalid pack reader close failed");
    } else if (retained) {
      readingSlot_ = slot;
    }
  }
  return file;
}
bool ProjectionStore::finishRead(FsFile& file, bool valid) {
  const bool closed = (&file == &reading_ && valid) || file.close();
  if (&file == &reading_ && !valid) readingSlot_ = 2;
  return valid && closed;
}
bool ProjectionStore::recover() {
  if (!closeReads()) {
    LOG_ERR("BSC", "Reader close before recovery failed");
    return false;
  }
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
#if !defined(ARDUINO) || FREEINK_FB_PSRAM || defined(SIMULATOR)
  metadataSignatureKnown_ = recovered && index_.ready() && loadMetadataSignature();
#endif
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
bool ProjectionStore::begin(bool preservePayload) {
  if ((RefreshControl::flags() & RefreshControl::Active) || !recover()) return false;
  const auto generation = index_.ready() ? index_.provenance().generation : 0;
  if (generation == std::numeric_limits<uint32_t>::max()) {
    LOG_ERR("BSC", "Catalog generation exhausted");
    return false;
  }
  pendingGeneration_ = generation + 1;
  pendingCount_ = 0;
#if !defined(ARDUINO) || FREEINK_FB_PSRAM || defined(SIMULATOR)
  pendingMetadataSignature_.fill(0);
  pendingMetadataSignatureKnown_ = true;
#endif
  failed_ = false;
  writingCompact_ = true;
  writingWatermark_ = true;
  compacting_ = !index_.ready() || !compact_;
  if (compact_) {
    auto pack = Storage.open(paths_[10 + packSlot_].data(), O_RDONLY);
    const bool large = pack && pack.fileSize() > 32u * 1024 * 1024;
    const bool closed = pack.close();
    if (!closed) return false;
    if (large && !preservePayload) {
      packSlot_ = 1 - packSlot_;
      compacting_ = true;
    }
  }
  if (!openPack(compacting_)) return false;
  if (!openIndexWriter({pendingGeneration_, CacheEpoch, namespace_, 0}, false)) return false;
  catalog_ = Storage.open(paths_[5 + (pendingGeneration_ % 2)].data(), O_WRONLY | O_CREAT | O_TRUNC);
  if (!catalog_ || !header(catalog_, namespace_, server_.data(), account_.data(), pendingGeneration_, true, nullptr,
                           nullptr, nullptr, true, packSlot_)) {
    LOG_ERR("BSC", "Catalog record stream open/header failed");
    cancel();
    return false;
  }
  return true;
}
bool ProjectionStore::prepareCheckpoint() {
  if (checkpointScratch_) return true;
  // Standalone stores own 1408 bytes only when staging; paired catalog feeds
  // borrow one worker-owned buffer because their checkpoints are serialized.
  if (!ownedCheckpoint_) ownedCheckpoint_ = makeUniqueNoThrow<ProjectionCheckpointScratch>();
  if (!ownedCheckpoint_) {
    LOG_ERR("BSC", "1408-byte checkpoint workspace allocation failed");
    return false;
  }
  checkpointScratch_ = ownedCheckpoint_.get();
  return true;
}
bool ProjectionStore::validStage(FsFile& file, void* raw) {
  auto& self = *static_cast<ProjectionStore*>(raw);
  if (!self.prepareCheckpoint()) return false;
  auto& b = self.checkpointScratch_->bytes;
  return file.fileSize() == b.size() && file.read(b.data(), b.size()) == int(b.size()) &&
         (!memcmp(b.data(), "BCS1", 4) || !memcmp(b.data(), "BCS2", 4)) &&
         RefreshControl::get(b.data() + 4, 8) == self.namespace_ && RefreshControl::get(b.data() + 12, 4) > 0 &&
         RefreshControl::get(b.data() + 16, 4) <= Index::MaxBooks && RefreshControl::get(b.data() + 20, 4) > 0 &&
         RefreshControl::get(b.data() + 32, 4) <= Index::MaxBooks && b[36] <= 1 &&
         !memcmp(b.data() + 40, self.server_.data(), 129) && !memcmp(b.data() + 169, self.account_.data(), 129) &&
         memchr(b.data() + 298, 0, 1025) &&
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
  if (!catalog_ || failed_ || !flushPayload() || cp.rows != pendingCount_ ||
      !memchr(cp.cursor.data(), 0, cp.cursor.size()) || !catalog_.sync() || !index_.flush()) {
    LOG_ERR("BSC", "Checkpoint data flush failed");
    return false;
  }
  if (!prepareCheckpoint()) return false;
  auto& b = checkpointScratch_->bytes;
  FilePublish out(stagePaths(), validStage, this);
  if (!out.begin(b.size())) return false;
  b.fill(0);
  memcpy(b.data(), writingCompact_ ? "BCS2" : "BCS1", 4);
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
  if (writingCompact_) {
    RefreshControl::put(b.data() + 1328, payload_.position(), 8);
    b[1336] = packSlot_;
    b[1337] = compacting_;
  }
  RefreshControl::put(b.data() + 1344, cp.updatedThrough, 8);
  RefreshControl::put(b.data() + 1404, RefreshControl::sum(b.data(), 1404), 4);
  return out.write(b.data(), b.size()) && out.finish();
}
bool ProjectionStore::beginResume(CatalogCheckpoint& cp, CatalogRow& scratch, ResumeObserver observer) {
  if (!observer.sample(0, 0)) return false;
  cp.cursor.fill(0);
  cp.rows = 0;
  cp.page = 1;
  cp.total = 0;
  cp.lastId = 0;
  cp.complete = false;
  cp.updatedThrough = 0;
  const auto flags = RefreshControl::flags();
  if (flags & (RefreshControl::Quarantine | RefreshControl::Active)) {
    LOG_ERR("BSC", "Stage decode bypassed by quarantine");
    return false;
  }
#if !defined(ARDUINO) || FREEINK_FB_PSRAM || defined(SIMULATOR)
  pendingMetadataSignatureKnown_ = false;  // Prefix may predate fingerprints; recover a checked sidecar later.
#endif
  if (!recover()) return false;
  const auto selected = FilePublish::select(stagePaths(), validStage, this);
  if (selected == PublishedFile::Missing) return begin();
  if (selected == PublishedFile::Unreadable) {
    RefreshControl::quarantine(false);
    LOG_ERR("BSC", "Stage checksum failed; quarantined");
    return false;
  }
  if (!prepareCheckpoint()) return false;
  auto& checkpointBytes = checkpointScratch_->bytes;
  auto file = Storage.open(selected == PublishedFile::Current ? stagePaths().current : stagePaths().backup, O_RDONLY);
  const bool read = file && file.read(checkpointBytes.data(), checkpointBytes.size()) == int(checkpointBytes.size());
  const bool closed = file.close();
  if (!read || !closed) return false;
  const auto* b = checkpointBytes.data();
  writingCompact_ = b[3] == '2';
  writingWatermark_ = false;
  if (writingCompact_) {
    packEnd_ = RefreshControl::get(b + 1328, 8);
    packSlot_ = b[1336];
    compacting_ = b[1337];
    if (packSlot_ > 1 || b[1337] > 1 || packEnd_ < HeaderBytes) {
      RefreshControl::quarantine(false);
      return false;
    }
  }
  pendingGeneration_ = RefreshControl::get(b + 12, 4);
  {
    auto probe = Storage.open(paths_[5 + (pendingGeneration_ % 2)].data(), O_RDONLY);
    uint8_t magic[4]{};
    const bool read = probe && probe.read(magic, 4) == 4;
    const bool closed = probe.close();
    if (!read || !closed) return false;
    writingWatermark_ = magic[3] == '7';
  }
  pendingCount_ = RefreshControl::get(b + 16, 4);
  cp.rows = pendingCount_;
  cp.page = RefreshControl::get(b + 20, 4);
  cp.lastId = RefreshControl::get(b + 24, 8);
  cp.total = RefreshControl::get(b + 32, 4);
  cp.complete = b[36];
  cp.updatedThrough = RefreshControl::get(b + 1344, 8);
  memcpy(cp.cursor.data(), b + 298, 1025);
  if (index_.ready() && pendingGeneration_ == index_.provenance().generation && cp.complete &&
      cp.rows == index_.count())
    return true;
  const uint32_t prior = index_.ready() ? index_.provenance().generation : 0;
  if (!observer.sample(0, cp.rows)) return false;
  if (pendingGeneration_ != prior + 1 ||
      !openIndexWriter({pendingGeneration_, CacheEpoch, namespace_, 0}, true, pendingCount_)) {
    RefreshControl::quarantine(false);
    return false;
  }
  if (writingCompact_) {
    file = Storage.open(paths_[5 + (pendingGeneration_ % 2)].data(), O_RDONLY);
    int slot = -1;
    bool ok =
        file &&
        header(file, namespace_, server_.data(), account_.data(), pendingGeneration_, false, nullptr, nullptr, &slot) &&
        slot == packSlot_;
    const bool closed = file.close();
    if (!ok || !closed || !openPack(false, packEnd_)) {
      index_.cancel();
      RefreshControl::quarantine(false);
      return false;
    }
    struct Prefix {
      ProjectionStore* store;
      CatalogRow* row;
      ResumeObserver observer;
      uint32_t done, total;
      bool canceled = false;
    };
    Prefix prefix{this, &scratch, observer, 0, cp.rows};
    const bool checked = index_.validatePending(
        [](void* raw, const IndexReference& ref) {
          auto& ctx = *static_cast<Prefix*>(raw);
          auto& self = *ctx.store;
          if (!ctx.observer.sample(ctx.done, ctx.total)) {
            ctx.canceled = true;
            return false;
          }
          const auto at = ref.offset & ~PackBit;
          if (uint8_t(ref.offset >> 63) != self.packSlot_ || at < HeaderBytes || at > self.packEnd_ ||
              ref.bytes > self.packEnd_ - at)
            return false;
          uint32_t indexHash = 0, rowHash = 0;
          // Checkpoint fields have been adopted already. Reuse their bounded
          // owner for both decoders instead of one SD read per encoded field.
          auto* bytes = self.checkpointScratch_->bytes.data();
          ReadWindow window{bytes};
          window.capacity = self.checkpointScratch_->bytes.size();
          window.limit = at + ref.bytes;
          ++ctx.done;
          return self.payload_.seekSet(size_t(at)) &&
                 compactIndexCodec(self.payload_, nullptr, false, false, false, &indexHash, nullptr, bytes, &window) &&
                 indexHash == ref.indexHash &&
                 rowCodec(self.payload_, *ctx.row, false, true, true, false, false, &rowHash, nullptr, bytes,
                          &window) &&
                 rowHash == ref.rowHash && readWindowEndsAt(self.payload_, &window, at + ref.bytes);
        },
        &prefix);
    if (!checked || !payload_.seekSet(size_t(packEnd_))) {
      cancel();
      if (prefix.canceled) return false;
      RefreshControl::quarantine(false);
      return false;
    }
    catalog_ = Storage.open(paths_[5 + (pendingGeneration_ % 2)].data(), O_WRONLY);
    if (!catalog_ || !catalog_.seekSet(HeaderBytes)) {
      cancel();
      return false;
    }
  } else {
    file = Storage.open(paths_[5 + (pendingGeneration_ % 2)].data(), O_RDONLY);
    bool exact = false;
    bool ok = file && header(file, namespace_, server_.data(), account_.data(), pendingGeneration_, false, &exact) &&
              file.fileSize() >= HeaderBytes + size_t(cp.rows) * RowBytes;
    bool canceled = false;
    for (uint32_t i = 0; ok && i < cp.rows; ++i) {
      if (!observer.sample(i, cp.rows)) {
        canceled = true;
        ok = false;
        break;
      }
      ok = rowCodec(file, scratch, false, exact, false, false, false, nullptr, nullptr,
                    checkpointScratch_->bytes.data());
    }
    const bool done = file.close();
    if (!ok || !done) {
      index_.cancel();
      if (canceled) return false;
      RefreshControl::quarantine(false);
      return false;
    }
    catalog_ = Storage.open(paths_[5 + (pendingGeneration_ % 2)].data(), O_WRONLY);
    if (!catalog_ || !catalog_.seekSet(HeaderBytes + size_t(cp.rows) * RowBytes)) {
      cancel();
      return false;
    }
  }
  if (!observer.sample(cp.rows, cp.rows)) {
    cancel();
    return false;
  }
  failed_ = false;
  return true;
}
bool ProjectionStore::openPack(bool truncate, uint64_t at) {
  if (!closeReads()) {
    LOG_ERR("BSC", "Reader close before payload writer failed");
    return false;
  }
  if (packSlot_ > 1) return false;
  payload_ = Storage.open(paths_[10 + packSlot_].data(), O_RDWR | O_CREAT | (truncate ? O_TRUNC : 0));
  if (!payload_) return false;
  if (truncate || payload_.fileSize() == 0) {
    if (!header(payload_, namespace_, server_.data(), account_.data(), 0, true, nullptr, nullptr, nullptr, true,
                packSlot_) ||
        !payload_.sync())
      return false;
  }
  const uint64_t end = at ? at : payload_.fileSize();
  return end >= HeaderBytes && end <= payload_.fileSize() && payload_.seekSet(size_t(end));
}
bool ProjectionStore::flushPayload() {
  if (!writingCompact_) return true;
  // Seal a durable boundary on a new SD sector. Later appends never rewrite
  // a sector containing a published payload (or a saved page prefix).
  static constexpr uint8_t zeros[64]{};
  size_t padding = (512 - payload_.position() % 512) % 512;
  while (padding) {
    const auto n = std::min(padding, sizeof(zeros));
    if (payload_.write(zeros, n) != n) return false;
    padding -= n;
  }
  return payload_.sync();
}
bool ProjectionStore::samePayload(const IndexReference& ref, const CatalogRow& row, const IndexRecord& record) {
  if (uint8_t(ref.offset >> 63) != packSlot_) return false;
  auto& file = payload_;
  auto* scratch = retainReads_ && checkpointScratch_ ? checkpointScratch_->bytes.data() : nullptr;
  ReadWindow window{scratch};
  auto* shared = scratch ? &window : nullptr;
  const auto end = file.position();
  const uint64_t at = ref.offset & ~PackBit;
  if (scratch) window.capacity = std::min<size_t>(1024, checkpointScratch_->bytes.size());
  window.limit = at + ref.bytes;
  const bool same =
      file && at >= HeaderBytes && at <= file.fileSize() && ref.bytes <= file.fileSize() - at &&
      file.seekSet(size_t(at)) &&
      compactIndexCodec(file, const_cast<IndexRecord*>(&record), true, false, true, nullptr, nullptr, scratch,
                        shared) &&
      rowCodec(file, const_cast<CatalogRow&>(row), true, true, true, false, true, nullptr, nullptr, scratch, shared) &&
      (!shared || finishReadWindow(file, window.buffered, window.readAt)) && file.position() == at + ref.bytes;
  const bool restored = file.seekSet(end);
  if (!restored) failed_ = true;
  return same && restored;
}
bool ProjectionStore::fingerprints(const CatalogRow& row, CatalogFingerprints& out) {
  FingerprintHash hash;
  return hash.begin() && hash.add("catalog-inventory-v1", 20) &&
         rowCodec(catalog_, const_cast<CatalogRow&>(row), true, true, true, true, false, nullptr, nullptr, nullptr,
                  nullptr, true, false, &hash) &&
         hash.finish(out.inventory.data()) && hash.begin() && hash.add("catalog-metadata-v1", 19) &&
         rowCodec(catalog_, const_cast<CatalogRow&>(row), true, true, true, true, false, nullptr, nullptr, nullptr,
                  nullptr, false, true, &hash) &&
         hash.finish(out.metadata.data());
}
bool ProjectionStore::sameIndexPayload(const IndexReference& ref, const IndexRecord& record, size_t indexBytes) {
  auto& file = payload_;
  const auto end = file.position();
  const auto at = ref.offset & ~PackBit;
  auto* buffer = checkpointScratch_ ? checkpointScratch_->bytes.data() : nullptr;
  // The fingerprint path compares only the measured native index section.
  // Bound its buffer too: a standalone codec otherwise prefetches 512 bytes
  // through row payloads and even adjacent records before restoring the cursor.
  ReadWindow window{buffer};
  if (buffer) window.capacity = std::min<size_t>(1024, checkpointScratch_->bytes.size());
  window.limit = at + indexBytes;
  auto* shared = buffer ? &window : nullptr;
  const bool same =
      file && uint8_t(ref.offset >> 63) == packSlot_ && at >= HeaderBytes && at <= file.fileSize() &&
      indexBytes <= ref.bytes && ref.bytes <= file.fileSize() - at && file.seekSet(size_t(at)) &&
      compactIndexCodec(file, const_cast<IndexRecord*>(&record), true, false, true, nullptr, nullptr, buffer, shared) &&
      (!shared || finishReadWindow(file, window.buffered, window.readAt)) && file.position() == at + indexBytes;
  const bool restored = file.seekSet(end);
  if (!restored) failed_ = true;
  return same && restored;
}
bool ProjectionStore::stageRow(const CatalogRow& row, const IndexRecord& record, IndexReference& ref) {
  if (!catalog_ || !row.alias[0] || !record.title[0] || (record.path[0] && record.path[0] != '/')) {
    failed_ = true;
    return false;
  }
  if (inventoryOnly_ && (record.source != SourceIdentity{} || record.path[0] || record.title != row.title ||
                         record.titleTruncated != row.titleTruncated || record.page || record.pages || record.seconds ||
                         record.readingKnown || record.statsKnown)) {
    LOG_ERR("BSC", "Private inventory cannot contain native binding data");
    failed_ = true;
    return false;
  }
  if (!prepareCheckpoint()) {
    failed_ = true;
    return false;
  }
  // A row finishes before any checkpoint uses this same owned storage.
  auto* buffer = checkpointScratch_->bytes.data();
  bool ok = false;
  if (writingCompact_) {
    if (!fingerprints(row, ref.fingerprints)) {
      failed_ = true;
      return false;
    }
    size_t indexBytes = 0, rowBytes = 0;
    ok = compactIndexCodec(catalog_, const_cast<IndexRecord*>(&record), true, true, false, &ref.indexHash,
                           &indexBytes) &&
         rowCodec(catalog_, const_cast<CatalogRow&>(row), true, true, true, true, false, &ref.rowHash, &rowBytes);
    ref.alias = numericAlias({row.alias.data(), strnlen(row.alias.data(), row.alias.size())});
    ref.bytes = uint32_t(indexBytes + rowBytes);
    IndexReference prior;
    // Restore already found this row in the immutable generation. Let the
    // checked lookup reuse it instead of seeking to an unrelated output ordinal.
    const bool located = ok && !compacting_ && index_.findReference(ref.alias, prior);
    const bool reused =
        located && prior.rowHash == ref.rowHash && prior.indexHash == ref.indexHash && prior.bytes == ref.bytes &&
        (index_.hasFingerprints()
             ? prior.fingerprints == ref.fingerprints && (inventoryOnly_ || sameIndexPayload(prior, record, indexBytes))
             : samePayload(prior, row, record));
    if (reused)
      ref.offset = prior.offset;
    else if (ok && !failed_) {
      ref.offset = payload_.position() | (packSlot_ ? PackBit : 0);
      ok = compactIndexCodec(payload_, const_cast<IndexRecord*>(&record), true, false, false, nullptr, nullptr,
                             buffer) &&
           rowCodec(payload_, const_cast<CatalogRow&>(row), true, true, true, false, false, nullptr, nullptr, buffer);
    }
    ok = ok && !failed_;
  } else
    ok = rowCodec(catalog_, const_cast<CatalogRow&>(row), true, true, false, false, false, nullptr, nullptr, buffer) &&
         index_.append(record);
  if (!ok) {
    LOG_ERR("BSC", "Catalog record publication failed");
    failed_ = true;
    return false;
  }
  return true;
}
bool ProjectionStore::append(const CatalogRow& row, const IndexRecord& record) {
  IndexReference ref;
  if (!stageRow(row, record, ref)) return false;
  if (writingCompact_) return appendReference(ref);
  ++pendingCount_;
  return true;
}
bool ProjectionStore::appendReference(const IndexReference& ref) {
  if (!catalog_ || failed_ || !writingCompact_ || uint8_t(ref.offset >> 63) != packSlot_ ||
      !index_.appendReference(ref)) {
    failed_ = true;
    LOG_ERR("BSC", "Delta reference publication failed");
    return false;
  }
#if !defined(ARDUINO) || FREEINK_FB_PSRAM || defined(SIMULATOR)
  if (pendingMetadataSignatureKnown_)
    pendingMetadataSignatureKnown_ = extendMetadataSignature(pendingMetadataSignature_, ref);
#endif
  ++pendingCount_;
  return true;
}
bool ProjectionStore::inventoryMatches(const IndexReference& ref, const CatalogRow& row) {
  if (!compact_) return false;
  if (index_.hasFingerprints()) {
    CatalogFingerprints incoming;
    return fingerprints(row, incoming) && incoming.inventory == ref.fingerprints.inventory;
  }
  FsFile local;
  auto& file = packFile(uint8_t(ref.offset >> 63), local);
  const uint64_t at = ref.offset & ~PackBit;
  auto* scratch = retainReads_ && checkpointScratch_ ? checkpointScratch_->bytes.data() : nullptr;
  uint32_t hash = 0;
  const bool same =
      file && at >= HeaderBytes && at <= file.fileSize() && ref.bytes <= file.fileSize() - at && file.seekSet(at) &&
      compactIndexCodec(file, nullptr, false, false, false, &hash, nullptr, scratch) && hash == ref.indexHash &&
      rowCodec(file, const_cast<CatalogRow&>(row), true, true, true, false, true, nullptr, nullptr, scratch, nullptr,
               true);
  return finishRead(file, same);
}
bool ProjectionStore::metadataMatches(const IndexReference& ref, const CatalogRow& row, bool& known) {
  CatalogFingerprints incoming;
  known = index_.hasFingerprints() && fingerprints(row, incoming);
  return known && incoming.metadata == ref.fingerprints.metadata;
}
bool ProjectionStore::commit(CatalogTotals totals) {
  if (!catalog_ || failed_) {
    LOG_ERR("BSC", "Incomplete catalog stream cannot commit");
    cancel();
    return false;
  }
  if (totals.known && totals.books != pendingCount_) totals = {};
  const bool packSynced = flushPayload();
  const bool packClosed = payload_.close();
  if (!packSynced || !packClosed) {
    cancel();
    return false;
  }
  const bool encoded = totalsCodec(catalog_, totals, true, writingWatermark_);
  const bool synced = encoded && catalog_.sync();
  // Inspect the length after flushing: native HAL implementations may use
  // buffered stdio, whose descriptor size can lag writes until sync().
  const bool complete = synced && catalog_.fileSize() >= HeaderBytes +
                                                             (writingCompact_ ? 0 : size_t(pendingCount_) * RowBytes) +
                                                             (writingWatermark_ ? DeltaTotalsBytes : TotalsBytes);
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
    compact_ = writingCompact_;
    totals_ = totals;
#if !defined(ARDUINO) || FREEINK_FB_PSRAM || defined(SIMULATOR)
    metadataSignature_ = pendingMetadataSignature_;
    metadataSignatureKnown_ = pendingMetadataSignatureKnown_;
    if (metadataSignatureKnown_ && !saveMetadataSignature()) {
      metadataSignatureKnown_ = false;
      LOG_ERR("BSGI", "Metadata signature publication failed; source catalog retained");
    }
#endif
  }
  return committed;
}
void ProjectionStore::cancel() {
  if (!closeReads()) LOG_ERR("BSC", "Catalog reader close failed");
  if (payload_ && !payload_.close()) LOG_ERR("BSC", "Payload close failed");
  if (catalog_ && !catalog_.close()) LOG_ERR("BSC", "Catalog close failed");
  index_.cancel();
}
bool ProjectionStore::validCatalog() {
  const auto p = index_.provenance();
  auto file = Storage.open(paths_[5 + (p.generation % 2)].data(), O_RDONLY);
  totals_ = {};
  bool hasTotals = false, hasWatermark = false;
  const size_t end = HeaderBytes + size_t(index_.count()) * RowBytes;
  uint8_t magic[4]{};
  const bool modern = file && file.read(magic, 4) == 4 && magic[3] == '5';
  const bool rewound = file && file.seekSet(0);
  int slot = -1;
  const bool valid =
      rewound &&
      header(file, namespace_, server_.data(), account_.data(), p.generation, false, &exactStatus_, &hasTotals, &slot,
             false, 0, &hasWatermark) &&
      (slot >= 0 ? file.fileSize() == HeaderBytes + (hasWatermark ? DeltaTotalsBytes : TotalsBytes)
                 : (modern ? file.fileSize() >= end + TotalsBytes
                           : file.fileSize() == end + (hasTotals ? TotalsBytes : 0))) &&
      (!hasTotals || (file.seekSet(slot >= 0 ? HeaderBytes : end) && totalsCodec(file, totals_, false, hasWatermark) &&
                      (!totals_.known || totals_.books == index_.count())));
  const bool closed = file.close();
  compact_ = slot >= 0;
  packSlot_ = compact_ ? uint8_t(slot) : 0;
  bool packValid = true;
  if (valid && closed && compact_) {
    auto pack = Storage.open(paths_[10 + packSlot_].data(), O_RDONLY);
    int selected = -1;
    packValid = pack &&
                header(pack, namespace_, server_.data(), account_.data(), 0, false, nullptr, nullptr, &selected) &&
                selected == packSlot_;
    const bool done = pack.close();
    packValid = packValid && done;
  }
  if (!valid || !closed || !packValid) LOG_ERR("BSC", "Catalog stream integrity/scope failed; bytes retained");
  return valid && closed && packValid;
}
bool ProjectionStore::read(BookKey key, CatalogRow& row) { return read(key, row, nullptr, 0); }
bool ProjectionStore::read(BookKey key, CatalogRow& row, void* scratch, size_t capacity) {
  const auto a = reinterpret_cast<uintptr_t>(scratch), b = reinterpret_cast<uintptr_t>(&row);
  const bool overlaps = a <= b ? b - a < capacity : a - b < sizeof(row);
  if (scratch && (capacity < 512 || overlaps)) {
    LOG_ERR("BSC", "Catalog read window unavailable");
    return false;
  }
  if (!index_.ready() || key.provenance.owner != namespace_ || key.provenance.accountEpoch != CacheEpoch ||
      key.provenance != index_.provenance() || key.ordinal >= index_.count())
    return false;
  if (compact_) {
    IndexReference ref;
    return index_.reference(key, ref) && readCompactRow(ref, row, static_cast<uint8_t*>(scratch), capacity);
  }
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
bool ProjectionStore::readCompactIndex(void* raw, const IndexReference& ref, IndexRecord& record) {
  auto& self = *static_cast<ProjectionStore*>(raw);
  const uint8_t slot = ref.offset >> 63;
  const uint64_t at = ref.offset & ~PackBit;
  FsFile local;
  auto& file = self.packFile(slot, local);
  auto* scratch = self.retainReads_ && self.checkpointScratch_ ? self.checkpointScratch_->bytes.data() : nullptr;
  uint32_t hash = 0;
  const bool ok = file && at >= HeaderBytes && at <= file.fileSize() && ref.bytes <= file.fileSize() - at &&
                  file.seekSet(size_t(at)) &&
                  compactIndexCodec(file, &record, false, false, false, &hash, nullptr, scratch) &&
                  hash == ref.indexHash;
  return self.finishRead(file, ok);
}
bool ProjectionStore::metadataSignature(std::array<uint8_t, 32>& out) const {
#if !defined(ARDUINO) || FREEINK_FB_PSRAM || defined(SIMULATOR)
  out = metadataSignature_;
  return metadataSignatureKnown_ && index_.ready();
#else
  out.fill(0);
  return false;
#endif
}
#if !defined(ARDUINO) || FREEINK_FB_PSRAM || defined(SIMULATOR)
bool ProjectionStore::loadMetadataSignature() {
  char name[64];
  std::snprintf(name, sizeof(name), "/.booksync/browse-%016llx.signature", static_cast<unsigned long long>(namespace_));
  if (!Storage.exists(name)) return false;
  auto file = Storage.open(name, O_RDONLY);
  uint8_t bytes[68]{};
  const auto p = index_.provenance();
  const bool read = file && file.fileSize() == sizeof(bytes) && file.read(bytes, sizeof(bytes)) == sizeof(bytes);
  const bool closed = file.close();
  const bool valid =
      read && closed && !std::memcmp(bytes, "BSM1", 4) && RefreshControl::get(bytes + 4, 4) == p.generation &&
      RefreshControl::get(bytes + 8, 4) == p.accountEpoch && RefreshControl::get(bytes + 12, 8) == p.owner &&
      RefreshControl::get(bytes + 20, 8) == p.capture && RefreshControl::get(bytes + 28, 4) == index_.count() &&
      RefreshControl::get(bytes + 64, 4) == RefreshControl::sum(bytes, 64);
  if (valid) std::memcpy(metadataSignature_.data(), bytes + 32, metadataSignature_.size());
  return valid;
}
bool ProjectionStore::saveMetadataSignature() {
  // Small checked sidecar and two FAT names; no catalog-sized commit scratch.
  char name[64], temporary[68];
  std::snprintf(name, sizeof(name), "/.booksync/browse-%016llx.signature", static_cast<unsigned long long>(namespace_));
  std::snprintf(temporary, sizeof(temporary), "%s.tmp", name);
  uint8_t bytes[68]{};
  std::memcpy(bytes, "BSM1", 4);
  const auto p = index_.provenance();
  RefreshControl::put(bytes + 4, p.generation, 4);
  RefreshControl::put(bytes + 8, p.accountEpoch, 4);
  RefreshControl::put(bytes + 12, p.owner, 8);
  RefreshControl::put(bytes + 20, p.capture, 8);
  RefreshControl::put(bytes + 28, index_.count(), 4);
  std::memcpy(bytes + 32, metadataSignature_.data(), metadataSignature_.size());
  RefreshControl::put(bytes + 64, RefreshControl::sum(bytes, 64), 4);
  auto file = Storage.open(temporary, O_WRONLY | O_CREAT | O_TRUNC);
  const bool saved = file && file.write(bytes, sizeof(bytes)) == sizeof(bytes) && file.sync();
  const bool closed = file.close();
  return saved && closed && (!Storage.exists(name) || Storage.remove(name)) && Storage.rename(temporary, name);
}
#endif
bool ProjectionStore::prepareMetadataSignature() {
#if !defined(ARDUINO) || FREEINK_FB_PSRAM || defined(SIMULATOR)
  if (metadataSignatureKnown_ || !index_.ready() || !index_.hasFingerprints()) return true;
  metadataSignature_.fill(0);
#if defined(ARDUINO_ARCH_ESP32) && FREEINK_FB_PSRAM && !defined(SIMULATOR)
  constexpr auto pool = MemoryPool::Psram;
#else
  constexpr auto pool = MemoryPool::Internal;
#endif
  // One cold contiguous transfer avoids evicting the SD cache per reference.
  const auto bytes = size_t(index_.count()) * Index::ReferenceBytes;
  auto references = makeAlignedByteBufferNoThrow(bytes, pool);
  if (bytes && !references) {
    LOG_ERR("BSGI", "Signature reference buffer unavailable");
    return false;
  }
  bool ok = !bytes || index_.copyReferenceBytes(references.get(), bytes), known = true;
  for (uint32_t i = 0; ok && known && i < index_.count(); ++i) {
    IndexReference ref;
    ok = index_.decodeReferenceBytes(references.get() + size_t(i) * Index::ReferenceBytes, ref);
    if (ok) known = extendMetadataSignature(metadataSignature_, ref);
#if defined(ARDUINO) && !defined(SIMULATOR)
    if (!(i % 64)) delay(1);
#endif
  }
  if (!ok) {
    LOG_ERR("BSGI", "Metadata signature read failed");
    return false;
  }
  metadataSignatureKnown_ = known;
  if (known && !saveMetadataSignature()) {
    metadataSignatureKnown_ = false;
    LOG_ERR("BSGI", "Metadata signature write failed");
    return false;
  }
#endif
  return true;
}
bool ProjectionStore::scanMetadata(CatalogMetadata& row, void* context,
                                   bool (*visit)(void*, uint32_t, const CatalogMetadata&)) {
#if !defined(ARDUINO) || FREEINK_FB_PSRAM || defined(SIMULATOR)
  if (!visit || !compact_ || !index_.ready() || !index_.hasFingerprints()) return false;
#if defined(ARDUINO_ARCH_ESP32) && FREEINK_FB_PSRAM && !defined(SIMULATOR)
  constexpr auto pool = MemoryPool::Psram;
#else
  constexpr auto pool = MemoryPool::Internal;
#endif
  // Cold S3-only scan: <=1.92 MiB of references plus 32 KiB streaming window.
  // Owned PSRAM buffers avoid small alternating index/pack SD reads; neither
  // could fit a task stack. Both retire before the foreground page is admitted.
  const auto bytes = size_t(index_.count()) * Index::ReferenceBytes;
  auto references = makeAlignedByteBufferNoThrow(bytes, pool);
  auto buffer = makeAlignedByteBufferNoThrow(32 * 1024, pool);
  if ((bytes && !references) || !buffer) {
    LOG_ERR("BSGI", "Metadata scan buffers unavailable");
    return false;
  }
  if (bytes && !index_.copyReferenceBytes(references.get(), bytes)) return false;
  if (!retainReads()) return false;
  ReadWindow window{buffer.get()};
  window.capacity = 32 * 1024;
  uint8_t previousSlot = 2;
  uint64_t logical = 0, packSize = 0;
  bool ok = true;
  for (uint32_t i = 0; ok && i < index_.count(); ++i) {
    IndexReference ref;
    ok = index_.decodeReferenceBytes(references.get() + size_t(i) * Index::ReferenceBytes, ref);
    if (!ok) break;
    const uint8_t slot = ref.offset >> 63;
    const auto at = ref.offset & ~PackBit;
    FsFile local;
    auto& file = packFile(slot, local);
    if (!file) {
      ok = false;
      break;
    }
    if (slot == previousSlot && logical >= window.readAt && at >= logical - window.readAt &&
        at <= logical + window.buffered - window.readAt) {
      window.readAt = size_t(at - (logical - window.readAt));
    } else {
      window.buffered = window.readAt = 0;
      packSize = file.fileSize();
      window.limit = packSize;
      ok = file.seekSet(size_t(at));
    }
    uint32_t indexHash = 0, rowHash = 0;
    uint8_t files = 0;
    ok = ok && at >= HeaderBytes && at <= packSize && ref.bytes <= packSize - at &&
         compactIndexCodec(file, nullptr, false, false, false, &indexHash, nullptr, buffer.get(), &window) &&
         indexHash == ref.indexHash &&
         rowCodecCore(file, row, nullptr, files, false, true, true, false, false, &rowHash, nullptr, buffer.get(),
                      &window) &&
         rowHash == ref.rowHash && readWindowEndsAt(file, &window, at + ref.bytes) &&
         (!ref.alias || numericAlias({row.alias.data(), strnlen(row.alias.data(), row.alias.size())}) == ref.alias) &&
         visit(context, i, row);
    previousSlot = slot;
    logical = at + ref.bytes;
#if defined(ARDUINO) && !defined(SIMULATOR)
    if (!(i % 64)) delay(1);
#endif
  }
  ok = retainReads(false) && ok;
  if (!ok) LOG_ERR("BSGI", "Metadata scan validation failed");
  return ok;
#else
  (void)row;
  (void)context;
  (void)visit;
  return false;
#endif
}
bool ProjectionStore::scanMetadataRange(uint32_t first, uint32_t count, CatalogMetadata& row, IndexRecord& record,
                                        void* references, size_t referenceCapacity, void* stream, size_t streamCapacity,
                                        void* context,
                                        bool (*visit)(void*, uint32_t, const CatalogMetadata&, const IndexRecord&)) {
  if (!visit || !compact_ || !index_.ready() || !index_.hasFingerprints() || !stream || streamCapacity < 512 ||
      !index_.copyReferenceRange(first, count, references, referenceCapacity))
    return false;
  // One pack reader per slice; no handle or borrowed view crosses a UI turn.
  if (!retainReads()) return false;
  ReadWindow window{static_cast<uint8_t*>(stream)};
  window.capacity = streamCapacity;
  uint8_t previousSlot = 2;
  uint64_t logical = 0, packSize = 0;
  bool ok = true;
  for (uint32_t i = 0; ok && i < count; ++i) {
    IndexReference ref;
    ok = index_.decodeReferenceBytes(static_cast<uint8_t*>(references) + size_t(i) * Index::ReferenceBytes, ref);
    if (!ok) break;
    const uint8_t slot = ref.offset >> 63;
    const auto at = ref.offset & ~PackBit;
    FsFile local;
    auto& file = packFile(slot, local);
    if (!file) {
      ok = false;
      break;
    }
    if (slot == previousSlot && logical >= window.readAt && at >= logical - window.readAt &&
        at <= logical + window.buffered - window.readAt) {
      window.readAt = size_t(at - (logical - window.readAt));
    } else {
      window.buffered = window.readAt = 0;
      packSize = file.fileSize();
      window.limit = packSize;
      ok = file.seekSet(size_t(at));
    }
    uint32_t indexHash = 0, rowHash = 0;
    uint8_t files = 0;
    ok = ok && at >= HeaderBytes && at <= packSize && ref.bytes <= packSize - at &&
         compactIndexCodec(file, &record, false, false, false, &indexHash, nullptr, window.buffer, &window) &&
         indexHash == ref.indexHash &&
         rowCodecCore(file, row, nullptr, files, false, true, true, false, false, &rowHash, nullptr, window.buffer,
                      &window) &&
         rowHash == ref.rowHash && readWindowEndsAt(file, &window, at + ref.bytes) &&
         (!ref.alias || numericAlias({row.alias.data(), strnlen(row.alias.data(), row.alias.size())}) == ref.alias) &&
         visit(context, first + i, row, record);
    previousSlot = slot;
    logical = at + ref.bytes;
  }
  ok = retainReads(false) && ok;
  if (!ok) LOG_ERR("BSGI", "Metadata slice validation failed");
  return ok;
}
bool ProjectionStore::readMetadata(BookKey key, CatalogMetadata& row, IndexRecord* record, void* scratch,
                                   size_t capacity) {
  const auto buffer = reinterpret_cast<uintptr_t>(scratch);
  const auto overlaps = [&](const void* object, size_t bytes) {
    const auto at = reinterpret_cast<uintptr_t>(object);
    return buffer <= at ? at - buffer < capacity : buffer - at < bytes;
  };
  if (!index_.ready() || key.provenance != index_.provenance() || key.ordinal >= index_.count() || !scratch ||
      capacity < 512 || overlaps(&row, sizeof(row)) || (record && overlaps(record, sizeof(*record)))) {
    LOG_ERR("BSC", "Metadata record or read window unavailable");
    return false;
  }
  uint8_t fileCount = 0;
  if (!compact_) {
    bool exact = false;
    auto f = Storage.open(paths_[5 + (key.provenance.generation % 2)].data(), O_RDONLY);
    const bool ok = f &&
                    header(f, namespace_, server_.data(), account_.data(), key.provenance.generation, false, &exact) &&
                    f.seekSet(HeaderBytes + size_t(key.ordinal) * RowBytes) &&
                    rowCodecCore(f, row, nullptr, fileCount, false, exact);
    const bool closed = f.close();
    return ok && closed && (!record || index_.read(key, *record));
  }
  IndexReference ref;
  if (!index_.reference(key, ref)) return false;
  const auto at = ref.offset & ~PackBit;
  FsFile local;
  auto& file = packFile(ref.offset >> 63, local);
  ReadWindow window{static_cast<uint8_t*>(scratch)};
  window.capacity = std::min<size_t>(1024, capacity);
  window.limit = at + ref.bytes;
  uint32_t indexHash = 0, rowHash = 0;
  const bool ok =
      file && at >= HeaderBytes && at <= file.fileSize() && ref.bytes <= file.fileSize() - at &&
      file.seekSet(size_t(at)) &&
      compactIndexCodec(file, record, false, false, false, &indexHash, nullptr, window.buffer, &window) &&
      indexHash == ref.indexHash &&
      rowCodecCore(file, row, nullptr, fileCount, false, true, true, false, false, &rowHash, nullptr, window.buffer,
                   &window) &&
      rowHash == ref.rowHash && readWindowEndsAt(file, &window, at + ref.bytes) &&
      (!ref.alias || numericAlias({row.alias.data(), strnlen(row.alias.data(), row.alias.size())}) == ref.alias);
  return finishRead(file, ok);
}
bool ProjectionStore::readQuery(BookKey key, CatalogRow& row, IndexRecord& record, void* scratch, size_t capacity) {
  const auto buffer = reinterpret_cast<uintptr_t>(scratch);
  const auto overlaps = [&](const void* object, size_t bytes) {
    const auto at = reinterpret_cast<uintptr_t>(object);
    return buffer <= at ? at - buffer < capacity : buffer - at < bytes;
  };
  if (!index_.ready() || key.provenance != index_.provenance() || key.ordinal >= index_.count() || !scratch ||
      capacity < 512 || overlaps(&row, sizeof(row)) || overlaps(&record, sizeof(record))) {
    LOG_ERR("BSC", "Query record or read window unavailable");
    return false;
  }
  if (!compact_) return read(key, row, scratch, capacity) && index_.read(key, record);
  IndexReference ref;
  return index_.reference(key, ref) && readCompactRow(ref, row, static_cast<uint8_t*>(scratch), capacity, &record);
}
bool ProjectionStore::readCompactRow(const IndexReference& ref, CatalogRow& row, uint8_t* borrowed, size_t capacity,
                                     IndexRecord* record) {
  const uint8_t slot = ref.offset >> 63;
  const uint64_t at = ref.offset & ~PackBit;
  FsFile local;
  auto& file = packFile(slot, local);
  auto* scratch = borrowed ? borrowed : retainReads_ && checkpointScratch_ ? checkpointScratch_->bytes.data() : nullptr;
  ReadWindow window{scratch};
  if (scratch) window.capacity = std::min<size_t>(1024, borrowed ? capacity : checkpointScratch_->bytes.size());
  window.limit = at + ref.bytes;
  auto* shared = scratch ? &window : nullptr;
  uint32_t indexHash = 0, rowHash = 0;
  const bool ok =
      file && at >= HeaderBytes && at <= file.fileSize() && ref.bytes <= file.fileSize() - at &&
      file.seekSet(size_t(at)) &&
      compactIndexCodec(file, record, false, false, false, &indexHash, nullptr, scratch, shared) &&
      indexHash == ref.indexHash &&
      rowCodec(file, row, false, true, true, false, false, &rowHash, nullptr, scratch, shared) &&
      rowHash == ref.rowHash && readWindowEndsAt(file, shared, at + ref.bytes) &&
      (!ref.alias || numericAlias({row.alias.data(), strnlen(row.alias.data(), row.alias.size())}) == ref.alias);
  return finishRead(file, ok);
}
bool ProjectionStore::mergeFiles(CatalogRow& row, void* scratch, size_t capacity) {
  const auto a = reinterpret_cast<uintptr_t>(scratch), b = reinterpret_cast<uintptr_t>(&row);
  const bool overlaps = a <= b ? b - a < capacity : a - b < sizeof(row);
  if (!scratch || overlaps || !std::align(alignof(CatalogMetadata), sizeof(CatalogMetadata), scratch, capacity)) {
    LOG_ERR("BSC", "Inventory metadata workspace unavailable");
    return false;
  }
  // Journal scratch is idle during inventory lookup and is overwritten only
  // after this metadata has been restored. Avoid retaining a second 2.4 KiB row.
  auto* metadata = ::new (scratch) CatalogMetadata(static_cast<const CatalogMetadata&>(row));
  const bool ok = findNumericAlias(metadata->alias.data(), row);
  static_cast<CatalogMetadata&>(row) = *metadata;
  metadata->~CatalogMetadata();
  return ok;
}
bool ProjectionStore::findNumericAlias(std::string_view wanted, CatalogRow& row) {
  if (!index_.ready() || wanted.empty() || wanted.size() >= row.alias.size() || wanted.front() == '0') return false;
  for (const char c : wanted)
    if (c < '0' || c > '9') return false;
  if (compact_) {
    IndexReference ref;
    return index_.findReference(numericAlias(wanted), ref) && readCompactRow(ref, row) && wanted == row.alias.data();
  }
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
