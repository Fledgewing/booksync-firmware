// SPDX-License-Identifier: GPL-3.0-or-later
#include "AnnotationNativeSD.h"

#include <Logging.h>

#include <cstdio>
#include <cstring>
#include <ctime>
#if defined(SIMULATOR) && defined(__APPLE__)
#include <CommonCrypto/CommonDigest.h>
#elif defined(SIMULATOR)
#include <openssl/md5.h>
#else
#include <mbedtls/md5.h>
#endif
namespace booksync::server {
namespace {
bool failure() {
  LOG_ERR("BNA", "Native annotations retained without application proof");
  return false;
}
constexpr char hex[] = "0123456789abcdef";
bool identified(const std::array<uint8_t, 16>& id) {
  for (auto b : id)
    if (b) return true;
  return false;
}
uint64_t hash(uint64_t h, const void* data, size_t n) {
  const auto* p = static_cast<const uint8_t*>(data);
  for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 1099511628211ULL;
  return h;
}
bool same(const AnnotationRow& a, const AnnotationRow& b) {
  return a.serverId == b.serverId && a.version == b.version && a.datetime == b.datetime && a.updated == b.updated &&
         a.start == b.start && a.end == b.end && a.format == b.format && a.drawer == b.drawer && a.color == b.color &&
         a.text == b.text && a.note == b.note && a.chapter == b.chapter && a.title == b.title && a.key == b.key &&
         a.page == b.page && a.fields == b.fields && a.pendingVerification == b.pendingVerification;
}
bool timestamp(uint32_t value, char* output, size_t capacity) {
  if (value < 946684800U) return false;
  const time_t time = value;
  tm parts{};
  return gmtime_r(&time, &parts) && std::strftime(output, capacity, "%Y-%m-%d %H:%M:%S", &parts) == 19;
}
uint32_t nativeTimestamp(std::string_view value) {
  if (value.size() != 19) return 0;
  for (size_t i = 0; i < 19; ++i) {
    const char sep = i == 4 || i == 7 ? '-' : i == 10 ? ' ' : i == 13 || i == 16 ? ':' : 0;
    if (sep ? value[i] != sep : value[i] < '0' || value[i] > '9') return 0;
  }
  const auto number = [&](size_t at, size_t n) {
    uint32_t v = 0;
    for (size_t i = 0; i < n; ++i) v = v * 10 + uint32_t(value[at + i] - '0');
    return v;
  };
  const auto year = number(0, 4), month = number(5, 2), day = number(8, 2), hour = number(11, 2),
             minute = number(14, 2), second = number(17, 2);
  const auto leap = [](uint32_t y) { return y % 4 == 0 && (y % 100 != 0 || y % 400 == 0); };
  static constexpr uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (year < 1970 || year > 2106 || !month || month > 12 || !day ||
      day > days[month - 1] + (month == 2 && leap(year)) || hour > 23 || minute > 59 || second > 59)
    return 0;
  uint64_t total = day - 1;
  for (uint32_t y = 1970; y < year; ++y) total += 365 + leap(y);
  for (uint32_t m = 1; m < month; ++m) total += days[m - 1] + (m == 2 && leap(year));
  total = ((total * 24 + hour) * 60 + minute) * 60 + second;
  return total <= UINT32_MAX ? uint32_t(total) : 0;
}
int nibble(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }
void bounded(char* out, size_t capacity, std::string_view input) {
  auto n = std::min(capacity - 1, input.size());
  while (n && n < input.size() && (uint8_t(input[n]) & 0xc0) == 0x80) --n;
  if (n) std::memcpy(out, input.data(), n);
  out[n] = 0;
}
}  // namespace
AnnotationNativeSD::AnnotationNativeSD(NativeAnnotationBinding binding, storage::SourceFile& file,
                                       AnnotationLocator& locator, const char* root, char* record, char* native,
                                       size_t capacity, Admission admission, Issuer issuer, Barrier barrier,
                                       void* context)
    : binding_(binding),
      file_(file),
      locator_(locator),
      root_(root),
      record_(record),
      native_(native),
      capacity_(capacity),
      admission_(admission),
      issuer_(issuer),
      barrier_(barrier),
      context_(context) {}
bool AnnotationNativeSD::annotationAdmitted() const { return admission_ && admission_(context_); }
bool AnnotationNativeSD::admit(void* p) { return static_cast<AnnotationNativeSD*>(p)->annotationAdmitted(); }
bool AnnotationNativeSD::initialize() {
  if (!annotationAdmitted() || !storage::valid(binding_.source) || !root_ ||
      !std::string_view(root_).starts_with("/.booksync/") || std::strlen(root_) > 96 || binding_.document.empty() ||
      binding_.document.size() > 128 || !record_ || !native_ || capacity_ < AnnotationRecordCodec::MaxBytes)
    return failure();
  auto a = reinterpret_cast<uintptr_t>(record_), b = reinterpret_cast<uintptr_t>(native_);
  if (a <= b ? b - a < capacity_ : a - b < capacity_) return failure();
  // Cache data is selected by the complete immutable source tuple, independently
  // of account routing hashes and native reader caches. A reused path or routing
  // collision cannot select another revision's parsed spine metadata.
  if (!cache_[0]) {
    static constexpr char prefix[] = "/.booksync/annotation-cache/";
    std::memcpy(cache_.data(), prefix, sizeof(prefix) - 1);
    size_t at = sizeof(prefix) - 1;
    for (const auto* id : {&binding_.source.book.bytes, &binding_.source.edition.bytes}) {
      for (auto byte : *id) {
        cache_[at++] = hex[byte >> 4];
        cache_[at++] = hex[byte & 15];
      }
      cache_[at++] = '/';
    }
    for (auto byte : binding_.source.revision.bytes) {
      cache_[at++] = hex[byte >> 4];
      cache_[at++] = hex[byte & 15];
    }
    cache_[at] = 0;
  }
  if (!bookmark_) bookmark_.emplace(binding_.path, binding_.title, binding_.author);
  if (!clipping_) clipping_.emplace(binding_.path, binding_.title, binding_.author, native_ + 8192, capacity_ - 8192);
  return true;
}
NativeAnnotationLedgerKey AnnotationNativeSD::ledgerKey(AnnotationKind kind) const {
  return {binding_.scope, binding_.source, kind, binding_.document};
}
bool AnnotationNativeSD::paths(Paths& paths, const char* role, AnnotationKind kind, const std::array<uint8_t, 16>* id) {
  if (!annotationAdmitted() || !root_) return failure();
  uint64_t route = 14695981039346656037ULL;
  for (auto part : {binding_.scope.server, binding_.scope.account,
                    std::string_view(role) == "claim" ? std::string_view{} : binding_.document}) {
    route = hash(route, part.data(), part.size());
    const char end = 0;
    route = hash(route, &end, 1);
  }
  route = hash(route, binding_.source.book.bytes.data(), 16);
  route = hash(route, binding_.source.edition.bytes.data(), 16);
  route = hash(route, binding_.source.revision.bytes.data(), 32);
  const int n = std::snprintf(paths.current.data(), paths.current.size(), "%s/%016llx-%u", root_,
                              static_cast<unsigned long long>(route), unsigned(kind));
  if (n <= 0 || size_t(n) + 48 >= paths.current.size() || !Storage.ensureDirectoryExists(paths.current.data()))
    return failure();
  size_t at = size_t(n);
  paths.current[at++] = '/';
  while (*role) paths.current[at++] = *role++;
  if (id) {
    paths.current[at++] = '-';
    for (auto byte : *id) {
      paths.current[at++] = hex[byte >> 4];
      paths.current[at++] = hex[byte & 15];
    }
  }
  paths.current[at] = 0;
  std::snprintf(paths.staging.data(), paths.staging.size(), "%s.tmp", paths.current.data());
  std::snprintf(paths.backup.data(), paths.backup.size(), "%s.bak", paths.current.data());
  return true;
}
bool AnnotationNativeSD::inventory(AnnotationKind kind) {
  index_.reset();
  if (!paths(indexPaths_, "index", kind)) return false;
  index_.emplace(indexPaths_.views(), ledgerKey(kind), admit, this);
  if (!Storage.exists(indexPaths_.current.data()) && Storage.exists(indexPaths_.backup.data()) && !index_->recover())
    return failure();
  return true;
}
bool AnnotationNativeSD::replica(AnnotationKind kind, const std::array<uint8_t, 16>& id) {
  replica_.reset();
  if (!paths(replicaPaths_, "replica", kind, &id)) return false;
  replica_.emplace(replicaPaths_.views(),
                   AnnotationReplicaKey{binding_.scope, binding_.source, kind, id, binding_.document}, record_,
                   capacity_, admit, this);
  if (!Storage.exists(replicaPaths_.current.data()) && Storage.exists(replicaPaths_.backup.data())) {
    storage::Revision actual;
    const auto& proof = generations_[size_t(kind)];
    if (!proof.generation || !fingerprint(kind, actual) || (actual != proof.before && actual != proof.after) ||
        !replica_->recover(actual, actual))
      return failure();
  }
  return true;
}
bool AnnotationNativeSD::ledger(AnnotationKind kind) {
  ledger_.reset();
  if (!paths(ledgerPaths_, "native", kind)) return false;
  ledger_.emplace(ledgerPaths_.views(), ledgerKey(kind), admit, this);
  return true;
}
bool AnnotationNativeSD::fingerprint(AnnotationKind kind, storage::Revision& output) {
  output = {};
  if (!annotationAdmitted() || !bookmark_ || !clipping_) return false;
  const char* path = kind == AnnotationKind::Bookmark ? bookmark_->currentPath() : clipping_->currentPath();
  if (!Storage.exists(path)) {
    const int n = std::snprintf(nativeBackup_.data(), nativeBackup_.size(), "%s.bak", path);
    return n > 0 && size_t(n) < nativeBackup_.size() && !Storage.exists(nativeBackup_.data()) && annotationAdmitted();
  }
  return file_.fingerprint(path, output);
}
bool AnnotationNativeSD::restoreNative(AnnotationKind kind, const NativeAnnotationLedgerValue& proof) {
  const char* current = kind == AnnotationKind::Bookmark ? bookmark_->currentPath() : clipping_->currentPath();
  if (Storage.exists(current)) return true;
  const int n = std::snprintf(nativeBackup_.data(), nativeBackup_.size(), "%s.bak", current);
  if (n <= 0 || size_t(n) >= nativeBackup_.size()) return failure();
  if (!Storage.exists(nativeBackup_.data())) return true;
  storage::Revision retained;
  if (!proof.pending || !file_.fingerprint(nativeBackup_.data(), retained) ||
      (retained != proof.before && retained != proof.after) || !annotationAdmitted() ||
      !Storage.rename(nativeBackup_.data(), current) || !barrier(this, current))
    return failure();
  return true;
}
bool AnnotationNativeSD::observe(AnnotationKind kind) {
  if (!initialize() || !ledger(kind)) return false;
  auto& saved = generations_[size_t(kind)];
  NativeAnnotationLedgerValue previous;
  auto status = ledger_->load(previous);
  if (status == NativeAnnotationLedgerLoad::Ready && !restoreNative(kind, previous)) return false;
  if (!fingerprint(kind, before_)) return false;
  if (status == NativeAnnotationLedgerLoad::Unreadable && !Storage.exists(ledgerPaths_.current.data()) &&
      ledger_->recover(before_))
    status = ledger_->load(previous);
  if (status == NativeAnnotationLedgerLoad::Ready) saved = previous;
  bool replay = false;
  if (status == NativeAnnotationLedgerLoad::Ready && previous.pending) {
    if (before_ == previous.after) {
      if ((!previous.retireDeletion &&
           (!replica(kind, previous.target) || !replica_->recover(before_, previous.after) ||
            !replica_->markApplied(before_))) ||
          !ledger_->finish(previous.target, previous.generation, before_))
        return failure();
    } else if (before_ == previous.before) {
      saved = previous;
      if (previous.retireDeletion) {
        if (kind != AnnotationKind::Highlight || !retire(previous.target) || !initialize() || !ledger(kind) ||
            !fingerprint(kind, before_))
          return failure();
      } else
        replay = true;
    } else
      return failure();
  }
  if (status == NativeAnnotationLedgerLoad::Ready && previous.retireDeletion && !replay && before_ == previous.after) {
    if (!replica(kind, previous.target) || !replica_->retireKnown()) return failure();
  }
  if (!replay && !ledger_->observe(before_, saved)) return false;
  userGenerations_[size_t(kind)] = saved.generation;
  if (kind == AnnotationKind::Bookmark) {
    bool done = false;
    uint64_t generation = 0;
    std::array<uint8_t, 16> id{};
    if (!bookmark_->read(0, bookmarkValue_, id, generation, done) || generation >= UINT64_MAX - 1) return failure();
    userGenerations_[size_t(kind)] = generation + 1;
  }
  return true;
}
bool AnnotationNativeSD::annotationSnapshotCurrent(AnnotationKind kind, uint64_t generation) const {
  if (size_t(kind) > 1 || !complete_[size_t(kind)] || !annotationAdmitted() ||
      generation != userGenerations_[size_t(kind)])
    return false;
  storage::Revision actual;
  return const_cast<AnnotationNativeSD*>(this)->fingerprint(kind, actual) && actual == generations_[size_t(kind)].after;
}
bool AnnotationNativeSD::archive(std::string_view input) {
  reader::IdentityClaim value;
  if (!initialize() || !reader::IdentityClaimCodec::decode(input, value) || value.scope != binding_.scope ||
      value.source != binding_.source)
    return failure();
  const auto kind = static_cast<AnnotationKind>(value.kind);
  claim_.reset();
  if (!paths(claimPaths_, "claim", kind, &value.nativeId)) return false;
  claim_.emplace(claimPaths_.views(),
                 reader::IdentityArchiveKey{binding_.scope, binding_.source, value.kind, value.nativeId}, admit, this);
  return claim_->put(input);
}
void AnnotationNativeSD::nativeKey(const std::array<uint8_t, 16>& id) {
  std::memcpy(nativeKey_.data(), "NP1:000000000000:", 17);
  for (size_t i = 0; i < 16; ++i) {
    nativeKey_[17 + i * 2] = hex[id[i] >> 4];
    nativeKey_[18 + i * 2] = hex[id[i] & 15];
  }
  nativeKey_[49] = 0;
}
bool AnnotationNativeSD::uuid(std::string_view key, std::array<uint8_t, 16>& id) const {
  id.fill(0);
  if (key.size() != 49 || !key.starts_with("NP1:000000000000:")) return false;
  for (size_t i = 0; i < 16; ++i) {
    int a = nibble(key[17 + i * 2]), b = nibble(key[18 + i * 2]);
    if (a < 0 || b < 0) return false;
    id[i] = uint8_t(a * 16 + b);
  }
  return identified(id);
}
bool AnnotationNativeSD::present(AnnotationKind kind, const std::array<uint8_t, 16>& wanted, bool& found) {
  found = false;
  if (!annotationAdmitted()) return false;
  if (kind == AnnotationKind::Highlight) {
    nativeKey(wanted);
    return clipping_->contains(nativeKey_.data(), found);
  }
  for (size_t ordinal = 0;; ++ordinal) {
    std::array<uint8_t, 16> id;
    uint64_t generation = 0;
    bool done = false;
    if (!bookmark_->read(ordinal, bookmarkValue_, id, generation, done)) return false;
    if (done) return true;
    if (id == wanted) {
      if (found) return failure();
      found = true;
    }
  }
}
bool AnnotationNativeSD::wireKey(AnnotationRow& row) {
  if (row.datetime.size() != 19 || row.start.empty()) return false;
  // Native structural locators are ASCII. Retained remote keys remain opaque;
  // unknown encodings with no supplied key cannot authorize deletion.
  if (row.key.size() == 32) {
    for (auto c : row.key)
      if (nibble(c) < 0) return false;
    return true;
  }
  for (auto c : row.start)
    if (uint8_t(c) > 127) return false;
#if defined(SIMULATOR) && defined(__APPLE__)
  CC_MD5_CTX context;
  CC_MD5_Init(&context);
  for (auto part : {row.datetime, std::string_view("|"), row.start}) CC_MD5_Update(&context, part.data(), part.size());
  unsigned char digest[16];
  CC_MD5_Final(digest, &context);
#elif defined(SIMULATOR)
  MD5_CTX context;
  MD5_Init(&context);
  for (auto part : {row.datetime, std::string_view("|"), row.start}) MD5_Update(&context, part.data(), part.size());
  unsigned char digest[16];
  MD5_Final(digest, &context);
#else
  mbedtls_md5_context context;
  mbedtls_md5_init(&context);
  bool ok = mbedtls_md5_starts(&context) == 0;
  for (auto part : {row.datetime, std::string_view("|"), row.start})
    ok = ok && mbedtls_md5_update(&context, reinterpret_cast<const unsigned char*>(part.data()), part.size()) == 0;
  unsigned char digest[16];
  ok = ok && mbedtls_md5_finish(&context, digest) == 0;
  mbedtls_md5_free(&context);
  if (!ok) return false;
#endif
  for (size_t i = 0; i < 16; ++i) {
    protocolKey_[2 * i] = hex[digest[i] >> 4];
    protocolKey_[2 * i + 1] = hex[digest[i] & 15];
  }
  protocolKey_[32] = 0;
  row.key = {protocolKey_.data(), 32};
  return true;
}
bool AnnotationNativeSD::captureRow(AnnotationKind kind, const std::array<uint8_t, 16>& id) {
  if (!replica(kind, id)) return false;
  AnnotationReplicaInfo info;
  const auto status = replica_->load(info);
  if (status == AnnotationReplicaLoad::Ready)
    return info.state != AnnotationReplicaState::Preparing && index_->ensure(id);
  if (status != AnnotationReplicaLoad::Missing) return failure();
  claim_.reset();
  if (!paths(claimPaths_, "claim", kind, &id)) return false;
  claim_.emplace(
      claimPaths_.views(),
      reader::IdentityArchiveKey{binding_.scope, binding_.source, static_cast<reader::IdentityKind>(kind), id}, admit,
      this);
  reader::IdentityClaim claim;
  const auto ownership = claim_->load(claim);
  if (ownership == reader::IdentityArchiveLoad::Missing) return true;  // foreign/unbound native rows remain local
  if (ownership != reader::IdentityArchiveLoad::Ready) return failure();
  row_ = {};
  row_.nativeId = id;
  row_.origin = AnnotationOrigin::Native;
  auto& row = row_.change.row;
  if (kind == AnnotationKind::Bookmark) {
    if (!timestamp(bookmarkValue_.timestamp, date_.data(), date_.size()) ||
        !locator_.nativeBookmark(bookmarkValue_, native_, 4001))
      return true;
    row.datetime = date_.data();
    row.start = native_;
    row.title = {bookmarkValue_.snippet, strnlen(bookmarkValue_.snippet, sizeof(bookmarkValue_.snippet))};
  } else {
    if (!timestamp(clippingValue_.timestamp, date_.data(), date_.size()) ||
        !locator_.nativeHighlight(clippingValue_, native_, native_ + 4001, 4001))
      return true;
    row.datetime = date_.data();
    row.start = native_;
    row.end = native_ + 4001;
    row.text = passage_;
    row.format = "xpointer";
    row.chapter = {clippingValue_.chapterTitle,
                   strnlen(clippingValue_.chapterTitle, sizeof(clippingValue_.chapterTitle))};
  }
  if (!wireKey(row) || !replica_->createNative(row_, userGenerations_[size_t(kind)]) || !index_->ensure(id))
    return failure();
  return true;
}
bool AnnotationNativeSD::capture(AnnotationKind kind) {
  if (!inventory(kind) || !locator_.bind(binding_.path, cache_.data(), admit, this)) return false;
  struct Release {
    AnnotationLocator& locator;
    ~Release() { locator.release(); }
  } release{locator_};
  for (size_t ordinal = 0;; ++ordinal) {
    std::array<uint8_t, 16> id{};
    bool done = false;
    if (kind == AnnotationKind::Bookmark) {
      uint64_t generation = 0;
      if (!bookmark_->read(ordinal, bookmarkValue_, id, generation, done)) return false;
    } else {
      std::string_view key;
      if (!clipping_->read(ordinal, clippingValue_, passage_, key, done)) return false;
      if (!done && !uuid(key, id)) continue;
    }
    if (done) break;
    if (!annotationAdmitted() || (identified(id) && !captureRow(kind, id))) return failure();
  }
  uint32_t count = 0;
  const auto status = index_->load(count);
  if (status == AnnotationIndexLoad::Missing) {
    count_ = 0;
    return true;
  }
  if (status != AnnotationIndexLoad::Ready) return failure();
  count_ = count;
  return true;
}
bool AnnotationNativeSD::load(size_t ordinal, AnnotationReplicaInfo& info, bool& done) {
  std::array<uint8_t, 16> id{};
  if (!index_->at(ordinal, id, done)) return false;
  if (done) return true;
  if (!replica(kind_, id) || replica_->load(info) != AnnotationReplicaLoad::Ready) return failure();
  const auto* record = replica_->row();
  if (!record) return failure();
  row_ = *record;
  return true;
}
bool AnnotationNativeSD::snapshot(AnnotationKind kind, const storage::JournalEntry&, AnnotationSnapshot& output) {
  output = {};
  if (size_t(kind) > 1 || !observe(kind) || !capture(kind)) return failure();
  kind_ = kind;
  // Both kinds share the same admission flags. Any unresolved mapping withholds
  // complete keys for both, while immutable captured outgoing rows still drain.
  uint32_t rows = 0, keys = 0;
  complete_[size_t(kind)] = true;
  for (uint32_t ordinal = 0; ordinal < count_; ++ordinal) {
    AnnotationReplicaInfo info;
    bool done = false, exists = false;
    if (!load(ordinal, info, done) || done || !present(kind, row_.nativeId, exists)) return failure();
    if (info.state == AnnotationReplicaState::Preparing || info.state == AnnotationReplicaState::Rejected)
      complete_[size_t(kind)] = false;
    if (row_.change.op == AnnotationOp::Delete || info.state == AnnotationReplicaState::Retired) continue;
    if (!exists) {
      // Only an explicit native user generation or a scoped clipping tombstone
      // proves removal. An unexplained missing row never proves server deletion.
      if (kind == AnnotationKind::Bookmark && userGenerations_[1] > info.nativeGeneration) continue;
      if (kind == AnnotationKind::Highlight) {
        nativeKey(row_.nativeId);
        bool deleted = false;
        for (size_t i = 0;; ++i) {
          std::string_view key;
          bool end = false;
          if (!clipping_->deletion(i, key, end)) return false;
          if (end) break;
          if (key == nativeKey_.data()) deleted = true;
        }
        if (deleted) continue;
      }
      complete_[size_t(kind)] = false;
      continue;
    }
    if (!wireKey(row_.change.row)) {
      complete_[size_t(kind)] = false;
      continue;
    }
    ++keys;
    if (info.state == AnnotationReplicaState::Native) ++rows;
  }
  if (keys > LifecycleAnnotations::MaxKeys) return failure();
  output.state.nativeGeneration = userGenerations_[size_t(kind)];
  output.state.rows = rows;
  output.state.keys = keys;
  output.state.flags = uint8_t(28U | (binding_.enabled ? 1U : 0U) | (binding_.legacyEnabled ? 2U : 0U) |
                               (generations_[size_t(kind)].known ? 32U : 0U));
  output.rows = &rows_;
  output.keys = &keys_;
  rows_.ordinal = rows_.next = keys_.ordinal = keys_.next = 0;
  return annotationAdmitted();
}
const AnnotationRecord* AnnotationNativeSD::Rows::at(size_t position) {
  if (position == 0) ordinal = next = 0;
  if (position != next) return nullptr;
  while (ordinal < owner.count_) {
    AnnotationReplicaInfo info;
    bool done = false, exists = false;
    if (!owner.load(ordinal++, info, done) || done || !owner.present(owner.kind_, owner.row_.nativeId, exists))
      return nullptr;
    if (exists && info.state == AnnotationReplicaState::Native && owner.row_.change.op != AnnotationOp::Delete &&
        owner.wireKey(owner.row_.change.row)) {
      ++next;
      return &owner.row_;
    }
  }
  return nullptr;
}
const AnnotationKey* AnnotationNativeSD::Keys::at(size_t position) {
  if (position == 0) ordinal = next = 0;
  if (position != next) return nullptr;
  while (ordinal < owner.count_) {
    AnnotationReplicaInfo info;
    bool done = false, exists = false;
    if (!owner.load(ordinal++, info, done) || done || !owner.present(owner.kind_, owner.row_.nativeId, exists))
      return nullptr;
    if (exists && info.state != AnnotationReplicaState::Retired && owner.row_.change.op != AnnotationOp::Delete &&
        owner.wireKey(owner.row_.change.row)) {
      key = {owner.row_.change.row.key, owner.row_.change.row.datetime};
      ++next;
      return &key;
    }
  }
  return nullptr;
}
bool AnnotationNativeSD::resolve(AnnotationKind kind, const AnnotationChange& incoming,
                                 std::array<uint8_t, 16>& output) {
  output.fill(0);
  if (!initialize() || !inventory(kind)) return false;
  uint32_t count = 0;
  const auto status = index_->load(count);
  if (status == AnnotationIndexLoad::Missing) return true;
  if (status != AnnotationIndexLoad::Ready) return failure();
  // The pending reply borrows record_. Resolution uses the other phase buffer;
  // project() switches back only after the immutable intent is published there.
  for (uint32_t i = 0; i < count; ++i) {
    std::array<uint8_t, 16> id;
    bool done = false;
    if (!index_->at(i, id, done) || done || !paths(replicaPaths_, "replica", kind, &id)) return false;
    replica_.reset();
    replica_.emplace(replicaPaths_.views(),
                     AnnotationReplicaKey{binding_.scope, binding_.source, kind, id, binding_.document}, native_,
                     capacity_, admit, this);
    AnnotationReplicaInfo info;
    auto loaded = replica_->load(info);
    if (loaded == AnnotationReplicaLoad::Unreadable && !Storage.exists(replicaPaths_.current.data()) &&
        Storage.exists(replicaPaths_.backup.data())) {
      NativeAnnotationLedgerValue proof;
      storage::Revision actual;
      if (!ledger(kind) || ledger_->load(proof) != NativeAnnotationLedgerLoad::Ready || !restoreNative(kind, proof) ||
          !fingerprint(kind, actual) || (actual != proof.before && actual != proof.after) ||
          !replica_->recover(actual, actual))
        return failure();
      loaded = replica_->load(info);
    }
    if (loaded != AnnotationReplicaLoad::Ready) return failure();
    const auto* current = replica_->row();
    if (!current) return false;
    if (LifecycleAnnotations::matches(current->change.row, incoming.row)) {
      if (identified(output) && output != id) return failure();
      output = id;
    }
  }
  return annotationAdmitted();
}
AnnotationProjection& AnnotationNativeSD::projection(AnnotationKind kind) {
  return kind == AnnotationKind::Bookmark ? static_cast<AnnotationProjection&>(bookmarks_)
                                          : static_cast<AnnotationProjection&>(highlights_);
}
bool AnnotationNativeSD::issue(std::array<uint8_t, 16>& id) {
  id.fill(0);
  if (!initialize() || !issuer_) return false;
  for (unsigned attempt = 0; attempt < 8; ++attempt) {
    if (!annotationAdmitted() || !issuer_(context_, id) || !identified(id)) return failure();
    bool collision = false;
    for (auto kind : {AnnotationKind::Highlight, AnnotationKind::Bookmark}) {
      bool exists = false;
      if (!present(kind, id, exists) || !paths(replicaPaths_, "replica", kind, &id)) return false;
      collision = collision || exists || Storage.exists(replicaPaths_.current.data()) ||
                  Storage.exists(replicaPaths_.backup.data());
    }
    if (!collision) return true;
  }
  id.fill(0);
  return failure();
}
bool AnnotationNativeSD::Projection::project(const AnnotationRecord& record, uint64_t generation, bool& applied) {
  return owner.project(kind, record, generation, applied);
}
bool AnnotationNativeSD::Projection::projectionReceipt(const AnnotationRecord& intent, AnnotationRow& row) {
  return owner.receipt(kind, intent, row);
}
bool AnnotationNativeSD::barrier(void* p, const char* path) {
  auto& owner = *static_cast<AnnotationNativeSD*>(p);
  return owner.annotationAdmitted() && owner.barrier_ && owner.barrier_(owner.context_, path);
}
bool AnnotationNativeSD::prepared(void* p, const char* current, const char* staging) {
  auto& o = *static_cast<AnnotationNativeSD*>(p);
  if (!o.annotationAdmitted() || !o.file_.fingerprint(staging, o.after_)) return false;
  storage::Revision actual{};
  if (Storage.exists(current) && !o.file_.fingerprint(current, actual)) return false;
  if (actual != o.before_) return false;
  if (o.cleanup_) {
    if (!o.ledger_->prepare(o.row_.nativeId, o.generations_[size_t(o.kind_)].generation, o.before_, o.after_, true))
      return false;
  } else if (!o.replica_->prepare(o.row_, o.projectionGeneration_, o.before_, o.after_) ||
             !o.ledger_->prepare(o.row_.nativeId, o.generations_[size_t(o.kind_)].generation, o.before_, o.after_))
    return false;
  o.prepared_ = true;
  return true;
}
bool AnnotationNativeSD::project(AnnotationKind kind, const AnnotationRecord& intent, uint64_t generation,
                                 bool& applied) {
  applied = false;
  kind_ = kind;
  if (!initialize() || !observe(kind) || generation != userGenerations_[size_t(kind)] ||
      !replica(kind, intent.nativeId))
    return failure();
  AnnotationReplicaInfo info;
  auto status = replica_->load(info);
  if (status != AnnotationReplicaLoad::Missing && status != AnnotationReplicaLoad::Ready) return failure();
  if (status == AnnotationReplicaLoad::Missing) {
    bool exists = false;
    if (!present(kind, intent.nativeId, exists) || exists) return failure();
  }
  row_ = intent;
  if (status == AnnotationReplicaLoad::Ready) {
    const auto* existing = replica_->row();
    if (!existing) return false;
    prior_ = existing->change.row;
    const bool repeated = info.state == AnnotationReplicaState::Applied && existing->change.op == intent.change.op &&
                          prior_.serverId == intent.change.row.serverId && prior_.version == intent.change.row.version;
    if (prior_.serverId == intent.change.row.serverId && intent.change.row.version < prior_.version) return failure();
    if (info.state == AnnotationReplicaState::Preparing) {
      // Replaying the durable intent may safely rebuild exactly the same stage.
      if (info.before != before_) return failure();
    }
    if (intent.change.op != AnnotationOp::Delete) {
      row_.change.row = existing->change.row;
      if (!LifecycleAnnotations::merge(kind, row_.change.row, intent.change.row, true)) return failure();
      if (kind == AnnotationKind::Bookmark && (intent.change.row.fields & Title))
        row_.change.row.title = intent.change.row.title;
      if (((intent.change.row.fields & Date) && intent.change.row.datetime != prior_.datetime) ||
          ((intent.change.row.fields & Start) && intent.change.row.start != prior_.start))
        row_.change.row.key = {};
    }
    if (repeated) {
      if (!same(prior_, row_.change.row) || !inventory(kind) || !index_->ensure(intent.nativeId)) return failure();
      applied = true;
      return true;
    }
  } else if (intent.change.op != AnnotationOp::Delete &&
             !LifecycleAnnotations::merge(kind, row_.change.row, intent.change.row, false)) {
    return replica_->reject(intent, generation) && inventory(kind) && index_->ensure(intent.nativeId);
  }
  row_.origin = AnnotationOrigin::Remote;
  row_.applied = row_.verified = false;
  if (!locator_.bind(binding_.path, cache_.data(), admit, this)) return false;
  bool supported = true;
  if (intent.change.op != AnnotationOp::Delete) {
    if (kind == AnnotationKind::Bookmark) {
      bookmarkValue_ = {};
      supported = locator_.bookmark(row_.change.row.start, bookmarkValue_);
      bookmarkValue_.timestamp = nativeTimestamp(row_.change.row.datetime);
      bounded(bookmarkValue_.chapterTitle, sizeof(bookmarkValue_.chapterTitle), row_.change.row.chapter);
      bounded(bookmarkValue_.snippet, sizeof(bookmarkValue_.snippet), row_.change.row.note);
    } else {
      clippingValue_ = {};
      supported = row_.change.row.text.size() <= CLIPPING_TEXT_MAX && row_.change.row.format == "xpointer" &&
                  locator_.highlight(row_.change.row.start, row_.change.row.end, clippingValue_);
      clippingValue_.timestamp = nativeTimestamp(row_.change.row.datetime);
      bounded(clippingValue_.chapterTitle, sizeof(clippingValue_.chapterTitle), row_.change.row.chapter);
      clippingValue_.scoped = clippingValue_.uploaded = true;
    }
  }
  locator_.release();
  if (!supported) return replica_->reject(row_, generation) && inventory(kind) && index_->ensure(intent.nativeId);
  if (!ledger(kind) || !fingerprint(kind, before_)) return failure();
  projectionGeneration_ = generation;
  prepared_ = false;
  cleanup_ = false;
  if (!applyNative(kind, intent, generation) || !fingerprint(kind, after_)) return failure();
  if (!prepared_) {
    if (intent.change.op != AnnotationOp::Delete || after_ != before_ ||
        !replica_->prepare(row_, generation, before_, after_) ||
        !ledger_->prepare(intent.nativeId, generations_[size_t(kind)].generation, before_, after_))
      return failure();
  }
  if (!replica_->markApplied(after_) ||
      !ledger_->finish(intent.nativeId, generations_[size_t(kind)].generation, after_) || !inventory(kind) ||
      !index_->ensure(intent.nativeId))
    return failure();
  generations_[size_t(kind)].after = after_;
  generations_[size_t(kind)].before = after_;
  generations_[size_t(kind)].pending = false;
  bookmark_.reset();
  clipping_.reset();
  applied = true;
  return annotationAdmitted();
}
bool AnnotationNativeSD::applyNative(AnnotationKind kind, const AnnotationRecord& intent, uint64_t generation) {
  const NativeProjectionHooks hooks{this, admit, prepared, barrier};
  if (kind == AnnotationKind::Bookmark) {
    NativeBookmarkFile::Patch patch;
    patch.value = bookmarkValue_;
    patch.id = intent.nativeId;
    patch.nativeGeneration = generation - 1;
    patch.deleted = intent.change.op == AnnotationOp::Delete;
    return bookmark_->apply(patch, hooks);
  } else {
    nativeKey(intent.nativeId);
    NativeClippingFile::Patch patch;
    patch.value = clippingValue_;
    patch.key = nativeKey_.data();
    patch.text = row_.change.row.text;
    patch.deleted = intent.change.op == AnnotationOp::Delete;
    return clipping_->apply(patch, hooks);
  }
}
bool AnnotationNativeSD::receipt(AnnotationKind kind, const AnnotationRecord& intent, AnnotationRow& output) {
  if (!annotationAdmitted() || !replica(kind, intent.nativeId)) return false;
  AnnotationReplicaInfo info;
  if (replica_->load(info) != AnnotationReplicaLoad::Ready || info.state != AnnotationReplicaState::Applied)
    return failure();
  const auto* record = replica_->row();
  if (!record || record->change.row.serverId != intent.change.row.serverId ||
      record->change.row.version != intent.change.row.version)
    return failure();
  output = record->change.row;
  return true;
}
bool AnnotationNativeSD::retire(const std::array<uint8_t, 16>& id) {
  kind_ = AnnotationKind::Highlight;
  if (!initialize() || !ledger(kind_) || !fingerprint(kind_, before_)) return false;
  row_ = {};
  row_.nativeId = id;
  nativeKey(id);
  prepared_ = false;
  cleanup_ = true;
  const bool ok = clipping_->retireDeletion(nativeKey_.data(), {this, admit, prepared, barrier});
  cleanup_ = false;
  if (!ok || !fingerprint(kind_, after_)) return failure();
  if (prepared_ &&
      (!ledger_->finish(id, generations_[0].generation, after_) || !replica(kind_, id) || !replica_->retireKnown()))
    return failure();
  if (!prepared_ && after_ != before_) return failure();
  generations_[0].before = generations_[0].after = after_;
  generations_[0].pending = false;
  clipping_.reset();
  return true;
}
bool AnnotationNativeSD::known(const AnnotationSpoolBinding& binding) {
  if (binding.scope != binding_.scope || binding.source != binding_.source || !initialize()) return failure();
  // Only a previously known, current complete-key capture can have sent this
  // local deletion. First sync and stale captures retain native queues.
  if (generations_[0].known && annotationSnapshotCurrent(AnnotationKind::Highlight, userGenerations_[0])) {
    if (!inventory(AnnotationKind::Highlight)) return false;
    uint32_t count = 0;
    const auto status = index_->load(count);
    if (status != AnnotationIndexLoad::Ready && status != AnnotationIndexLoad::Missing) return failure();
    for (uint32_t ordinal = 0; ordinal < count; ++ordinal) {
      std::array<uint8_t, 16> id;
      bool done = false, exists = false;
      if (!index_->at(ordinal, id, done) || done || !replica(AnnotationKind::Highlight, id)) return false;
      AnnotationReplicaInfo info;
      if (replica_->load(info) != AnnotationReplicaLoad::Ready) return false;
      if (info.state == AnnotationReplicaState::Preparing || info.state == AnnotationReplicaState::Rejected)
        return failure();
      if (!present(AnnotationKind::Highlight, id, exists)) return false;
      if (!exists) {
        if (!retire(id) || !initialize()) return false;
      }
    }
  }
  for (auto kind : {AnnotationKind::Highlight, AnnotationKind::Bookmark})
    if (!ledger(kind) || !ledger_->markKnown()) return false;
  return annotationAdmitted();
}
}  // namespace booksync::server
