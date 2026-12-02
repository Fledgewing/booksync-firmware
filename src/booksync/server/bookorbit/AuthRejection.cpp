// SPDX-License-Identifier: GPL-3.0-or-later
#include "AuthRejection.h"

#include <Logging.h>

#include <cstdio>
#include <cstring>

#include "LiveAdapter.h"
#include "booksync/storage/SourceFile.h"
namespace booksync::server {
namespace {
uint32_t checksum(const char* p, size_t size) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < size; ++i) h = (h ^ uint8_t(p[i])) * 16777619u;
  return h;
}
}  // namespace
bool AuthRejection::validate(FsFile& file, void* raw) {
  auto& self = *static_cast<AuthRejection*>(raw);
  auto& bytes = self.validation_;
  if (file.fileSize() != bytes.size() || file.read(bytes.data(), bytes.size()) != int(bytes.size()) ||
      std::memcmp(bytes.data(), "BAR1", 4))
    return false;
  uint32_t sum = 0;
  for (unsigned i = 0; i < 4; ++i) sum |= uint32_t(uint8_t(bytes[36 + i])) << (8 * i);
  return sum == checksum(bytes.data(), 36);
}
bool AuthRejection::load(const HttpLogin& login, bool& blocked) {
  blocked = false;
  loaded_ = false;
  storage::Revision route, credential;
  if (!storage::SourceFile::lookupDigest({"sync auth rejection v1", login.origin.data(), login.user.data()}, route) ||
      !storage::SourceFile::lookupDigest(
          {"sync credential fingerprint v1", login.origin.data(), login.user.data(), login.secret.data(),
           login.authorizationUser.data(), login.authorizationSecret.data()},
          credential))
    return false;
  credential_ = credential.bytes;
  char key[65]{};
  constexpr char hex[] = "0123456789abcdef";
  for (size_t i = 0; i < 32; ++i) {
    key[2 * i] = hex[route.bytes[i] >> 4];
    key[2 * i + 1] = hex[route.bytes[i] & 15];
  }
  std::snprintf(paths_[0].data(), paths_[0].size(), "/.booksync/rejected-%s.sync", key);
  for (size_t i = 1; i < 3; ++i)
    std::snprintf(paths_[i].data(), paths_[i].size(), "%s%s", paths_[0].data(), i == 1 ? ".tmp" : ".bak");
  const auto selected = storage::FilePublish::select(paths(), validate, this);
  if (selected == storage::PublishedFile::Unreadable ||
      (selected == storage::PublishedFile::Backup && Storage.exists(paths_[0].data()))) {
    LOG_ERR("BSA", "Saved authentication rejection unreadable; transport refused");
    return false;
  }
  if (selected == storage::PublishedFile::Backup && !storage::FilePublish::restoreBackup(paths(), validate, this))
    return false;
  if (selected != storage::PublishedFile::Missing) {
    storage::FilePublish stable(paths(), validate, this);
    if (!stable.confirm()) return false;
  }
  loaded_ = true;
  if (selected != storage::PublishedFile::Missing)
    blocked_ = !std::memcmp(validation_.data() + 4, credential_.data(), 32);
  else
    blocked_ = false;
  blocked = blocked_;
  return true;
}
bool AuthRejection::reject() {
  if (!loaded_) return false;
  if (!Storage.exists("/.booksync") && !Storage.mkdir("/.booksync")) return false;
  std::memcpy(bytes_.data(), "BAR1", 4);
  std::memcpy(bytes_.data() + 4, credential_.data(), 32);
  const auto sum = checksum(bytes_.data(), 36);
  for (unsigned i = 0; i < 4; ++i) bytes_[36 + i] = char(sum >> (8 * i));
  storage::FilePublish writer(paths(), validate, this);
  if (!writer.begin(bytes_.size()) || !writer.write(bytes_.data(), bytes_.size())) return false;
  if (writer.finish()) return true;
  const bool ok = writer.confirm();
  if (!ok) LOG_ERR("BSA", "Authentication rejection remains pending durable storage");
  return ok && std::memcmp(validation_.data(), bytes_.data(), bytes_.size()) == 0;
}
}  // namespace booksync::server
