// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Capture.h"
namespace booksync::reader {
// Worker prepares an exact source/scope binding before a native open. Main-loop
// load reads this bounded record only; it never hashes a book or performs HTTP.
class PreparedCapture final {
 public:
  PreparedCapture(storage::ScopeView scope, std::string_view path) : scope_(scope), path_(path) {}
  bool save(std::string_view boundPayload);
  bool load(OpenCapture&);

 private:
  storage::ScopeView scope_;
  std::string_view path_;
  std::array<std::array<char, 128>, 3> paths_{};
  std::array<char, 2524> bytes_{};
  size_t size_ = 0;
  bool route();
  storage::PublishPaths paths() const { return {paths_[0].data(), paths_[1].data(), paths_[2].data()}; }
  bool matches(std::string_view, OpenCapture&) const;
  static bool validate(FsFile&, void*);
};
}  // namespace booksync::reader
