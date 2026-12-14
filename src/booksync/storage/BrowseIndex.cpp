// SPDX-License-Identifier: GPL-3.0-or-later
#include "BrowseIndex.h"

#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#if defined(ARDUINO) && !defined(SIMULATOR)
#include <Arduino.h>
#endif
namespace booksync::storage {
namespace {
constexpr size_t Header = 80, Width = 176;
constexpr uint8_t Missing = 1, End = 2;
void cooperate(uint32_t work) {
#if defined(ARDUINO) && !defined(SIMULATOR)
  if (!(work % 64)) delay(1);  // Let the idle task and input/network tasks run during cold indexing.
#else
  (void)work;
#endif
}
void progress(unsigned stage, uint32_t done, uint32_t total) {
#if defined(ARDUINO) && !defined(SIMULATOR)
  LOG_INF("BSGI", "Stage stage=%u done=%u total=%u", stage, unsigned(done), unsigned(total));
#else
  (void)stage;
  (void)done;
  (void)total;
#endif
}
struct Entry {
  std::array<char, 96> label{};
  std::array<char, 64> key{};
  uint32_t ordinal = 0, books = 1;
  uint8_t flags = End;
};
struct Workspace {
  CatalogMetadata row{};
  Entry left{}, right{}, pending{};
  std::array<Entry, 16> run{};
  uint8_t runCount = 0;
  uint8_t* authorSeeds = nullptr;
  uint8_t* seriesSeeds = nullptr;
  uint32_t authorCount = 0, seriesCount = 0, sourceCount = 0;
  std::array<FsFile, 4> files{};
  std::array<uint8_t, 768> scratch{};
  std::array<std::array<char, 96>, 8> paths{};
};
static_assert(sizeof(Workspace) <= 8 * 1024);
uint32_t hash(const uint8_t* bytes, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; ++i) h = (h ^ bytes[i]) * 16777619u;
  return h;
}
uint64_t get(const uint8_t* p, unsigned n) {
  uint64_t v = 0;
  for (unsigned i = 0; i < n; ++i) v |= uint64_t(p[i]) << (8 * i);
  return v;
}
void put(uint8_t* p, uint64_t v, unsigned n) {
  for (unsigned i = 0; i < n; ++i) p[i] = uint8_t(v >> (8 * i));
}
void path(char* p, size_t n, uint64_t owner, char suffix) {
  // FAT folds case: scratch -a must never alias the published Authors -A.
  std::snprintf(p, n,
                suffix >= 'a' && suffix <= 'f' ? "/.booksync/browse-%016llx-run-%c" : "/.booksync/browse-%016llx-%c",
                static_cast<unsigned long long>(owner), suffix);
}
void header(uint8_t* p, const ProjectionStore& store, QueryGroup group, uint32_t count) {
  std::memset(p, 0, Header);
  std::memcpy(p, "BSG2", 4);
  const auto v = store.index().provenance();
  put(p + 4, v.generation, 4);
  put(p + 8, v.accountEpoch, 4);
  put(p + 12, v.owner, 8);
  put(p + 20, v.capture, 8);
  put(p + 28, store.index().count(), 4);
  put(p + 32, count, 4);
  p[36] = unsigned(group);
  std::array<uint8_t, 32> signature{};
  if (store.metadataSignature(signature)) std::memcpy(p + 44, signature.data(), signature.size());
  put(p + 76, hash(p, 76), 4);
}
bool validHeader(FsFile& f, ProjectionStore& store, QueryGroup group, uint32_t& count, uint8_t* bytes) {
  if (!f || f.read(bytes, Header) != int(Header)) return false;
  count = get(bytes + 32, 4);
  if (count > store.index().count() || f.fileSize() != Header + uint64_t(count) * Width) return false;
  if (get(bytes + 76, 4) != hash(bytes, 76)) return false;
  // Recreate the expected header. A checked canonical metadata signature also
  // proves unchanged row order across a no-op generation; hydrate current keys.
  header(bytes + Header, store, group, count);
  if (!std::memcmp(bytes, bytes + Header, Header)) return true;
  bool known = false;
  for (unsigned i = 44; i < 76; ++i) known = known || bytes[Header + i];
  return known && !std::memcmp(bytes, bytes + Header, 4) && !std::memcmp(bytes + 28, bytes + Header + 28, 48);
}
bool encode(FsFile& f, Entry& e, uint8_t* p) {
  std::memset(p, 0, Width);
  std::memcpy(p, e.label.data(), 96);
  std::memcpy(p + 96, e.key.data(), 64);
  put(p + 160, e.ordinal, 4);
  put(p + 164, e.books, 4);
  p[168] = e.flags;
  put(p + 172, hash(p, 172), 4);
  return f.write(p, Width) == Width;
}
bool decode(FsFile& f, Entry& e, uint8_t* p, uint32_t books) {
  if (f.read(p, Width) != int(Width) || get(p + 172, 4) != hash(p, 172) || !std::memchr(p, 0, 96) ||
      !std::memchr(p + 96, 0, 64) || p[168] > (Missing | End) || p[169] || p[170] || p[171] ||
      get(p + 160, 4) >= books || !get(p + 164, 4) || get(p + 164, 4) > books)
    return false;
  std::memcpy(e.label.data(), p, 96);
  std::memcpy(e.key.data(), p + 96, 64);
  e.ordinal = get(p + 160, 4);
  e.books = get(p + 164, 4);
  e.flags = p[168];
  return true;
}
unsigned char fold(unsigned char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; }
int compare(const Entry& a, const Entry& b, bool series) {
  if (series && bool(a.flags & Missing) != bool(b.flags & Missing)) return a.flags & Missing ? 1 : -1;
  for (size_t i = 0; i < a.label.size(); ++i) {
    const auto x = fold(a.label[i]), y = fold(b.label[i]);
    if (x != y) return x < y ? -1 : 1;
    if (!x) break;
  }
  return std::strcmp(series ? a.key.data() : a.label.data(), series ? b.key.data() : b.label.data());
}
// Small insertion-sorted seed runs remove four full external passes without
// a second metadata owner or recursive/template sorting frames on C3.
bool emitRun(Workspace& w, FsFile& a, FsFile& b, bool series, uint32_t& runs, uint32_t books) {
  if (!w.runCount) return true;
  for (unsigned i = 1; i < w.runCount; ++i) {
    w.pending = w.run[i];
    unsigned at = i;
    while (at && compare(w.pending, w.run[at - 1], series) < 0) {
      w.run[at] = w.run[at - 1];
      --at;
    }
    w.run[at] = w.pending;
  }
  auto& file = runs++ % 2 ? b : a;
  w.pending = w.run[0];
  for (unsigned i = 1; i < w.runCount; ++i) {
    if (!compare(w.pending, w.run[i], series)) {
      if (w.run[i].books > books - w.pending.books) return false;
      w.pending.books += w.run[i].books;
      w.pending.ordinal = std::min(w.pending.ordinal, w.run[i].ordinal);
    } else {
      w.pending.flags &= ~End;
      if (!encode(file, w.pending, w.scratch.data())) return false;
      w.pending = w.run[i];
    }
  }
  w.pending.flags |= End;
  w.runCount = 0;
  return encode(file, w.pending, w.scratch.data());
}
bool close(FsFile& a, FsFile& b) {
  const bool x = a.close(), y = b.close();
  return x && y;
}
// Each input contains alternating sorted runs, delimited by End. Runs collapse
// duplicate labels as they merge; no fixed-length assumption loses boundaries.
bool merge(Workspace& w, unsigned input, unsigned output, bool series, uint32_t books, uint32_t& runs) {
  auto& left = w.files[0];
  auto& right = w.files[1];
  auto& a = w.files[2];
  auto& b = w.files[3];
  left = Storage.open(w.paths[input].data(), O_RDONLY);
  right = Storage.open(w.paths[input + 1].data(), O_RDONLY);
  a = Storage.open(w.paths[output].data(), O_WRONLY | O_CREAT | O_TRUNC);
  b = Storage.open(w.paths[output + 1].data(), O_WRONLY | O_CREAT | O_TRUNC);
  bool ok = left && right && a && b;
  runs = 0;
  uint32_t work = 0;
  while (ok && (left.position() < left.fileSize() || right.position() < right.fileSize())) {
    bool l = left.position() < left.fileSize(), r = right.position() < right.fileSize();
    if (l) ok = decode(left, w.left, w.scratch.data(), books);
    if (r) ok = decode(right, w.right, w.scratch.data(), books) && ok;
    auto& dest = runs++ % 2 ? b : a;
    bool pending = false;
    while (ok && (l || r)) {
      cooperate(++work);
      const bool takeLeft = l && (!r || compare(w.left, w.right, series) <= 0);
      auto& next = takeLeft ? w.left : w.right;
      if (pending && !compare(w.pending, next, series)) {
        if (next.books > books - w.pending.books) {
          ok = false;
          break;
        }
        w.pending.books += next.books;
        w.pending.ordinal = std::min(w.pending.ordinal, next.ordinal);
      } else {
        if (pending) {
          w.pending.flags &= ~End;
          ok = encode(dest, w.pending, w.scratch.data());
        }
        w.pending = next;
        pending = true;
      }
      auto& active = takeLeft ? l : r;
      auto& file = takeLeft ? left : right;
      if (next.flags & End)
        active = false;
      else
        ok = decode(file, next, w.scratch.data(), books) && ok;
    }
    if (ok && pending) {
      w.pending.flags |= End;
      ok = encode(dest, w.pending, w.scratch.data());
    }
  }
  const bool synced = ok && a.sync() && b.sync();
  const bool inputsClosed = close(left, right), outputsClosed = close(a, b);
  return synced && inputsClosed && outputsClosed;
}
bool seedSeriesRuns(Workspace& w, uint32_t books, uint32_t& runs) {
  auto& left = w.files[0];
  auto& right = w.files[1];
  auto& a = w.files[2];
  auto& b = w.files[3];
  left = Storage.open(w.paths[2].data(), O_RDONLY);
  right = Storage.open(w.paths[3].data(), O_RDONLY);
  a = Storage.open(w.paths[4].data(), O_WRONLY | O_CREAT | O_TRUNC);
  b = Storage.open(w.paths[5].data(), O_WRONLY | O_CREAT | O_TRUNC);
  bool ok = left && right && a && b;
  runs = 0;
  uint32_t work = 0;
  for (auto* file : {&left, &right}) {
    while (ok && file->position() < file->fileSize()) {
      cooperate(++work);
      ok = decode(*file, w.run[w.runCount], w.scratch.data(), books);
      if (ok && ++w.runCount == w.run.size()) ok = emitRun(w, a, b, true, runs, books);
    }
  }
  ok = ok && emitRun(w, a, b, true, runs, books) && a.sync() && b.sync();
  const bool inputsClosed = close(left, right), outputsClosed = close(a, b);
  return ok && inputsClosed && outputsClosed;
}
bool publish(Workspace& w, ProjectionStore& store, unsigned input, QueryGroup group) {
  const unsigned target = group == QueryGroup::Author ? 6 : 7;
  char temporary[100];
  std::snprintf(temporary, sizeof(temporary), "%s.tmp", w.paths[target].data());
  auto& from = w.files[0];
  auto& to = w.files[1];
  from = Storage.open(w.paths[input].data(), O_RDONLY);
  to = Storage.open(temporary, O_WRONLY | O_CREAT | O_TRUNC);
  const uint32_t count = from ? from.fileSize() / Width : 0;
  header(w.scratch.data(), store, group, count);
  bool ok = from && to && to.write(w.scratch.data(), Header) == Header;
  for (uint32_t i = 0; ok && i < count; ++i)
    ok = decode(from, w.pending, w.scratch.data(), store.index().count()) && encode(to, w.pending, w.scratch.data());
  ok = ok && to.sync();
  const bool closed = close(from, to);
  if (!ok || !closed) return false;
  if (Storage.exists(w.paths[target].data()) && !Storage.remove(w.paths[target].data())) return false;
  return Storage.rename(temporary, w.paths[target].data());
}
// RAM seeds omit group counts and the unused author identity column: 100 bytes
// per author and 164 per series. The high ordinal bit carries missing-author.
constexpr uint32_t MissingOrdinal = 1u << 31;
constexpr size_t AuthorSeed = 100, SeriesSeed = 164;
uint32_t seedOrdinal(const uint8_t* p, size_t stride) { return get(p + stride - 4, 4) & ~MissingOrdinal; }
int seedCompare(const uint8_t* a, const uint8_t* b, bool series, bool ordinal = false) {
  for (size_t i = 0; i < 96; ++i) {
    const auto x = fold(a[i]), y = fold(b[i]);
    if (x != y) return x < y ? -1 : 1;
    if (!x) break;
  }
  const int c = std::strcmp(reinterpret_cast<const char*>(a + (series ? 96 : 0)),
                            reinterpret_cast<const char*>(b + (series ? 96 : 0)));
  if (c || !ordinal) return c;
  const auto x = seedOrdinal(a, series ? SeriesSeed : AuthorSeed), y = seedOrdinal(b, series ? SeriesSeed : AuthorSeed);
  return x < y ? -1 : x != y;
}
void sortSeeds(Workspace& w, uint8_t* data, uint32_t count, bool series) {
  const auto width = series ? SeriesSeed : AuthorSeed;
  const auto node = [&](uint32_t n) { return data + size_t(n) * width; };
  const auto sift = [&](uint32_t root, uint32_t end) {
    std::memcpy(w.scratch.data(), node(root), width);
    for (uint32_t child = root * 2 + 1; child < end; child = root * 2 + 1) {
      if (child + 1 < end && seedCompare(node(child), node(child + 1), series, true) < 0) ++child;
      if (seedCompare(w.scratch.data(), node(child), series, true) >= 0) break;
      std::memcpy(node(root), node(child), width);
      root = child;
    }
    std::memcpy(node(root), w.scratch.data(), width);
  };
  for (uint32_t root = count / 2; root;) sift(--root, count);
  for (uint32_t end = count; end > 1;) {
    --end;
    std::memcpy(w.scratch.data() + Width, node(end), width);
    std::memcpy(node(end), node(0), width);
    std::memcpy(node(0), w.scratch.data() + Width, width);
    sift(0, end);
    cooperate(end);
  }
}
bool collectSeed(void* context, uint32_t ordinal, const CatalogMetadata& row) {
  auto& w = *static_cast<Workspace*>(context);
  if (!(ordinal % 256)) progress(0, ordinal, w.sourceCount);
  auto* author = w.authorSeeds + size_t(w.authorCount++) * AuthorSeed;
  std::memset(author, 0, AuthorSeed);
  if (row.authorCount)
    std::memcpy(author, row.authors[0].data(), 96);
  else
    std::strcpy(reinterpret_cast<char*>(author), "Unknown author");
  put(author + 96, ordinal | (row.authorCount ? 0 : MissingOrdinal), 4);
  if (row.series[0]) {
    auto* series = w.seriesSeeds + size_t(w.seriesCount++) * SeriesSeed;
    std::memcpy(series, row.series.data(), 96);
    std::memcpy(series + 96, row.seriesAlias.data(), 64);
    put(series + 160, ordinal, 4);
  }
  return true;
}
bool publishSeeds(Workspace& w, ProjectionStore& store, uint8_t* data, uint32_t count, QueryGroup group) {
  const bool series = group == QueryGroup::Series;
  const auto width = series ? SeriesSeed : AuthorSeed;
  uint32_t groups = 0;
  for (uint32_t i = 0; i < count; ++i)
    if (!i || seedCompare(data + size_t(i - 1) * width, data + size_t(i) * width, series)) ++groups;
  const unsigned target = series ? 7 : 6;
  char temporary[100];
  std::snprintf(temporary, sizeof(temporary), "%s.tmp", w.paths[target].data());
  auto& file = w.files[0];
  file = Storage.open(temporary, O_WRONLY | O_CREAT | O_TRUNC);
  header(w.scratch.data(), store, group, groups);
  bool ok = file && file.write(w.scratch.data(), Header) == Header;
  for (uint32_t i = 0; ok && i < count;) {
    const auto* seed = data + size_t(i) * width;
    w.pending = {};
    std::memcpy(w.pending.label.data(), seed, 96);
    if (series) std::memcpy(w.pending.key.data(), seed + 96, 64);
    w.pending.ordinal = seedOrdinal(seed, width);
    w.pending.flags = get(seed + width - 4, 4) & MissingOrdinal ? Missing : 0;
    uint32_t next = i + 1;
    while (next < count && !seedCompare(seed, data + size_t(next) * width, series)) ++next;
    w.pending.books = next - i;
    if (next == count) w.pending.flags |= End;
    ok = encode(file, w.pending, w.scratch.data());
    i = next;
  }
  const bool synced = ok && file.sync(), closed = file.close();
  return synced && closed && (!Storage.exists(w.paths[target].data()) || Storage.remove(w.paths[target].data())) &&
         Storage.rename(temporary, w.paths[target].data());
}
bool ready(ProjectionStore& store, QueryGroup group) {
  char filename[64];
  uint8_t bytes[Header * 2];
  path(filename, sizeof(filename), store.cacheNamespace(), group == QueryGroup::Author ? 'A' : 'S');
  if (!Storage.exists(filename)) return false;
  auto file = Storage.open(filename, O_RDONLY);
  uint32_t count = 0;
  const bool valid = validHeader(file, store, group, count, bytes);
  const bool closed = file.close();
  return valid && closed;
}
}  // namespace
Availability BrowseIndex::read(QueryGroup group, uint32_t ordinal, QueryEntry& out, uint32_t& total, void* scratch,
                               size_t capacity) {
  if (!scratch || capacity < 512 || (group != QueryGroup::Author && group != QueryGroup::Series))
    return Availability::Unavailable;
  char filename[64];
  path(filename, sizeof(filename), store_.cacheNamespace(), group == QueryGroup::Author ? 'A' : 'S');
  if (!Storage.exists(filename)) return Availability::NotSaved;
  auto f = Storage.open(filename, O_RDONLY);
  auto* bytes = static_cast<uint8_t*>(scratch);
  bool ok = validHeader(f, store_, group, total, bytes);
  if (ok && ordinal < total) {
    // Decode directly into compact scratch borrowed from the query owner.
    // Callers lend byte windows, whose address need not align Entry on C3.
    const auto address =
        (reinterpret_cast<uintptr_t>(bytes + Width) + alignof(Entry) - 1) & ~uintptr_t(alignof(Entry) - 1);
    auto* entry = ::new (reinterpret_cast<void*>(address)) Entry;
    ok = f.seekSet(Header + uint64_t(ordinal) * Width) && decode(f, *entry, bytes, store_.index().count());
    if (ok) {
      out.clear();
      out.label = entry->label;
      out.groupKey = entry->key;
      out.book.key = {store_.index().provenance(), entry->ordinal};
      out.books = entry->books;
      out.missing = entry->flags & Missing;
    }
    entry->~Entry();
  }
  const bool closed = f.close();
  return ok && closed ? Availability::Ready : Availability::NotSaved;
}
bool BrowseIndex::prepare(BuildMode mode) {
  if (!store_.index().ready()) return true;
#if defined(ARDUINO) && !defined(SIMULATOR)
  const auto began = millis();
#endif
  if (!store_.prepareMetadataSignature()) return false;
  if (ready(store_, QueryGroup::Author) && ready(store_, QueryGroup::Series)) {
#if defined(ARDUINO) && !defined(SIMULATOR)
    LOG_INF("BSGI", "Prepared books=%u ms=%lu", unsigned(store_.index().count()), millis() - began);
#endif
    return true;
  }
  // Cold, transient workspace: metadata + three merge heads cannot fit on the
  // task stack. No catalog-sized array survives preparation, including on C3.
#if FREEINK_FB_PSRAM && !defined(SIMULATOR)
  HeapObject<Workspace> owner;
  owner.init(MemoryPool::Psram);
#else
  auto owner = makeUniqueNoThrow<Workspace>();
#endif
  if (!owner) {
    LOG_ERR("BSGI", "Browse index workspace unavailable: %u bytes", unsigned(sizeof(Workspace)));
    return false;
  }
  auto& w = *owner;
  for (unsigned i = 0; i < 8; ++i)
    path(w.paths[i].data(), w.paths[i].size(), store_.cacheNamespace(), i < 6 ? char('a' + i) : i == 6 ? 'A' : 'S');
#if !defined(ARDUINO) || FREEINK_FB_PSRAM || defined(SIMULATOR)
#if defined(ARDUINO_ARCH_ESP32) && FREEINK_FB_PSRAM && !defined(SIMULATOR)
  constexpr auto pool = MemoryPool::Psram;
#else
  constexpr auto pool = MemoryPool::Internal;
#endif
  const auto books = store_.index().count();
  const auto seedBytes = size_t(books) * (AuthorSeed + SeriesSeed);
  const auto required = seedBytes + size_t(books) * Index::ReferenceBytes + 32 * 1024 + 512 * 1024;
  const auto memory = byteHeapSnapshot(pool);
  if (mode == BuildMode::Automatic && books && books <= 12000 && store_.index().hasFingerprints() &&
      memory.free >= required && memory.largest >= seedBytes) {
    // <=3.02 MiB at the 12,000-book limit, transient S3 PSRAM only. Sorting
    // compact seeds avoids hundreds of full external SD passes/activations.
    auto seeds = makeAlignedByteBufferNoThrow(seedBytes, pool);
    if (!seeds) {
      LOG_ERR("BSGI", "Memory sort seeds unavailable: %u bytes", unsigned(seedBytes));
      return false;
    }
    w.authorSeeds = seeds.get();
    w.seriesSeeds = seeds.get() + size_t(books) * AuthorSeed;
    w.sourceCount = books;
    progress(0, 0, books);
    bool ok = store_.scanMetadata(w.row, &w, collectSeed);
    if (ok) {
      progress(1, 0, 32);
      sortSeeds(w, w.authorSeeds, w.authorCount, false);
      progress(1, 1, 32);
      ok = publishSeeds(w, store_, w.authorSeeds, w.authorCount, QueryGroup::Author);
    }
    if (ok) {
      progress(2, 0, 32);
      sortSeeds(w, w.seriesSeeds, w.seriesCount, true);
      progress(2, 1, 32);
      ok = publishSeeds(w, store_, w.seriesSeeds, w.seriesCount, QueryGroup::Series);
    }
    if (!ok) LOG_ERR("BSGI", "Memory browse preparation failed; source retained");
#if defined(ARDUINO) && !defined(SIMULATOR)
    if (ok) LOG_INF("BSGI", "Prepared books=%u ms=%lu", unsigned(books), millis() - began);
#endif
    return ok;
  }
#else
  (void)mode;
#endif
  auto& seeds = w.files;
  bool ok = true;
  for (unsigned i = 0; i < 4; ++i) {
    seeds[i] = Storage.open(w.paths[i].data(), O_WRONLY | O_CREAT | O_TRUNC);
    ok = bool(seeds[i]) && ok;
  }
  uint32_t seriesRows = 0, authorRuns = 0;
  progress(0, 0, store_.index().count());
  store_.retainReads();
  for (uint32_t i = 0; ok && i < store_.index().count(); ++i) {
    if (i && !(i % 256)) progress(0, i, store_.index().count());
    cooperate(i);
    ok = store_.readMetadata({store_.index().provenance(), i}, w.row, nullptr, w.scratch.data(), w.scratch.size());
    if (!ok) break;
    w.pending = {};
    w.pending.ordinal = i;
    if (w.row.authorCount)
      w.pending.label = w.row.authors[0];
    else {
      std::strcpy(w.pending.label.data(), "Unknown author");
      w.pending.flags |= Missing;
    }
    w.run[w.runCount++] = w.pending;
    if (w.runCount == w.run.size()) ok = emitRun(w, seeds[0], seeds[1], false, authorRuns, store_.index().count());
    if (ok && w.row.series[0]) {
      w.pending = {};
      w.pending.ordinal = i;
      w.pending.label = w.row.series;
      w.pending.key = w.row.seriesAlias;
      w.pending.flags = End;
      ok = encode(seeds[2 + seriesRows++ % 2], w.pending, w.scratch.data());
    }
  }
  ok = store_.retainReads(false) && ok;
  if (ok) ok = emitRun(w, seeds[0], seeds[1], false, authorRuns, store_.index().count());
  for (auto& f : seeds) {
    const bool synced = f && f.sync(), closed = f.close();
    ok = synced && closed && ok;
  }
  for (unsigned kind = 0; ok && kind < 2; ++kind) {
    unsigned input = 0, output = 4;
    uint32_t runs = authorRuns;
    if (kind) {
      ok = seedSeriesRuns(w, store_.index().count(), runs);
      input = 4;
      output = 2;
    }
    unsigned pass = 0;
    progress(kind + 1, 0, 32);
    while (ok && runs > 1) {
      ok = merge(w, input, output, kind, store_.index().count(), runs);
      std::swap(input, output);
      if (ok) progress(kind + 1, ++pass, 32);
    }
    ok = ok && publish(w, store_, input, kind ? QueryGroup::Series : QueryGroup::Author);
  }
  for (unsigned i = 0; i < 6; ++i)
    if (Storage.exists(w.paths[i].data()) && !Storage.remove(w.paths[i].data())) ok = false;
  if (!ok) LOG_ERR("BSGI", "Browse index preparation failed; catalog retained");
#if defined(ARDUINO) && !defined(SIMULATOR)
  if (ok) LOG_INF("BSGI", "Prepared books=%u ms=%lu", unsigned(store_.index().count()), millis() - began);
#endif
  return ok;
}
}  // namespace booksync::storage
