// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "NativeAnnotationLedger.h"

namespace booksync::server {
enum class AnnotationIndexLoad : uint8_t { Missing, Ready, Conflict, Unreadable };
// Monotonic, sorted routing inventory. Membership never grants ownership: every
// selected replica/producer claim still validates its complete independent key.
// A closed worker streams this index instead of holding directory and leaf
// readers together or allocating an in-memory UUID array.
class AnnotationIndex final {
 public:
  static constexpr uint32_t MaxRows = 2048;
  using Admission = bool (*)(void*);
  AnnotationIndex(storage::PublishPaths paths, NativeAnnotationLedgerKey key, Admission admission, void* context)
      : paths_(paths), key_(key), admission_(admission), context_(context) {}
  AnnotationIndex(const AnnotationIndex&) = delete;
  AnnotationIndex& operator=(const AnnotationIndex&) = delete;
  AnnotationIndexLoad load(uint32_t& count);
  bool ensure(const std::array<uint8_t, 16>&);
  bool at(uint32_t ordinal, std::array<uint8_t, 16>&, bool& done);
  // Missing current only, complete tuple required; membership is append-only.
  bool recover();

 private:
  static constexpr size_t Header = 92, MaxHeader = Header + 3 * 128;
  storage::PublishPaths paths_;
  NativeAnnotationLedgerKey key_;
  Admission admission_;
  void* context_;
  std::array<char, MaxHeader> header_{};
  std::array<uint8_t, 16> id_{}, previous_{};
  uint32_t count_ = 0;
  size_t rowsAt_ = 0;
  bool ready_ = false, conflict_ = false;
  bool indexAdmitted() const;
  bool validKey() const;
  bool validate(FsFile&);
  static bool validator(FsFile&, void*);
};
static_assert(sizeof(AnnotationIndex) <= 1024);
}  // namespace booksync::server
