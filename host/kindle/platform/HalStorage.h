// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <dirent.h>
#include <fcntl.h>
#include <sys/types.h>

#include <cstddef>
#include <cstdint>
#include <string>

// POSIX implementation of the firmware HalStorage/HalFile contract. This
// include directory is selected only by the separate host build.
namespace booksync::posix {
enum class Operation { Open, Read, Write, FileSync, DirectorySync, Close, Rename, Remove, Iterate };
// Before each syscall: return errno to fail, or shorten limit. After each
// successful syscall: observation/crash point (return value ignored).
using Fault = int (*)(Operation, bool after, size_t& limit, void*);
void setFault(Fault, void* = nullptr);
uint64_t monotonicMs64();
uint32_t monotonicMs();                 // Existing Library account deadline callback.
uint64_t wallClock();                   // Existing SyncWorkRequest / BookFileAccess callback.
bool entropy(uint8_t*, size_t, void*);  // Existing entropy callback signature.
class ProcessLock {
 public:
  ~ProcessLock();
  bool acquire(const char* privateDirectory);
  ProcessLock() = default;
  ProcessLock(const ProcessLock&) = delete;
  ProcessLock& operator=(const ProcessLock&) = delete;

 private:
  int fd_ = -1;
};
}  // namespace booksync::posix
class HalStorage;
class HalFile {
 public:
  HalFile() = default;
  ~HalFile();
  HalFile(HalFile&&) noexcept;
  HalFile& operator=(HalFile&&) noexcept;
  HalFile(const HalFile&) = delete;
  HalFile& operator=(const HalFile&) = delete;
  explicit operator bool() const { return fd_ >= 0; }
  bool isOpen() const { return fd_ >= 0; }
  bool close();
  int read(void*, size_t);
  int read();
  size_t write(const void*, size_t);
  bool sync();
  void flush() { sync(); }
  size_t fileSize() const;
  uint64_t fileSize64() const { return fileSize(); }
  size_t size() const { return fileSize(); }
  size_t position() const;
  bool seekSet(size_t);
  bool seek(size_t p) { return seekSet(p); }
  bool seek64(uint64_t p) { return seekSet(p); }
  bool seekCur(int64_t);
  int available() const;
  bool isDirectory() const { return directory_ != nullptr; }
  HalFile openNextFile();
  bool iterationFailed() const { return iterationFailed_; }
  bool allocationFailed() const { return false; }
  size_t getName(char*, size_t) const;
  uint32_t modificationTime() const;
  struct DirectoryPosition {
    long offset = 0;
  };
  DirectoryPosition directoryPosition() const;
  bool seekDirectoryPosition(const DirectoryPosition&);
  void rewindDirectory();

 private:
  friend class HalStorage;
  explicit HalFile(int fd, const char* name, const HalStorage* owner);
  const HalStorage* owner_ = nullptr;
  uint64_t generation_ = 0;
  bool accessible() const;
  int fd_ = -1;
  DIR* directory_ = nullptr;
  std::string name_;  // Host-owned handle metadata; never allocated by firmware.
  bool iterationFailed_ = false;
};
using FsFile = HalFile;
class HalStorage {
 public:
  HalStorage() = default;
  HalStorage(const HalStorage&) = delete;
  HalStorage& operator=(const HalStorage&) = delete;
  ~HalStorage();
  // Pins root inode/device. Reject symlink components and changed/detached roots.
  bool mount(const char* root);
  bool ready() const;
  // Borrow an owned descriptor for a serialized POSIX transfer, preserving the
  // mounted root instead of reopening its name through mutable ancestors.
  int duplicateRoot() const;
  HalFile open(const char*, int flags = O_RDONLY);
  bool exists(const char*);
  bool remove(const char*);
  bool rename(const char*, const char*);
  bool mkdir(const char*);
  bool ensureDirectoryExists(const char* p) { return mkdir(p); }
  bool syncParent(const char*);
  uint64_t totalBytes() const;
  uint64_t usedBytes() const;
  bool openFileForRead(const char*, const char* p, HalFile& f) {
    f = open(p);
    return bool(f);
  }
  bool openFileForWrite(const char*, const char* p, HalFile& f) {
    f = open(p, O_WRONLY | O_CREAT | O_TRUNC);
    return bool(f);
  }
  int lastError() const { return error_; }
  static bool validPath(const char*);

 private:
  friend class HalFile;
  uint64_t generation_ = 0;
  int root_ = -1;
  dev_t device_ = 0;
  ino_t inode_ = 0;
  std::string rootPath_;
  mutable int error_ = 0;
  int parent(const char*, std::string& leaf) const;
};
extern HalStorage Storage;
