// SPDX-License-Identifier: GPL-3.0-or-later
#include "PhasePayload.h"

#include <Logging.h>

#include <cmath>
#include <cstdio>
namespace booksync::server {
namespace {
bool valid(std::string_view value) {
  for (size_t i = 0; i < value.size(); ++i) {
    const auto lead = uint8_t(value[i]);
    if (!lead) return false;
    if (lead < 0x80) continue;
    const unsigned extra = lead >= 0xc2 && lead <= 0xdf   ? 1
                           : lead >= 0xe0 && lead <= 0xef ? 2
                           : lead >= 0xf0 && lead <= 0xf4 ? 3
                                                          : 0;
    if (!extra || extra > value.size() - i - 1) return false;
    for (unsigned n = 0; n < extra; ++n) {
      const auto c = uint8_t(value[++i]);
      if (c < 0x80 || c > 0xbf ||
          (!n && ((lead == 0xe0 && c < 0xa0) || (lead == 0xed && c > 0x9f) || (lead == 0xf0 && c < 0x90) ||
                  (lead == 0xf4 && c > 0x8f))))
        return false;
    }
  }
  return true;
}
}  // namespace
void PhasePayload::close() {
  file_.close();
  writing_ = sealed_ = false;
  size_ = offset_ = 0;
}
bool PhasePayload::begin() {
  close();
  if (!permitted_ || !permitted_()) return false;
  file_ = Storage.open(Path, O_WRONLY | O_CREAT | O_TRUNC);
  writing_ = bool(file_);
  if (!writing_) LOG_ERR("BPH", "Cannot create phase request spool");
  return writing_;
}
bool PhasePayload::raw(std::string_view bytes) {
  if (!writing_ || !permitted_() || bytes.size() > Maximum - size_) {
    writing_ = false;
    return false;
  }
  if (!bytes.empty() && file_.write(bytes.data(), bytes.size()) != bytes.size()) {
    writing_ = false;
    LOG_ERR("BPH", "Phase request spool write failed");
    return false;
  }
  size_ += bytes.size();
  return true;
}
bool PhasePayload::text(std::string_view value) {
  if (!valid(value)) {
    writing_ = false;
    LOG_ERR("BPH", "Invalid phase request text");
    return false;
  }
  if (!raw("\"")) return false;
  constexpr char Hex[] = "0123456789abcdef";
  size_t start = 0;
  for (size_t i = 0; i < value.size(); ++i) {
    const auto c = uint8_t(value[i]);
    if (c >= 32 && c != '"' && c != '\\') continue;
    if (!raw(value.substr(start, i - start))) return false;
    if (c == '"' || c == '\\') {
      const char escaped[2] = {'\\', char(c)};
      if (!raw({escaped, 2})) return false;
    } else {
      const char escaped[6] = {'\\', 'u', '0', '0', Hex[c >> 4], Hex[c & 15]};
      if (!raw({escaped, 6})) return false;
    }
    start = i + 1;
  }
  return raw(value.substr(start)) && raw("\"");
}
bool PhasePayload::textField(std::string_view prefix, std::string_view value) { return raw(prefix) && text(value); }
bool PhasePayload::integerField(std::string_view prefix, uint64_t value) { return raw(prefix) && integer(value); }
bool PhasePayload::integer(uint64_t value) {
  char bytes[24];
  const int n = std::snprintf(bytes, sizeof(bytes), "%llu", static_cast<unsigned long long>(value));
  return n > 0 && size_t(n) < sizeof(bytes) && raw({bytes, size_t(n)});
}
bool PhasePayload::number(double value) {
  if (!std::isfinite(value)) {
    writing_ = false;
    return false;
  }
  char bytes[32];
  const int n = std::snprintf(bytes, sizeof(bytes), "%.17g", value);
  return n > 0 && size_t(n) < sizeof(bytes) && raw({bytes, size_t(n)});
}
bool PhasePayload::seal() {
  const bool allowed = writing_ && permitted_();
  const bool closed = file_.close();
  writing_ = false;
  sealed_ = allowed && closed && size_ != 0;
  if (!sealed_) LOG_ERR("BPH", "Phase request spool incomplete");
  return sealed_;
}
size_t PhasePayload::read(void* raw, size_t at, uint8_t* out, size_t count) {
  auto& self = *static_cast<PhasePayload*>(raw);
  if (!self.sealed_ || !self.permitted_() || at != self.offset_ || count > self.size_ - self.offset_) return 0;
  if (!self.file_) {
    if (at) return 0;
    self.file_ = Storage.open(Path, O_RDONLY);
    if (!self.file_ || self.file_.fileSize() != self.size_) {
      self.file_.close();
      return 0;
    }
  }
  const int n = self.file_.read(out, count);
  if (n < 0 || size_t(n) != count) {
    self.file_.close();
    return 0;
  }
  self.offset_ += count;
  if (self.offset_ == self.size_ && !self.file_.close()) return 0;
  return self.permitted_() ? count : 0;
}
}  // namespace booksync::server
