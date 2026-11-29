// SPDX-License-Identifier: GPL-3.0-or-later
#include "NativeClippingFile.h"

#include <Logging.h>
#include <Serialization.h>
#include <uzlib.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {
uint32_t get(const uint8_t* p, size_t count) {
  uint32_t value = 0;
  for (size_t i = 0; i < count; ++i) value |= uint32_t(p[i]) << (8 * i);
  return value;
}
void put(uint8_t* p, uint32_t value, size_t count) {
  for (size_t i = 0; i < count; ++i) p[i] = uint8_t(value >> (8 * i));
}
bool text(std::string_view value, size_t cap) { return value.size() <= cap && value.find('\0') == value.npos; }
bool write(FsFile& file, const void* data, size_t size) {
  return !size || file.write(static_cast<const uint8_t*>(data), size) == size;
}
bool failure() {
  LOG_ERR("NCL", "Closed clipping publication deferred");
  return false;
}
}  // namespace
NativeClippingFile::NativeClippingFile(std::string_view book, std::string_view title, std::string_view author,
                                       char* textScratch, size_t capacity)
    : book_(book), title_(title), author_(author), text_(textScratch), capacity_(capacity) {
  if (book.empty() || book.front() != '/' || !text(book, 1024) || !text(title, 4096) || !text(author, 4096) || !text_ ||
      capacity_ < CLIPPING_TEXT_MAX)
    return;
  const auto crc = uzlib_crc32(book.data(), static_cast<unsigned>(book.size()), 0);
  const int size = snprintf(current_.data(), current_.size(), "/.crosspoint/clippings/epub_%lu.bin",
                            static_cast<unsigned long>(crc));
  if (size <= 0 || static_cast<size_t>(size) + 4 >= current_.size()) return;
  snprintf(staging_.data(), staging_.size(), "%s.tmp", current_.data());
  snprintf(backup_.data(), backup_.size(), "%s.bak", current_.data());
  valid_ = true;
}
bool NativeClippingFile::target(std::string_view key) {
  if (!key.starts_with("NP1:") || key.size() <= 16 || !text(key, 80)) return false;
  std::memcpy(target_.data(), key.data(), key.size());
  target_[key.size()] = 0;
  return true;
}
bool NativeClippingFile::field(FsFile& file, bool compareBook) {
  uint32_t size = 0;
  if (!serialization::tryReadPod(file, size) || size > 4096 || (compareBook && size != book_.size())) return false;
  size_t at = 0;
  while (at < size) {
    const auto count = std::min<size_t>(size - at, transfer_.size());
    if (file.read(transfer_.data(), count) != static_cast<int>(count) ||
        (compareBook && std::memcmp(transfer_.data(), book_.data() + at, count)))
      return false;
    at += count;
  }
  return true;
}
bool NativeClippingFile::header(FsFile& file, std::string_view targetKey) {
  uint8_t version = 0;
  if (!serialization::tryReadPod(file, version) || version != 7 || !serialization::tryReadPod(file, count_) ||
      count_ > CLIPPING_MAX_PER_BOOK || !field(file, false) || !field(file, false) || !field(file, true))
    return false;
  deletedAt_ = file.position();
  deletedMatchAt_ = SIZE_MAX;
  if (!serialization::tryReadPod(file, deletedCount_) || deletedCount_ > CLIPPING_MAX_PER_BOOK) return false;
  for (size_t i = 0; i < deletedCount_; ++i) {
    const auto at = file.position();
    uint32_t size = 0;
    if (!serialization::tryReadPod(file, size) || size <= 16 || size > 80 ||
        file.read(transfer_.data(), size) != static_cast<int>(size))
      return false;
    if (!targetKey.empty() && std::string_view(reinterpret_cast<const char*>(transfer_.data()), size) == targetKey) {
      if (deletedMatchAt_ != SIZE_MAX) return false;
      deletedMatchAt_ = at;
      deletedMatchEnd_ = file.position();
    }
  }
  recordsAt_ = file.position();
  return true;
}
bool NativeClippingFile::record(FsFile& file, bool payload) {
  rowAt_ = file.position();
  if (file.read(prefix_.data(), prefix_.size()) != int(prefix_.size())) return false;
  const auto size = get(prefix_.data() + 34, 4);
  if (size > 80 || file.read(key_.data(), size) != static_cast<int>(size)) return false;
  key_[size] = 0;
  uint8_t flags = 0;
  if (!serialization::tryReadPod(file, flags) || flags > 3 || ((flags & 2) ? size <= 16 : size > 64)) return false;
  decoded_ = {};
  auto* p = prefix_.data();
  decoded_.spineIndex = get(p, 2);
  decoded_.startPage = get(p + 2, 2);
  decoded_.endPage = get(p + 4, 2);
  decoded_.pageCount = get(p + 6, 2);
  decoded_.startWordIndex = get(p + 8, 2);
  decoded_.endWordIndex = get(p + 10, 2);
  decoded_.wordCount = get(p + 12, 2);
  decoded_.paragraphIndex = get(p + 14, 2);
  decoded_.timestamp = get(p + 16, 4);
  decoded_.layoutSignature = get(p + 20, 4);
  decoded_.tableSelection = get(p + 24, 2);
  decoded_.sourceStart = get(p + 26, 4);
  decoded_.sourceEnd = get(p + 30, 4);
  decoded_.scoped = flags & 2;
  decoded_.uploaded = flags & 1;
  decoded_.syncKeyLength = size;
  if ((!clippingHasSourceRange(decoded_) && !clippingSourceRangeBlocked(decoded_) &&
       (decoded_.sourceStart != UINT32_MAX || decoded_.sourceEnd != UINT32_MAX)) ||
      file.read(decoded_.chapterTitle, sizeof(decoded_.chapterTitle)) != int(sizeof(decoded_.chapterTitle)) ||
      !serialization::tryReadPod(file, decoded_.textLength) || decoded_.textLength > CLIPPING_TEXT_MAX ||
      file.available() < decoded_.textLength)
    return false;
  decoded_.chapterTitle[CLIPPING_CHAPTER_TITLE_MAX - 1] = 0;
  decoded_.textOffset = file.position();
  if (payload ? file.read(text_, decoded_.textLength) != int(decoded_.textLength)
              : !file.seekSet(file.position() + decoded_.textLength))
    return false;
  rowEnd_ = file.position();
  return true;
}
bool NativeClippingFile::inspect(const char* path, std::string_view targetKey) {
  auto file = Storage.open(path);
  if (!file) return failure();
  bool ok = header(file, targetKey);
  match_ = SIZE_MAX;
  for (size_t i = 0; ok && i < count_; ++i) {
    ok = record(file, false);
    if (ok && decoded_.scoped && !targetKey.empty() &&
        std::string_view(key_.data(), decoded_.syncKeyLength) == targetKey) {
      if (match_ != SIZE_MAX) ok = false;
      match_ = i;
      matchEnd_ = rowEnd_;
      matchTextAt_ = decoded_.textOffset;
      matchTextBytes_ = decoded_.textLength;
    }
  }
  ok = ok && file.available() == 0;
  const bool closed = file.close();
  return (ok && closed) || failure();
}
bool NativeClippingFile::contains(std::string_view key, bool& found) {
  found = false;
  if (!valid_ || !target(key)) return failure();
  if (!Storage.exists(current_.data())) return !Storage.exists(backup_.data()) || failure();
  if (!inspect(current_.data(), key)) return false;
  found = match_ != SIZE_MAX;
  return true;
}
bool NativeClippingFile::captureReady(bool& missing) {
  missing = false;
  if (!valid_) return failure();
  if (!Storage.exists(current_.data())) {
    if (Storage.exists(backup_.data())) return failure();
    missing = true;
    return true;
  }
  if (!readReady_) {
    if (!inspect(current_.data())) return false;
    nextOrdinal_ = 0;
    nextAt_ = recordsAt_;
    readReady_ = true;
  }
  return true;
}
bool NativeClippingFile::read(size_t ordinal, Clipping& value, std::string_view& passage, std::string_view& key,
                              bool& done) {
  done = false;
  passage = key = {};
  value = {};
  bool missing = false;
  if (!captureReady(missing)) return false;
  if (missing || ordinal >= count_) {
    done = true;
    return true;
  }
  if (ordinal < nextOrdinal_) {
    nextOrdinal_ = 0;
    nextAt_ = recordsAt_;
  }
  auto file = Storage.open(current_.data());
  if (!file) return failure();
  bool ok = file.seekSet(nextAt_);
  while (ok && nextOrdinal_ <= ordinal) {
    ok = record(file, nextOrdinal_ == ordinal);
    if (ok) {
      ++nextOrdinal_;
      nextAt_ = file.position();
    }
  }
  const bool closed = file.close();
  if (!ok || !closed) {
    readReady_ = false;
    return failure();
  }
  value = decoded_;
  passage = {text_, decoded_.textLength};
  key = {key_.data(), decoded_.syncKeyLength};
  return true;
}
bool NativeClippingFile::deletion(size_t ordinal, std::string_view& key, bool& done) {
  key = {};
  done = false;
  bool missing = false;
  if (!captureReady(missing)) return false;
  if (missing || ordinal >= deletedCount_) {
    done = true;
    return true;
  }
  auto file = Storage.open(current_.data());
  if (!file) return failure();
  bool ok = file.seekSet(deletedAt_ + 2);
  uint32_t size = 0;
  for (size_t i = 0; ok && i <= ordinal; ++i)
    ok = serialization::tryReadPod(file, size) && size > 16 && size <= 80 && file.read(key_.data(), size) == int(size);
  const bool closed = file.close();
  if (!ok || !closed) return failure();
  key_[size] = 0;
  key = {key_.data(), size};
  return true;
}
bool NativeClippingFile::projectionReady(NativeProjectionHooks hooks, bool& exists) {
  readReady_ = false;
  if (!valid_ || !hooks.admit || !hooks.prepared || !hooks.barrier || !hooks.admit(hooks.context)) return failure();
  exists = Storage.exists(current_.data());
  if (exists && Storage.exists(backup_.data()) &&
      (!inspect(backup_.data()) || !hooks.admit(hooks.context) || !hooks.barrier(hooks.context, current_.data())))
    return failure();
  if (!exists && Storage.exists(backup_.data())) {
    if (!inspect(backup_.data()) || !hooks.admit(hooks.context) || !Storage.rename(backup_.data(), current_.data()) ||
        !hooks.barrier(hooks.context, current_.data()))
      return failure();
    exists = true;
  }
  if (exists) return inspect(current_.data(), target_.data());
  count_ = deletedCount_ = 0;
  match_ = deletedMatchAt_ = SIZE_MAX;
  return true;
}
bool NativeClippingFile::copy(FsFile& input, FsFile& output, size_t bytes) {
  while (bytes) {
    const auto count = std::min(bytes, transfer_.size());
    if (input.read(transfer_.data(), count) != int(count) || !write(output, transfer_.data(), count)) return false;
    bytes -= count;
  }
  return true;
}
bool NativeClippingFile::writeField(FsFile& file, std::string_view value) {
  return serialization::tryWritePod(file, static_cast<uint32_t>(value.size())) &&
         write(file, value.data(), value.size());
}
bool NativeClippingFile::replacement(FsFile& input, FsFile& output) {
  const auto& value = operation_.value;
  auto* p = prefix_.data();
  put(p, value.spineIndex, 2);
  put(p + 2, value.startPage, 2);
  put(p + 4, value.endPage, 2);
  put(p + 6, value.pageCount, 2);
  put(p + 8, value.startWordIndex, 2);
  put(p + 10, value.endWordIndex, 2);
  put(p + 12, value.wordCount, 2);
  put(p + 14, value.paragraphIndex, 2);
  put(p + 16, value.timestamp, 4);
  put(p + 20, 0, 4);
  put(p + 24, UINT16_MAX, 2);
  put(p + 26, value.sourceStart, 4);
  put(p + 30, value.sourceEnd, 4);
  put(p + 34, operation_.key.size(), 4);
  const auto bytes = static_cast<uint16_t>(operation_.text.empty() ? matchTextBytes_ : operation_.text.size());
  if (!write(output, p, prefix_.size()) || !write(output, operation_.key.data(), operation_.key.size()) ||
      !serialization::tryWritePod(output, uint8_t(3)) ||
      !write(output, value.chapterTitle, sizeof(value.chapterTitle)) || !serialization::tryWritePod(output, bytes))
    return false;
  return operation_.text.empty() ? input.seekSet(matchTextAt_) && copy(input, output, bytes)
                                 : write(output, operation_.text.data(), bytes);
}
bool NativeClippingFile::publish(bool exists, bool retire, NativeProjectionHooks hooks) {
  if (!Storage.exists("/.crosspoint/clippings") && !Storage.mkdir("/.crosspoint/clippings")) return failure();
  const auto rows = static_cast<uint16_t>(count_ + (retire ? 0 : match_ == SIZE_MAX ? 1 : operation_.deleted ? -1 : 0));
  FsFile input, output;
  if (exists) {
    input = Storage.open(current_.data());
    if (!input) return failure();
  }
  if (!hooks.admit(hooks.context) || !Storage.openFileForWrite("NCL", staging_.data(), output)) {
    input.close();
    output.close();
    return failure();
  }
  bool ok = serialization::tryWritePod(output, uint8_t(7)) && serialization::tryWritePod(output, rows);
  if (!exists) {
    ok = ok && writeField(output, title_) && writeField(output, author_) && writeField(output, book_) &&
         serialization::tryWritePod(output, uint16_t(0));
  } else if (retire) {
    ok = ok && input.seekSet(3) && copy(input, output, deletedAt_ - 3) &&
         serialization::tryWritePod(output, static_cast<uint16_t>(deletedCount_ - 1)) &&
         input.seekSet(deletedAt_ + 2) && copy(input, output, deletedMatchAt_ - deletedAt_ - 2) &&
         input.seekSet(deletedMatchEnd_) && copy(input, output, recordsAt_ - deletedMatchEnd_);
  } else {
    ok = ok && input.seekSet(3) && copy(input, output, recordsAt_ - 3);
  }
  for (size_t i = 0; ok && i < count_; ++i) {
    if (!retire && i == match_) {
      if (!operation_.deleted) ok = replacement(input, output);
      ok = ok && input.seekSet(matchEnd_);
    } else {
      ok = record(input, false);
      const auto at = rowAt_, bytes = rowEnd_ - rowAt_;
      ok = ok && input.seekSet(at) && copy(input, output, bytes);
    }
  }
  if (ok && !retire && match_ == SIZE_MAX) ok = replacement(input, output);
  const bool inputClosed = input.close();
  const bool synced = output.sync();
  const bool outputClosed = output.close();
  if (!ok || !inputClosed || !synced || !outputClosed || !hooks.admit(hooks.context) || !inspect(staging_.data()) ||
      !hooks.barrier(hooks.context, staging_.data()) ||
      !hooks.prepared(hooks.context, current_.data(), staging_.data()) || !hooks.admit(hooks.context))
    return failure();
  if ((Storage.exists(backup_.data()) && !Storage.remove(backup_.data())) ||
      (exists && !Storage.rename(current_.data(), backup_.data())) ||
      !Storage.rename(staging_.data(), current_.data()) || !hooks.barrier(hooks.context, current_.data()) ||
      !hooks.admit(hooks.context) || (Storage.exists(backup_.data()) && !Storage.remove(backup_.data())) ||
      !hooks.barrier(hooks.context, current_.data()))
    return failure();
  return true;
}
bool NativeClippingFile::apply(const Patch& patch, NativeProjectionHooks hooks) {
  if (!target(patch.key) ||
      (!patch.deleted && (!clippingHasSourceRange(patch.value) || patch.text.size() > CLIPPING_TEXT_MAX ||
                          !std::memchr(patch.value.chapterTitle, 0, sizeof(patch.value.chapterTitle)))))
    return failure();
  operation_ = patch;
  operation_.key = target_.data();
  bool exists = false;
  if (!projectionReady(hooks, exists)) return false;
  if (operation_.deleted && match_ == SIZE_MAX)
    return (hooks.admit(hooks.context) && hooks.barrier(hooks.context, current_.data())) || failure();
  if (!operation_.deleted && (deletedMatchAt_ != SIZE_MAX ||
                              (match_ == SIZE_MAX && (operation_.text.empty() || count_ == CLIPPING_MAX_PER_BOOK))))
    return failure();
  return publish(exists, false, hooks);
}
bool NativeClippingFile::retireDeletion(std::string_view key, NativeProjectionHooks hooks) {
  if (!target(key)) return failure();
  bool exists = false;
  if (!projectionReady(hooks, exists) || match_ != SIZE_MAX) return failure();
  if (deletedMatchAt_ == SIZE_MAX)
    return (hooks.admit(hooks.context) && hooks.barrier(hooks.context, current_.data())) || failure();
  return publish(exists, true, hooks);
}
