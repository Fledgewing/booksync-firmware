#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>
constexpr int O_RDONLY = 0;
constexpr int O_WRONLY = 1;
constexpr int O_CREAT = 2;
constexpr int O_TRUNC = 4;
constexpr int O_RDWR = 8;
struct PowerCut {};
struct FakeCard {
  std::map<std::string, std::string> files, disk;
  std::map<std::string, uint32_t> modificationTimes;
  std::vector<std::string> events;
  int stop = -1, fail = -1, readOnlyAt = -1;
  int cutWrite = -1, prefix = 0, writes = 0;
  bool readOnly = false, full = false, eager = false, dead = false, present = true;
  int handles = 0, maxHandles = 0, readers = 0, maxReaders = 0;
  bool oneReader = false, caseInsensitive = false;
  std::string key(const char* path) const {
    std::string value(path);
    if (caseInsensitive)
      for (auto& c : value)
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return value;
  }
  // Opt-in listable directories; existing tests keep "/.booksync" only.
  std::set<std::string> directories;
  size_t reportedSize = 0;
  uint64_t capacityBytes = 1024ull * 1024 * 1024;
  // Optional counters let large catalog models measure real I/O without keeping
  // millions of fault events. Existing fault tests retain their original mode.
  bool recordEvents = true;
  uint64_t bytesRead = 0, bytesWritten = 0, opens = 0, syncs = 0, usageScans = 0, lookups = 0;
  bool event(const std::string& name) {
    if (name == "read") ++readCalls;
    if (name == "open") ++opens;
    if (name == "file-sync:before" || name == "fs-sync:before") ++syncs;
    if (!recordEvents) return true;
    events.push_back(name);
    const int n = static_cast<int>(events.size()) - 1;
    if (n == readOnlyAt) readOnly = true;
    if (n == stop) {
      dead = true;
      throw PowerCut{};
    }
    return n != fail;
  }
  uint64_t readCalls = 0;
  void metadata() {
    if (eager) disk = files;
  }
  void restart() {
    files = disk;
    stop = fail = cutWrite = readOnlyAt = -1;
    dead = false;
    handles = readers = 0;
    events.clear();
  }
};
inline FakeCard card;
class HalFile {
  std::string path;
  bool opened = false, reader = false, iteratorFailed_ = false;
  size_t offset = 0;

 public:
  HalFile() = default;
  explicit HalFile(std::string p, bool reading = true) : path(std::move(p)), opened(true), reader(reading) {
    if (reader) card.maxReaders = std::max(card.maxReaders, ++card.readers);
    ++card.handles;
    card.maxHandles = std::max(card.maxHandles, card.handles);
  }
  HalFile(HalFile&& other) noexcept { *this = std::move(other); }
  HalFile& operator=(HalFile&& other) noexcept {
    path = std::move(other.path);
    opened = std::exchange(other.opened, false);
    offset = other.offset;
    reader = other.reader;
    iteratorFailed_ = other.iteratorFailed_;
    return *this;
  }
  explicit operator bool() const { return opened; }
  size_t write(const void* data, size_t size) {
    if (!card.event("write:before") || card.readOnly) return 0;
    const bool cut = card.writes++ == card.cutWrite;
    const size_t n = cut ? static_cast<size_t>(card.prefix) : (card.full ? size / 2 : size);
    auto& bytes = card.files[path];
    if (offset + n > bytes.size()) bytes.resize(offset + n);
    if (n) std::memcpy(bytes.data() + offset, data, n);
    offset += n;
    card.bytesWritten += n;
    if (card.eager) card.disk = card.files;
    if (cut) {
      card.dead = true;
      throw PowerCut{};
    }
    if (!card.event("write:after")) return 0;
    return n;
  }
  void flush() {}
  bool sync() {
    if (card.dead) return false;
    if (!card.event("file-sync:before") || card.readOnly || card.full) return false;
    card.disk[path] = card.files[path];
    return card.event("file-sync:after");
  }
  bool close() {
    if (!opened) return true;
    opened = false;
    if (card.dead) return false;
    --card.handles;
    if (reader) --card.readers;
    return card.event("close");
  }
  int read(void* data, size_t size) {
    if (!card.event("read")) return -1;
    const auto& bytes = card.files.at(path);
    size = std::min(size, bytes.size() - offset);
    bytes.copy(static_cast<char*>(data), size, offset);
    offset += size;
    card.bytesRead += size;
    return static_cast<int>(size);
  }
  struct DirectoryPosition {
    size_t offset = 0;
  };
  size_t position() const { return offset; }
  DirectoryPosition directoryPosition() const { return {offset}; }
  bool seekDirectoryPosition(DirectoryPosition saved) { return seekSet(saved.offset); }
  bool isDirectory() const { return opened && (path == "/.booksync" || card.directories.count(path)); }
  HalFile openNextFile() {
    if (!isDirectory()) return {};
    if (!card.event("directory-next")) {
      iteratorFailed_ = true;
      return {};
    }
    size_t at = 0;
    const auto prefix = path + "/";
    for (const auto& item : card.files) {
      if (item.first.rfind(prefix, 0) || item.first.find('/', prefix.size()) != std::string::npos) continue;
      if (at++ == offset) {
        ++offset;
        return HalFile(item.first);
      }
    }
    return {};
  }
  bool allocationFailed() const { return false; }
  bool iterationFailed() const { return iteratorFailed_; }
  size_t getName(char* out, size_t capacity) {
    if (!capacity) return 0;
    const auto at = path.find_last_of('/');
    const auto name = path.substr(at == std::string::npos ? 0 : at + 1);
    const auto n = std::min(name.size(), capacity - 1);
    memcpy(out, name.data(), n);
    out[n] = 0;
    return n;
  }
  bool seekSet(size_t position) {
    if (!card.event("seek") || position > fileSize()) return false;
    offset = position;
    return true;
  }
  int available() const { return opened ? int(fileSize() - offset) : 0; }
  uint32_t modificationTime() {
    const auto saved = card.modificationTimes.find(path);
    return saved == card.modificationTimes.end() ? 0 : saved->second;
  }
  size_t fileSize() const { return card.reportedSize ? card.reportedSize : card.files.at(path).size(); }
};
using FsFile = HalFile;
class HalStorage {
 public:
  bool ready() const { return card.present; }
  uint64_t totalBytes() const { return card.present ? card.capacityBytes : 0; }
  uint64_t usedBytes() const {
    ++card.usageScans;
    return card.full ? card.capacityBytes : 0;
  }
  bool mkdir(const char*) { return true; }
  bool ensureDirectoryExists(const char* path) {
    return card.event(std::string("mkdir:") + path) && !card.readOnly && !card.full;
  }
  bool exists(const char* path) {
    ++card.lookups;
    return card.files.count(card.key(path)) || card.directories.count(card.key(path));
  }
  FsFile open(const char* path, int flags = O_RDONLY) {
    const auto normalized = card.key(path);
    path = normalized.c_str();
    if (!card.event("open") || (card.oneReader && !(flags & (O_WRONLY | O_RDWR)) && card.readers)) return {};
    if (flags & (O_WRONLY | O_RDWR)) {
      if (card.readOnly || card.full) return {};
      if (flags & O_TRUNC)
        card.files[path].clear();
      else if (!exists(path) && !(flags & O_CREAT))
        return {};
      card.files.try_emplace(path);
      card.metadata();
    } else if (!exists(path) && !(std::string(path) == "/.booksync" &&
                                  std::any_of(card.files.begin(), card.files.end(), [](const auto& item) {
                                    return item.first.rfind("/.booksync/", 0) == 0;
                                  })))
      return {};
    return FsFile(path, !(flags & (O_WRONLY | O_RDWR)));
  }
  bool openFileForRead(const char*, const char* path, HalFile& file) {
    file = open(path, O_RDONLY);
    return bool(file);
  }
  bool openFileForRead(const char* tag, const std::string& path, HalFile& file) {
    return openFileForRead(tag, path.c_str(), file);
  }
  bool openFileForWrite(const char*, const char* path, HalFile& file) {
    file = open(path, O_WRONLY | O_CREAT | O_TRUNC);
    return bool(file);
  }
  bool remove(const char* path) {
    if (!card.event("remove:before") || card.readOnly) return false;
    card.files.erase(card.key(path));
    card.metadata();
    return card.event("remove:after");
  }
  bool rename(const char* from, const char* to) {
    if (!card.event("rename:before") || card.readOnly || !exists(from) || exists(to)) return false;
    const auto source = card.key(from), target = card.key(to);
    card.files[target] = card.files.at(source);
    card.files.erase(source);
    card.metadata();
    return card.event("rename:after");
  }
  bool syncFilesystem() {
    if (card.dead) return false;
    if (!card.event("fs-sync:before") || card.readOnly) return false;
    card.disk = card.files;
    return card.event("fs-sync:after");
  }
};
inline HalStorage Storage;
