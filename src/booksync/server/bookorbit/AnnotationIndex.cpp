// SPDX-License-Identifier: GPL-3.0-or-later
#include "AnnotationIndex.h"

#include <Logging.h>

#include <cstring>
namespace booksync::server {
namespace {
uint32_t get(const char* p, size_t n) {
  uint32_t v = 0;
  for (size_t i = 0; i < n; ++i) v |= uint32_t(uint8_t(p[i])) << (8 * i);
  return v;
}
void put(char* p, uint32_t v, size_t n) {
  for (size_t i = 0; i < n; ++i) p[i] = char(v >> (8 * i));
}
uint32_t sum(uint32_t v, const void* data, size_t n) {
  auto* p = static_cast<const uint8_t*>(data);
  for (size_t i = 0; i < n; ++i) v = (v ^ p[i]) * 16777619U;
  return v;
}
bool identified(const std::array<uint8_t, 16>& id) {
  for (auto b : id)
    if (b) return true;
  return false;
}
bool text(std::string_view s) { return !s.empty() && s.size() <= 128 && s.find('\0') == s.npos; }
bool failure() {
  LOG_ERR("BNI", "Annotation inventory retained without proof");
  return false;
}
}  // namespace
bool AnnotationIndex::indexAdmitted() const { return admission_ && admission_(context_); }
bool AnnotationIndex::validKey() const {
  if (!storage::FilePublish::pathsValid(paths_) || !storage::valid(key_.source) || !text(key_.scope.server) ||
      !text(key_.scope.account) || !text(key_.document) || uint8_t(key_.kind) > uint8_t(AnnotationKind::Bookmark))
    return false;
  auto a = reinterpret_cast<uintptr_t>(header_.data());
  for (auto part : {key_.scope.server, key_.scope.account, key_.document}) {
    auto b = reinterpret_cast<uintptr_t>(part.data());
    if (a <= b ? b - a < header_.size() : a - b < part.size()) return false;
  }
  return true;
}
bool AnnotationIndex::validate(FsFile& file) {
  ready_ = false;
  if (!validKey() || !indexAdmitted() || file.fileSize() < Header || file.read(header_.data(), Header) != int(Header))
    return false;
  auto* h = header_.data();
  const auto count = get(h + 16, 4), bytes = get(h + 4, 4), expected = get(h + 8, 4);
  size_t length = Header;
  for (size_t pos = 84; pos < 90; pos += 2) {
    const auto n = get(h + pos, 2);
    if (!n || n > 128) return false;
    length += n;
  }
  if (std::string_view(h, 4) != "BNI1" || !count || count > MaxRows || get(h + 13, 3) || get(h + 90, 2) ||
      bytes != length + 16 * count || file.fileSize() != bytes ||
      file.read(h + Header, length - Header) != int(length - Header))
    return false;
  if (uint8_t(h[12]) != uint8_t(key_.kind) || std::memcmp(h + 20, key_.source.book.bytes.data(), 16) ||
      std::memcmp(h + 36, key_.source.edition.bytes.data(), 16) ||
      std::memcmp(h + 52, key_.source.revision.bytes.data(), 32)) {
    conflict_ = true;
    return false;
  }
  size_t offset = Header, pos = 84;
  for (auto part : {key_.scope.server, key_.scope.account, key_.document}) {
    if (get(h + pos, 2) != part.size() || std::string_view(h + offset, part.size()) != part) {
      conflict_ = true;
      return false;
    }
    offset += part.size();
    pos += 2;
  }
  uint32_t hash = sum(2166136261U, h + 12, length - 12);
  previous_.fill(0);
  for (uint32_t i = 0; i < count; ++i) {
    if (!indexAdmitted() || file.read(id_.data(), 16) != 16 || !identified(id_) || (i && !(previous_ < id_)))
      return false;
    hash = sum(hash, id_.data(), 16);
    previous_ = id_;
  }
  char extra;
  if (hash != expected || file.read(&extra, 1) != 0 || !indexAdmitted()) return false;
  rowsAt_ = length;
  count_ = count;
  ready_ = true;
  return true;
}
bool AnnotationIndex::validator(FsFile& file, void* p) { return static_cast<AnnotationIndex*>(p)->validate(file); }
AnnotationIndexLoad AnnotationIndex::load(uint32_t& count) {
  count = 0;
  ready_ = false;
  conflict_ = false;
  if (!validKey() || !indexAdmitted()) return AnnotationIndexLoad::Unreadable;
  if (!Storage.exists(paths_.current) && !Storage.exists(paths_.backup)) return AnnotationIndexLoad::Missing;
  storage::FilePublish publication(paths_, validator, this);
  if (!publication.confirm() || !indexAdmitted())
    return conflict_ ? AnnotationIndexLoad::Conflict : AnnotationIndexLoad::Unreadable;
  count = count_;
  return AnnotationIndexLoad::Ready;
}
bool AnnotationIndex::at(uint32_t ordinal, std::array<uint8_t, 16>& output, bool& done) {
  output.fill(0);
  done = false;
  uint32_t count = 0;
  if ((!ready_ && load(count) != AnnotationIndexLoad::Ready) || !indexAdmitted() || ordinal > count_) return failure();
  if (ordinal == count_) {
    done = true;
    return true;
  }
  FsFile file = Storage.open(paths_.current, O_RDONLY);
  const bool ok = file && file.seekSet(rowsAt_ + 16 * ordinal) && file.read(output.data(), 16) == 16 && indexAdmitted();
  file.close();
  return ok || failure();
}
bool AnnotationIndex::ensure(const std::array<uint8_t, 16>& requested) {
  // Snapshot before validators reuse member UUID scratch.
  const auto wanted = requested;
  if (!identified(wanted) || !indexAdmitted()) return failure();
  uint32_t oldCount = 0;
  const auto status = load(oldCount);
  const bool fresh = status == AnnotationIndexLoad::Missing;
  if (!fresh && status != AnnotationIndexLoad::Ready) return failure();
  uint32_t insert = oldCount;
  if (!fresh) {
    for (uint32_t i = 0; i < oldCount; ++i) {
      bool done = false;
      if (!at(i, id_, done)) return false;
      if (id_ == wanted) return true;
      if (wanted < id_) {
        insert = i;
        break;
      }
    }
  }
  if (oldCount >= MaxRows) return failure();
  const size_t length = Header + key_.scope.server.size() + key_.scope.account.size() + key_.document.size();
  const size_t bytes = length + 16 * (oldCount + 1);
  storage::FilePublish publication(paths_, validator, this);
  if (!publication.begin(bytes)) return failure();
  header_.fill(0);
  auto* h = header_.data();
  std::memcpy(h, "BNI1", 4);
  put(h + 4, bytes, 4);
  h[12] = char(key_.kind);
  put(h + 16, oldCount + 1, 4);
  std::memcpy(h + 20, key_.source.book.bytes.data(), 16);
  std::memcpy(h + 36, key_.source.edition.bytes.data(), 16);
  std::memcpy(h + 52, key_.source.revision.bytes.data(), 32);
  size_t offset = Header, pos = 84;
  for (auto part : {key_.scope.server, key_.scope.account, key_.document}) {
    put(h + pos, part.size(), 2);
    std::memcpy(h + offset, part.data(), part.size());
    offset += part.size();
    pos += 2;
  }
  uint32_t hash = sum(2166136261U, h + 12, length - 12);
  // Two streaming passes: first checksum, then publication. The only reader is
  // closed before finish() validates/promotes the staged file.
  for (unsigned pass = 0; pass < 2; ++pass) {
    FsFile old;
    if (!fresh) {
      old = Storage.open(paths_.current, O_RDONLY);
      if (!old || !old.seekSet(length)) {
        old.close();
        return failure();
      }
    }
    bool ok = true;
    if (pass) {
      put(h + 8, hash, 4);
      ok = publication.write(h, length);
    }
    for (uint32_t i = 0; ok && i <= oldCount; ++i) {
      if (i == insert)
        id_ = wanted;
      else if (old.read(id_.data(), 16) != 16) {
        ok = false;
        break;
      }
      if (!indexAdmitted()) {
        ok = false;
        break;
      }
      if (pass)
        ok = publication.write(id_.data(), 16);
      else
        hash = sum(hash, id_.data(), 16);
    }
    old.close();
    if (!ok) return failure();
  }
  if (!indexAdmitted() || !(fresh ? publication.finishNew() : publication.finish())) return failure();
  return load(oldCount) == AnnotationIndexLoad::Ready;
}
bool AnnotationIndex::recover() {
  if (!validKey() || !indexAdmitted()) return failure();
  if (!Storage.exists(paths_.current) && !storage::FilePublish::restoreBackup(paths_, validator, this))
    return failure();
  uint32_t count = 0;
  return load(count) == AnnotationIndexLoad::Ready || failure();
}
}  // namespace booksync::server
