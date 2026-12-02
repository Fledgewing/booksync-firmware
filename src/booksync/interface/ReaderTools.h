// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
namespace booksync {
enum class ReaderToolScene : uint8_t {
  Menu,
  DictionaryList,
  DictionaryEmpty,
  DictionaryLookup,
  DictionaryNoMatch,
  DictionaryError,
  DictionaryChange,
  DictionaryDefinition,
  SearchEntry,
  SearchProgress,
  SearchEmpty,
  SearchError,
  SearchUnsupported,
  SearchStop,
  SearchMatches,
  LookupEntry
};
enum class ReaderToolAction : uint8_t {
  Dictionary,
  LookupEntry,
  Search,
  SetText,
  RunLookup,
  RunSearch,
  PickDictionary,
  SaveDictionary,
  RefreshDictionary,
  DictionaryPage,
  DefinitionPage,
  FullDefinition,
  SearchPage,
  OpenMatch,
  AskStop,
  KeepSearching,
  Stop,
  Back
};
struct ReaderDictionaryRow {
  std::array<char, 48> name{};
  uint16_t key = 0;
  bool selected = false;
};
struct ReaderSearchRow {
  std::array<char, 96> snippet{};
  uint8_t key = 0;
  uint32_t page = 0, chapter = 0;
};
struct ReaderToolsView {
  uint64_t epoch = 0, revision = 0;
  std::array<char, 64> title{};
  std::array<char, 48> text{}, word{}, dictionaryName{};
  std::array<char, 384> definition{};
  std::array<ReaderDictionaryRow, 3> dictionaries{};
  std::array<ReaderSearchRow, 3> matches{};
  uint16_t dictionaryPage = 0, definitionPage = 0;
  uint8_t dictionaryCount = 0, matchCount = 0, searchPage = 0;
  ReaderToolScene scene = ReaderToolScene::Menu;
  bool open = false, dictionaryMore = false, definitionMore = false, limited = false, nativeDefinition = false;
};
struct ReaderToolRequest {
  uint64_t epoch = 0, revision = 0;
  ReaderToolAction action = ReaderToolAction::Back;
  uint16_t value = 0;
  std::array<char, 48> text{};
};
static_assert(sizeof(ReaderToolsView) <= 1152);
}  // namespace booksync
