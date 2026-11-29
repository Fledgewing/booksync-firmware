// SPDX-License-Identifier: GPL-3.0-or-later
#include "SyncCheck.h"

#include <Logging.h>

#include <cstring>
namespace booksync::storage {
namespace {
uint64_t get(const char* p, unsigned count) {
  uint64_t n = 0;
  for (unsigned i = 0; i < count; ++i) n |= uint64_t(uint8_t(p[i])) << (8 * i);
  return n;
}
void put(char* p, uint64_t n, unsigned count) {
  for (unsigned i = 0; i < count; ++i) p[i] = char(n >> (8 * i));
}
uint32_t checksum(std::string_view value, uint32_t hash = 2166136261u) {
  for (uint8_t byte : value) hash = (hash ^ byte) * 16777619u;
  return hash;
}
bool scopeText(std::string_view value) {
  return !value.empty() && value.size() <= 128 && value.find('\0') == value.npos;
}
bool time(uint64_t utc) { return utc >= 946684800ULL && utc <= 4165516800ULL; }
}  // namespace
bool SyncCheck::validate(FsFile& file, void* raw) {
  auto& self = *static_cast<SyncCheck*>(raw);
  const auto size = file.fileSize();
  if (size < 24 || size > self.bytes_.size() || file.read(self.bytes_.data(), size) != int(size)) return false;
  const auto* p = self.bytes_.data();
  const auto server = get(p + 16, 2), account = get(p + 18, 2);
  if (std::memcmp(p, "BCK1\1\0\0\0", 8) || server > 128 || account > 128 || size != 24 + server + account ||
      !time(get(p + 8, 8)))
    return false;
  if (std::string_view(p + 24, server) != self.scope_.server ||
      std::string_view(p + 24 + server, account) != self.scope_.account ||
      get(p + 20, 4) != checksum({p + 24, size - 24}, checksum({p, 20})))
    return false;
  self.utc_ = get(p + 8, 8);
  return true;
}
bool SyncCheck::load(uint64_t& utc) {
  utc = 0;
  utc_ = 0;
  if (!scopeText(scope_.server) || !scopeText(scope_.account)) return false;
  const auto selected = FilePublish::select(paths_, validate, this);
  if (selected == PublishedFile::Missing) return true;
  if (selected == PublishedFile::Unreadable || (Storage.exists(paths_.current) && selected != PublishedFile::Current)) {
    LOG_ERR("BSCK", "Saved sync check unavailable; retained");
    return false;
  }
  utc = utc_;
  return true;
}
bool SyncCheck::save(uint64_t utc) {
  uint64_t prior;
  if (!time(utc) || !load(prior)) return false;
  char header[24]{};
  std::memcpy(header, "BCK1\1", 5);
  put(header + 8, utc, 8);
  put(header + 16, scope_.server.size(), 2);
  put(header + 18, scope_.account.size(), 2);
  auto sum = checksum({header, 20});
  sum = checksum(scope_.server, sum);
  sum = checksum(scope_.account, sum);
  put(header + 20, sum, 4);
  FilePublish writer(paths_, validate, this);
  if (!writer.begin(sizeof(header) + scope_.server.size() + scope_.account.size()) ||
      !writer.write(header, sizeof(header)) || !writer.write(scope_.server.data(), scope_.server.size()) ||
      !writer.write(scope_.account.data(), scope_.account.size()) || (!writer.finish() && !writer.confirm())) {
    LOG_ERR("BSCK", "Successful sync check timestamp was not saved");
    return false;
  }
  return true;
}
}  // namespace booksync::storage
