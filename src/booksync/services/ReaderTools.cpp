// SPDX-License-Identifier: GPL-3.0-or-later
#include "ReaderTools.h"

#include <Logging.h>

#include <cstring>
namespace booksync {
namespace {
unsigned char folded(unsigned char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; }
template <size_t N>
void copyToolText(std::array<char, N>& out, const char* text) {
  size_t n = 0;
  while (n + 1 < N && text[n]) ++n;
  while (n && (static_cast<unsigned char>(text[n]) & 0xc0) == 0x80) --n;
  std::memcpy(out.data(), text, n);
  out[n] = 0;
}
}  // namespace
bool ReaderTools::enterTools(uint64_t epoch, const char* title, bool supported, ReaderToolScene scene) {
  if (!epoch || epoch <= latestEpoch_) return false;
  if (scene != ReaderToolScene::Menu && scene != ReaderToolScene::SearchEntry &&
      scene != ReaderToolScene::LookupEntry && scene != ReaderToolScene::DictionaryList)
    return false;
  latestEpoch_ = epoch;
  fullDefinitionPending_ = false;
  view_ = {};
  view_.epoch = epoch;
  view_.revision = 1;
  view_.open = true;
  view_.scene = scene;
  searchSupported_ = supported;
  copyToolText(view_.title, title ? title : "");
  catalogPending_ = scene == ReaderToolScene::DictionaryList;
  lookupStarted_ = selectPending_ = definitionPending_ = openPending_ = false;
  if (scene == ReaderToolScene::SearchEntry) {
    view_.text = needle_;
    if (!supported)
      view_.scene = ReaderToolScene::SearchUnsupported;
    else if (hitCount_) {
      view_.scene = ReaderToolScene::SearchMatches;
      searchWindow();
    }
  }
  return true;
}
void ReaderTools::retireTools(uint64_t epoch, ReaderToolPorts p) {
  if (epoch != view_.epoch) return;
  if (p.cancelLookup) p.cancelLookup(p.context);
  view_.open = false;
  view_.epoch = 0;
  catalogPending_ = lookupStarted_ = selectPending_ = definitionPending_ = openPending_ = false;
}
void ReaderTools::startSearch() {
  needle_ = view_.text;
  needleLength_ = std::strlen(needle_.data());
  cursor_ = 0;
  chapter_ = headingLength_ = 0;
  hitCount_ = historyCount_ = historyNext_ = 0;
  stopped_ = false;
  hits_ = {};
  view_.limited = false;
  view_.matchCount = 0;
  view_.searchPage = 0;
  view_.scene = ReaderToolScene::SearchProgress;
}
void ReaderTools::searchWindow() {
  view_.matchCount = 0;
  view_.text = needle_;
  view_.limited = stopped_ || hitCount_ == hits_.size();
  const unsigned begin = view_.searchPage * 3;
  for (unsigned i = begin; i < hitCount_ && view_.matchCount < view_.matches.size(); ++i) {
    auto& row = view_.matches[view_.matchCount++];
    row.key = i;
    row.page = hits_[i].page;
    row.chapter = hits_[i].chapter;
    row.snippet = hits_[i].snippet;
  }
}
CommandStatus ReaderTools::submitTools(ReaderToolRequest r) {
  using A = ReaderToolAction;
  using S = ReaderToolScene;
  if (!view_.open || !r.epoch || r.epoch != view_.epoch || r.revision != view_.revision)
    return CommandStatus::Unavailable;
  switch (r.action) {
    case A::Dictionary:
      view_.scene = S::DictionaryList;
      view_.dictionaryPage = 0;
      catalogPending_ = true;
      break;
    case A::LookupEntry:
      view_.scene = S::LookupEntry;
      view_.text = {};
      break;
    case A::Search:
      view_.scene = searchSupported_ ? S::SearchEntry : S::SearchUnsupported;
      view_.text = needle_;
      if (searchSupported_ && stopped_ && hitCount_) {
        view_.scene = S::SearchMatches;
        searchWindow();
      }
      break;
    case A::SetText:
      if ((view_.scene != S::SearchEntry && view_.scene != S::LookupEntry) || r.text.back())
        return CommandStatus::Unavailable;
      view_.text = r.text;
      break;
    case A::RunSearch:
      if (view_.scene != S::SearchEntry || !view_.text[0] || view_.text.back() || !searchSupported_)
        return CommandStatus::Unavailable;
      startSearch();
      break;
    case A::RunLookup:
      if (view_.scene != S::LookupEntry || !view_.text[0] || view_.text.back()) return CommandStatus::Unavailable;
      view_.word = view_.text;
      view_.scene = S::DictionaryLookup;
      lookupStarted_ = false;
      break;
    case A::PickDictionary:
      if (view_.scene != S::DictionaryList || r.value >= view_.dictionaryCount) return CommandStatus::Unavailable;
      dictionaryKey_ = view_.dictionaries[r.value].key;
      view_.dictionaryName = view_.dictionaries[r.value].name;
      view_.scene = S::DictionaryChange;
      break;
    case A::SaveDictionary:
      if (view_.scene != S::DictionaryChange || selectPending_) return CommandStatus::Unavailable;
      selectPending_ = true;
      break;
    case A::RefreshDictionary:
      view_.scene = S::DictionaryList;
      catalogPending_ = true;
      break;
    case A::DictionaryPage:
      if (view_.scene != S::DictionaryList || (r.value > view_.dictionaryPage && !view_.dictionaryMore))
        return CommandStatus::Unavailable;
      view_.dictionaryPage = r.value;
      catalogPending_ = true;
      break;
    case A::FullDefinition:
      if (view_.scene != S::DictionaryDefinition || !view_.nativeDefinition) return CommandStatus::Unavailable;
      fullDefinitionPending_ = true;
      break;
    case A::DefinitionPage:
      if (view_.scene != S::DictionaryDefinition || (r.value > view_.definitionPage && !view_.definitionMore))
        return CommandStatus::Unavailable;
      view_.definitionPage = r.value;
      definitionPending_ = true;
      break;
    case A::SearchPage:
      if (view_.scene != S::SearchMatches || r.value * 3 >= hitCount_) return CommandStatus::Unavailable;
      view_.searchPage = r.value;
      searchWindow();
      break;
    case A::OpenMatch:
      if (view_.scene != S::SearchMatches || r.value >= view_.matchCount) return CommandStatus::Unavailable;
      wantedMatch_ = view_.matches[r.value].key;
      openPending_ = true;
      break;
    case A::AskStop:
      if (view_.scene != S::SearchProgress) return CommandStatus::Unavailable;
      view_.scene = S::SearchStop;
      break;
    case A::KeepSearching:
      if (view_.scene != S::SearchStop) return CommandStatus::Unavailable;
      view_.scene = S::SearchProgress;
      break;
    case A::Stop:
      if (view_.scene != S::SearchStop) return CommandStatus::Unavailable;
      stopped_ = true;
      view_.open = false;
      break;
    case A::Back:
      if (view_.scene == S::SearchProgress) {
        view_.scene = S::SearchStop;
        break;
      }
      if (view_.scene == S::SearchStop) {
        view_.scene = S::SearchProgress;
        break;
      }
      if (view_.scene == S::DictionaryChange) {
        view_.scene = S::DictionaryList;
        break;
      }
      view_.open = false;
      break;
  }
  ++view_.revision;
  return CommandStatus::Accepted;
}
bool ReaderTools::workTools(ReaderToolPorts p) {
  using S = ReaderToolScene;
  if (!view_.open) return false;
  if (fullDefinitionPending_) {
    fullDefinitionPending_ = false;
    if (!p.fullDefinition || !p.fullDefinition(p.context)) view_.scene = S::DictionaryError;
  } else if (openPending_) {
    openPending_ = false;
    if (wantedMatch_ < hitCount_ && p.openMatch && p.openMatch(p.context, hits_[wantedMatch_].offset))
      view_.open = false;
    else {
      LOG_ERR("BSC4", "Search match navigation unavailable");
      view_.scene = S::SearchError;
    }
  } else if (catalogPending_) {
    catalogPending_ = false;
    view_.dictionaryCount = 0;
    if (!p.catalog || !p.catalog(p.context, view_.dictionaryPage, view_) ||
        view_.dictionaryCount > view_.dictionaries.size())
      view_.scene = S::DictionaryError;
    else
      view_.scene = view_.dictionaryCount ? S::DictionaryList : S::DictionaryEmpty;
  } else if (selectPending_) {
    selectPending_ = false;
    if (!p.selectDictionary || !p.selectDictionary(p.context, dictionaryKey_))
      view_.scene = S::DictionaryError;
    else {
      view_.scene = S::DictionaryList;
      catalogPending_ = true;
    }
  } else if (definitionPending_) {
    definitionPending_ = false;
    if (!p.definition || !p.definition(p.context, view_.definitionPage, view_)) view_.scene = S::DictionaryError;
  } else if (view_.scene == S::DictionaryLookup) {
    const auto result = p.lookup ? p.lookup(p.context, !lookupStarted_, view_) : DictionaryStep::Error;
    lookupStarted_ = true;
    if (result == DictionaryStep::Pending) return false;
    view_.scene = result == DictionaryStep::Found     ? S::DictionaryDefinition
                  : result == DictionaryStep::Missing ? S::DictionaryNoMatch
                  : result == DictionaryStep::Empty   ? S::DictionaryEmpty
                                                      : S::DictionaryError;
  } else if (view_.scene == S::SearchProgress) {
    const int n = p.read ? p.read(p.context, cursor_, chunk_.data(), chunk_.size()) : -1;
    if (n < 0 || n > int(chunk_.size())) {
      LOG_ERR("BSC4", "Book search read failed");
      stopped_ = true;
      view_.scene = S::SearchError;
      searchWindow();
    } else if (!n) {
      view_.scene = hitCount_ ? S::SearchMatches : S::SearchEmpty;
      searchWindow();
    } else {
      for (int b = 0; b < n; ++b) {
        const char c = chunk_[b] ? chunk_[b] : ' ';
        // Recognize standalone numbered TXT headings, including across chunks.
        // Other text keeps a Match label rather than inventing a chapter.
        if (c == '\n') {
          if (headingLength_ > 8 && headingLength_ < heading_.size() &&
              std::memcmp(heading_.data(), "Chapter ", 8) == 0) {
            uint32_t number = 0;
            unsigned i = 8;
            for (; i < headingLength_ && heading_[i] >= '0' && heading_[i] <= '9'; ++i) {
              if (number > 99999) break;
              number = number * 10 + unsigned(heading_[i] - '0');
            }
            if (number && (i == headingLength_ || (i + 1 == headingLength_ && heading_[i] == '\r'))) {
              chapter_ = number;
              // A query may match the heading itself before its newline arrives.
              for (unsigned h = 0; h < hitCount_; ++h)
                if (hits_[h].offset >= cursor_ - headingLength_) hits_[h].chapter = number;
            }
          }
          headingLength_ = 0;
        } else if (headingLength_ < heading_.size())
          heading_[headingLength_++] = c;
        for (unsigned h = 0; h < hitCount_; ++h) {
          auto& hit = hits_[h];
          if (hit.length + 1 < hit.snippet.size()) {
            hit.snippet[hit.length++] = c;
            hit.snippet[hit.length] = 0;
          }
        }
        history_[historyNext_] = c;
        historyNext_ = (historyNext_ + 1) % history_.size();
        if (historyCount_ < history_.size()) ++historyCount_;
        bool match = historyCount_ >= needleLength_;
        for (unsigned i = 0; match && i < needleLength_; ++i)
          match = folded(history_[(historyNext_ + history_.size() - needleLength_ + i) % history_.size()]) ==
                  folded(needle_[i]);
        ++cursor_;
        if (match) {
          auto& hit = hits_[hitCount_++];
          hit = {};
          hit.offset = cursor_ - needleLength_;
          hit.page = p.pageAt ? p.pageAt(p.context, hit.offset) : 0;
          hit.chapter = chapter_;
          // Until a possible heading is complete, prefer an unknown section to
          // the preceding chapter (also safe when the six-hit limit stops here).
          const unsigned prefixLength = headingLength_ < 8 ? headingLength_ : 8;
          if (prefixLength && std::memcmp(heading_.data(), "Chapter ", prefixLength) == 0) hit.chapter = 0;
          const unsigned count = historyCount_ < 48 ? historyCount_ : 48;
          for (unsigned i = 0; i < count; ++i)
            hit.snippet[i] = history_[(historyNext_ + history_.size() - count + i) % history_.size()];
          hit.length = count;
          if (hitCount_ == hits_.size()) {
            view_.scene = S::SearchMatches;
            searchWindow();
            break;
          }
        }
      }
      if (view_.scene == S::SearchProgress) return false;
    }
  } else
    return false;
  ++view_.revision;
  return true;
}
}  // namespace booksync
