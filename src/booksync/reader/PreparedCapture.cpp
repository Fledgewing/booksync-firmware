// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreparedCapture.h"

#include <Logging.h>

#include <cstdio>
#include <cstring>

#include "booksync/storage/SourceFile.h"
namespace booksync::reader {
namespace {
uint32_t checksum(std::string_view value) {
  uint32_t n = 2166136261u;
  for (uint8_t byte : value) n = (n ^ byte) * 16777619u;
  return n;
}
uint32_t get(const char* p) {
  uint32_t n = 0;
  for (unsigned i = 0; i < 4; ++i) n |= uint32_t(uint8_t(p[i])) << (8 * i);
  return n;
}
void put(char* p, uint32_t value) {
  for (unsigned i = 0; i < 4; ++i) p[i] = char(value >> (8 * i));
}
}  // namespace
bool PreparedCapture::route() {
  if (scope_.server.empty() || scope_.account.empty() || path_.empty()) return false;
  storage::Revision digest;
  if (!storage::SourceFile::lookupDigest({scope_.server, scope_.account, path_}, digest)) return false;
  constexpr char hex[] = "0123456789abcdef";
  char key[65]{};
  for (size_t i = 0; i < digest.bytes.size(); ++i) {
    key[i * 2] = hex[digest.bytes[i] >> 4];
    key[i * 2 + 1] = hex[digest.bytes[i] & 15];
  }
  std::snprintf(paths_[0].data(), paths_[0].size(), "/.booksync/binding-%s.record", key);
  for (size_t i = 1; i < 3; ++i)
    std::snprintf(paths_[i].data(), paths_[i].size(), "%s%s", paths_[0].data(), i == 1 ? ".tmp" : ".bak");
  return true;
}
bool PreparedCapture::matches(std::string_view payload, OpenCapture& opened) const {
  return Capture::decodeOpen(payload, opened) && opened.bound && opened.binding.scope == scope_ && opened.path == path_;
}
bool PreparedCapture::validate(FsFile& file, void* context) {
  auto& self = *static_cast<PreparedCapture*>(context);
  const auto size = file.fileSize();
  if (size < 12 || size > self.bytes_.size() || file.read(self.bytes_.data(), size) != int(size)) return false;
  const auto* data = self.bytes_.data();
  OpenCapture opened;
  if (std::memcmp(data, "BPC1", 4) || get(data + 4) != size - 12 || get(data + 8) != checksum({data + 12, size - 12}) ||
      !self.matches({data + 12, size - 12}, opened))
    return false;
  self.size_ = size;
  return true;
}
bool PreparedCapture::load(OpenCapture& opened) {
  opened = {};
  if (!route()) return false;
  const auto selected = storage::FilePublish::select(paths(), validate, this);
  if (selected == storage::PublishedFile::Missing) return false;
  if (selected == storage::PublishedFile::Unreadable ||
      (Storage.exists(paths_[0].data()) && selected != storage::PublishedFile::Current)) {
    LOG_ERR("BSC", "Prepared capture unavailable; retained");
    return false;
  }
  return matches({bytes_.data() + 12, size_ - 12}, opened);
}
bool PreparedCapture::save(std::string_view payload) {
  OpenCapture opened;
  const auto a = reinterpret_cast<uintptr_t>(bytes_.data()), b = reinterpret_cast<uintptr_t>(payload.data());
  if (payload.size() > bytes_.size() - 12 || !matches(payload, opened) || !route() ||
      (a <= b ? b - a < bytes_.size() : a - b < payload.size()))
    return false;
  storage::FilePublish writer(paths(), validate, this);
  char header[12];
  std::memcpy(header, "BPC1", 4);
  put(header + 4, payload.size());
  put(header + 8, checksum(payload));
  if (!writer.begin(12 + payload.size()) || !writer.write(header, 12) ||
      !writer.write(payload.data(), payload.size()) || (!writer.finish() && !writer.confirm())) {
    LOG_ERR("BSC", "Prepared capture publication incomplete");
    return false;
  }
  return true;
}
}  // namespace booksync::reader
