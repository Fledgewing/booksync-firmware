// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
namespace booksync::server {
// Private pull decoder: one 128-byte input window and caller-owned string arena.
// No JSON tree, payload allocation or truncated strings. Unknown values are
// validated and skipped with a bounded nesting depth. Key views last until key().
class PhaseJson final {
 public:
  typedef int ReadFunction(void*, char*, size_t);
  using Read = ReadFunction*;
  PhaseJson(Read read, void* context, char* arena, size_t capacity)
      : read_(read), context_(context), arena_(arena), capacity_(capacity) {}
  bool expect(char);
  bool next(bool& first, char end);
  bool key(std::string_view&);
  bool text(std::string_view&, size_t maximum);
  bool integer(uint64_t&);
  bool number(double&);
  bool boolean(bool&);
  bool null();
  bool isNull();
  bool skip(unsigned depth = 0);
  bool done();
  bool good() const { return good_; }
  void resetArena() { used_ = 0; }
  void reset() {
    at_ = count_ = used_ = 0;
    good_ = true;
    eof_ = false;
  }

 private:
  Read read_;
  void* context_;
  char* arena_;
  size_t capacity_, used_ = 0;
  std::array<char, 128> input_{};
  std::array<char, 65> key_{};
  size_t at_ = 0, count_ = 0;
  bool good_ = true, eof_ = false;
  int peek();
  int take();
  void space();
  bool fail() {
    good_ = false;
    return false;
  }
  bool string(char*, size_t, size_t maximum, size_t& count);
  bool numeric(char*, size_t, size_t& count);
  bool literal(std::string_view);
};
}  // namespace booksync::server
