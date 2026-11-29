// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>
#include <initializer_list>

#include "Identity.h"

namespace booksync::storage {
// Worker-owned full-file evidence. The binding must come from retained F08
// authority; this class never issues identity or treats a filename as identity.
// closed() also proves the caller's writer/read exclusion and admission. It is
// checked before opening, between every bounded read, and after closing.
class SourceFile final {
 public:
  using Closed = bool (*)(void*);
  SourceFile(const BindingView& binding, Closed closed, void* context);
  // Initial read-only digest before independent identity issuance. This grants
  // fingerprint access only; verify() still requires a retained F08 binding.
  SourceFile(Closed closed, void* context);
  ~SourceFile();
  SourceFile(const SourceFile&) = delete;
  SourceFile& operator=(const SourceFile&) = delete;
  bool verify(const SourceIdentity&, std::string_view path);
  // Reuse the same bounded context for a closed native file or prepared
  // sibling. This digest grants no book identity and changes no binding.
  // path is null-terminated. Missing/read/close/admission failures return false
  // with an empty output; callers must prove absence separately.
  bool fingerprint(const char* path, Revision&);
  enum class Step : uint8_t { Working, Verified, Mismatch, Unavailable };
  // Cooperative alternative. begin performs no file I/O; step reads at most
  // min(allowance, 256) bytes and closes its handle before returning. The caller
  // retains the same closed-writer proof for the complete verification lifetime.
  bool begin(const SourceIdentity&, std::string_view path);
  Step step(uint16_t allowance = 256);
  Step result() const { return result_; }
  // Length-framed routing digest only. Never issues identity or source proof.
  static bool lookupDigest(std::initializer_list<std::string_view>, Revision&);

 private:
  struct Hash;
  SourceIdentity source_{};
  std::array<char, 1025> path_{};
  std::array<uint8_t, 256> buffer_{};
  std::unique_ptr<Hash> hash_;
  Closed closed_;
  void* context_;
  bool valid_ = false, sized_ = false, probe_ = false;
  uint64_t offset_ = 0, size_ = 0;
  Step result_ = Step::Unavailable;
};
static_assert(sizeof(SourceFile) <= 2 * 1024);
}  // namespace booksync::storage
