// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string_view>

// The Library worker needs only file classification, not Arduino String,
// directory sorting or the native filesystem implementation.
namespace FsHelpers {
inline bool hasEpubExtension(std::string_view path) {
  constexpr std::string_view extension = ".epub";
  if (path.size() < extension.size()) return false;
  path.remove_prefix(path.size() - extension.size());
  for (size_t i = 0; i < extension.size(); ++i) {
    const unsigned char c = path[i];
    if ((c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c) != extension[i]) return false;
  }
  return true;
}
}  // namespace FsHelpers
