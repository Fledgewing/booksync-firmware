// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "FilePublish.h"
#include "SourceFile.h"
namespace booksync::storage {
// A bucket locator only. Every reader still validates the embedded full tuple.
class SourcePaths {
 public:
  bool set(ScopeView, const SourceIdentity&, std::string_view suffix);
  PublishPaths paths() const { return {paths_[0].data(), paths_[1].data(), paths_[2].data()}; }

 private:
  std::array<std::array<char, 128>, 3> paths_{};
};
}  // namespace booksync::storage
