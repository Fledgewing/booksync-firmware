// SPDX-License-Identifier: GPL-3.0-or-later
#include "HalStorage.h"

#include <sys/file.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstring>
#include <utility>

#include "Logging.h"

namespace {
using booksync::posix::Operation;
thread_local booksync::posix::Fault fault = nullptr;
thread_local void* faultContext = nullptr;
int inject(Operation op, bool after, size_t& limit) {
  const int error = fault ? fault(op, after, limit, faultContext) : 0;
  if (error && !after) errno = error;
  return after ? 0 : error;
}
bool barrier(int fd, Operation op) {
  size_t unused = 0;
  for (;;) {
    const int rc = inject(op, false, unused) ? -1 : ::fsync(fd);
    if (!rc) {
      inject(op, true, unused);
      return true;
    }
    if (errno != EINTR) {
      LOG_ERR("POSIX", "Barrier failed: %d", errno);
      return false;
    }
  }
}
bool safeAncestor(int fd) {
  struct stat st{};
  return !::fstat(fd, &st) && (st.st_uid == 0 || st.st_uid == ::geteuid()) &&
         (!(st.st_mode & 022) || (st.st_mode & S_ISVTX));
}
int openDirectory(const char* path, bool privateRuntime = false) {
  // Walk from /, never follow a symlink in any component (including ancestors).
  if (!HalStorage::validPath(path)) {
    errno = EINVAL;
    return -1;
  }
  int fd = ::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  if (fd >= 0 && privateRuntime && !safeAncestor(fd)) {
    ::close(fd);
    errno = EACCES;
    return -1;
  }
  std::string value(path + 1);
  size_t start = 0;
  while (fd >= 0 && start < value.size()) {
    const size_t end = value.find('/', start);
    const auto part = value.substr(start, end - start);
    const int next = ::openat(fd, part.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    const int error = errno;
    ::close(fd);
    fd = next;
    if (fd >= 0 && privateRuntime && !safeAncestor(fd)) {
      ::close(fd);
      errno = EACCES;
      return -1;
    }
    errno = error;
    if (end == std::string::npos) break;
    start = end + 1;
  }
  return fd;
}
}  // namespace
namespace booksync::posix {
void setFault(Fault value, void* context) {
  fault = value;
  faultContext = context;
}
uint64_t monotonicMs64() {
  timespec t{};
  if (::clock_gettime(CLOCK_MONOTONIC, &t)) {
    LOG_ERR("POSIX", "Monotonic clock failed");
    return 0;
  }
  return uint64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}
uint32_t monotonicMs() { return static_cast<uint32_t>(monotonicMs64()); }
uint64_t wallClock() {
  timespec t{};
  if (::clock_gettime(CLOCK_REALTIME, &t) || t.tv_sec < 0) {
    LOG_ERR("POSIX", "Wall clock failed");
    return 0;
  }
  return t.tv_sec;
}
bool entropy(uint8_t* out, size_t size, void*) {
  if (!out || !size) return false;
  // Portable old-kernel fallback; no weak PRNG or clock-derived seed.
  const int fd = ::open("/dev/urandom", O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
  if (fd < 0) {
    LOG_ERR("POSIX", "Entropy open failed");
    return false;
  }
  size_t done = 0;
  while (done < size) {
    const auto n = ::read(fd, out + done, size - done);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) break;
    done += n;
  }
  const bool closed = ::close(fd) == 0;
  if (done != size || !closed) LOG_ERR("POSIX", "Entropy read/close failed");
  return done == size && closed;
}
ProcessLock::~ProcessLock() {
  if (fd_ >= 0) ::close(fd_);
}
bool ProcessLock::acquire(const char* path) {
  if (fd_ >= 0) {
    errno = EALREADY;
    return false;
  }
  const int dir = openDirectory(path, true);
  if (dir < 0) return false;
  struct stat st{};
  if (::fstat(dir, &st) || st.st_uid != ::geteuid() || (st.st_mode & 077) != 0) {
    ::close(dir);
    errno = EACCES;
    return false;
  }
  int fd = ::openat(dir, "owner.lock", O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0600);
  ::close(dir);
  if (fd < 0) return false;
  if (::fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != ::geteuid() || st.st_nlink != 1 || (st.st_mode & 077) ||
      ::flock(fd, LOCK_EX | LOCK_NB)) {
    ::close(fd);
    LOG_ERR("POSIX", "Process owner rejected");
    return false;
  }
  fd_ = fd;
  return true;
}
}  // namespace booksync::posix
HalStorage Storage;
HalFile::HalFile(int fd, const char* name, const HalStorage* owner) : owner_(owner), fd_(fd), name_(name) {
  generation_ = owner_ ? owner_->generation_ : 0;
  struct stat st{};
  if (::fstat(fd_, &st)) {
    close();
    return;
  }
  if (S_ISDIR(st.st_mode)) {
    directory_ = ::fdopendir(fd_);
    if (!directory_) {
      ::close(fd_);
      fd_ = -1;
    }
  }
}
HalFile::~HalFile() { close(); }
HalFile::HalFile(HalFile&& other) noexcept { *this = std::move(other); }
HalFile& HalFile::operator=(HalFile&& other) noexcept {
  if (this != &other) {
    close();
    owner_ = other.owner_;
    generation_ = other.generation_;
    fd_ = std::exchange(other.fd_, -1);
    directory_ = std::exchange(other.directory_, nullptr);
    name_ = std::move(other.name_);
    iterationFailed_ = other.iterationFailed_;
  }
  return *this;
}
bool HalFile::close() {
  if (fd_ < 0) return true;
  size_t unused = 0;
  const int injected = inject(Operation::Close, false, unused);
  // Never retry close(EINTR): Linux may already have released/reused this fd.
  const int rc = directory_ ? ::closedir(directory_) : ::close(fd_);
  fd_ = -1;
  directory_ = nullptr;
  if (injected || rc) {
    LOG_ERR("POSIX", "Close failed");
    return false;
  }
  inject(Operation::Close, true, unused);
  return true;
}
bool HalFile::accessible() const {
  if (!owner_) return true;
  if (generation_ != owner_->generation_) {
    errno = ENODEV;
    return false;
  }
  return owner_->ready();
}
int HalFile::read(void* bytes, size_t count) {
  if (!bytes && count) {
    errno = EINVAL;
    return -1;
  }
  if (!accessible()) return -1;
  if (count > INT_MAX) {
    errno = EINVAL;
    return -1;
  }
  size_t done = 0;
  while (done < count) {
    size_t limit = count - done;
    const ssize_t n = inject(Operation::Read, false, limit) ? -1 : ::read(fd_, static_cast<char*>(bytes) + done, limit);
    if (n < 0 && errno == EINTR) continue;
    if (n < 0) {
      LOG_ERR("POSIX", "Read failed: %d", errno);
      return -1;
    }
    if (!n) break;
    done += n;
    inject(Operation::Read, true, limit);
  }
  return static_cast<int>(done);
}
int HalFile::read() {
  uint8_t b;
  return read(&b, 1) == 1 ? b : -1;
}
size_t HalFile::write(const void* bytes, size_t count) {
  if (!bytes && count) {
    errno = EINVAL;
    return 0;
  }
  if (!accessible()) return 0;
  size_t done = 0;
  while (done < count) {
    size_t limit = count - done;
    const ssize_t n =
        inject(Operation::Write, false, limit) ? -1 : ::write(fd_, static_cast<const char*>(bytes) + done, limit);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) {
      if (!n) errno = EIO;
      LOG_ERR("POSIX", "Write failed: %d", errno);
      break;
    }
    done += n;
    inject(Operation::Write, true, limit);
  }
  return done;
}
bool HalFile::sync() {
  if (!accessible()) return false;
  return barrier(fd_, Operation::FileSync);
}
size_t HalFile::fileSize() const {
  struct stat s{};
  return ::fstat(fd_, &s) ? 0 : s.st_size;
}
size_t HalFile::position() const {
  const auto p = ::lseek(fd_, 0, SEEK_CUR);
  return p < 0 ? 0 : p;
}
bool HalFile::seekSet(size_t p) {
  if constexpr (sizeof(size_t) >= sizeof(off_t)) {
    if (p > static_cast<size_t>(INT64_MAX)) return false;
  }
  return ::lseek(fd_, static_cast<off_t>(p), SEEK_SET) >= 0;
}
bool HalFile::seekCur(int64_t p) { return ::lseek(fd_, p, SEEK_CUR) >= 0; }
int HalFile::available() const {
  return static_cast<int>(std::min<size_t>(INT_MAX, fileSize() - std::min(fileSize(), position())));
}
size_t HalFile::getName(char* out, size_t capacity) const {
  if (!capacity) return 0;
  const auto n = std::min(name_.size(), capacity - 1);
  memcpy(out, name_.data(), n);
  out[n] = 0;
  return n;
}
uint32_t HalFile::modificationTime() const {
  struct stat s{};
  // Match firmware's packed FAT date/time, not raw Unix seconds.
  if (::fstat(fd_, &s)) return 0;
  tm t{};
  if (!::localtime_r(&s.st_mtime, &t) || t.tm_year < 80 || t.tm_year > 207) return 0;
  return (uint32_t(t.tm_year - 80) << 25) | (t.tm_mon + 1) << 21 | t.tm_mday << 16 | t.tm_hour << 11 | t.tm_min << 5 |
         t.tm_sec / 2;
}
HalFile::DirectoryPosition HalFile::directoryPosition() const { return {directory_ ? ::telldir(directory_) : 0}; }
bool HalFile::seekDirectoryPosition(const DirectoryPosition& p) {
  if (!directory_) return false;
  ::seekdir(directory_, p.offset);
  iterationFailed_ = false;
  return true;
}
void HalFile::rewindDirectory() {
  if (directory_) ::rewinddir(directory_);
  iterationFailed_ = false;
}
HalFile HalFile::openNextFile() {
  if (!accessible() || !directory_) {
    iterationFailed_ = true;
    return {};
  }
  for (;;) {
    size_t unused = 0;
    errno = 0;
    if (inject(Operation::Iterate, false, unused)) {
      iterationFailed_ = true;
      return {};
    }
    auto* e = ::readdir(directory_);
    if (!e) {
      iterationFailed_ = errno != 0;
      return {};
    }
    if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
    const int fd = ::openat(fd_, e->d_name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) {
      iterationFailed_ = true;
      return {};
    }
    struct stat child{}, parent{};
    if (::fstat(fd, &child) || ::fstat(fd_, &parent) || child.st_dev != parent.st_dev ||
        (!S_ISDIR(child.st_mode) && !S_ISREG(child.st_mode))) {
      ::close(fd);
      iterationFailed_ = true;
      return {};
    }
    inject(Operation::Iterate, true, unused);
    return HalFile(fd, e->d_name, owner_);
  }
}
int HalStorage::duplicateRoot() const { return ready() ? ::fcntl(root_, F_DUPFD_CLOEXEC, 0) : -1; }
HalStorage::~HalStorage() {
  if (root_ >= 0) ::close(root_);
}
bool HalStorage::validPath(const char* p) {
  if (!p || *p != '/' || strlen(p) > 1024 || !p[1]) return false;
  const std::string s(p + 1);
  size_t start = 0;
  do {
    const auto end = s.find('/', start);
    const auto part = s.substr(start, end - start);
    if (part.empty() || part == "." || part == ".." || part.size() > 255) return false;
    if (end == std::string::npos) break;
    start = end + 1;
  } while (start <= s.size());
  return true;
}
bool HalStorage::mount(const char* path) {
  const int fd = openDirectory(path);
  if (fd < 0) return false;
  struct stat s{};
  if (::fstat(fd, &s)) {
    ::close(fd);
    return false;
  }
  if (root_ >= 0) ::close(root_);
  root_ = fd;
  ++generation_;
  rootPath_ = path;
  device_ = s.st_dev;
  inode_ = s.st_ino;
  return true;
}
bool HalStorage::ready() const {
  struct stat s{};
  const int fd = openDirectory(rootPath_.c_str());
  const bool ok = fd >= 0 && !::fstat(fd, &s) && s.st_dev == device_ && s.st_ino == inode_;
  if (fd >= 0) ::close(fd);
  if (!ok) {
    error_ = ENODEV;
    errno = ENODEV;
  }
  return ok;
}
int HalStorage::parent(const char* path, std::string& leaf) const {
  if (!validPath(path)) {
    error_ = errno = EINVAL;
    return -1;
  }
  if (!ready()) return -1;
  std::string p(path + 1);
  const auto last = p.rfind('/');
  leaf = p.substr(last == std::string::npos ? 0 : last + 1);
  int fd = ::fcntl(root_, F_DUPFD_CLOEXEC, 0);
  size_t start = 0;
  while (fd >= 0 && last != std::string::npos && start < last) {
    const auto end = p.find('/', start);
    const auto part = p.substr(start, end - start);
    const int next = ::openat(fd, part.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    struct stat s{};
    const bool valid = next >= 0 && !::fstat(next, &s) && s.st_dev == device_;
    const int error = errno;
    ::close(fd);
    if (!valid) {
      if (next >= 0) ::close(next);
      error_ = errno = error ? error : EXDEV;
      return -1;
    }
    fd = next;
    start = end + 1;
  }
  if (fd < 0) error_ = errno;
  return fd;
}
HalFile HalStorage::open(const char* path, int flags) {
  if (path && !strcmp(path, "/") && flags == O_RDONLY && ready())
    return HalFile(::fcntl(root_, F_DUPFD_CLOEXEC, 0), "/", this);
  std::string leaf;
  const int dir = parent(path, leaf);
  if (dir < 0) return {};
  size_t unused = 0;
  int fd;
  do {
    fd = inject(Operation::Open, false, unused)
             ? -1
             : ::openat(dir, leaf.c_str(), flags | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0600);
  } while (fd < 0 && errno == EINTR);
  error_ = fd < 0 ? errno : 0;
  ::close(dir);
  struct stat s{};
  if (fd >= 0 &&
      (::fstat(fd, &s) || s.st_dev != device_ || (!S_ISREG(s.st_mode) && !S_ISDIR(s.st_mode)) || s.st_nlink == 0)) {
    ::close(fd);
    fd = -1;
    error_ = EINVAL;
  }
  if (fd < 0) {
    LOG_ERR("POSIX", "Open failed: %d", error_);
    return {};
  }
  inject(Operation::Open, true, unused);
  return HalFile(fd, leaf.c_str(), this);
}
bool HalStorage::exists(const char* p) {
  // Fail closed: an inaccessible or unsafe candidate is present/unreadable,
  // never permission to overwrite a journal as though it were missing.
  std::string leaf;
  const int dir = parent(p, leaf);
  if (dir < 0) return true;
  struct stat s{};
  const int rc = ::fstatat(dir, leaf.c_str(), &s, AT_SYMLINK_NOFOLLOW);
  const int error = errno;
  ::close(dir);
  return rc == 0 || error != ENOENT;
}
bool HalStorage::remove(const char* p) {
  std::string leaf;
  const int dir = parent(p, leaf);
  if (dir < 0) return false;
  size_t unused = 0;
  int rc;
  do {
    rc = inject(Operation::Remove, false, unused) ? -1 : ::unlinkat(dir, leaf.c_str(), 0);
  } while (rc && errno == EINTR);
  error_ = rc ? errno : 0;
  ::close(dir);
  if (!rc) inject(Operation::Remove, true, unused);
  return rc == 0;
}
bool HalStorage::rename(const char* from, const char* to) {
  std::string a, b;
  const int ad = parent(from, a);
  if (ad < 0) return false;
  const int bd = parent(to, b);
  if (bd < 0) {
    ::close(ad);
    return false;
  }
  // External serialization + process lock required, as on firmware. Refuse
  // replacing an existing destination (including a symlink).
  struct stat s{};
  size_t unused = 0;
  int rc = -1;
  if (::fstatat(bd, b.c_str(), &s, AT_SYMLINK_NOFOLLOW) == 0)
    errno = EEXIST;
  else if (errno == ENOENT) {
    do {
      rc = inject(Operation::Rename, false, unused) ? -1 : ::renameat(ad, a.c_str(), bd, b.c_str());
    } while (rc && errno == EINTR);
  }
  error_ = rc ? errno : 0;
  ::close(ad);
  ::close(bd);
  if (!rc) inject(Operation::Rename, true, unused);
  return rc == 0;
}
bool HalStorage::mkdir(const char* p) {
  std::string leaf;
  const int fd = parent(p, leaf);
  if (fd < 0) return false;
  bool ok = ::mkdirat(fd, leaf.c_str(), 0700) == 0;
  if (!ok && errno == EEXIST) {
    struct stat s{};
    ok = !::fstatat(fd, leaf.c_str(), &s, AT_SYMLINK_NOFOLLOW) && S_ISDIR(s.st_mode);
  }
  if (ok) ok = barrier(fd, Operation::DirectorySync);
  error_ = ok ? 0 : errno;
  ::close(fd);
  return ok;
}
bool HalStorage::syncParent(const char* p) {
  std::string leaf;
  const int fd = parent(p, leaf);
  if (fd < 0) return false;
  const bool ok = barrier(fd, Operation::DirectorySync);
  error_ = ok ? 0 : errno;
  ::close(fd);
  return ok;
}
uint64_t HalStorage::totalBytes() const {
  struct statvfs s{};
  return ready() && !::fstatvfs(root_, &s) ? uint64_t(s.f_blocks) * s.f_frsize : 0;
}
uint64_t HalStorage::usedBytes() const {
  struct statvfs s{};
  return ready() && !::fstatvfs(root_, &s) ? uint64_t(s.f_blocks - s.f_bfree) * s.f_frsize : 0;
}
