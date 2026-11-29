// SPDX-License-Identifier: GPL-3.0-or-later
#include "NativeBookmarkFile.h"

#include <Logging.h>
#include <Serialization.h>
#include <uzlib.h>

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
bool failure() {
  LOG_ERR("NBK", "Closed bookmark publication deferred");
  return false;
}
bool text(std::string_view value) { return value.size() <= 1024 && value.find('\0') == value.npos; }
bool identified(const std::array<uint8_t, 16>& id) {
  for (auto byte : id)
    if (byte) return true;
  return false;
}
bool write(FsFile& file, const void* bytes, size_t size) {
  return !size || file.write(static_cast<const uint8_t*>(bytes), size) == size;
}
}  // namespace

NativeBookmarkFile::NativeBookmarkFile(std::string_view book, std::string_view title, std::string_view author)
    : book_(book), title_(title), author_(author) {
  if (!text(book) || book.empty() || book.front() != '/' || !text(title) || !text(author)) return;
  const auto crc = uzlib_crc32(book.data(), static_cast<unsigned>(book.size()), 0);
  const int size = snprintf(current_.data(), current_.size(), "/.crosspoint/bookmarks/epub_%lu.bin",
                            static_cast<unsigned long>(crc));
  if (size <= 0 || static_cast<size_t>(size) + 4 >= current_.size()) return;
  snprintf(staging_.data(), staging_.size(), "%s.tmp", current_.data());
  snprintf(backup_.data(), backup_.size(), "%s.bak", current_.data());
  valid_ = true;
}
size_t NativeBookmarkFile::recordBytes() const {
  return version_ >= 6 ? 140 : version_ >= 5 ? 124 : version_ >= 4 ? 60 : 58;
}
bool NativeBookmarkFile::field(FsFile& file, bool compareBook) {
  uint32_t size = 0;
  if (!serialization::tryReadPod(file, size) || size > 1024 || (compareBook && size != book_.size())) return false;
  size_t offset = 0;
  while (offset < size) {
    const auto amount = std::min<size_t>(transfer_.size(), size - offset);
    if (file.read(transfer_.data(), amount) != static_cast<int>(amount) ||
        (compareBook && std::memcmp(transfer_.data(), book_.data() + offset, amount)))
      return false;
    offset += amount;
  }
  return true;
}
bool NativeBookmarkFile::header(FsFile& file) {
  generation_ = 0;
  count_ = 0;
  if (!serialization::tryReadPod(file, version_) || version_ < 2 || version_ > 6) return false;
  if (version_ == 2) {
    uint8_t count = 0;
    if (!serialization::tryReadPod(file, count)) return false;
    count_ = count;
  } else if (!serialization::tryReadPod(file, count_)) {
    return false;
  }
  if (count_ > 1024 || !field(file, false) || !field(file, false) || !field(file, true) ||
      (version_ == 6 && !serialization::tryReadPod(file, generation_)))
    return false;
  recordsAt_ = file.position();
  return file.available() >= 0 && static_cast<size_t>(file.available()) == count_ * recordBytes();
}
bool NativeBookmarkFile::record(FsFile& file) {
  record_.fill(0);
  if (file.read(record_.data(), recordBytes()) != static_cast<int>(recordBytes())) return false;
  float progress = 0;
  std::memcpy(&progress, record_.data() + 2, sizeof(progress));
  return std::isfinite(progress) && progress >= 0 && progress <= 1 &&
         std::memchr(record_.data() + 10, 0, BOOKMARK_CHAPTER_TITLE_MAX) &&
         (version_ < 5 || std::memchr(record_.data() + 60, 0, BOOKMARK_SNIPPET_MAX));
}
bool NativeBookmarkFile::inspect(const char* path, const Patch* patch) {
  auto file = Storage.open(path);
  if (!file) return failure();
  bool ok = header(file);
  match_ = SIZE_MAX;
  for (size_t i = 0; ok && i < count_; ++i) {
    ok = record(file);
    if (ok && patch && version_ == 6 && !std::memcmp(record_.data() + 124, patch->id.data(), 16)) {
      if (match_ != SIZE_MAX) ok = false;
      match_ = i;
    }
  }
  const bool closed = file.close();
  return (ok && closed) || failure();
}
bool NativeBookmarkFile::read(size_t ordinal, Bookmark& value, std::array<uint8_t, 16>& id, uint64_t& generation,
                              bool& done) {
  value = {};
  id.fill(0);
  generation = 0;
  done = false;
  if (!valid_) return failure();
  if (!Storage.exists(current_.data())) {
    if (Storage.exists(backup_.data())) return failure();
    done = true;
    return true;
  }
  if (!readReady_ && !inspect(current_.data())) return false;
  readReady_ = true;
  generation = generation_;
  if (ordinal >= count_) {
    done = true;
    return true;
  }
  auto file = Storage.open(current_.data());
  if (!file) return failure();
  const bool ok = file.seekSet(recordsAt_ + ordinal * recordBytes()) && record(file);
  const bool closed = file.close();
  if (!ok || !closed) {
    readReady_ = false;
    return failure();
  }
  std::memcpy(&value.spineIndex, record_.data(), 2);
  std::memcpy(&value.progress, record_.data() + 2, 4);
  std::memcpy(&value.timestamp, record_.data() + 6, 4);
  std::memcpy(value.chapterTitle, record_.data() + 10, BOOKMARK_CHAPTER_TITLE_MAX);
  value.paragraphIndex = UINT16_MAX;
  if (version_ >= 4) std::memcpy(&value.paragraphIndex, record_.data() + 58, 2);
  if (version_ >= 5) std::memcpy(value.snippet, record_.data() + 60, BOOKMARK_SNIPPET_MAX);
  if (version_ == 6) std::memcpy(id.data(), record_.data() + 124, id.size());
  return true;
}
bool NativeBookmarkFile::copy(FsFile& input, FsFile& output, size_t count) {
  while (count) {
    const auto amount = std::min(count, transfer_.size());
    if (input.read(transfer_.data(), amount) != static_cast<int>(amount) || !write(output, transfer_.data(), amount))
      return false;
    count -= amount;
  }
  return true;
}
bool NativeBookmarkFile::writeField(FsFile& file, std::string_view value) {
  return serialization::tryWritePod(file, static_cast<uint32_t>(value.size())) &&
         write(file, value.data(), value.size());
}
void NativeBookmarkFile::encode(const Patch& patch) {
  const auto& value = patch.value;
  std::memcpy(record_.data(), &value.spineIndex, 2);
  std::memcpy(record_.data() + 2, &value.progress, 4);
  std::memcpy(record_.data() + 6, &value.timestamp, 4);
  std::memcpy(record_.data() + 10, value.chapterTitle, BOOKMARK_CHAPTER_TITLE_MAX);
  std::memcpy(record_.data() + 58, &value.paragraphIndex, 2);
  std::memcpy(record_.data() + 60, value.snippet, BOOKMARK_SNIPPET_MAX);
  std::memcpy(record_.data() + 124, patch.id.data(), patch.id.size());
}
bool NativeBookmarkFile::apply(const Patch& patch, NativeProjectionHooks hooks) {
  readReady_ = false;
  const auto admit = [&] { return hooks.admit && hooks.admit(hooks.context); };
  const auto barrier = [&](const char* path) { return hooks.barrier && hooks.barrier(hooks.context, path); };
  if (!valid_ || !hooks.prepared || !hooks.barrier || !admit() || !identified(patch.id) ||
      patch.nativeGeneration == UINT64_MAX ||
      (!patch.deleted &&
       (!std::isfinite(patch.value.progress) || patch.value.progress < 0 || patch.value.progress > 1 ||
        !std::memchr(patch.value.chapterTitle, 0, BOOKMARK_CHAPTER_TITLE_MAX) ||
        !std::memchr(patch.value.snippet, 0, BOOKMARK_SNIPPET_MAX))))
    return failure();
  bool exists = Storage.exists(current_.data());
  // An unrelated/corrupt backup is retained evidence, never spare space for
  // this transaction. Confirm a complete current before retiring an older copy.
  if (exists && Storage.exists(backup_.data()) && (!inspect(backup_.data()) || !admit() || !barrier(current_.data())))
    return failure();
  if (!exists && Storage.exists(backup_.data())) {
    if (!inspect(backup_.data(), &patch) || version_ != 6 || generation_ != patch.nativeGeneration || !admit() ||
        !Storage.rename(backup_.data(), current_.data()) || !barrier(current_.data()))
      return failure();
    exists = true;
  }
  if (exists) {
    if (!inspect(current_.data(), &patch) || version_ != 6 || generation_ != patch.nativeGeneration) return failure();
  } else {
    version_ = 6;
    count_ = 0;
    generation_ = 0;
    match_ = SIZE_MAX;
    if (patch.nativeGeneration) return failure();
  }
  if (!Storage.exists("/.crosspoint/bookmarks") && !Storage.mkdir("/.crosspoint/bookmarks")) return failure();
  if (patch.deleted && match_ == SIZE_MAX) return (admit() && barrier(current_.data())) || failure();
  if (!patch.deleted && match_ == SIZE_MAX && count_ == 1024) return failure();
  const auto count = static_cast<uint16_t>(count_ + (match_ == SIZE_MAX ? 1 : patch.deleted ? -1 : 0));
  FsFile input, output;
  if (exists) {
    input = Storage.open(current_.data());
    if (!input) return failure();
  }
  if (!admit() || !Storage.openFileForWrite("NBK", staging_.data(), output)) {
    input.close();
    output.close();
    return failure();
  }
  bool ok = serialization::tryWritePod(output, uint8_t(6)) && serialization::tryWritePod(output, count);
  if (exists)
    ok = ok && input.seekSet(3) && copy(input, output, recordsAt_ - 3);
  else
    ok = ok && writeField(output, title_) && writeField(output, author_) && writeField(output, book_) &&
         serialization::tryWritePod(output, generation_);
  for (size_t i = 0; ok && i < count_; ++i) {
    if (i == match_) {
      ok = input.seekSet(input.position() + record_.size());
      if (!patch.deleted) {
        encode(patch);
        ok = ok && write(output, record_.data(), record_.size());
      }
    } else {
      ok = copy(input, output, record_.size());
    }
  }
  if (ok && !patch.deleted && match_ == SIZE_MAX) {
    encode(patch);
    ok = write(output, record_.data(), record_.size());
  }
  const bool inputClosed = input.close();
  const bool synced = output.sync();
  const bool outputClosed = output.close();
  if (!ok || !inputClosed || !synced || !outputClosed || !admit() || !barrier(staging_.data()) ||
      !hooks.prepared(hooks.context, current_.data(), staging_.data()) || !admit())
    return failure();
  if ((Storage.exists(backup_.data()) && !Storage.remove(backup_.data())) ||
      (exists && !Storage.rename(current_.data(), backup_.data())) ||
      !Storage.rename(staging_.data(), current_.data()) || !barrier(current_.data()) || !admit() ||
      (Storage.exists(backup_.data()) && !Storage.remove(backup_.data())) || !barrier(current_.data()))
    return failure();
  return true;
}
