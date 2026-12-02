// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
class GfxRenderer;
class MappedInputManager;
namespace booksync {
class ReaderTools;
struct ReaderToolsDelete {
  void operator()(ReaderTools*) const;
};
using ReaderToolsOwner = std::unique_ptr<ReaderTools, ReaderToolsDelete>;
struct ReaderToolSource {
  void* context = nullptr;
  int (*read)(void*, uint64_t, char*, size_t) = nullptr;
  bool (*navigate)(void*, uint64_t) = nullptr;
  uint32_t (*pageAt)(void*, uint64_t) = nullptr;
  void (*retire)(void*) = nullptr;
};
void showReaderTools(GfxRenderer&, MappedInputManager&, ReaderToolsOwner&, const char* title, const char* cachePath,
                     ReaderToolSource = {});
#ifdef SIMULATOR
bool readerToolControlCenter(uint8_t, int&, int&);
uint8_t readerToolScene();
uint8_t readerToolFocus();
void simulateReaderToolFault(uint8_t);
#endif
}  // namespace booksync
