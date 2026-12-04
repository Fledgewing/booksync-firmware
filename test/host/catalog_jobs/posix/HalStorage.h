#pragma once
// Host benchmark disk: OS files, fixed descriptors; disk contents are not charged
// to the firmware application allocator. No STL containers in this backend.
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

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

 public:
  HalFile() = default;
  explicit HalFile(int f) : fd_(f) {}
  HalFile(HalFile&& f) noexcept : fd_(std::exchange(f.fd_, -1)) {}
  HalFile& operator=(HalFile&& f) noexcept {
    if (fd_ >= 0) ::close(fd_);
    fd_ = std::exchange(f.fd_, -1);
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
  bool close() { return fd_ < 0 || ::close(std::exchange(fd_, -1)) == 0; }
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
