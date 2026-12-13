// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <HalStorage.h>

#include <cstdint>
namespace booksync::storage {
// Segmented journals name their slots "<directory>/NNNNNN.bin" (+ ".bak" or
// ".tmp"). Recovery used to probe every slot up to the cap, about five SD
// metadata lookups per empty slot: 782 page-history slots cost ~4000 lookups
// and ~6 s on every sync start, holding the SD bus while the UI waited.
//
// Returns how many leading slots recovery must probe: one past the highest
// slot number present in one directory walk. Slots past it are all Missing,
// so the probe result is unchanged, holes included. Any walk failure, an
// unexpected name length, or more entries than the walk bound returns
// `slots`, the previous full bounded probe.
inline uint32_t segmentSlotsInUse(const char* directory, uint32_t slots) {
  auto dir = Storage.open(directory, O_RDONLY);
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return slots;
  }
  uint32_t used = 0;
  // Three files per slot (current, staging, backup) plus room for strays.
  const uint32_t bound = slots * 3 + 64;
  for (uint32_t visited = 0; visited <= bound; ++visited) {
    auto entry = dir.openNextFile();
    if (!entry) {
      const bool ok = !dir.iterationFailed() && !dir.allocationFailed();
      return dir.close() && ok ? used : slots;
    }
    char name[32]{};
    const auto length = entry.getName(name, sizeof(name));
    if (!entry.close() || length >= sizeof(name) - 1) break;
    bool digits = length >= 10 && name[6] == '.' && name[7] == 'b' && name[8] == 'i' && name[9] == 'n';
    uint32_t slot = 0;
    for (unsigned i = 0; digits && i < 6; ++i) {
      digits = name[i] >= '0' && name[i] <= '9';
      slot = slot * 10 + uint32_t(name[i] - '0');
    }
    if (!digits) continue;  // Not a slot file: the probe never looks at it either.
    if (slot >= slots) slot = slots - 1;
    if (slot + 1 > used) used = slot + 1;
  }
  dir.close();
  return slots;
}
}  // namespace booksync::storage
