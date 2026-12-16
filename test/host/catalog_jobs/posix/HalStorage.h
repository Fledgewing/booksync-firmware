#pragma once
// Host benchmark disk: OS files, fixed descriptors; disk contents are not charged
// to the firmware application allocator. No STL containers in this backend.
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>
struct DiskStats {
  uint64_t reads = 0, writes = 0, opens = 0, syncs = 0, lookups = 0;
};
inline DiskStats diskStats;
class HalFile {
  int fd_ = -1;
  DIR* directory_ = nullptr;
  char name_[96]{};
  bool iterationFailed_ = false;

 public:
  HalFile() = default;
  explicit HalFile(int f) : fd_(f) {}
  HalFile(HalFile&& f) noexcept { *this = std::move(f); }
  HalFile& operator=(HalFile&& f) noexcept {
    close();
    fd_ = std::exchange(f.fd_, -1);
    directory_ = std::exchange(f.directory_, nullptr);
    memcpy(name_, f.name_, sizeof(name_));
    iterationFailed_ = f.iterationFailed_;
    return *this;
  }
  explicit operator bool() const { return fd_ >= 0; }
  size_t write(const void* p, size_t n) {
    const auto k = ::write(fd_, p, n);
    if (k > 0) diskStats.writes += k;
    return k < 0 ? 0 : size_t(k);
  }
  int read(void* p, size_t n) {
    const auto k = ::read(fd_, p, n);
    if (k > 0) diskStats.reads += k;
    return int(k);
  }
  bool seekSet(size_t at) { return ::lseek(fd_, at, SEEK_SET) == off_t(at); }
  size_t position() { return size_t(::lseek(fd_, 0, SEEK_CUR)); }
  size_t fileSize() {
    struct stat s{};
    return ::fstat(fd_, &s) ? 0 : size_t(s.st_size);
  }
  uint64_t fileSize64() { return fileSize(); }
  bool sync() {
    ++diskStats.syncs;
    return fd_ >= 0 && ::fsync(fd_) == 0;
  }
  bool close() {
    const bool directory = !directory_ || ::closedir(std::exchange(directory_, nullptr)) == 0;
    const bool file = fd_ < 0 || ::close(std::exchange(fd_, -1)) == 0;
    return directory && file;
  }
  bool isDirectory() {
    struct stat state{};
    return fd_ >= 0 && !::fstat(fd_, &state) && S_ISDIR(state.st_mode);
  }
  bool iterationFailed() const { return iterationFailed_; }
  size_t getName(char* out, size_t capacity) {
    if (!capacity) return 0;
    const auto n = std::min(strlen(name_), capacity - 1);
    memcpy(out, name_, n);
    out[n] = 0;
    return n;
  }
  HalFile openNextFile() {
    if (!directory_) directory_ = ::fdopendir(::dup(fd_));
    if (!directory_) {
      iterationFailed_ = true;
      return {};
    }
    for (;;) {
      errno = 0;
      auto* entry = ::readdir(directory_);
      if (!entry) {
        iterationFailed_ = errno != 0;
        return {};
      }
      if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
      const int fd = ::openat(fd_, entry->d_name, O_RDONLY);
      if (fd < 0) {
        iterationFailed_ = true;
        return {};
      }
      HalFile result(fd);
      snprintf(result.name_, sizeof(result.name_), "%s", entry->d_name);
      return result;
    }
  }
  bool allocationFailed() const { return false; }
};
using FsFile = HalFile;
class HalStorage {
 public:
  inline static char root[256]{};
  static void setRoot(const char* path) { snprintf(root, sizeof(root), "%s", path); }
  static bool path(char* out, size_t cap, const char* value) {
    const int n = snprintf(out, cap, "%s%s", root, value);
    return n > 0 && size_t(n) < cap;
  }
  bool ready() const { return true; }
  bool exists(const char* p) {
    ++diskStats.lookups;
    char name[512];
    return path(name, sizeof(name), p) && ::access(name, F_OK) == 0;
  }
  bool mkdir(const char* p) {
    char name[512];
    return path(name, sizeof(name), p) && (::mkdir(name, 0700) == 0 || exists(p));
  }
  bool ensureDirectoryExists(const char* p) {
    char parent[256];
    const size_t size = strnlen(p, sizeof(parent));
    if (!size || size >= sizeof(parent) || p[0] != '/') return false;
    memcpy(parent, p, size + 1);
    for (size_t i = 1; i <= size; ++i) {
      if (parent[i] && parent[i] != '/') continue;
      const char saved = parent[i];
      parent[i] = 0;
      const bool made = mkdir(parent);
      parent[i] = saved;
      if (!made) return false;
    }
    return true;
  }

  FsFile open(const char* p, int flags = O_RDONLY) {
    char name[512];
    ++diskStats.opens;
    return path(name, sizeof(name), p) ? FsFile(::open(name, flags, 0600)) : FsFile{};
  }
  bool remove(const char* p) {
    char name[512];
    return path(name, sizeof(name), p) && ::unlink(name) == 0;
  }
  bool rename(const char* a, const char* b) {
    char from[512], to[512];
    return path(from, sizeof(from), a) && path(to, sizeof(to), b) && ::rename(from, to) == 0;
  }
  bool syncFilesystem() {
    ++diskStats.syncs;
    return true;
  }
};
inline HalStorage Storage;
