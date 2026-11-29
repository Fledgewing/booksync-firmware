// SPDX-License-Identifier: GPL-3.0-or-later
#include "NativeWord.h"

#include <Logging.h>
#include <Memory.h>

#include "activities/reader/DictionaryDefinitionActivity.h"
#include "activities/settings/DictionarySelectActivity.h"
#include "util/DictionaryLookupController.h"
namespace booksync {
namespace {
// Cold user-initiated native flow. Keep the full target in one fallible owned
// allocation across Home exit. Native controller/definition string copies are
// retained ABI working data, bounded by the 384-byte captured word; no paint
// allocation, reader policy change or history writer is introduced.
class NativeWordActivity final : public Activity {
  std::unique_ptr<NativeWordRequest> request_;
  const std::string cachePath_{};
  DictionaryLookupController controller_;
  bool child_ = false;

 public:
  NativeWordActivity(GfxRenderer& renderer, MappedInputManager& input, std::unique_ptr<NativeWordRequest> request)
      : Activity("HomeWordLookup", renderer, input),
        request_(std::move(request)),
        controller_(renderer, input, *this, cachePath_, false) {}
  void onEnter() override {
    Activity::onEnter();
    Dictionary::clearLookupDictPathOverride();
    if (!request_ || !request_->word[0] || request_->word.back()) {
      finish();
      return;
    }
    controller_.startLookup(std::string(request_->word.data()), false);
  }
  void onExit() override {
    controller_.onExit();
    Dictionary::clearLookupDictPathOverride();
    Activity::onExit();
  }
  bool skipLoopDelay() override { return controller_.skipLoopDelay(); }
  void loop() override {
    if (child_) return;
    if (!controller_.isActive()) {finish();return;}
    using Event = DictionaryLookupController::LookupEvent;
    switch (controller_.handleInput()) {
      case Event::FoundDefinition: {
        auto definition =
            makeUniqueNoThrow<DictionaryDefinitionActivity>(renderer, mappedInput, controller_.getFoundWord(),
                                                            controller_.getFoundLocation(), false, cachePath_, false);
        if (!definition) {
          LOG_ERR("BSW", "Cannot allocate native definition (%u bytes)",
                  unsigned(sizeof(DictionaryDefinitionActivity)));
          finish();
          return;
        }
        child_ = true;
        startActivityForResult(std::move(definition), [this](const ActivityResult&) { finish(); });
        break;
      }
      case Event::SwitchDictionary: {
        auto picker = makeUniqueNoThrow<DictionarySelectActivity>(renderer, mappedInput, cachePath_, true, true);
        if (!picker) {
          LOG_ERR("BSW", "Cannot allocate native dictionary picker (%u bytes)",
                  unsigned(sizeof(DictionarySelectActivity)));
          finish();
          return;
        }
        child_ = true;
        startActivityForResult(std::move(picker), [this](const ActivityResult& result) {
          child_ = false;
          if (result.isCancelled) {
            finish();
            return;
          }
          const auto* selection = std::get_if<FilePathResult>(&result.data);
          if (!selection) {
            LOG_ERR("BSW", "Native dictionary selection returned no path");
            finish();
            return;
          }
          Dictionary::setLookupDictPathOverride(selection->path.c_str());
          controller_.startLookup(controller_.getLookupWord(), false, false);
        });
        break;
      }
      case Event::Cancelled:
      case Event::NotFoundDismissedBack:
      case Event::NotFoundDismissedDone:
        finish();
        break;
      default:
        break;
    }
  }
  void render(RenderLock&&) override { controller_.render(); }
};
}  // namespace
std::unique_ptr<Activity> createNativeWordLookup(GfxRenderer& renderer, MappedInputManager& input,
                                                 std::unique_ptr<NativeWordRequest> request) {
  auto activity = makeUniqueNoThrow<NativeWordActivity>(renderer, input, std::move(request));
  if (!activity)
    LOG_ERR("BSW", "Cannot allocate native lookup activity (%u bytes)", unsigned(sizeof(NativeWordActivity)));
  return activity;
}
}  // namespace booksync
