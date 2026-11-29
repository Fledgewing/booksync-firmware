// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <HalStorage.h>

#include <array>
#include <string_view>

#include "ClippingStore.h"
#include "NativeProjection.h"

// Closed v7 native clipping file, owned by the sole worker while readers and
// native editors are excluded. Borrowed metadata and >=4096-byte text scratch
// outlive the phase. Streams records/deletions without loading the native index,
// assigning identities, migrating old formats or notifying native producers.
class NativeClippingFile final {
 public:
  struct Patch {
    Clipping value{};
    std::string_view key, text;
    bool deleted = false;
  };
  NativeClippingFile(std::string_view book, std::string_view title, std::string_view author, char* textScratch,
                     size_t capacity);
  bool read(size_t ordinal, Clipping&, std::string_view& text, std::string_view& key, bool& done);
  bool deletion(size_t ordinal, std::string_view& key, bool& done);
  // Keep closed-file mutation boundaries visible in optimized image evidence.
  __attribute__((noinline)) bool apply(const Patch&, NativeProjectionHooks);
  // Metadata-only exact-key lookup; never overwrites borrowed payload scratch.
  bool contains(std::string_view key, bool& found);
  // Only an acknowledged, fully scoped native tombstone may call this. Never
  // retire a legacy key or a key still present in the live native records.
  __attribute__((noinline)) bool retireDeletion(std::string_view key, NativeProjectionHooks);

  const char* currentPath() const { return current_.data(); }

 private:
  std::string_view book_, title_, author_;
  char* text_;
  size_t capacity_;
  std::array<char, 96> current_{}, staging_{}, backup_{};
  std::array<uint8_t, 38> prefix_{};
  std::array<uint8_t, 128> transfer_{};
  std::array<char, 81> key_{}, target_{};
  Clipping decoded_{};
  Patch operation_{};
  uint16_t count_ = 0, deletedCount_ = 0;
  size_t recordsAt_ = 0, deletedAt_ = 0, rowAt_ = 0, rowEnd_ = 0;
  size_t match_ = SIZE_MAX, matchEnd_ = 0, matchTextAt_ = 0, matchTextBytes_ = 0;
  size_t deletedMatchAt_ = SIZE_MAX, deletedMatchEnd_ = 0;
  size_t nextAt_ = 0, nextOrdinal_ = 0;
  bool valid_ = false, readReady_ = false;
  bool field(FsFile&, bool compareBook);
  bool header(FsFile&, std::string_view target);
  bool record(FsFile&, bool payload);
  bool inspect(const char*, std::string_view target = {});
  bool captureReady(bool& missing);
  bool projectionReady(NativeProjectionHooks, bool& exists);
  bool copy(FsFile&, FsFile&, size_t);
  bool writeField(FsFile&, std::string_view);
  bool replacement(FsFile&, FsFile&);
  bool publish(bool exists, bool retire, NativeProjectionHooks);
  bool target(std::string_view);
};
static_assert(sizeof(NativeClippingFile) <= 1536);
