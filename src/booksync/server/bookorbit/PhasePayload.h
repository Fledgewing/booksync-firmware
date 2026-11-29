// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <HalStorage.h>

#include "LiveAdapter.h"
namespace booksync::server {
// Disposable worker spool; immutable once closed, never a remote commit receipt.
// It opens lazily for upload, after retained trust has closed its native reader,
// and closes on the final read before HTTP opens its response cursor.
class PhasePayload final {
 public:
  using Permitted = bool (*)();
  static constexpr size_t Maximum = 4 * 1024 * 1024;
  explicit PhasePayload(Permitted permitted) : permitted_(permitted) {}
  ~PhasePayload() { close(); }
  bool begin();
  bool raw(std::string_view);
  bool text(std::string_view);
  bool integer(uint64_t);
  bool number(double);
  __attribute__((noinline)) bool textField(std::string_view prefix, std::string_view value);
  __attribute__((noinline)) bool integerField(std::string_view prefix, uint64_t value);
  bool boolean(bool value) { return raw(value ? "true" : "false"); }
  bool seal();
  HttpBody body() { return sealed_ ? HttpBody{size_, read, this} : HttpBody{}; }
  void close();

 private:
  static constexpr const char* Path = "/.booksync/phase.request.tmp";
  Permitted permitted_;
  FsFile file_;
  size_t size_ = 0, offset_ = 0;
  bool writing_ = false, sealed_ = false;
  static size_t read(void*, size_t, uint8_t*, size_t);
};
}  // namespace booksync::server
