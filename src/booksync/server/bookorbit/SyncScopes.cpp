// SPDX-License-Identifier: GPL-3.0-or-later
#include "SyncScopes.h"

#include <Logging.h>

#include <cstring>
namespace booksync::server {
namespace {
uint32_t checksum(const char* bytes) {
  uint32_t value = 2166136261u;
  for (unsigned i = 0; i < 72; ++i) value = (value ^ uint8_t(bytes[i])) * 16777619u;
  return value;
}
uint32_t get(const char* p) {
  uint32_t value = 0;
  for (unsigned i = 0; i < 4; ++i) value |= uint32_t(uint8_t(p[i])) << (8 * i);
  return value;
}
bool nonzero(const uint8_t* bytes, size_t size) {
  for (size_t i = 0; i < size; ++i)
    if (bytes[i]) return true;
  return false;
}
void token(const char* bytes, char kind, std::array<char, 35>& out) {
  static constexpr char hex[] = "0123456789abcdef";
  out[0] = kind;
  out[1] = '-';
  for (size_t i = 0; i < 16; ++i) {
    out[2 + i * 2] = hex[uint8_t(bytes[i]) >> 4];
    out[3 + i * 2] = hex[uint8_t(bytes[i]) & 15];
  }
  out[34] = 0;
}
}  // namespace
bool SyncScopes::validate(FsFile& file, void* raw) {
  auto& self = *static_cast<SyncScopes*>(raw);
  auto& b = self.bytes_;
  return file.fileSize() == b.size() && file.read(b.data(), b.size()) == static_cast<int>(b.size()) &&
         !std::memcmp(b.data(), "BSC3\1\0\0\0", 8) && !std::memcmp(b.data() + 8, self.lookup_.data(), 32) &&
         get(b.data() + 72) == checksum(b.data()) && nonzero(reinterpret_cast<const uint8_t*>(b.data() + 40), 16) &&
         nonzero(reinterpret_cast<const uint8_t*>(b.data() + 56), 16) && std::memcmp(b.data() + 40, b.data() + 56, 16);
}
bool SyncScopes::load(SyncScope& out) {
  if (!storage::FilePublish::validateCurrent(paths_, validate, this)) return false;
  token(bytes_.data() + 40, 's', out.server);
  token(bytes_.data() + 56, 'a', out.account);
  return true;
}
bool SyncScopes::select(const std::array<uint8_t, 32>& lookup, Entropy entropy, void* context, SyncScope& out) {
  out = {};
  if (!nonzero(lookup.data(), lookup.size())) {
    LOG_ERR("BSNS", "Scope lookup unavailable");
    return false;
  }
  lookup_ = lookup;
  if (load(out)) return true;
  if (!entropy || Storage.exists(paths_.current) || Storage.exists(paths_.backup)) {
    LOG_ERR("BSNS", "Scope authority unavailable; retained");
    return false;
  }
  bytes_.fill(0);
  std::memcpy(bytes_.data(), "BSC3\1", 5);
  std::memcpy(bytes_.data() + 8, lookup.data(), lookup.size());
  if (!entropy(reinterpret_cast<uint8_t*>(bytes_.data() + 40), 32, context) ||
      !nonzero(reinterpret_cast<const uint8_t*>(bytes_.data() + 40), 16) ||
      !nonzero(reinterpret_cast<const uint8_t*>(bytes_.data() + 56), 16)) {
    LOG_ERR("BSNS", "Scope entropy unavailable");
    return false;
  }
  for (const size_t start : {size_t(40), size_t(56)}) {
    bytes_[start + 6] = char((uint8_t(bytes_[start + 6]) & 15) | 64);
    bytes_[start + 8] = char((uint8_t(bytes_[start + 8]) & 63) | 128);
  }
  if (!std::memcmp(bytes_.data() + 40, bytes_.data() + 56, 16)) {
    LOG_ERR("BSNS", "Scope entropy repeated");
    return false;
  }
  const auto hash = checksum(bytes_.data());
  for (unsigned i = 0; i < 4; ++i) bytes_[72 + i] = char(hash >> (8 * i));
  storage::FilePublish writer(paths_, validate, this);
  if (!writer.begin(bytes_.size()) || !writer.write(bytes_.data(), bytes_.size()) ||
      (!writer.finishNew() && !writer.confirm()) || !load(out)) {
    LOG_ERR("BSNS", "Scope publication incomplete");
    return false;
  }
  return true;
}
}  // namespace booksync::server
