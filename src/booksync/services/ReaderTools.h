// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>

#include "booksync/interface/Commands.h"
#include "booksync/interface/ReaderTools.h"
namespace booksync {
enum class DictionaryStep : uint8_t { Pending, Found, Missing, Error, Empty };
struct ReaderToolPorts {
  void* context = nullptr;
  bool (*catalog)(void*, uint16_t, ReaderToolsView&) = nullptr;
  DictionaryStep (*lookup)(void*, bool, ReaderToolsView&) = nullptr;
  void (*cancelLookup)(void*) = nullptr;
  bool (*selectDictionary)(void*, uint16_t) = nullptr;
  bool (*definition)(void*, uint16_t, ReaderToolsView&) = nullptr;
  // At most capacity bytes per step; negative is a read error, zero is EOF.
  int (*read)(void*, uint64_t, char*, size_t) = nullptr;
  bool (*openMatch)(void*, uint64_t) = nullptr;
  bool (*fullDefinition)(void*) = nullptr;
  uint32_t (*pageAt)(void*, uint64_t) = nullptr;
};
class ReaderTools {
 public:
  bool enterTools(uint64_t, const char*, bool, ReaderToolScene);
  void readTools(ReaderToolsView& out) const { out = view_; }
  CommandStatus submitTools(ReaderToolRequest);
  bool workTools(ReaderToolPorts);
  void retireTools(uint64_t, ReaderToolPorts);

 private:
  struct Hit {
    uint64_t offset = 0;
    uint32_t page = 0, chapter = 0;
    std::array<char, 96> snippet{};
    uint8_t length = 0;
  };
  ReaderToolsView view_{};
  std::array<Hit, 6> hits_{};
  std::array<char, 256> chunk_{};
  std::array<char, 96> history_{};
  std::array<char, 48> needle_{};
  uint64_t latestEpoch_ = 0, cursor_ = 0;
  // Bounded TXT heading scratch, reused across 256-byte read steps. No I/O or heap allocation.
  std::array<char, 32> heading_{};
  uint32_t chapter_ = 0;
  uint8_t headingLength_ = 0;
  uint16_t dictionaryKey_ = 0;
  uint8_t hitCount_ = 0, historyCount_ = 0, historyNext_ = 0, needleLength_ = 0;
  bool searchSupported_ = false, catalogPending_ = false, lookupStarted_ = false, selectPending_ = false,
       definitionPending_ = false, openPending_ = false;
  uint8_t wantedMatch_ = 0;
  bool stopped_ = false, fullDefinitionPending_ = false;
  void searchWindow();
  void startSearch();
};
static_assert(sizeof(ReaderTools) <= 2304);
}  // namespace booksync
