// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "SupportInfo.h"
namespace SupportInfo {
namespace detail {
template <class Settings>
constexpr uint8_t Settings::* supportByteMember(uint8_t Settings::* member) {
  return member;
}
template <class Settings>
constexpr uint8_t Settings::* supportByteMember(uint16_t Settings::*) {
  return nullptr;
}
}  // namespace detail
// The same manually reviewed allowlist as the native exporter, represented as
// flash-resident member pointers instead of 127 separate load/store sequences.
// No raw offsets, layout assumptions, extra stack workspace or runtime registry.
// The language value is deliberately left to the native privacy normalizer.
template <class Settings>
void captureSupportScalars(const Settings& settings, Snapshot& data) {
  static constexpr uint8_t Settings::* members[] = {
#define SUPPORT_LANGUAGE_CODE() nullptr,
#define SUPPORT_PREF(name) detail::supportByteMember(&Settings::name),
#include "SupportPreferences.inc"
#undef SUPPORT_PREF
#undef SUPPORT_LANGUAGE_CODE
  };
  static_assert(sizeof(members) / sizeof(members[0]) == PreferenceCount);
  constexpr unsigned special = [] {
    unsigned count = 0;
    for (auto member : members)
      if (!member) ++count;
    return count;
  }();
  static_assert(special == 4, "Review every new wide scalar or language conversion");
  for (unsigned i = 0; i < PreferenceCount; ++i)
    if (members[i]) data.preferences[i] = settings.*members[i];
  data.preferences[frontlightScheduleStart] = settings.frontlightScheduleStart;
  data.preferences[frontlightScheduleEnd] = settings.frontlightScheduleEnd;
  data.preferences[keyboardLayouts] = settings.keyboardLayouts;
}
}  // namespace SupportInfo
