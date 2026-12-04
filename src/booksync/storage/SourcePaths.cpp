// SPDX-License-Identifier: GPL-3.0-or-later
#include "SourcePaths.h"

#include <cstdio>
#include <cstring>
namespace booksync::storage {
bool SourcePaths::set(ScopeView scope, const SourceIdentity& source, std::string_view suffix) {
  Revision digest;
  if (!valid(source) || suffix.size() > 24 ||
      !SourceFile::lookupDigest({scope.server,
                                 scope.account,
                                 {reinterpret_cast<const char*>(source.book.bytes.data()), 16},
                                 {reinterpret_cast<const char*>(source.edition.bytes.data()), 16},
                                 {reinterpret_cast<const char*>(source.revision.bytes.data()), 32}},
                                digest))
    return false;
  char key[65]{};
  constexpr char hex[] = "0123456789abcdef";
  for (size_t i = 0; i < 32; ++i) {
    key[2 * i] = hex[digest.bytes[i] >> 4];
    key[2 * i + 1] = hex[digest.bytes[i] & 15];
  }
  const int n = std::snprintf(paths_[0].data(), paths_[0].size(), "/.booksync/native-%s%.*s", key, int(suffix.size()),
                              suffix.data());
  if (n <= 0 || size_t(n) + 4 >= paths_[0].size()) return false;
  for (size_t i = 1; i < 3; ++i) {
    // n + suffix + NUL was checked above; keep that bound visible to GCC.
    std::memcpy(paths_[i].data(), paths_[0].data(), static_cast<size_t>(n));
    std::memcpy(paths_[i].data() + n, i == 1 ? ".tmp" : ".bak", 5);
  }
  return true;
}
}  // namespace booksync::storage
