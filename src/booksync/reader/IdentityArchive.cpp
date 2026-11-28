// SPDX-License-Identifier: GPL-3.0-or-later
#include "IdentityArchive.h"

#include <Logging.h>

namespace booksync::reader {
namespace {
bool failure() {
  LOG_ERR("BUI", "Native identity provenance retained without archival proof");
  return false;
}
bool text(std::string_view value) { return !value.empty() && value.size() <= 128 && value.find('\0') == value.npos; }
}  // namespace
bool IdentityArchive::storageAdmitted() const { return admission_ && admission_(context_); }
bool IdentityArchive::disjoint(std::string_view value) const {
  const auto a = reinterpret_cast<uintptr_t>(frame_.data()), b = reinterpret_cast<uintptr_t>(value.data());
  return value.empty() || (a <= b ? b - a >= frame_.size() : a - b >= value.size());
}
bool IdentityArchive::validKey() const {
  bool identified = false;
  for (auto byte : key_.nativeId) identified = identified || byte;
  return storage::FilePublish::pathsValid(paths_) && storage::valid(key_.source) && text(key_.scope.server) &&
         text(key_.scope.account) && uint8_t(key_.kind) <= uint8_t(IdentityKind::Bookmark) && identified &&
         disjoint(key_.scope.server) && disjoint(key_.scope.account);
}
bool IdentityArchive::matches(const IdentityClaim& value) const {
  return value.scope == key_.scope && value.source == key_.source && value.kind == key_.kind &&
         value.nativeId == key_.nativeId;
}
bool IdentityArchive::validate(FsFile& file) {
  const auto bytes = file.fileSize();
  if (!validKey() || !storageAdmitted() || bytes < IdentityClaimCodec::Header || bytes > frame_.size() ||
      file.read(frame_.data(), bytes) != static_cast<int>(bytes) ||
      !IdentityClaimCodec::decode({frame_.data(), bytes}, decoded_))
    return false;
  if (!matches(decoded_) || (!expected_.empty() && std::string_view(frame_.data(), bytes) != expected_)) {
    conflict_ = true;
    return false;
  }
  char extra = 0;
  return file.read(&extra, 1) == 0 && storageAdmitted();
}
bool IdentityArchive::validator(FsFile& file, void* context) {
  return static_cast<IdentityArchive*>(context)->validate(file);
}
IdentityArchiveLoad IdentityArchive::load(IdentityClaim& output) {
  output = {};
  expected_ = {};
  conflict_ = false;
  if (!validKey() || !storageAdmitted()) return IdentityArchiveLoad::Unreadable;
  if (!Storage.exists(paths_.current) && !Storage.exists(paths_.backup)) return IdentityArchiveLoad::Missing;
  storage::FilePublish publication(paths_, validator, this);
  if (!publication.confirm() || !storageAdmitted())
    return conflict_ ? IdentityArchiveLoad::Conflict : IdentityArchiveLoad::Unreadable;
  output = decoded_;
  return IdentityArchiveLoad::Ready;
}
bool IdentityArchive::put(std::string_view encodedClaim) {
  if (!validKey() || !storageAdmitted() || !disjoint(encodedClaim) ||
      !IdentityClaimCodec::decode(encodedClaim, decoded_) || !matches(decoded_))
    return failure();
  expected_ = encodedClaim;
  struct ClearExpected {
    std::string_view& view;
    ~ClearExpected() { view = {}; }
  } clear{expected_};
  storage::FilePublish publication(paths_, validator, this);
  if (Storage.exists(paths_.current) || Storage.exists(paths_.backup)) {
    if (!Storage.exists(paths_.current) && !storage::FilePublish::restoreBackup(paths_, validator, this))
      return failure();
    return (publication.confirm() && storageAdmitted()) || failure();
  }
  return (publication.begin(encodedClaim.size()) && publication.write(encodedClaim.data(), encodedClaim.size()) &&
          storageAdmitted() && publication.finishNew() && publication.confirm() && storageAdmitted()) ||
         failure();
}
}  // namespace booksync::reader
