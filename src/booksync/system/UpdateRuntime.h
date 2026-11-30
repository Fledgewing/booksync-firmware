// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
namespace booksync {
// Foreground activity owner only; no renderer or borrowed service handle in UI.
bool beginUpdates();
void endUpdates();
void workUpdates(bool visible);
void acknowledgeUpdateFrame(uint64_t revision);
bool updateAwaitingBoot();
#ifdef SIMULATOR
namespace update {
struct FetchIo;
struct NativeConfig;
}  // namespace update
class Library;
}
#include "UpdateFetch.h"
#include "UpdateNative.h"
namespace booksync {
struct UpdateScenarioPorts {
  HalUpdateIo* slots = nullptr;
  update::NativeConfig config{};
  update::FetchIo transport{};
  const char* product = nullptr;
};
bool updateScenarioPorts(UpdateScenarioPorts);
bool updateScenarioBoot();
#endif
}
