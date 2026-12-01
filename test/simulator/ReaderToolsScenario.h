// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "SettingsControlScenario.h"
#include "activities/reader/EpubReaderActivity.h"
#include "activities/reader/TxtReaderActivity.h"
#include "booksync/interface/ReaderTools.h"
#include "booksync/system/ReaderToolsScreen.h"
namespace readerToolsScenario {
using namespace booksync;
using settingsControlScenario::capture;
using settingsControlScenario::require;
using S = ReaderToolScene;
inline bool press(unsigned i) {
  if (mappedInputManager.hasTouch()) {
    int x = 0, y = 0;
    require(readerToolControlCenter(i, x, y), "reader tool target");
    settingsControlScenario::injectTap(x, y);
    return true;
  }
  require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "button focus fence");
  if (readerToolFocus() != i) {
    mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
    return false;
  }
  mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  return true;
}
inline bool tick() {
  const auto* out = std::getenv("BOOKSYNC_C4_READER");
  if (!out) return false;
  static unsigned stage = 0, wait = 0, letter = 0, round = 0;
  static uint32_t page = 0, matchPage = 0;
  static ReaderToolsView v;
  static bool dictionaryCaptured = false, matchesCaptured = false, entryCaptured = false;
  mappedInputManager.simulatorClearInputFrame();
  auto back = []() { mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back); };
  if (wait) {
    --wait;
    return true;
  }
  homeLibrary().readReaderTools(v);
  auto expect = [](S s) { require(readerToolScene() == uint8_t(s), "reader scene transition"); };
  auto enter = [&]() {
    auto* reader = dynamic_cast<TxtReaderActivity*>(activityManager.simulatorCurrentActivity());
    require(reader, "native TXT parent");
    page = reader->getScreenshotInfo().currentPage;
    require(reader->openReaderSettingsMenu(), "native TXT menu intent");
  };
  if (stage == 0) {
    showHome(renderer, mappedInputManager, HalDisplay::FULL_REFRESH);
    stage = 1;
    wait = 8;
    return true;
  }
  if (stage == 1) {
    activityManager.goToReader("/Books/The Lantern Room.txt", true);
    stage = 2;
    wait = 12;
    return true;
  }
  if (stage == 2) {
    enter();
    stage = 3;
    wait = 5;
    return true;
  }
  if (stage == 3) {
    expect(S::Menu);
    capture(out, "reader-tools-menu");
    if (press(0)) {
      stage = 4;
      wait = 6;
    }
    return true;
  }
  if (stage == 4) {
    expect(S::DictionaryList);
    require(v.dictionaryCount == 2 && v.dictionaries[0].selected && !v.dictionaries[1].selected,
            "reader default is the only selected dictionary before a book override");
    if (!dictionaryCaptured) {
      capture(out, "dictionary-list");
      dictionaryCaptured = true;
    }
    if (press(1)) {
      stage = 5;
      wait = 3;
    }
    return true;
  }
  if (stage == 5) {
    if (press(2)) {
      stage = 6;
      wait = 4;
    }
    return true;
  }
  if (stage == 6) {
    expect(S::DictionaryChange);
    capture(out, "dictionary-change");
    back();
    stage = 7;
    wait = 4;
    return true;
  }
  if (stage == 7) {
    expect(S::DictionaryList);
    back();
    stage = 8;
    wait = 5;
    return true;
  }
  if (stage == 8) {
    enter();
    stage = 9;
    wait = 5;
    return true;
  }
  if (stage == 9) {
    if (press(1)) {
      stage = 10;
      letter = 0;
      wait = 4;
    }
    return true;
  }
  if (stage == 10) {
    expect(S::LookupEntry);
    const char* word = round == 1 ? "zzzz" : "lantern";
    if (letter < std::strlen(word)) {
      const char* keys = "qwertyuiopasdfghjkl zxcvbnm";
      const auto* found = std::strchr(keys, word[letter]);
      require(found, "synthetic lookup key");
      if (press(3 + unsigned(found - keys))) {
        ++letter;
        wait = 2;
      }
      return true;
    }
    capture(out, "dictionary-entry");
    if (round == 0) simulateReaderToolFault(2);
    if (round == 2) simulateReaderToolFault(3);
    if (press(1)) {
      stage = 11;
    }
    return true;
  }
  if (stage == 11) {
    if (round == 0) {
      capture(out, "dictionary-lookup");
      expect(S::DictionaryLookup);
      simulateReaderToolFault(0);
      stage = 12;
      wait = 12;
      return true;
    }
    stage = 12;
    wait = 12;
    return true;
  }
  if (stage == 12) {
    if (round == 0) {
      expect(S::DictionaryDefinition);
      capture(out, "dictionary-definition");
    } else if (round == 1) {
      expect(S::DictionaryNoMatch);
      capture(out, "dictionary-no-match");
    } else if (round == 2) {
      expect(S::DictionaryError);
      capture(out, "dictionary-error");
      simulateReaderToolFault(0);
    } else {
      expect(S::DictionaryEmpty);
      capture(out, "dictionary-empty");
    }
    back();
    stage = 13;
    wait = 6;
    return true;
  }
  if (stage == 13) {
    auto* reader = dynamic_cast<TxtReaderActivity*>(activityManager.simulatorCurrentActivity());
    require(reader && reader->getScreenshotInfo().currentPage == page, "dictionary preserved reading place");
    if (++round < 4) {
      if (round == 3) {
        require(Storage.rename("/dictionaries", "/hidden-dictionaries"), "remove dictionary fixture");
      }
      stage = 8;
      return true;
    }
    require(Storage.rename("/hidden-dictionaries", "/dictionaries"), "restore dictionary fixture");
    stage = 14;
    return true;
  }
  if (stage == 14) {
    enter();
    stage = 15;
    wait = 5;
    return true;
  }
  if (stage == 15) {
    if (press(2)) {
      stage = 16;
      letter = 0;
      wait = 4;
    }
    return true;
  }
  if (stage == 16) {
    expect(S::SearchEntry);
    const char* word = "lantern";
    if (letter < std::strlen(word)) {
      const auto* k = std::strchr("qwertyuiopasdfghjkl zxcvbnm", word[letter]);
      if (press(3 + unsigned(k - "qwertyuiopasdfghjkl zxcvbnm"))) {
        ++letter;
        wait = 2;
      }
      return true;
    }
    stage = 32;
    return true;
  }
  if (stage == 32) {
    // Return to the initial q key through real input after entering the sample.
    if (!entryCaptured) {
      require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "entry focus fence");
      if (!mappedInputManager.hasTouch() && readerToolFocus() != 3) {
        mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
        return true;
      }
      capture(out, "search-entry");
      entryCaptured = true;
    }
    stage = 33;
    return true;
  }
  if (stage == 33) {
    require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "search action fence");
    if (!mappedInputManager.hasTouch() && readerToolFocus() != 1) {
      const unsigned down = (1 + 33 - readerToolFocus()) % 33;
      mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(
          down <= 16 ? MappedInputManager::Button::Down : MappedInputManager::Button::Up));
      return true;
    }
    if (round == 6) simulateReaderToolFault(1);
    if (press(1)) stage = 17;
    return true;
  }
  if (stage == 17) {
    if (round == 4) {
      capture(out, "search-progress");
      expect(S::SearchProgress);
      if (press(0)) {
        stage = 18;
        wait = 4;
      }
      return true;
    }
    stage = 21;
    wait = 6;
    return true;
  }
  if (stage == 18) {
    expect(S::SearchStop);
    capture(out, "search-stop");
    if (press(0)) {
      stage = 19;
      wait = 2;
    }
    return true;
  }
  if (stage == 19) {
    expect(S::SearchProgress);
    if (press(0)) {
      stage = 20;
      wait = 3;
    }
    return true;
  }
  if (stage == 20) {
    expect(S::SearchStop);
    if (press(1)) {
      stage = 22;
      wait = 5;
    }
    return true;
  }
  if (stage == 21) {
    if (round == 5) {
      if (readerToolScene() == uint8_t(S::SearchProgress)) {
        wait = 5;
        return true;
      }
      expect(S::SearchEmpty);
      capture(out, "search-empty");
    } else if (round == 6) {
      expect(S::SearchError);
      capture(out, "search-error");
      simulateReaderToolFault(0);
    } else {
      if (readerToolScene() == uint8_t(S::SearchProgress)) {
        wait = 5;
        return true;
      }
      expect(S::SearchMatches);
      if (!matchesCaptured) {
        capture(out, "search-matches");
        matchesCaptured = true;
      }
      require(v.matchCount == 3 && v.matches[0].page == 18 && v.matches[1].page == 46 && v.matches[2].page == 92,
              "fixture text has native destination pages 18/46/92");
      require(v.matchCount >= 2 && v.matches[1].page > page, "later exact match has a native page locator");
      matchPage = v.matches[1].page;
      if (press(1)) {
        stage = 31;
        wait = 3;
      }
      return true;
    }
    back();
    stage = 22;
    wait = 5;
    return true;
  }
  if (stage == 22) {
    auto* reader = dynamic_cast<TxtReaderActivity*>(activityManager.simulatorCurrentActivity());
    require(reader && reader->getScreenshotInfo().currentPage == page, "cancel preserved native page");
    // Re-open the real reader, retiring its retained search session, for independent queries.
    ++round;
    if (round == 5) {
      require(Storage.rename("/Books/The Lantern Room.txt", "/Books/With matches.txt"), "retain matching fixture");
      require(Storage.rename("/Books/No matches.txt", "/Books/The Lantern Room.txt"), "install no-match fixture");
    } else if (round == 6) {
      require(Storage.rename("/Books/The Lantern Room.txt", "/Books/No matches.txt"), "retire no-match fixture");
      require(Storage.rename("/Books/With matches.txt", "/Books/The Lantern Room.txt"), "restore matching fixture");
    }
    activityManager.goToReader("/Books/The Lantern Room.txt", true);
    stage = 23;
    wait = 10;
    return true;
  }
  if (stage == 23) {
    stage = 14;
    return true;
  }
  if (stage == 31) {
    if (press(v.matchCount)) {
      stage = 24;
      wait = 5;
    }
    return true;
  }
  if (stage == 24) {
    auto* reader = dynamic_cast<TxtReaderActivity*>(activityManager.simulatorCurrentActivity());
    require(reader, "explicit match returned to TXT reader");
    require(reader->getScreenshotInfo().currentPage == matchPage, "exact match opened its advertised native page");
    activityManager.goHome();
    stage = 25;
    wait = 8;
    return true;
  }
  if (stage == 25) {
    // The retained EPUB dictionary settings route has no text-offset search port.
    activityManager.goToReader("/Books/Synthetic.epub", true);
    stage = 26;
    wait = 14;
    return true;
  }
  if (stage == 26) {
    auto* reader = dynamic_cast<EpubReaderActivity*>(activityManager.simulatorCurrentActivity());
    require(reader, "native EPUB parent");
    require(reader->openBookSyncReaderTools(), "EPUB tools route");
    stage = 27;
    wait = 5;
    return true;
  }
  if (stage == 27) {
    if (press(2)) {
      stage = 28;
      wait = 5;
    }
    return true;
  }
  if (stage == 28) {
    expect(S::SearchUnsupported);
    capture(out, "search-unsupported");
    back();
    stage = 29;
    wait = 5;
    return true;
  }
  require(!activityManager.isCurrentActivityNamed("BookSync reader tools"), "reader tools Back");
  LOG_INF("C4", "Reader tools PASS: native readers, dictionary worker, bounded search, cancel and exact navigation");
  std::fflush(nullptr);
  std::_Exit(0);
}
}  // namespace readerToolsScenario
