#include <gtest/gtest.h>

#include <cstring>
#include <string>

#include "booksync/services/ReaderTools.h"
using namespace booksync;
namespace {
ReaderToolsView view(ReaderTools& s) {
  ReaderToolsView v;
  s.readTools(v);
  return v;
}
CommandStatus send(ReaderTools& s, ReaderToolAction a, uint16_t n = 0, const char* text = "") {
  auto v = view(s);
  ReaderToolRequest r{v.epoch, v.revision, a, n};
  std::snprintf(r.text.data(), r.text.size(), "%s", text);
  return s.submitTools(r);
}
struct Port {
  std::string text;
  unsigned reads = 0;
  uint64_t opened = UINT64_MAX;
  bool fail = false;
  unsigned saved = 0;
  ReaderToolPorts ports() {
    return {this,
            [](void*, uint16_t, ReaderToolsView& v) {
              v.dictionaryCount = 1;
              v.dictionaries[0].key = 7;
              return true;
            },
            [](void*, bool, ReaderToolsView&) { return DictionaryStep::Missing; },
            nullptr,
            [](void* c, uint16_t key) {
              static_cast<Port*>(c)->saved = key;
              return true;
            },
            nullptr,
            [](void* c, uint64_t off, char* out, size_t capacity) {
              auto& p = *static_cast<Port*>(c);
              ++p.reads;
              if (p.fail) return -1;
              if (off >= p.text.size()) return 0;
              size_t n = std::min(capacity, p.text.size() - size_t(off));
              std::memcpy(out, p.text.data() + off, n);
              return int(n);
            },
            [](void* c, uint64_t off) {
              static_cast<Port*>(c)->opened = off;
              return true;
            }};
  }
};
void run(ReaderTools& s, Port& p) {
  for (unsigned i = 0; i < 100 && view(s).scene == ReaderToolScene::SearchProgress; ++i) s.workTools(p.ports());
}
}  // namespace
TEST(ReaderTools, CrossChunkLiteralMatchesAndExactOffset) {
  ReaderTools s;
  Port p;
  p.text = std::string(254, 'x') + "Lantern light";
  s.enterTools(1, "Book", true, ReaderToolScene::SearchEntry);
  send(s, ReaderToolAction::SetText, 0, "lantern");
  send(s, ReaderToolAction::RunSearch);
  run(s, p);
  ASSERT_EQ(view(s).scene, ReaderToolScene::SearchMatches);
  EXPECT_EQ(view(s).matchCount, 1);
  send(s, ReaderToolAction::OpenMatch, 0);
  s.workTools(p.ports());
  EXPECT_EQ(p.opened, 254u);
  EXPECT_FALSE(view(s).open);
}
TEST(ReaderTools, StopPreservesMatchesAndPlaceAcrossClosedView) {
  ReaderTools s;
  Port p;
  p.text = "lantern" + std::string(1000, 'x');
  s.enterTools(1, "Book", true, ReaderToolScene::SearchEntry);
  send(s, ReaderToolAction::SetText, 0, "lantern");
  send(s, ReaderToolAction::RunSearch);
  s.workTools(p.ports());
  send(s, ReaderToolAction::AskStop);
  unsigned reads = p.reads;
  s.workTools(p.ports());
  EXPECT_EQ(p.reads, reads);
  send(s, ReaderToolAction::Stop);
  s.retireTools(1, p.ports());
  s.enterTools(2, "Book", true, ReaderToolScene::SearchEntry);
  EXPECT_EQ(view(s).scene, ReaderToolScene::SearchMatches);
  EXPECT_EQ(view(s).matchCount, 1);
  EXPECT_EQ(p.opened, UINT64_MAX);
}
TEST(ReaderTools, ErrorsKeepCompletedMatchesAndUnsupportedDoesNoIo) {
  ReaderTools s;
  Port p;
  p.text = "lantern" + std::string(1000, 'x');
  s.enterTools(1, "Book", true, ReaderToolScene::SearchEntry);
  send(s, ReaderToolAction::SetText, 0, "lantern");
  send(s, ReaderToolAction::RunSearch);
  s.workTools(p.ports());
  p.fail = true;
  s.workTools(p.ports());
  EXPECT_EQ(view(s).scene, ReaderToolScene::SearchError);
  EXPECT_EQ(view(s).matchCount, 1);
  ReaderTools no;
  no.enterTools(3, "Images", false, ReaderToolScene::SearchEntry);
  EXPECT_EQ(view(no).scene, ReaderToolScene::SearchUnsupported);
  EXPECT_FALSE(no.workTools(p.ports()));
}
TEST(ReaderTools, EmptySearchAndBoundedHits) {
  ReaderTools s;
  Port p;
  p.text = "nothing";
  s.enterTools(1, "Book", true, ReaderToolScene::SearchEntry);
  send(s, ReaderToolAction::SetText, 0, "lantern");
  send(s, ReaderToolAction::RunSearch);
  run(s, p);
  EXPECT_EQ(view(s).scene, ReaderToolScene::SearchEmpty);
  p.text = "a a a a a a a a";
  send(s, ReaderToolAction::Search);
  send(s, ReaderToolAction::SetText, 0, "a");
  send(s, ReaderToolAction::RunSearch);
  run(s, p);
  EXPECT_TRUE(view(s).limited);
  EXPECT_EQ(view(s).matchCount, 3);
  send(s, ReaderToolAction::SearchPage, 1);
  EXPECT_EQ(view(s).matchCount, 3);
  EXPECT_NE(send(s, ReaderToolAction::SearchPage, 2), CommandStatus::Accepted);
}
TEST(ReaderTools, DictionaryRequiresExplicitBookConfirmation) {
  ReaderTools s;
  Port p;
  s.enterTools(1, "Book", false, ReaderToolScene::DictionaryList);
  s.workTools(p.ports());
  send(s, ReaderToolAction::PickDictionary, 0);
  EXPECT_EQ(view(s).scene, ReaderToolScene::DictionaryChange);
  EXPECT_EQ(p.saved, 0u);
  send(s, ReaderToolAction::SaveDictionary);
  s.workTools(p.ports());
  EXPECT_EQ(p.saved, 7u);
}
TEST(ReaderTools, ClosedAndStaleCommandsCannotReadOrNavigate) {
  ReaderTools s;
  Port p;
  s.enterTools(1, "Book", true, ReaderToolScene::SearchEntry);
  auto old = view(s);
  s.retireTools(1, p.ports());
  EXPECT_FALSE(s.workTools(p.ports()));
  EXPECT_NE(s.submitTools({old.epoch, old.revision, ReaderToolAction::RunSearch}), CommandStatus::Accepted);
  s.enterTools(2, "Book", true, ReaderToolScene::SearchEntry);
  EXPECT_FALSE(s.enterTools(1, "Other", true, ReaderToolScene::SearchEntry));
}
TEST(ReaderTools, RichDefinitionUsesDeferredNativePort) {
  ReaderTools s;
  unsigned opened = 0;
  ReaderToolPorts p{};
  p.context = &opened;
  p.lookup = [](void*, bool, ReaderToolsView& v) {
    v.nativeDefinition = true;
    return DictionaryStep::Found;
  };
  p.fullDefinition = [](void* c) {
    ++*static_cast<unsigned*>(c);
    return true;
  };
  s.enterTools(1, "Book", false, ReaderToolScene::LookupEntry);
  send(s, ReaderToolAction::SetText, 0, "word");
  send(s, ReaderToolAction::RunLookup);
  s.workTools(p);
  ASSERT_EQ(view(s).scene, ReaderToolScene::DictionaryDefinition);
  EXPECT_EQ(send(s, ReaderToolAction::FullDefinition), CommandStatus::Accepted);
  EXPECT_EQ(opened, 0u);
  s.workTools(p);
  EXPECT_EQ(opened, 1u);
  EXPECT_TRUE(view(s).open);
}

TEST(ReaderTools, ChapterDestinationsSurviveChunkBoundariesAndPagination) {
  ReaderTools s;
  Port p;
  p.text = std::string(250, 'x') + "\nChapter 2\nlantern\nChapter 5\r\nlantern\nChapter 9\nlantern";
  s.enterTools(1, "Book", true, ReaderToolScene::SearchEntry);
  send(s, ReaderToolAction::SetText, 0, "lantern");
  send(s, ReaderToolAction::RunSearch);
  auto ports = p.ports();
  ports.pageAt = [](void*, uint64_t offset) { return uint32_t(offset / 10 + 1); };
  for (unsigned i = 0; i < 10 && view(s).scene == ReaderToolScene::SearchProgress; ++i) s.workTools(ports);
  ASSERT_EQ(view(s).matchCount, 3);
  EXPECT_EQ(view(s).matches[0].chapter, 2u);
  EXPECT_EQ(view(s).matches[1].chapter, 5u);
  EXPECT_EQ(view(s).matches[2].chapter, 9u);
  EXPECT_EQ(view(s).matches[0].page, uint32_t(p.text.find("lantern") / 10 + 1));
  send(s, ReaderToolAction::OpenMatch, 1);
  s.workTools(ports);
  EXPECT_EQ(p.opened, p.text.find("lantern", p.text.find("lantern") + 1));
}

TEST(ReaderTools, HeadingMatchesUseTheirOwnChapterAndUnknownAtEarlyLimit) {
  ReaderTools s;
  Port p;
  p.text = "Chapter 2\nChapter 5\nChapter 9\n";
  s.enterTools(1, "Book", true, ReaderToolScene::SearchEntry);
  send(s, ReaderToolAction::SetText, 0, "Chapter");
  send(s, ReaderToolAction::RunSearch);
  run(s, p);
  ASSERT_EQ(view(s).matchCount, 3);
  EXPECT_EQ(view(s).matches[0].chapter, 2u);
  EXPECT_EQ(view(s).matches[1].chapter, 5u);
  EXPECT_EQ(view(s).matches[2].chapter, 9u);
  send(s, ReaderToolAction::Search);
  p.text += "Chapter 11\nChapter 12\nChapter 13\n";
  send(s, ReaderToolAction::RunSearch);
  run(s, p);
  send(s, ReaderToolAction::SearchPage, 1);
  EXPECT_EQ(view(s).matches[0].chapter, 11u);
  EXPECT_EQ(view(s).matches[1].chapter, 12u);
  EXPECT_EQ(view(s).matches[2].chapter, 0u);
}
