// SPDX-License-Identifier: GPL-3.0-or-later
#include "AnnotationReplica.h"

#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace booksync::server {
namespace {
constexpr uint32_t Seed = 2166136261U;
uint32_t sum(std::string_view bytes, uint32_t value = Seed) {
  for (uint8_t byte : bytes) value = (value ^ byte) * 16777619U;
  return value;
}
uint64_t get(const char* p, size_t count) {
  uint64_t value = 0;
  for (size_t i = 0; i < count; ++i) value |= uint64_t(uint8_t(p[i])) << (i * 8);
  return value;
}
void put(char* p, uint64_t value, size_t count) {
  for (size_t i = 0; i < count; ++i) p[i] = char(value >> (i * 8));
}
template <size_t N>
bool nonzero(const std::array<uint8_t, N>& bytes) {
  for (auto byte : bytes)
    if (byte) return true;
  return false;
}
bool text(std::string_view part) { return !part.empty() && part.size() <= 128 && part.find('\0') == part.npos; }
bool failure() {
  LOG_ERR("BNR", "Scoped native replica retained without application proof");
  return false;
}
bool same(const AnnotationRecord& a, const AnnotationRecord& b) {
  const auto &x = a.change.row, &y = b.change.row;
  return a.nativeId == b.nativeId && a.origin == b.origin && a.change.op == b.change.op && a.applied == b.applied &&
         a.verified == b.verified && x.serverId == y.serverId && x.version == y.version && x.datetime == y.datetime &&
         x.updated == y.updated && x.start == y.start && x.end == y.end && x.format == y.format &&
         x.drawer == y.drawer && x.color == y.color && x.text == y.text && x.note == y.note && x.chapter == y.chapter &&
         x.title == y.title && x.key == y.key && x.page == y.page && x.fields == y.fields &&
         x.pendingVerification == y.pendingVerification;
}
struct Measure {
  uint32_t checksum = Seed;
  size_t bytes = 0;
  static bool write(void* context, std::string_view bytes) {
    auto& self = *static_cast<Measure*>(context);
    self.checksum = sum(bytes, self.checksum);
    self.bytes += bytes.size();
    return true;
  }
};
bool write(void* context, std::string_view bytes) {
  return static_cast<storage::FilePublish*>(context)->write(bytes.data(), bytes.size());
}
}  // namespace
bool AnnotationReplica::storageAdmitted() const { return admission_ && admission_(context_); }
bool AnnotationReplica::disjoint(std::string_view value) const {
  const auto a = reinterpret_cast<uintptr_t>(scratch_), b = reinterpret_cast<uintptr_t>(value.data());
  return value.empty() || (a <= b ? b - a >= capacity_ : a - b >= value.size());
}
bool AnnotationReplica::validKey() const {
  return storage::FilePublish::pathsValid(paths_) && scratch_ && capacity_ >= AnnotationRecordCodec::MaxBytes &&
         text(key_.scope.server) && text(key_.scope.account) && text(key_.document) && storage::valid(key_.source) &&
         nonzero(key_.nativeId) && uint8_t(key_.kind) <= uint8_t(AnnotationKind::Bookmark) &&
         disjoint(key_.scope.server) && disjoint(key_.scope.account) && disjoint(key_.document);
}
bool AnnotationReplica::validRecord(const AnnotationRecord& row, bool native) const {
  return row.nativeId == key_.nativeId &&
         row.origin == (native ? AnnotationOrigin::Native : AnnotationOrigin::Remote) && !row.applied &&
         !row.verified && (native || row.change.row.serverId) && AnnotationRecordCodec::size(row);
}
bool AnnotationReplica::decodeRecord(FsFile& file, size_t bytes) {
  return bytes >= AnnotationRecordCodec::Header && bytes <= capacity_ &&
         file.read(scratch_, bytes) == static_cast<int>(bytes) &&
         AnnotationRecordCodec::decode({scratch_, bytes}, decoded_) && decoded_.nativeId == key_.nativeId &&
         !decoded_.applied && !decoded_.verified;
}
bool AnnotationReplica::validate(FsFile& file) {
  loaded_ = decodedLatest_ = false;
  if (!validKey() || !storageAdmitted() || file.read(header_.data(), Header) != int(Header)) return false;
  const auto* h = header_.data();
  const auto state = uint8_t(h[12]);
  if ((std::string_view(h, 4) != "BNR1" && std::string_view(h, 4) != "BNR2") || get(h + 4, 4) != file.fileSize() ||
      state > 4 || (state >= 3 && std::string_view(h, 4) != "BNR2") || get(h + 14, 2) || get(h + 182, 2))
    return false;
  if (uint8_t(h[13]) != uint8_t(key_.kind) || std::memcmp(h + 24, key_.nativeId.data(), 16) ||
      std::memcmp(h + 40, key_.source.book.bytes.data(), 16) ||
      std::memcmp(h + 56, key_.source.edition.bytes.data(), 16) ||
      std::memcmp(h + 72, key_.source.revision.bytes.data(), 32)) {
    conflict_ = true;
    return false;
  }
  info_ = {};
  info_.state = static_cast<AnnotationReplicaState>(state);
  info_.nativeGeneration = get(h + 16, 8);
  std::memcpy(info_.before.bytes.data(), h + 104, 32);
  std::memcpy(info_.after.bytes.data(), h + 136, 32);
  oldBytes_ = get(h + 174, 4);
  newBytes_ = get(h + 178, 4);
  info_.previous = oldBytes_ != 0;
  if (!info_.nativeGeneration || info_.nativeGeneration == UINT64_MAX ||
      (oldBytes_ && (oldBytes_ < AnnotationRecordCodec::Header || oldBytes_ > capacity_)) ||
      newBytes_ < AnnotationRecordCodec::Header || newBytes_ > capacity_ ||
      (info_.state == AnnotationReplicaState::Native &&
       (oldBytes_ || nonzero(info_.before.bytes) || nonzero(info_.after.bytes))))
    return false;
  auto checksum = sum({h + 12, Header - 12});
  size_t at = 168;
  for (const auto part : {key_.scope.server, key_.scope.account, key_.document}) {
    if (get(h + at, 2) != part.size() || file.read(transfer_.data(), part.size()) != int(part.size()) ||
        std::string_view(transfer_.data(), part.size()) != part) {
      conflict_ = true;
      return false;
    }
    checksum = sum({transfer_.data(), part.size()}, checksum);
    at += 2;
  }
  oldAt_ = file.position();
  if (oldBytes_) {
    if (!decodeRecord(file, oldBytes_) || !validRecord(decoded_, decoded_.origin == AnnotationOrigin::Native))
      return false;
    checksum = sum({scratch_, oldBytes_}, checksum);
  }
  newAt_ = file.position();
  if (!decodeRecord(file, newBytes_) || !validRecord(decoded_, info_.state == AnnotationReplicaState::Native ||
                                                                   (info_.state == AnnotationReplicaState::Retired &&
                                                                    decoded_.origin == AnnotationOrigin::Native)))
    return false;
  if (info_.state != AnnotationReplicaState::Native && info_.state != AnnotationReplicaState::Rejected &&
      info_.state != AnnotationReplicaState::Retired && !nonzero(info_.after.bytes) &&
      decoded_.change.op != AnnotationOp::Delete)
    return false;
  checksum = sum({scratch_, newBytes_}, checksum);
  char extra = 0;
  if (file.read(&extra, 1) != 0 || checksum != get(h + 8, 4) || !storageAdmitted()) return false;
  serverId_ = decoded_.change.row.serverId;
  version_ = decoded_.change.row.version;
  loaded_ = decodedLatest_ = true;
  return true;
}
bool AnnotationReplica::validator(FsFile& file, void* context) {
  return static_cast<AnnotationReplica*>(context)->validate(file);
}
AnnotationReplicaLoad AnnotationReplica::load(AnnotationReplicaInfo& info) {
  loaded_ = conflict_ = decodedLatest_ = false;
  if (!validKey() || !storageAdmitted()) return AnnotationReplicaLoad::Unreadable;
  if (!Storage.exists(paths_.current) && !Storage.exists(paths_.backup)) return AnnotationReplicaLoad::Missing;
  storage::FilePublish publication(paths_, validator, this);
  if (!publication.confirm() || !storageAdmitted()) {
    loaded_ = false;
    return conflict_ ? AnnotationReplicaLoad::Conflict : AnnotationReplicaLoad::Unreadable;
  }
  info = info_;
  return AnnotationReplicaLoad::Ready;
}
const AnnotationRecord* AnnotationReplica::row(bool previous) {
  if (!loaded_ || !storageAdmitted() || (previous && !oldBytes_)) return nullptr;
  auto file = Storage.open(paths_.current, O_RDONLY);
  if (!file) return nullptr;
  const bool ok = file.seekSet(previous ? oldAt_ : newAt_) && decodeRecord(file, previous ? oldBytes_ : newBytes_);
  const bool closed = file.close();
  if (!ok || !closed || !storageAdmitted()) {
    loaded_ = decodedLatest_ = false;
    return nullptr;
  }
  decodedLatest_ = !previous;
  return &decoded_;
}
bool AnnotationReplica::raw(const char* path, size_t offset, size_t count, AnnotationRecordSink sink) {
  if (!count) return true;
  auto file = Storage.open(path, O_RDONLY);
  if (!file) return false;
  bool ok = file.seekSet(offset);
  while (ok && count) {
    const auto amount = std::min(count, transfer_.size());
    ok = storageAdmitted() && file.read(transfer_.data(), amount) == static_cast<int>(amount) &&
         sink.write(sink.context, {transfer_.data(), amount});
    count -= amount;
  }
  const bool closed = file.close();
  return ok && closed;
}
bool AnnotationReplica::stageRow(const AnnotationRecord& next) {
  const auto bytes = AnnotationRecordCodec::size(next);
  const bool native = next.origin == AnnotationOrigin::Native;
  const int size = snprintf(preparedRow_.data(), preparedRow_.size(), "%s.row", paths_.current);
  if (size <= 0 || static_cast<size_t>(size) >= preparedRow_.size() || !storageAdmitted()) return false;
  auto file = Storage.open(preparedRow_.data(), O_WRONLY | O_CREAT | O_TRUNC);
  if (!file) return false;
  const auto sink = [](void* p, std::string_view value) {
    return value.empty() ||
           static_cast<FsFile*>(p)->write(reinterpret_cast<const uint8_t*>(value.data()), value.size()) == value.size();
  };
  const bool written = AnnotationRecordCodec::write(next, {&file, sink}, rowHeader_.data(), rowHeader_.size());
  const bool synced = file.sync();
  const bool closed = file.close();
  if (!written || !synced || !closed || !storageAdmitted()) return false;
  // This sibling is overwritten from retained input for every attempt. It is
  // never selected on restart and carries no independent source authority.
  // SD staging preserves borrowed canonical fields without another 32 KiB RAM
  // buffer or weakening FilePublish's full source/staging validators.
  file = Storage.open(preparedRow_.data(), O_RDONLY);
  if (!file) return false;
  const bool valid = file.fileSize() == bytes && decodeRecord(file, bytes) && validRecord(decoded_, native);
  const bool readClosed = file.close();
  return valid && readClosed && storageAdmitted();
}
bool AnnotationReplica::emit(bool replacement, size_t nextBytes, size_t previousAt, size_t previousBytes,
                             size_t wholeBytes, AnnotationRecordSink sink) {
  if (!replacement) return raw(paths_.current, Header, wholeBytes, sink);
  for (const auto part : {key_.scope.server, key_.scope.account, key_.document})
    if (!storageAdmitted() || !sink.write(sink.context, part)) return false;
  return raw(paths_.current, previousAt, previousBytes, sink) && storageAdmitted() &&
         raw(preparedRow_.data(), 0, nextBytes, sink);
}
bool AnnotationReplica::publish(const AnnotationRecord* next, AnnotationReplicaInfo info, bool createOnly) {
  const bool replacement = next != nullptr;
  const auto previousAt = newAt_,
             previousBytes = replacement && loaded_ && info.state != AnnotationReplicaState::Native ? newBytes_ : 0;
  const auto scopeBytes = key_.scope.server.size() + key_.scope.account.size() + key_.document.size();
  const auto nextBytes = next ? AnnotationRecordCodec::size(*next) : newBytes_;
  const auto oldBytes = replacement ? previousBytes : oldBytes_;
  const auto wholeBytes = scopeBytes + oldBytes + nextBytes;
  if (next && !stageRow(*next)) return failure();
  storage::FilePublish publication(paths_, validator, this);
  if (!publication.begin(Header + wholeBytes)) return failure();
  // begin() validates old authority and may reuse all decode storage. The new
  // canonical row is already on SD, and output metadata is built afterward.
  header_.fill(0);
  auto* h = header_.data();
  std::memcpy(h, "BNR2", 4);
  put(h + 4, Header + wholeBytes, 4);
  h[12] = char(info.state);
  h[13] = char(key_.kind);
  put(h + 16, info.nativeGeneration, 8);
  std::memcpy(h + 24, key_.nativeId.data(), 16);
  std::memcpy(h + 40, key_.source.book.bytes.data(), 16);
  std::memcpy(h + 56, key_.source.edition.bytes.data(), 16);
  std::memcpy(h + 72, key_.source.revision.bytes.data(), 32);
  std::memcpy(h + 104, info.before.bytes.data(), 32);
  std::memcpy(h + 136, info.after.bytes.data(), 32);
  put(h + 168, key_.scope.server.size(), 2);
  put(h + 170, key_.scope.account.size(), 2);
  put(h + 172, key_.document.size(), 2);
  put(h + 174, oldBytes, 4);
  put(h + 178, nextBytes, 4);
  Measure measured;
  Measure::write(&measured, {h + 12, Header - 12});
  if (!emit(replacement, nextBytes, previousAt, previousBytes, wholeBytes, {&measured, Measure::write}) ||
      measured.bytes != Header - 12 + wholeBytes)
    return failure();
  put(h + 8, measured.checksum, 4);
  const bool ok = publication.write(h, Header) &&
                  emit(replacement, nextBytes, previousAt, previousBytes, wholeBytes, {&publication, write}) &&
                  storageAdmitted() && (createOnly ? publication.finishNew() : publication.finish());
  if (!ok) {
    loaded_ = false;
    return failure();
  }
  AnnotationReplicaInfo published;
  return load(published) == AnnotationReplicaLoad::Ready;
}
bool AnnotationReplica::createNative(const AnnotationRecord& native, uint64_t generation) {
  if (!validKey() || !storageAdmitted() || !generation || generation == UINT64_MAX || !validRecord(native, true) ||
      Storage.exists(paths_.current) || Storage.exists(paths_.backup))
    return failure();
  loaded_ = false;
  AnnotationReplicaInfo info;
  info.nativeGeneration = generation;
  return publish(&native, info, true);
}
bool AnnotationReplica::inputLoad(const AnnotationRecord& next) {
  if (loaded_) return true;
  // Validation reuses scratch. Borrowed canonical values require an instance
  // already loaded under this same exclusive lease.
  const auto& row = next.change.row;
  for (auto part : {row.datetime, row.updated, row.start, row.end, row.format, row.drawer, row.color, row.text,
                    row.note, row.chapter, row.title, row.key})
    if (!disjoint(part)) return failure();
  AnnotationReplicaInfo current;
  const auto status = load(current);
  return (status == AnnotationReplicaLoad::Missing || status == AnnotationReplicaLoad::Ready) || failure();
}
bool AnnotationReplica::refreshNative(const AnnotationRecord& native, uint64_t generation) {
  if (!validKey() || !storageAdmitted() || !generation || generation == UINT64_MAX || !validRecord(native, true) ||
      !inputLoad(native))
    return failure();
  if (!loaded_) return createNative(native, generation);
  if (info_.state == AnnotationReplicaState::Preparing || generation < info_.nativeGeneration ||
      native.change.row.serverId != serverId_ || native.change.row.version != version_)
    return failure();
  if (info_.state == AnnotationReplicaState::Native && generation == info_.nativeGeneration && decodedLatest_ &&
      same(native, decoded_))
    return true;
  AnnotationReplicaInfo info;
  info.nativeGeneration = generation;
  return publish(&native, info, false);
}
bool AnnotationReplica::prepare(const AnnotationRecord& next, uint64_t generation, const storage::Revision& before,
                                const storage::Revision& after) {
  if (!validKey() || !storageAdmitted() || !generation || generation == UINT64_MAX ||
      (!nonzero(after.bytes) && next.change.op != AnnotationOp::Delete) || !validRecord(next, false))
    return failure();
  if (!inputLoad(next)) return false;
  if (loaded_) {
    if (generation < info_.nativeGeneration) return failure();
    if (info_.state == AnnotationReplicaState::Preparing) {
      // Compare without overwriting a borrowed replacement: preparing retries
      // use independently retained incoming bytes, not this scratch buffer.
      const auto& incoming = next.change.row;
      for (auto part :
           {incoming.datetime, incoming.updated, incoming.start, incoming.end, incoming.format, incoming.drawer,
            incoming.color, incoming.text, incoming.note, incoming.chapter, incoming.title, incoming.key})
        if (!disjoint(part) && !decodedLatest_) return failure();
      const auto* existing = decodedLatest_ ? &decoded_ : row();
      return (generation == info_.nativeGeneration && before == info_.before && after == info_.after && existing &&
              same(*existing, next)) ||
             failure();
    }
  }
  AnnotationReplicaInfo info;
  info.state = AnnotationReplicaState::Preparing;
  info.nativeGeneration = generation;
  info.before = before;
  info.after = after;
  return publish(&next, info, !loaded_);
}
bool AnnotationReplica::reject(const AnnotationRecord& next, uint64_t generation) {
  if (!validKey() || !storageAdmitted() || !generation || generation == UINT64_MAX ||
      next.change.op == AnnotationOp::Delete || !validRecord(next, false) || !inputLoad(next) ||
      (loaded_ && (info_.state == AnnotationReplicaState::Preparing || generation < info_.nativeGeneration)))
    return failure();
  AnnotationReplicaInfo info;
  info.state = AnnotationReplicaState::Rejected;
  info.nativeGeneration = generation;
  return publish(&next, info, !loaded_);
}
bool AnnotationReplica::retireKnown() {
  AnnotationReplicaInfo info;
  if (load(info) != AnnotationReplicaLoad::Ready || info.state == AnnotationReplicaState::Preparing ||
      info.state == AnnotationReplicaState::Rejected)
    return failure();
  if (info.state == AnnotationReplicaState::Retired) return true;
  info.state = AnnotationReplicaState::Retired;
  info.before = {};
  info.after = {};
  return publish(nullptr, info, false);
}
bool AnnotationReplica::markApplied(const storage::Revision& actualNativeHash) {
  AnnotationReplicaInfo info;
  if (load(info) != AnnotationReplicaLoad::Ready ||
      (info.state == AnnotationReplicaState::Native || info.state == AnnotationReplicaState::Rejected ||
       info.state == AnnotationReplicaState::Retired) ||
      actualNativeHash != info.after)
    return failure();
  if (info.state == AnnotationReplicaState::Applied) return true;
  info.state = AnnotationReplicaState::Applied;
  return publish(nullptr, info, false);
}
bool AnnotationReplica::recover(const storage::Revision& actualNativeHash,
                                const storage::Revision& expectedNativeHash) {
  if (!validKey() || !storageAdmitted() || actualNativeHash != expectedNativeHash) return failure();
  if (!Storage.exists(paths_.current) && !storage::FilePublish::restoreBackup(paths_, validator, this))
    return failure();
  AnnotationReplicaInfo info;
  return load(info) == AnnotationReplicaLoad::Ready;
}
}  // namespace booksync::server
