// SPDX-License-Identifier: GPL-3.0-or-later
#include "FilePublish.h"

#include <Logging.h>

#include <cstring>
#ifdef SIMULATOR
#include <fcntl.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#endif

namespace booksync::storage {
#ifdef SIMULATOR
namespace {
uint32_t checkpointCount = 0;
}
uint32_t publicationCheckpoints() { return checkpointCount; }
void copyPublicationTestPoint(const char* path, const char* stage) {
  const auto* requested = std::getenv("BOOKSYNC_LIBRARY_COPY_CUT");
  const auto* book = std::getenv("BOOKSYNC_LIBRARY_SYNC_BOOK");
  if (requested && book && !std::strcmp(path, book) && !std::strcmp(stage, requested)) {
    std::fflush(nullptr);
    std::_Exit(86);
  }
}
#endif
namespace {
void publicationCheckpoint() {
#ifdef SIMULATOR
  // Test-only hard power loss, with no destructors/cleanup. Every publication
  // operation still uses the real simulator HAL and parent-directory barrier.
  if (std::getenv("BOOKSYNC_ACTIVATION_SCENARIO") || std::getenv("BOOKSYNC_COPY_JOBS_SCENARIO") ||
      std::getenv("BOOKSYNC_NATIVE_APPLICATION_SCENARIO")) {
    const char* cut =
        std::getenv(std::getenv("BOOKSYNC_NATIVE_APPLICATION_SCENARIO") ? "BOOKSYNC_NATIVE_APPLICATION_CUT"
                    : std::getenv("BOOKSYNC_COPY_JOBS_SCENARIO")        ? "BOOKSYNC_COPY_CUT"
                                                                        : "BOOKSYNC_ACTIVATION_CUT");
    if (cut && std::strtoul(cut, nullptr, 10) == checkpointCount) {
      std::fflush(nullptr);
      std::_Exit(86);
    }
    ++checkpointCount;
  }
#endif
}
// The pinned native HAL has no volume-sync API. Flush its POSIX parent
// directory explicitly; hardware always uses the HAL volume cache barrier.
bool syncDirectory(const char* current) {
#ifdef BOOKSYNC_POSIX
  return Storage.syncParent(current);
#elif defined(SIMULATOR)
  const char* root = std::getenv("CROSSPOINT_SIM_SD");
  if (!root || !*root) root = std::getenv("CROSSPOINT_EMU_SD");
  if (!root || !*root) root = "./fs_";
  const auto length = strrchr(current, '/') - current;
  char directory[256];
  if (length >= static_cast<decltype(length)>(sizeof(directory))) return false;
  const int count = snprintf(directory, sizeof(directory), "%s%.*s", root, static_cast<int>(length), current);
  if (count < 0 || static_cast<size_t>(count) >= sizeof(directory)) return false;
  const int fd = ::open(directory, O_RDONLY);
  if (fd < 0) return false;
  const bool synced = ::fsync(fd) == 0;
  const bool closed = ::close(fd) == 0;
  return synced && closed;
#else
  (void)current;
  return Storage.syncFilesystem();
#endif
}
bool suffixOf(const char* base, const char* path, const char* suffix) {
  if (!base || !path || base[0] != '/' || base[1] == '\0' || base[strlen(base) - 1] == '/') return false;
  if (strstr(base, "//") || strstr(base, "/./") || strstr(base, "/../")) return false;
  const char* last = strrchr(base, '/') + 1;
  if (strcmp(last, ".") == 0 || strcmp(last, "..") == 0) return false;
  const size_t length = strlen(base);
  return strlen(path) == length + strlen(suffix) && strncmp(base, path, length) == 0 &&
         strcmp(path + length, suffix) == 0;
}
bool validPaths(PublishPaths paths) {
  return suffixOf(paths.current, paths.staging, ".tmp") && suffixOf(paths.current, paths.backup, ".bak");
}
bool validate(const char* path, FileValidator validator, void* context) {
  publicationCheckpoint();
  FsFile file = Storage.open(path, O_RDONLY);
  publicationCheckpoint();
  if (!file) {
    LOG_ERR("BSP", "Publication candidate open failed");
    return false;
  }
  publicationCheckpoint();
  const bool valid = validator(file, context);
  publicationCheckpoint();
  const bool closed = file.close();
  publicationCheckpoint();
  if (!valid || !closed) LOG_ERR("BSP", "Publication candidate validation/close failed");
  return valid && closed;
}
}  // namespace

FilePublish::FilePublish(PublishPaths paths, FileValidator validator, void* context)
    : paths_(paths), validator_(validator), context_(context) {}
FilePublish::~FilePublish() {
  if (file_ && !file_.close()) LOG_ERR("BSP", "Publication abandoned close failed");
}
bool FilePublish::fail(const char* step) {
  LOG_ERR("BSP", "Publication failed: %s", step);
  failed_ = true;
  active_ = false;
  if (file_ && !file_.close()) LOG_ERR("BSP", "Publication failure close failed");
  return false;
}
PublishedFile FilePublish::select(PublishPaths paths, FileValidator validator, void* context) {
  if (!validPaths(paths) || !validator) {
    LOG_ERR("BSP", "Invalid publication paths/validator");
    return PublishedFile::Unreadable;
  }
  const bool current = Storage.exists(paths.current);
  if (current && validate(paths.current, validator, context)) return PublishedFile::Current;
  const bool backup = Storage.exists(paths.backup);
  if (backup && validate(paths.backup, validator, context)) return PublishedFile::Backup;
  return current || backup ? PublishedFile::Unreadable : PublishedFile::Missing;
}
bool FilePublish::restoreBackup(PublishPaths paths, FileValidator validator, void* context) {
  if (!validPaths(paths) || !validator || Storage.exists(paths.current) || !Storage.exists(paths.backup) ||
      !validate(paths.backup, validator, context)) {
    LOG_ERR("BSP", "Backup restoration rejected");
    return false;
  }
  publicationCheckpoint();
  if (!Storage.rename(paths.backup, paths.current)) {
    LOG_ERR("BSP", "Backup restoration rename failed");
    return false;
  }
  publicationCheckpoint();
  if (!syncDirectory(paths.current)) {
    LOG_ERR("BSP", "Backup restoration directory sync failed");
    return false;
  }
  publicationCheckpoint();
  return true;
}
bool FilePublish::begin(size_t expectedBytes) {
  if (active_) {
    LOG_ERR("BSP", "Publication already active");
    return false;
  }
  if (!validPaths(paths_) || !validator_) return fail("paths/validator");
  if (select(paths_, validator_, context_) == PublishedFile::Unreadable) return fail("unreadable source retained");
  publicationCheckpoint();
  file_ = Storage.open(paths_.staging, O_WRONLY | O_CREAT | O_TRUNC);
  publicationCheckpoint();
  if (!file_) return fail("staging open");
  remaining_ = expectedBytes;
  failed_ = false;
  active_ = true;
  return true;
}
bool FilePublish::resume(size_t expectedBytes, size_t received) {
  if (active_ || received > expectedBytes || !validPaths(paths_) || !validator_) return fail("resume bounds");
  // One handle at a time, including on the constrained SD transport.
  file_ = Storage.open(paths_.staging, O_RDONLY);
  if (!file_) return fail("resume open");
  const bool exact = file_.fileSize() == received;
  const bool closed = file_.close();
  if (!exact || !closed) return fail("resume length");
  file_ = Storage.open(paths_.staging, O_WRONLY);
  if (!file_ || !file_.seekSet(received)) return fail("resume seek");
  remaining_ = expectedBytes - received;
  failed_ = false;
  active_ = true;
  return true;
}
bool FilePublish::syncParent(const char* current) {
  return current && current[0] == '/' && current[1] && std::strlen(current) < 192 &&
         current[std::strlen(current) - 1] != '/' && !std::strstr(current, "/../") && !std::strstr(current, "/./") &&
         !std::strstr(current, "//") && syncDirectory(current);
}
bool FilePublish::pathsValid(PublishPaths paths) { return validPaths(paths); }
bool FilePublish::flush() {
  if (!active_ || failed_) return fail("inactive flush");
  if (!file_.sync() || !syncDirectory(paths_.current)) return fail("partial flush");
  return true;
}
bool FilePublish::checkpoint() {
  if (!active_ || failed_) return fail("inactive checkpoint");
  active_ = false;
  if (!file_.sync()) return fail("checkpoint sync");
  if (!file_.close()) return fail("checkpoint close");
  return syncDirectory(paths_.current) ? true : fail("checkpoint directory sync");
}
bool FilePublish::write(const void* bytes, size_t count) {
  if (!active_ || failed_) return fail("inactive write");
  if (count > remaining_ || (!bytes && count)) return fail("write bounds");
  publicationCheckpoint();
  if (count && file_.write(bytes, count) != count) return fail("short write");
  publicationCheckpoint();
  remaining_ -= count;
  return true;
}
bool FilePublish::confirm() {
  if (active_) return fail("active confirmation");
  if (select(paths_, validator_, context_) != PublishedFile::Current) return fail("current confirmation");
  if (!syncDirectory(paths_.current)) return fail("confirmation directory sync");
  failed_ = false;
  return true;
}
bool FilePublish::validateCurrent(PublishPaths paths, FileValidator validator, void* context) {
  // First publication has no current authority yet. Absence is not an I/O
  // failure; existing unreadable/corrupt candidates still go through validate.
  return validPaths(paths) && validator && Storage.exists(paths.current) &&
         validate(paths.current, validator, context);
}
bool FilePublish::finish() { return finishImpl(true); }
bool FilePublish::finishNew() { return finishImpl(false); }
bool FilePublish::finishImpl(bool replace) {
  if (!active_ || failed_ || remaining_) return fail("incomplete transaction");
  active_ = false;
  publicationCheckpoint();
  if (!file_.sync()) return fail("file sync");
  publicationCheckpoint();
  if (!file_.close()) return fail("file close");
  publicationCheckpoint();
  if (!syncDirectory(paths_.current)) return fail("staging directory sync");
  publicationCheckpoint();
  if (!validate(paths_.staging, validator_, context_)) return fail("staging validation");
  publicationCheckpoint();

  const auto source = select(paths_, validator_, context_);
  if (source == PublishedFile::Unreadable) return fail("source validation");
  if (!replace && source != PublishedFile::Missing) return fail("initial state already exists");
  if (source == PublishedFile::Current) {
    // Current remains valid while retiring the older backup. Never erase the
    // only valid source to make room for a rename.
    if (Storage.exists(paths_.backup)) {
      publicationCheckpoint();
      if (!Storage.remove(paths_.backup)) return fail("retire backup");
      publicationCheckpoint();
      if (!syncDirectory(paths_.current)) return fail("retire backup directory sync");
      publicationCheckpoint();
    }
    publicationCheckpoint();
    if (!Storage.rename(paths_.current, paths_.backup)) return fail("retain current");
    publicationCheckpoint();
    if (!syncDirectory(paths_.current)) return fail("retain current directory sync");
#ifdef SIMULATOR
    copyPublicationTestPoint(paths_.current, "backup");
#endif
    publicationCheckpoint();
  } else if (source == PublishedFile::Backup && Storage.exists(paths_.current)) {
    publicationCheckpoint();
    if (!Storage.remove(paths_.current)) return fail("retire invalid current");
    publicationCheckpoint();
    if (!syncDirectory(paths_.current)) return fail("retire invalid directory sync");
    publicationCheckpoint();
  }
  publicationCheckpoint();
  if (!Storage.rename(paths_.staging, paths_.current)) return fail("publish rename");
#ifdef SIMULATOR
  copyPublicationTestPoint(paths_.current, "visible");
#endif
  publicationCheckpoint();
  if (!syncDirectory(paths_.current)) return fail("publish directory sync");
  publicationCheckpoint();
  // Keep the backup. Read-only recovery needs no rename, cleanup or repair.
  return true;
}
}  // namespace booksync::storage
