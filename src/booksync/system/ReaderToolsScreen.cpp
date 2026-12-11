// SPDX-License-Identifier: GPL-3.0-or-later
#include "ReaderToolsScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "Bootstrap.h"
#include "ControlActions.h"
#include "NetworkPhase.h"
#include "activities/Activity.h"
#include "activities/reader/DictionaryDefinitionActivity.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/ReaderTools.h"
#include "components/BookSyncPresentation.h"
#include "util/Dictionary.h"
#include "util/DictionaryLookupController.h"
#include "util/DictionaryRegistry.h"
namespace booksync {
namespace {
namespace kit = BookSyncPresentation;
using S = ReaderToolScene;
using A = ReaderToolAction;
uint64_t toolEpoch = 0;
#ifdef SIMULATOR
Rect toolTargets[40];
uint8_t toolScene = 255, toolFocus = 0, toolFault = 0;
#endif
template <size_t N>
void boundedToolCopy(std::array<char, N>& out, const char* text) {
  size_t n = std::min(std::strlen(text), N - 1);
  while (n && (static_cast<unsigned char>(text[n]) & 0xc0) == 0x80) --n;
  std::memcpy(out.data(), text, n);
  out[n] = 0;
}
class ReaderToolsActivity final : public Activity {
  ReaderTools& tools;
  ReaderToolsView memo{};
  ReaderToolSource source;
  std::string cache;
  DictionaryLookupController lookup;
  DictionaryRegistry registry;
  DictionaryDefinitionSource definitionSource;
  DictInfo dictInfo{};
  DictDefinitionSlice slice;
  uint8_t focus = 0, picked = 0;
  uint64_t painted = 0;
  unsigned scanBudget = 0;
  mutable char titleText[128]{}, bodyText[192]{};
  kit::Frame toolFrame() const { return kit::screenFrame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()); }
  static bool toolCatalog(void* c, uint16_t page, ReaderToolsView& v) {
    auto& self = *static_cast<ReaderToolsActivity*>(c);
    self.scanBudget = 0;
    DictLookupCallbacks cb{&self, nullptr,
                           [](void* c) { return ++static_cast<ReaderToolsActivity*>(c)->scanBudget > 2048; }};
    bool more = false;
    if (!self.registry.scan(cb, page ? 3 : 2, page ? 2 + (page - 1) * 3 : 0, &more)) return false;
    v.dictionaryCount = 0;
    v.dictionaryMore = more;
    const auto selected = Dictionary::readConfiguredDictPath(self.cache.c_str());
    bool bookSelected = false;
    if (!self.cache.empty()) {
      // Match the retained per-book store without allocating another path. The
      // resolved reader-default path alone cannot distinguish an explicit choice.
      char path[128];
      const int length = std::snprintf(path, sizeof(path), "%s/dictionary.bin", self.cache.c_str());
      if (length < 0 || static_cast<size_t>(length) >= sizeof(path)) {
        LOG_ERR("BSC4", "Book dictionary path is too long");
        return false;
      }
      auto choice = Storage.open(path);
      if (choice) {
        bookSelected = choice.fileSize() != 0;
        choice.close();
      }
    }
    if (!page) {
      auto& row = v.dictionaries[v.dictionaryCount++];
      row = {};
      boundedToolCopy(row.name, tr(STR_C4_RT_DEFAULT));
      row.key = 0;
      row.selected = !bookSelected;
    }
    for (size_t i = 0; i < self.registry.getEntries().size(); ++i) {
      const auto& e = self.registry.getEntries()[i];
      auto& row = v.dictionaries[v.dictionaryCount++];
      row = {};
      boundedToolCopy(row.name, e.name.c_str());
      row.key = i + 1;
      row.selected = bookSelected && e.basePath == selected;
    }
    // A default row is useful only when a real installed dictionary exists.
    if (!page && self.registry.getEntries().empty()) v.dictionaryCount = 0;
    return true;
  }
  static bool toolSelect(void* c, uint16_t key) {
    auto& self = *static_cast<ReaderToolsActivity*>(c);
    if (key > self.registry.getEntries().size()) return false;
    return Dictionary::saveBookDictPath(self.cache.c_str(),
                                        key ? self.registry.getEntries()[key - 1].basePath.c_str() : "");
  }
  static bool toolDefinition(void* c, uint16_t page, ReaderToolsView& v) {
    auto& self = *static_cast<ReaderToolsActivity*>(c);
    if (!self.slice.found) return false;
    v.nativeDefinition = self.slice.isHtml;
    if (v.nativeDefinition) {
      boundedToolCopy(v.definition, tr(STR_C4_RT_UNAVAILABLE));
      v.definitionMore = false;
      return true;
    }
    // Stream one bounded page; never allocate the entire definition.
    constexpr unsigned part = 320;
    const uint64_t start = uint64_t(page) * part;
    if (start >= self.slice.size) return false;
    auto file = Storage.open(self.definitionSource.path().c_str());
    if (!file) {
      LOG_ERR("BSC4", "Definition open failed");
      return false;
    }
    const unsigned count = std::min<uint64_t>(part + 3, self.slice.size - start);
    const bool ok = file.seekSet(self.slice.offset + start) && file.read(v.definition.data(), count) == int(count);
    file.close();
    if (!ok) {
      LOG_ERR("BSC4", "Definition read failed");
      return false;
    }
    unsigned first = 0;
    while (first < count && (static_cast<unsigned char>(v.definition[first]) & 0xc0) == 0x80) ++first;
    unsigned last = std::min<unsigned>(part, count);
    while (last < count && (static_cast<unsigned char>(v.definition[last]) & 0xc0) == 0x80) ++last;
    if (first) std::memmove(v.definition.data(), v.definition.data() + first, last - first);
    v.definition[last - first] = 0;
    v.definitionMore = start + last < self.slice.size;
    return true;
  }
  static DictionaryStep toolLookup(void* c, bool begin, ReaderToolsView& v) {
    auto& self = *static_cast<ReaderToolsActivity*>(c);
#ifdef SIMULATOR
    if (toolFault == 2) return DictionaryStep::Pending;
    if (toolFault == 3) return DictionaryStep::Error;
#endif
    if (begin) {
      if (!Dictionary::exists(self.cache.c_str())) return DictionaryStep::Empty;
      self.lookup.startLookup(v.word.data(), false, false, true);
      return DictionaryStep::Pending;
    }
    const auto result = self.lookup.pollOwnedLookup();
    using R = DictionaryLookupController::OwnedResult;
    if (result == R::Pending) return DictionaryStep::Pending;
    if (result == R::Missing) return DictionaryStep::Missing;
    if (result != R::Found) return DictionaryStep::Error;
    const auto& location = self.lookup.getFoundLocation();
    Dictionary::readInfoInto(location.folderPath.c_str(), self.dictInfo);
    if (!self.dictInfo.valid || !self.definitionSource.open(location)) return DictionaryStep::Error;
    self.slice = Dictionary::resolveDefinitionSlice(location, self.dictInfo, self.definitionSource);
    boundedToolCopy(v.dictionaryName, self.dictInfo.bookname);
    boundedToolCopy(v.word, self.lookup.getFoundWord().c_str());
    v.definitionPage = 0;
    return toolDefinition(c, 0, v) ? DictionaryStep::Found : DictionaryStep::Error;
  }
  ReaderToolPorts toolPorts() {
    return {this,
            toolCatalog,
            toolLookup,
            [](void* c) { static_cast<ReaderToolsActivity*>(c)->lookup.onExit(); },
            toolSelect,
            toolDefinition,
            [](void* c, uint64_t o, char* b, size_t n) {
              auto& s = *static_cast<ReaderToolsActivity*>(c);
#ifdef SIMULATOR
              if (toolFault == 1) return -1;
#endif
              return s.source.read ? s.source.read(s.source.context, o, b, n) : -1;
            },
            [](void* c, uint64_t o) {
              auto& s = *static_cast<ReaderToolsActivity*>(c);
              return s.source.navigate && s.source.navigate(s.source.context, o);
            },
            [](void* c) {
              auto& self = *static_cast<ReaderToolsActivity*>(c);
              // Retain native streaming/rich formatting behind an explicit Library intent.
              auto screen = makeUniqueNoThrow<DictionaryDefinitionActivity>(
                  self.renderer, self.mappedInput, self.lookup.getFoundWord(), self.lookup.getFoundLocation(), false,
                  self.cache);
              if (!screen) {
                LOG_ERR("BSC4", "Native definition allocation failed");
                return false;
              }
              self.definitionSource.reset();
              activityManager.pushActivity(std::move(screen));
              return true;
            },
            [](void* c, uint64_t offset) {
              auto& self = *static_cast<ReaderToolsActivity*>(c);
              return self.source.pageAt ? self.source.pageAt(self.source.context, offset) : 0u;
            }};
  }
  const char* toolTitle() const {
    switch (memo.scene) {
      case S::Menu:
        return tr(STR_C4_RT_MENU_TITLE);
      case S::DictionaryList:
        return tr(STR_DICTIONARY);
      case S::DictionaryEmpty:
        return tr(STR_C4_RT_DICTIONARY_EMPTY_TITLE);
      case S::DictionaryLookup:
        std::snprintf(titleText, sizeof(titleText), tr(STR_C4_RT_DICTIONARY_LOOKUP_TITLE_FORMAT), memo.word.data());
        return titleText;
      case S::DictionaryNoMatch:
        return tr(STR_C4_RT_DICTIONARY_NO_MATCH_TITLE);
      case S::DictionaryError:
        return tr(STR_C4_RT_DICTIONARY_ERROR_TITLE);
      case S::DictionaryChange:
        return tr(STR_C4_RT_DICTIONARY_CHANGE_TITLE);
      case S::DictionaryDefinition:
        return memo.word.data();
      case S::SearchEntry:
        return tr(STR_C4_RT_SEARCH_ENTRY_TITLE);
      case S::SearchProgress:
        return tr(STR_C4_RT_SEARCH_PROGRESS_TITLE);
      case S::SearchEmpty:
        return tr(STR_C4_RT_SEARCH_EMPTY_TITLE);
      case S::SearchError:
        return tr(STR_C4_RT_SEARCH_ERROR_TITLE);
      case S::SearchUnsupported:
        return tr(STR_C4_RT_SEARCH_UNSUPPORTED_TITLE);
      case S::SearchStop:
        return tr(STR_C4_RT_SEARCH_STOP_TITLE);
      case S::SearchMatches:
        std::snprintf(titleText, sizeof(titleText), tr(STR_C4_RT_SEARCH_MATCHES_TITLE_FORMAT), memo.text.data());
        return titleText;
      case S::LookupEntry:
        return tr(STR_C4_RT_LOOKUP_TITLE);
    }
    return "";
  }
  const char* toolBody() const {
    switch (memo.scene) {
      case S::Menu:
        return tr(STR_C4_RT_MENU_BODY);
      case S::DictionaryList:
        return tr(STR_C4_RT_DICTIONARY_LIST_BODY);
      case S::DictionaryEmpty:
        return tr(STR_C4_RT_DICTIONARY_EMPTY_BODY);
      case S::DictionaryLookup:
      case S::SearchEntry:
        return memo.title.data();
      case S::SearchMatches:
        if (memo.limited) {
          std::snprintf(bodyText, sizeof(bodyText), "%s\n%s", memo.title.data(), tr(STR_C4_RT_PARTIAL));
          return bodyText;
        }
        return memo.title.data();
      case S::DictionaryNoMatch:
        return tr(STR_C4_RT_DICTIONARY_NO_MATCH_BODY);
      case S::DictionaryError:
        return tr(STR_C4_RT_DICTIONARY_ERROR_BODY);
      case S::DictionaryChange:
        return tr(STR_C4_RT_DICTIONARY_CHANGE_BODY);
      case S::DictionaryDefinition:
        return memo.definition.data();
      case S::SearchProgress:
        return tr(STR_C4_RT_SEARCH_PROGRESS_BODY);
      case S::SearchEmpty:
        std::snprintf(bodyText, sizeof(bodyText), tr(STR_C4_RT_SEARCH_EMPTY_BODY_FORMAT), memo.text.data());
        return bodyText;
      case S::SearchError:
        return tr(STR_C4_RT_SEARCH_ERROR_BODY);
      case S::SearchUnsupported:
        return tr(STR_C4_RT_SEARCH_UNSUPPORTED_BODY);
      case S::SearchStop:
        return tr(STR_C4_RT_SEARCH_STOP_BODY);
      case S::LookupEntry:
        return tr(STR_C4_RT_LOOKUP_BODY);
    }
    return "";
  }
  bool toolEntry() const { return memo.scene == S::SearchEntry || memo.scene == S::LookupEntry; }
  uint8_t toolRows() const {
    return memo.scene == S::Menu             ? 3
           : memo.scene == S::DictionaryList ? memo.dictionaryCount
           : memo.scene == S::SearchMatches  ? memo.matchCount
           : toolEntry() || memo.scene == S::DictionaryChange || memo.scene == S::DictionaryDefinition ? 1
                                                                                                       : 0;
  }
  uint8_t toolActionCount() const {
    return memo.scene == S::Menu ? 1
           : memo.scene == S::DictionaryLookup || memo.scene == S::SearchProgress || memo.scene == S::SearchUnsupported
               ? 1
               : 2;
  }
  bool toolPages() const {
    return (memo.scene == S::DictionaryList && (memo.dictionaryPage || memo.dictionaryMore)) ||
           (memo.scene == S::SearchMatches && (memo.searchPage || memo.limited)) ||
           (memo.scene == S::DictionaryDefinition && (memo.definitionPage || memo.definitionMore));
  }
  int toolTitleWidth() const {
    const auto f = toolFrame();
    // The approved serif confirmation uses two heading lines; X3 uses one.
    return memo.scene == S::DictionaryChange && !f.textDevice ? std::min(f.content().width, f.unit(400))
                                                              : f.content().width;
  }
  kit::Flow toolLayout() const {
    const auto f = toolFrame();
    auto layout = kit::flow(renderer, f, toolTitle(), toolBody(), toolRows());
    if (toolTitleWidth() != f.content().width) {
      const int extra = kit::paragraphHeight(renderer, f, toolTitleWidth(), toolTitle(), kit::Type::Title) -
                        kit::paragraphHeight(renderer, f, f.content().width, toolTitle(), kit::Type::Title);
      layout.bodyY += extra;
      layout.rowsY += extra;
      layout.actionsY += extra;
    }
    return layout;
  }
  int toolBodyTop() const { return toolLayout().bodyY; }
  int toolRowsTop() const { return toolLayout().rowsY; }
  int toolActionsTop() const {
    const auto f = toolFrame();
    return toolLayout().actionsY + (toolEntry() && !f.touch ? f.unit(136) : 0);
  }
  uint8_t toolCount() const { return toolRows() + toolActionCount() + (toolEntry() ? 30 : toolPages() ? 2 : 0); }
  Rect toolControl(uint8_t i) const {
    auto f = toolFrame();
    if (i < toolRows()) return f.row(toolRowsTop() + i * f.unit(62));
    i -= toolRows();
    if (i < toolActionCount()) return f.actions(toolActionsTop(), toolActionCount()).buttons[i];
    i -= toolActionCount();
    if (toolEntry()) {
      const int gap = f.unit(5), usable = f.content().width - 9 * gap;
      const int column = i % 10;
      const int left = usable * column / 10 + column * gap;
      const int width = usable * (column + 1) / 10 - usable * column / 10;
      const int y = f.touch ? f.area.y + f.area.height - f.unit(130) : toolRowsTop() + f.unit(80);
      return Rect{f.content().x + left, y + (i / 10) * f.unit(41), width, f.unit(36)};
    }
    return f.actions(toolActionsTop() + f.unit(128), 2, false).buttons[i];
  }
  const char* toolActionLabel(uint8_t i) const {
    switch (memo.scene) {
      case S::Menu:
        return tr(STR_BACK);
      case S::DictionaryList:
        return I18N.get(i ? StrId::STR_BACK : StrId::STR_CONNECTION_RELAY_REGIONS_PRIMARY);
      case S::DictionaryEmpty:
        return I18N.get(i ? StrId::STR_CONNECTION_NETWORK_REFUSED_PRIMARY : StrId::STR_C4_CHECK_AGAIN);
      case S::DictionaryLookup:
        return tr(STR_CANCEL);
      case S::DictionaryNoMatch:
      case S::DictionaryError:
        return I18N.get(i ? StrId::STR_CONNECTION_NETWORK_REFUSED_PRIMARY : StrId::STR_C4_RT_DICTIONARY);
      case S::DictionaryChange:
        return I18N.get(i ? StrId::STR_CANCEL : StrId::STR_C4_RT_USE);
      case S::DictionaryDefinition:
        return I18N.get(i                       ? StrId::STR_C4_RT_DICTIONARY
                        : memo.nativeDefinition ? StrId::STR_C4_RT_CONTINUE
                                                : StrId::STR_CONNECTION_NETWORK_REFUSED_PRIMARY);
      case S::SearchEntry:
        return I18N.get(i ? StrId::STR_CANCEL : StrId::STR_SEARCH);
      case S::LookupEntry:
        return I18N.get(i ? StrId::STR_CANCEL : StrId::STR_C4_RT_LOOKUP);
      case S::SearchProgress:
        return tr(STR_C4_RT_STOP);
      case S::SearchStop:
        return I18N.get(i ? StrId::STR_C4_RT_STOP : StrId::STR_C4_RT_KEEP);
      case S::SearchUnsupported:
        return tr(STR_CONNECTION_NETWORK_REFUSED_PRIMARY);
      case S::SearchEmpty:
        return I18N.get(i ? StrId::STR_CONNECTION_NETWORK_REFUSED_PRIMARY : StrId::STR_C4_EDIT_SEARCH);
      case S::SearchMatches:
        return I18N.get(i ? StrId::STR_CONNECTION_NETWORK_REFUSED_PRIMARY : StrId::STR_C4_RT_OPEN_MATCH);
      default:
        return I18N.get(i ? StrId::STR_CONNECTION_NETWORK_REFUSED_PRIMARY : StrId::STR_ACCOUNT_TRY_AGAIN);
    }
  }
  void toolDispatch(A a, uint16_t value = 0) {
    homeLibrary().readerToolAction({memo.epoch, memo.revision, a, value, {}});
    homeLibrary().readReaderTools(memo);
  }
  void activateTool(uint8_t i) {
    if (i < toolRows()) {
      picked = i;
      if (memo.scene == S::Menu) toolDispatch(i == 0 ? A::Dictionary : i == 1 ? A::LookupEntry : A::Search);
      return;
    }
    i -= toolRows();
    if (i >= toolActionCount()) {
      i -= toolActionCount();
      if (toolEntry()) {
        if (i == 29) {
          toolDispatch(memo.scene == S::SearchEntry ? A::RunSearch : A::RunLookup);
          return;
        }
        ReaderToolRequest r{memo.epoch, memo.revision, A::SetText};
        r.text = memo.text;
        const auto n = std::strlen(r.text.data());
        if (i == 19) {
          if (n) r.text[n - 1] = 0;
        } else if (n + 1 < r.text.size())
          r.text[n] = i == 27 ? ' ' : i == 28 ? '.' : "qwertyuiopasdfghjkl zxcvbnm"[i];
        homeLibrary().readerToolAction(r);
        homeLibrary().readReaderTools(memo);
        return;
      }
      if (memo.scene == S::DictionaryList) {
        if (i ? memo.dictionaryMore : memo.dictionaryPage > 0)
          toolDispatch(A::DictionaryPage, memo.dictionaryPage + (i ? 1 : -1));
      } else if (memo.scene == S::DictionaryDefinition) {
        if (i ? memo.definitionMore : memo.definitionPage > 0)
          toolDispatch(A::DefinitionPage, memo.definitionPage + (i ? 1 : -1));
      } else if (i ? memo.matchCount == 3 : memo.searchPage > 0)
        toolDispatch(A::SearchPage, memo.searchPage + (i ? 1 : -1));
      return;
    }
    switch (memo.scene) {
      case S::Menu:
        toolDispatch(A::Back);
        break;
      case S::DictionaryList:
        toolDispatch(i ? A::Back : A::PickDictionary, picked);
        break;
      case S::DictionaryEmpty:
        toolDispatch(i ? A::Back : A::RefreshDictionary);
        break;
      case S::DictionaryNoMatch:
      case S::DictionaryError:
        toolDispatch(i ? A::Back : A::Dictionary);
        break;
      case S::DictionaryChange:
        toolDispatch(i ? A::Back : A::SaveDictionary);
        break;
      case S::DictionaryDefinition:
        toolDispatch(i ? A::Dictionary : memo.nativeDefinition ? A::FullDefinition : A::Back);
        break;
      case S::SearchEntry:
      case S::LookupEntry:
        toolDispatch(i ? A::Back : memo.scene == S::SearchEntry ? A::RunSearch : A::RunLookup);
        break;
      case S::SearchProgress:
        toolDispatch(A::AskStop);
        break;
      case S::SearchStop:
        toolDispatch(i ? A::Stop : A::KeepSearching);
        break;
      case S::SearchEmpty:
      case S::SearchError:
        toolDispatch(i ? A::Back : A::Search);
        break;
      case S::SearchMatches:
        toolDispatch(i ? A::Back : A::OpenMatch, picked);
        break;
      default:
        toolDispatch(A::Back);
        break;
    }
  }

 public:
  ReaderToolsActivity(GfxRenderer& r, MappedInputManager& i, ReaderTools& t, const char* title, const char* path,
                      ReaderToolSource s)
      : Activity("BookSync reader tools", r, i),
        tools(t),
        source(s),
        cache(path ? path : ""),
        lookup(r, i, *this, cache) {
    tools.enterTools(++toolEpoch, title, bool(s.read && s.navigate), S::Menu);
    lookup.setLookupToastEnabled(false);
  }
  void onEnter() override {
    Activity::onEnter();
    RenderLock lock;
    bindReaderToolAccess({&tools, [](void* c, ReaderToolsView& o) { static_cast<ReaderTools*>(c)->readTools(o); },
                          [](void* c, ReaderToolRequest r) { return static_cast<ReaderTools*>(c)->submitTools(r); }});
    homeLibrary().readReaderTools(memo);
    requestUpdate();
  }
  void onExit() override {
    tools.retireTools(memo.epoch, toolPorts());
    if (source.retire) source.retire(source.context);
    bindReaderToolAccess({});
    definitionSource.reset();
    Activity::onExit();
  }
  bool allowGlobalHomeSwipeGesture() const override { return false; }
  bool skipLoopDelay() override { return memo.scene == S::SearchProgress || memo.scene == S::DictionaryLookup; }
  void loop() override {
    if (!networkDisplayReady()) return;
    RenderLock lock;
    const auto before = memo.scene;
    const auto beforeDictionaryPage = memo.dictionaryPage;
    bool changed = false;
    int x = 0, y = 0;
    const bool tap = mappedInput.wasScreenTapped(x, y);
    auto f = toolFrame();
    auto hit = [x, y](Rect r) { return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height; };
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) || (tap && hit(f.back()))) {
      toolDispatch(A::Back);
      changed = true;
    } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) {
      focus = (focus + 1) % toolCount();
      changed = true;
    } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
      focus = (focus + toolCount() - 1) % toolCount();
      changed = true;
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      activateTool(focus);
      changed = true;
    } else if (tap)
      for (uint8_t i = 0; i < toolCount(); ++i)
        if (hit(toolControl(i))) {
          activateTool(i);
          changed = true;
          break;
        }
    if (!memo.open) {
      finish();
      return;
    }
    if ((memo.scene != S::DictionaryLookup && memo.scene != S::SearchProgress) || painted == memo.revision)
      changed = tools.workTools(toolPorts()) || changed;
    homeLibrary().readReaderTools(memo);
    if (before != memo.scene) {
      focus = memo.scene == S::DictionaryDefinition || memo.scene == S::DictionaryChange ? toolRows()
              : toolEntry() && !mappedInput.hasTouch() ? toolRows() + toolActionCount()
                                                       : 0;
      picked = 0;
      changed = true;
    }
    if (memo.scene == S::DictionaryList && (before != memo.scene || beforeDictionaryPage != memo.dictionaryPage)) {
      picked = 0;
      for (uint8_t i = 0; i < memo.dictionaryCount; ++i)
        if (memo.dictionaries[i].selected) picked = i;
    }
    if (!memo.open)
      finish();
    else if (changed)
      requestUpdate();
  }
  void render(RenderLock&&) override {
    if (!memo.open) return;
    renderer.clearScreen();
    auto f = toolFrame();
    auto c = f.content();
#ifdef SIMULATOR
    toolScene = uint8_t(memo.scene);
    toolFocus = focus;
    for (uint8_t i = 0; i < 40; ++i) toolTargets[i] = i < toolCount() ? toolControl(i) : Rect{};
#endif
    kit::header(renderer, f, tr(STR_C4_SUBTITLE), nullptr, false, tr(STR_C4_RT_BOOK));
    static constexpr StrId tags[] = {StrId::STR_ACCOUNT_READY,
                                     StrId::STR_ACCOUNT_READY,
                                     StrId::STR_CONNECTION_WIFI_EMPTY_CAPTION,
                                     StrId::STR_CONNECTION_WIFI_SCAN_CAPTION,
                                     StrId::STR_CONNECTION_WIFI_EMPTY_CAPTION,
                                     StrId::STR_CONNECTION_WIFI_FAILED_CAPTION,
                                     StrId::STR_CONNECTION_WIFI_SAVE_CAPTION,
                                     StrId::STR_ACCOUNT_READY,
                                     StrId::STR_CONNECTION_WIFI_HIDDEN_CAPTION,
                                     StrId::STR_CONNECTION_WIFI_SCAN_CAPTION,
                                     StrId::STR_CONNECTION_WIFI_EMPTY_CAPTION,
                                     StrId::STR_CONNECTION_WIFI_FAILED_CAPTION,
                                     StrId::STR_C4_RT_SEARCH_UNSUPPORTED_CAP,
                                     StrId::STR_CONNECTION_WIFI_SAVE_CAPTION,
                                     StrId::STR_ACCOUNT_READY,
                                     StrId::STR_CONNECTION_WIFI_HIDDEN_CAPTION};
    const char* cap = I18N.get(tags[unsigned(memo.scene)]);
    kit::section(renderer, f, Rect{c.x, c.y, c.width, f.unit(16)}, cap);
    kit::paragraph(renderer, f, Rect{c.x, toolLayout().titleY, toolTitleWidth(), f.unit(140)}, toolTitle(),
                   kit::Type::Title);
    kit::paragraph(renderer, f, Rect{c.x, toolBodyTop(), c.width, f.unit(250)}, toolBody());
    for (uint8_t i = 0; i < toolRows(); ++i) {
      const char* label = "";
      const char* value = "";
      char rowLabel[48], destination[48];
      if (memo.scene == S::Menu)
        label = I18N.get(i == 0   ? StrId::STR_C4_RT_DICTIONARY
                         : i == 1 ? StrId::STR_C4_RT_LOOKUP
                                  : StrId::STR_SEARCH);
      else if (memo.scene == S::DictionaryList) {
        label = memo.dictionaries[i].name.data();
        value = picked == i ? tr(STR_SELECTED) : "";
      } else if (memo.scene == S::SearchMatches) {
        std::snprintf(rowLabel, sizeof(rowLabel),
                      memo.matches[i].chapter ? tr(STR_C4_RT_CHAPTER_FORMAT) : tr(STR_C4_RT_MATCH_FORMAT),
                      unsigned(memo.matches[i].chapter ? memo.matches[i].chapter : memo.matches[i].key + 1));
        std::snprintf(destination, sizeof(destination), tr(STR_HOME_PAGE_DEFAULT_FORMAT), unsigned(memo.matches[i].page));
        label = rowLabel;
        value = memo.matches[i].page ? destination : tr(STR_HOME_UNAVAILABLE);
      } else if (toolEntry()) {
        label = tr(STR_C4_RT_FIND);
        value = memo.text.data();
      } else {
        label = memo.dictionaryName.data();
        if (memo.scene == S::DictionaryChange)
          value = tr(STR_C4_FOR_THIS_BOOK);
        else if (memo.scene == S::DictionaryDefinition && !memo.nativeDefinition) {
          std::snprintf(rowLabel, sizeof(rowLabel), tr(STR_C4_DEFINITION_PAGE_FORMAT),
                        unsigned(memo.definitionPage + 1), unsigned((uint64_t(slice.size) + 319) / 320));
          value = rowLabel;
        }
      }
      char numbered[128];
      if (f.textDevice) {
        std::snprintf(numbered, sizeof(numbered), tr(STR_REMINDER_NUMBERED_FORMAT), unsigned(i + 1), label);
        label = numbered;
      }
      kit::row(renderer, f, toolControl(i), label, value, !f.touch && focus == i);
    }
    const char* labels[] = {toolActionLabel(0), toolActionLabel(1)};
    drawControlActions(renderer, f, f.actions(toolActionsTop(), toolActionCount()), labels, 0,
                       focus >= toolRows() ? focus - toolRows() : -1);
    if (toolEntry()) {
      if (f.touch) {
        const int dock = f.area.y + f.area.height - f.unit(142);
        renderer.drawLine(f.area.x, dock, f.area.x + f.area.width - 1, dock);
      }
      for (uint8_t k = 0; k < 30; ++k) {
        char key[2] = {k == 27 ? ' ' : k == 28 ? '.' : "qwertyuiopasdfghjkl zxcvbnm"[std::min<unsigned>(k, 26)], 0};
        const auto bounds = toolControl(toolRows() + toolActionCount() + k);
        kit::keyboardKey(renderer, f, bounds, key, false,
                         k == 19   ? kit::KeySymbol::Erase
                         : k == 29 ? kit::KeySymbol::Accept
                                   : kit::KeySymbol::None);
        if (!f.touch && focus == toolRows() + toolActionCount() + k)
          TouchActionButtons::drawFocus(renderer, bounds, BookSyncStyle::FocusKind::Action, f.unit(5));
      }
    } else if (toolPages()) {
      const char* pages[] = {tr(STR_HOME_PREV), tr(STR_HOME_NEXT)};
      drawControlActions(renderer, f, f.actions(toolActionsTop() + f.unit(128), 2, false), pages, -1,
                         focus >= toolRows() + toolActionCount() ? focus - toolRows() - toolActionCount() : -1);
    }
    auto footerFrame = f;
    if (toolEntry() && f.touch) footerFrame.area.height -= f.unit(142);
    kit::footer(renderer, footerFrame, toolTitle(), f.touch ? tr(STR_BOOKSYNC_FOOTER_HINT) : tr(STR_SERIES_BUTTON_HINT),
                tr(STR_BOOKSYNC_FOOTER_BRAND));
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    painted = memo.revision;
  }
};
static_assert(sizeof(ReaderToolsActivity) <= 4096);
}  // namespace
void ReaderToolsDelete::operator()(ReaderTools* p) const { delete p; }
void showReaderTools(GfxRenderer& r, MappedInputManager& i, ReaderToolsOwner& owner, const char* title,
                     const char* cache, ReaderToolSource s) {
  // The <=2.3 KiB session retains bounded search matches while its reader lives.
  // The <=4 KiB screen owns the cached projection and native dictionary state.
  // Both allocations are cold, fallible, and create no framebuffer or new task.
  if (!owner) {
    auto fresh = makeUniqueNoThrow<ReaderTools>();
    if (!fresh) {
      LOG_ERR("BSC4", "Reader tools session allocation failed");
      return;
    }
    owner.reset(fresh.release());
  }
  auto screen = makeUniqueNoThrow<ReaderToolsActivity>(r, i, *owner, title, cache, s);
  if (!screen) {
    LOG_ERR("BSC4", "Reader tools screen allocation failed");
    return;
  }
  activityManager.pushActivity(std::move(screen));
}
#ifdef SIMULATOR
bool readerToolControlCenter(uint8_t i, int& x, int& y) {
  RenderLock lock;
  if (i >= 40 || !toolTargets[i].width) return false;
  x = toolTargets[i].x + toolTargets[i].width / 2;
  y = toolTargets[i].y + toolTargets[i].height / 2;
  return true;
}
uint8_t readerToolScene() {
  RenderLock lock;
  return toolScene;
}
uint8_t readerToolFocus() {
  RenderLock lock;
  return toolFocus;
}
void simulateReaderToolFault(uint8_t f) { toolFault = f; }
#endif
}  // namespace booksync
