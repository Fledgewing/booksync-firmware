// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string_view>

enum class HalHttpEncoding { Identity, Gzip, Unsupported };
inline HalHttpEncoding halHttpEncoding(std::string_view value) {
  while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) value.remove_prefix(1);
  while (!value.empty() && (value.back() == ' ' || value.back() == '\t')) value.remove_suffix(1);
  const auto equals = [value](std::string_view expected) {
    if (value.size() != expected.size()) return false;
    for (size_t i = 0; i < value.size(); ++i) {
      char ch = value[i];
      if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
      if (ch != expected[i]) return false;
    }
    return true;
  };
  return value.empty() || equals("identity") ? HalHttpEncoding::Identity
         : equals("gzip")                    ? HalHttpEncoding::Gzip
                                             : HalHttpEncoding::Unsupported;
}
