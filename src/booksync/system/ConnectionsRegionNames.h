// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <I18n.h>

#include <cstring>

namespace booksync {
// Presentation only: persisted route choices and Library region IDs/codes stay
// unchanged. Unknown future/private region codes remain usable as a fallback.
inline const char* connectionRegionName(const char* code) {
  struct Name {
    const char* code;
    StrId label;
  };
  static const Name names[] = {
      {"sea", StrId::STR_CONNECTION_REGION_SEATTLE},       {"lhr", StrId::STR_CONNECTION_REGION_LONDON},
      {"dfw", StrId::STR_CONNECTION_REGION_DALLAS},        {"nyc", StrId::STR_CONNECTION_REGION_NEW_YORK},
      {"sfo", StrId::STR_CONNECTION_REGION_SAN_FRANCISCO}, {"fra", StrId::STR_CONNECTION_REGION_FRANKFURT},
      {"ams", StrId::STR_CONNECTION_REGION_AMSTERDAM},     {"syd", StrId::STR_CONNECTION_REGION_SYDNEY},
#ifdef SIMULATOR
      {"one", StrId::STR_CONNECTION_REGION_ONE},           {"two", StrId::STR_CONNECTION_REGION_TWO},
#endif
  };
  for (const auto& name : names)
    if (std::strcmp(code, name.code) == 0) return I18N.get(name.label);
  return code;
}
}  // namespace booksync
