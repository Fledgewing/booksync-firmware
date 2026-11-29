// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <HalStorage.h>

#include <array>
#include <string_view>

#include "BookmarkStore.h"
#include "NativeProjection.h"

// Worker-owned, closed native bookmark file. No global store, reader, task,
// identity issuance or producer notification. Borrowed metadata outlives this
// phase object. Fixed paths/transfer storage are reused rather than allocating
// the native index or per-record buffers. Filenames never prove book identity.
class NativeBookmarkFile final {
 public:
  struct Patch {
    Bookmark value{};
    std::array<uint8_t, 16> id{};
    uint64_t nativeGeneration = 0;
    bool deleted = false;
  };
  NativeBookmarkFile(std::string_view book, std::string_view title, std::string_view author);
  // Read-only, current-only capture. Old versions remain unbound and unchanged.
  // The caller holds the same closed-file lease across sequential reads.
  bool read(size_t ordinal, Bookmark&, std::array<uint8_t, 16>&, uint64_t& generation, bool& done);
  // Exact UUID only. Preserve user generation, unrelated rows and original
  // metadata. Unsupported old formats defer to the normal native migration.
  // Keep the closed-file mutation entry visible in optimized image evidence.
  __attribute__((noinline)) bool apply(const Patch&, NativeProjectionHooks);

  const char* currentPath() const { return current_.data(); }

 private:
  std::string_view book_, title_, author_;
  std::array<char, 96> current_{}, staging_{}, backup_{};
  std::array<uint8_t, 140> record_{};
  std::array<uint8_t, 128> transfer_{};
  uint64_t generation_ = 0;
  size_t recordsAt_ = 0, match_ = SIZE_MAX;
  uint16_t count_ = 0;
  uint8_t version_ = 0;
  bool valid_ = false, readReady_ = false;
  size_t recordBytes() const;
  bool field(FsFile&, bool compareBook);
  bool header(FsFile&);
  bool record(FsFile&);
  bool inspect(const char*, const Patch* = nullptr);
  bool copy(FsFile&, FsFile&, size_t);
  bool writeField(FsFile&, std::string_view);
  void encode(const Patch&);
};
static_assert(sizeof(NativeBookmarkFile) <= 1024);
