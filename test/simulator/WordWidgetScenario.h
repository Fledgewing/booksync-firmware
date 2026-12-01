// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "CaptureTextReference.h"
#include "activities/Activity.h"
#include "booksync/services/Layout.h"
#include "booksync/services/widgets/Word.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/system/NativeWord.h"
#include "booksync/ui/WidgetHost.h"
#include "booksync/system/WidgetText.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace wordWidgetScenario {
using namespace booksync;
class Fixture final : public Library {
 public:
  HomePage page{};
  LibraryWindow publication{};
  WordWidget wordValue{};
  unsigned batches = 0, commands = 0;
  mutable unsigned reads = 0, wordReads = 0;
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {publication.publication, 1, true}; }
  CommandStatus submit(Intent) override {
    ++commands;
    return CommandStatus::Unavailable;
  }
  void readWindow(LibraryWindow& out) const override {
    ++reads;
    out = publication;
  }
  void readWordWidget(WordWidget& out) const override {
    ++wordReads;
    out = wordValue;
  }
  CommandStatus lookupWord(uint64_t revision) override {
    ++commands;if(revision!=7 || (sceneIndex!=0 && sceneIndex!=1) || (sceneIndex==1 && std::strlen(wordValue.word.data())!=96))std::_Exit(7);
    return CommandStatus::Accepted;
  }
  unsigned sceneIndex=0;
  bool requestBatch(WindowBatchRequest b) override {
    ++batches;
    ++publication.publication;
    publication.windowCount = b.count;
    publication.count = 0;
    for (unsigned i = 0; i < b.count; ++i) {
      auto& span = publication.windows[i];
      span = {};
      span.request = b.windows[i];
      span.first = publication.count;
      span.bytes = sizeof(WindowSpan);
      span.availability =
          span.request.source == WindowSource::Unknown ? Availability::Unsupported : Availability::Ready;
      if (span.availability == Availability::Ready) {
        span.total = 7;
        span.count = 1;
        span.bytes += sizeof(BookRow);
        auto& row = publication.rows[publication.count++];
        row = {};
        std::snprintf(row.title.data(), row.title.size(), "Synthetic sibling book");
      }
    }
    return true;
  }
  void scene(unsigned index) {
    sceneIndex=index;
    page = {};
    page.revision = 1;
    page.cols = 2;
    page.rows = index == 9 ? 7 : 6;
    page.textOnly = std::strcmp(Layout::deviceClass(), "x3") == 0;
    page.count = page.textOnly ? 1 : 2;
    page.pages = 1;
    if (!page.textOnly) page.widgets[0] = {WidgetKind::Word, WindowSource::Unknown, 0, 0, 1, 1};
    page.widgets[page.count - 1] = {WidgetKind::Browse, WindowSource::OnDevice, 0, 1, 2, 1};
    wordValue.clear();wordValue.revision=7;wordValue.total=3;wordValue.canLookup=true;wordValue.state=StatsCardState::Ready;
    std::snprintf(wordValue.word.data(),wordValue.word.size(),"luminous");
#if BOOKSYNC_WIDGET_WORD
    if ((index == 0 || index == 8) && !std::getenv("BOOKSYNC_WORD_NO_CONTEXT")) {
      std::snprintf(wordValue.definition.data(), wordValue.definition.size(), "“A luminous path crossed the garden.”");
      std::snprintf(wordValue.origin.data(), wordValue.origin.size(), "The Orchard Map");
    }

#endif
    if(index==1){std::memset(wordValue.word.data(),'x',96);wordValue.word[96]=0;}
    if(index==2)wordValue.state=StatsCardState::Empty;
    if(index==3)wordValue.state=StatsCardState::NotSaved;
    if(index==4)wordValue.state=StatsCardState::Off;
    if(index==5)wordValue.state=StatsCardState::Unsupported;
    if(index==7)wordValue.state=StatsCardState::Unavailable;
    if(index==8){wordValue.stale=wordValue.ageKnown=true;wordValue.ageDays=2;}
    if(index==6 || index==9)++wordValue.bytes;
    batches = reads = wordReads = commands = 0;
  }
};
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_WORD_CAPTURES");
  if (!output) return false;
  mappedInputManager.simulatorClearInputFrame();
  static Fixture fixture;
  static unsigned frame = 0, scene = 0;
  if(scene==10){
    if(frame++==0){auto request=makeUniqueNoThrow<NativeWordRequest>();if(!request)std::_Exit(8);std::snprintf(request->word.data(),request->word.size(),"luminous");auto activity=createNativeWordLookup(renderer,mappedInputManager,std::move(request));if(!activity)std::_Exit(9);activityManager.pushActivity(std::move(activity));}
    if(frame==25 && !activityManager.hasActivityNamed("HomeWordLookup"))std::_Exit(10);
    if(frame==40)mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
    if(frame<80)return true;
    if(activityManager.hasActivityNamed("HomeWordLookup"))std::_Exit(11);
    LOG_INF("BSN","BookSync Word PASS: scenes=10 native-lookup-back=1 history-recording=0");std::fflush(nullptr);std::_Exit(0);
  }
  if (frame++ == 0) {
    fixture.scene(scene);
    showHomeScene(renderer, mappedInputManager, fixture);
  }
  if (frame == 20 && (scene == 0 || scene == 1 || scene == 6 || scene == 9) && !fixture.page.textOnly) {
#if CROSSINK_APP_CAP_TOUCH
    if (mappedInputManager.hasTouch()) {
      mappedInputManager.simulatorInjectTouchDown(180, 155);
      mappedInputManager.simulatorInjectTouchRelease(180, 155);
    } else
#endif
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  }
  if (frame < 40) return true;
  if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(2);
  {
    RenderLock lock;
    const unsigned expected = !fixture.page.textOnly && scene == 6 ? 2 : 1;
    if (fixture.batches != expected || fixture.reads != expected ||
        fixture.wordReads != (fixture.page.textOnly ? 0 : expected) || fixture.commands != (!fixture.page.textOnly && scene<2 ? 1u : 0u)) {
      LOG_ERR("BSN", "Buddy publication/input isolation failed: %u/%u/%u", fixture.batches, fixture.reads,
              fixture.wordReads);
      std::_Exit(3);
    }
    std::filesystem::create_directories(output);
    static constexpr const char* names[] = {"known",       "long-word", "empty",       "not-saved", "off",
                                            "unsupported", "oversize",     "unavailable", "stale",     "small"};
    const auto path =
        std::filesystem::path(output) / (std::string(fixture.page.textOnly ? "x3-off" : names[scene]) + ".pgm");
    FILE* image = std::fopen(path.c_str(), "wb");
    if (!image) std::_Exit(4);
    std::fprintf(image, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, image);
    std::fclose(image);
#if BOOKSYNC_WIDGET_WORD
    if (!fixture.page.textOnly && scene == 0)
      captureTextReference(output, "title.reference", "Word of the day", BOOKSYNC_WIDGET_LABEL_FONT_ID, 256, false,
                           EpdFontFamily::BOLD);
    if (!fixture.page.textOnly && scene == 2) {
      const auto first = widgets::fitTextLine(renderer, BOOKSYNC_BODY_FONT_ID, "Look up a word while",
                                               EpdFontFamily::REGULAR, 256, 16);
      const auto second = widgets::fitTextLine(renderer, BOOKSYNC_BODY_FONT_ID, "reading.",
                                                EpdFontFamily::REGULAR, 256, 17);
      captureTextReference(output, "empty-first.reference", "Look up a word while", BOOKSYNC_BODY_FONT_ID, first.scale, false);
      captureTextReference(output, "empty-second.reference", "reading.", BOOKSYNC_BODY_FONT_ID, second.scale, false);
    }
#endif
#if BOOKSYNC_WIDGET_WORD
    if (!fixture.page.textOnly && scene == 0 && fixture.wordValue.definition[0])
      captureTextReference(output, "definition.reference", fixture.wordValue.definition.data(),
                           BOOKSYNC_CAPTION_FONT_ID, 208, false);
#endif
  }
  if (fixture.page.textOnly) {
    LOG_INF("BSN", "BookSync Word PASS: scenes=%u paint-io=0", fixture.page.textOnly ? 1 : 10);
    std::fflush(nullptr);
    std::_Exit(0);
  }
  ++scene;
  frame = 0;
  return true;
}
}  // namespace wordWidgetScenario
