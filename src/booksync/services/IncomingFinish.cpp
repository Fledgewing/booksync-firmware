// SPDX-License-Identifier: GPL-3.0-or-later
#include <Logging.h>

#include <cstring>
#ifdef SIMULATOR
#include <cstdio>
#include <cstdlib>
#endif

#include "Finish.h"
namespace booksync {
namespace {
IncomingCompletionPort incoming = nullptr;
constexpr size_t Header = 52;
uint32_t get(const char* p) {
  return uint8_t(p[0]) | uint32_t(uint8_t(p[1])) << 8 | uint32_t(uint8_t(p[2])) << 16 | uint32_t(uint8_t(p[3])) << 24;
}
void put(char* p, uint32_t v) {
  for (unsigned i = 0; i < 4; ++i) p[i] = char(v >> (8 * i));
}
bool valid(const CompletionPlan& p) {
  return !p.cache.empty() && p.cache.size() <= 128 && p.cache.front() == '/' && p.cache.find('\0') == p.cache.npos &&
         ((p.before == p.completed && p.beforeCount == p.afterCount) ||
          (!p.before && p.completed && p.beforeCount != UINT32_MAX && p.afterCount == p.beforeCount + 1) ||
          (p.before && !p.completed && p.afterCount == (p.beforeCount ? p.beforeCount - 1 : 0)) ||
          p.beforeCount == p.afterCount) &&
         ((!p.year && !p.month && !p.day) ||
          (p.year >= 2000 && p.year <= 9999 && p.month >= 1 && p.month <= 12 && p.day >= 1 && p.day <= 31));
}
uint32_t checksum(std::string_view bytes) {
  uint32_t sum = 2166136261u;
  for (uint8_t c : bytes) sum = (sum ^ c) * 16777619u;
  return sum;
}
void nativeCheckpoint(const char* stage) {
#ifdef SIMULATOR
  const auto* cut = std::getenv("BOOKSYNC_INCOMING_COMPLETION_CUT");
  if (cut && !std::strcmp(cut, stage)) {
    std::fflush(nullptr);
    std::_Exit(86);
  }
#else
  (void)stage;
#endif
}
bool fail() {
  LOG_ERR("BSF", "Incoming completion retained; recover before another completion or reset");
  return false;
}
}  // namespace
void bindIncomingCompletion(IncomingCompletionPort port) { incoming = port; }
bool observeIncomingCompletion(std::string_view path) { return incoming && incoming(path); }
bool IncomingFinish::decode(std::string_view bytes, CompletionPlan& p) {
  if (bytes.size() < Header || bytes.substr(0, 4) != "BCF1" || uint8_t(bytes[4]) > 1 || uint8_t(bytes[5]) > 1 ||
      uint8_t(bytes[10]) > 1 || bytes[11])
    return false;
  p = {};
  p.before = bytes[4];
  p.completed = bytes[5];
  p.year = uint8_t(bytes[6]) | uint16_t(uint8_t(bytes[7])) << 8;
  p.month = bytes[8];
  p.day = bytes[9];
  p.beforeCount = get(bytes.data() + 12);
  p.afterCount = get(bytes.data() + 16);
  std::memcpy(p.bookCounter.data(), bytes.data() + 20, 16);
  std::memcpy(p.globalCounter.data(), bytes.data() + 36, 16);
  p.cache = bytes.substr(Header);
  return valid(p);
}
bool IncomingFinish::validate(FsFile& file, void* raw) {
  auto& self = *static_cast<IncomingFinish*>(raw);
  self.loaded_ = file.fileSize();
  if (!self.scratch_ || self.capacity_ < MaxBytes || self.loaded_ < Header + 4 || self.loaded_ > MaxBytes ||
      file.read(self.validation_.data(), self.loaded_) != int(self.loaded_))
    return false;
  CompletionPlan plan;
  return (!self.expecting_ || get(self.validation_.data() + self.loaded_ - 4) == self.expected_) &&
         get(self.validation_.data() + self.loaded_ - 4) == checksum({self.validation_.data(), self.loaded_ - 4}) &&
         decode({self.validation_.data(), self.loaded_ - 4}, plan);
}
bool IncomingFinish::publish() {
  put(scratch_ + size_ - 4, checksum({scratch_, size_ - 4}));
  storage::FilePublish writer(paths_, validate, this);
  if (!writer.begin(size_) || !writer.write(scratch_, size_)) return false;
  expected_ = get(scratch_ + size_ - 4);
  if (writer.finish()) return true;
  expecting_ = true;
  const bool saved = writer.confirm();
  expecting_ = false;
  return saved;
}
bool IncomingFinish::recover() {
  using namespace storage;
  if (!scratch_ || capacity_ < MaxBytes) return fail();
  const auto selected = FilePublish::select(paths_, validate, this);
  if (selected == PublishedFile::Missing) return true;
  if (selected == PublishedFile::Unreadable ||
      (selected == PublishedFile::Backup &&
       (Storage.exists(paths_.current) || !FilePublish::restoreBackup(paths_, validate, this))))
    return fail();
  FilePublish stable(paths_, validate, this);
  if (!stable.confirm()) return fail();
  size_ = loaded_;
  std::memcpy(scratch_, validation_.data(), size_);
  CompletionPlan plan;
  if (!decode({scratch_, size_ - 4}, plan)) return fail();
  if (!scratch_[10]) return true;
  if (!native_.book(plan)) return fail();
  nativeCheckpoint("book");
  if (!native_.totals(plan)) return fail();
  nativeCheckpoint("totals");
  scratch_[10] = 0;
  return publish() || fail();
}
bool IncomingFinish::apply(const CompletionPlan& plan) {
  if (!valid(plan) || !recover()) return fail();
  auto* p = scratch_;
  std::memset(p, 0, Header);
  std::memcpy(p, "BCF1", 4);
  p[4] = plan.before;
  p[5] = plan.completed;
  p[6] = char(plan.year);
  p[7] = char(plan.year >> 8);
  p[8] = char(plan.month);
  p[9] = char(plan.day);
  p[10] = 1;  // Local write-ahead intent, never a lifecycle acknowledgement.
  put(p + 12, plan.beforeCount);
  put(p + 16, plan.afterCount);
  std::memcpy(p + 20, plan.bookCounter.data(), 16);
  std::memcpy(p + 36, plan.globalCounter.data(), 16);
  std::memcpy(p + Header, plan.cache.data(), plan.cache.size());
  size_ = Header + plan.cache.size() + 4;
  if (!publish()) return fail();
  return recover();
}
}  // namespace booksync
