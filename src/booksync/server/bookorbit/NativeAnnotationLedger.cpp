// SPDX-License-Identifier: GPL-3.0-or-later
#include "NativeAnnotationLedger.h"

#include <Logging.h>

#include <cstring>

namespace booksync::server {
namespace {
uint32_t checksum(std::string_view value) {
  uint32_t sum = 2166136261U;
  for (uint8_t byte : value) sum = (sum ^ byte) * 16777619U;
  return sum;
}
uint64_t get(const char* p, size_t count) {
  uint64_t value = 0;
  for (size_t i = 0; i < count; ++i) value |= uint64_t(uint8_t(p[i])) << (8 * i);
  return value;
}
void put(char* p, uint64_t value, size_t count) {
  for (size_t i = 0; i < count; ++i) p[i] = char(value >> (8 * i));
}
bool identified(const std::array<uint8_t, 16>& id) {
  for (auto byte : id)
    if (byte) return true;
  return false;
}
bool text(std::string_view value) { return !value.empty() && value.size() <= 128 && value.find('\0') == value.npos; }
bool failure() {
  LOG_ERR("BNL", "Native annotation generation retained without proof");
  return false;
}
}  // namespace
bool NativeAnnotationLedger::storageAdmitted() const { return admission_ && admission_(context_); }
bool NativeAnnotationLedger::validKey() const {
  if (!storage::FilePublish::pathsValid(paths_) || !storage::valid(key_.source) || !text(key_.scope.server) ||
      !text(key_.scope.account) || !text(key_.document) || uint8_t(key_.kind) > uint8_t(AnnotationKind::Bookmark))
    return false;
  const auto a = reinterpret_cast<uintptr_t>(frame_.data());
  for (auto part : {key_.scope.server, key_.scope.account, key_.document}) {
    const auto b = reinterpret_cast<uintptr_t>(part.data());
    if (a <= b ? b - a < frame_.size() : a - b < part.size()) return false;
  }
  return true;
}
bool NativeAnnotationLedger::validValue(const NativeAnnotationLedgerValue& value) const {
  return value.generation && value.generation != UINT64_MAX &&
         (value.pending ? identified(value.target) : value.before == value.after) &&
         (!value.retireDeletion || identified(value.target));
}
bool NativeAnnotationLedger::validate(FsFile& file) {
  const auto size = file.fileSize();
  if (!validKey() || !storageAdmitted() || size < Header || size > frame_.size() ||
      file.read(frame_.data(), size) != static_cast<int>(size))
    return false;
  const auto* h = frame_.data();
  if (std::string_view(h, 4) != "BNL1" || get(h + 4, 4) != size || get(h + 8, 4) != checksum({h + 12, size - 12}) ||
      (uint8_t(h[12]) & ~7U) || get(h + 172, 4))
    return false;
  if (uint8_t(h[13]) != uint8_t(key_.kind) || std::memcmp(h + 28, key_.source.book.bytes.data(), 16) ||
      std::memcmp(h + 44, key_.source.edition.bytes.data(), 16) ||
      std::memcmp(h + 60, key_.source.revision.bytes.data(), 32)) {
    conflict_ = true;
    return false;
  }
  size_t at = Header, lengthAt = 14;
  for (auto part : {key_.scope.server, key_.scope.account, key_.document}) {
    if (get(h + lengthAt, 2) != part.size() || at + part.size() > size ||
        std::string_view(h + at, part.size()) != part) {
      conflict_ = true;
      return false;
    }
    at += part.size();
    lengthAt += 2;
  }
  if (at != size) return false;
  value_ = {};
  value_.pending = h[12] & 1;
  value_.known = h[12] & 2;
  value_.retireDeletion = h[12] & 4;
  value_.generation = get(h + 20, 8);
  std::memcpy(value_.before.bytes.data(), h + 92, 32);
  std::memcpy(value_.after.bytes.data(), h + 124, 32);
  std::memcpy(value_.target.data(), h + 156, 16);
  char extra = 0;
  return validValue(value_) && file.read(&extra, 1) == 0 && storageAdmitted() &&
         (!recovering_ || !value_.pending || recoveryHash_ == value_.before || recoveryHash_ == value_.after);
}
bool NativeAnnotationLedger::validator(FsFile& file, void* context) {
  return static_cast<NativeAnnotationLedger*>(context)->validate(file);
}
NativeAnnotationLedgerLoad NativeAnnotationLedger::load(NativeAnnotationLedgerValue& output) {
  conflict_ = false;
  if (!validKey() || !storageAdmitted()) return NativeAnnotationLedgerLoad::Unreadable;
  if (!Storage.exists(paths_.current) && !Storage.exists(paths_.backup)) return NativeAnnotationLedgerLoad::Missing;
  storage::FilePublish publication(paths_, validator, this);
  if (!publication.confirm() || !storageAdmitted())
    return conflict_ ? NativeAnnotationLedgerLoad::Conflict : NativeAnnotationLedgerLoad::Unreadable;
  output = value_;
  return NativeAnnotationLedgerLoad::Ready;
}
bool NativeAnnotationLedger::save(NativeAnnotationLedgerValue next, bool createOnly) {
  if (!validKey() || !storageAdmitted() || !validValue(next)) return failure();
  const auto bytes = Header + key_.scope.server.size() + key_.scope.account.size() + key_.document.size();
  storage::FilePublish publication(paths_, validator, this);
  // Full validation in begin() may reuse the member frame. Build the new
  // bounded metadata afterward; next is a small by-value snapshot.
  if (!publication.begin(bytes)) return failure();
  frame_.fill(0);
  auto* h = frame_.data();
  std::memcpy(h, "BNL1", 4);
  put(h + 4, bytes, 4);
  h[12] = char(next.pending | next.known << 1 | next.retireDeletion << 2);
  h[13] = char(key_.kind);
  put(h + 14, key_.scope.server.size(), 2);
  put(h + 16, key_.scope.account.size(), 2);
  put(h + 18, key_.document.size(), 2);
  put(h + 20, next.generation, 8);
  std::memcpy(h + 28, key_.source.book.bytes.data(), 16);
  std::memcpy(h + 44, key_.source.edition.bytes.data(), 16);
  std::memcpy(h + 60, key_.source.revision.bytes.data(), 32);
  std::memcpy(h + 92, next.before.bytes.data(), 32);
  std::memcpy(h + 124, next.after.bytes.data(), 32);
  std::memcpy(h + 156, next.target.data(), 16);
  size_t at = Header;
  for (auto part : {key_.scope.server, key_.scope.account, key_.document}) {
    std::memcpy(h + at, part.data(), part.size());
    at += part.size();
  }
  put(h + 8, checksum({h + 12, bytes - 12}), 4);
  if (!publication.write(h, bytes) || !storageAdmitted() ||
      !(createOnly ? publication.finishNew() : publication.finish()))
    return failure();
  return load(value_) == NativeAnnotationLedgerLoad::Ready;
}
bool NativeAnnotationLedger::observe(const storage::Revision& actual, NativeAnnotationLedgerValue& output) {
  NativeAnnotationLedgerValue value;
  const auto status = load(value);
  if (status == NativeAnnotationLedgerLoad::Missing) {
    value.generation = 1;
    value.before = value.after = actual;
    if (!save(value, true)) return false;
  } else if (status != NativeAnnotationLedgerLoad::Ready || value.pending) {
    return failure();
  } else if (value.after != actual) {
    if (value.generation >= UINT64_MAX - 1) return failure();
    ++value.generation;
    value.before = value.after = actual;
    value.target.fill(0);
    value.retireDeletion = false;
    if (!save(value)) return false;
  }
  output = value;
  return true;
}
bool NativeAnnotationLedger::prepare(const std::array<uint8_t, 16>& id, uint64_t generation,
                                     const storage::Revision& before, const storage::Revision& after,
                                     bool retireDeletion) {
  NativeAnnotationLedgerValue value;
  if (!identified(id) || load(value) != NativeAnnotationLedgerLoad::Ready || generation != value.generation)
    return failure();
  if (value.pending)
    return (id == value.target && before == value.before && after == value.after &&
            retireDeletion == value.retireDeletion) ||
           failure();
  if (value.after != before) return failure();
  value.pending = true;
  value.retireDeletion = retireDeletion;
  value.target = id;
  value.before = before;
  value.after = after;
  return save(value);
}
bool NativeAnnotationLedger::finish(const std::array<uint8_t, 16>& id, uint64_t generation,
                                    const storage::Revision& actual) {
  NativeAnnotationLedgerValue value;
  if (!identified(id) || load(value) != NativeAnnotationLedgerLoad::Ready || id != value.target ||
      generation != value.generation || actual != value.after)
    return failure();
  if (!value.pending) return true;
  value.pending = false;
  value.before = value.after;
  return save(value);
}
bool NativeAnnotationLedger::markKnown() {
  NativeAnnotationLedgerValue value;
  if (load(value) != NativeAnnotationLedgerLoad::Ready || value.pending) return failure();
  if (value.known) return true;
  value.known = true;
  return save(value);
}
bool NativeAnnotationLedger::recover(const storage::Revision& actual) {
  if (!validKey() || !storageAdmitted()) return failure();
  if (!Storage.exists(paths_.current)) {
    recoveryHash_ = actual;
    recovering_ = true;
    const bool restored = storage::FilePublish::restoreBackup(paths_, validator, this);
    recovering_ = false;
    if (!restored) return failure();
  }
  NativeAnnotationLedgerValue value;
  return (load(value) == NativeAnnotationLedgerLoad::Ready &&
          (!value.pending || actual == value.before || actual == value.after)) ||
         failure();
}
}  // namespace booksync::server
