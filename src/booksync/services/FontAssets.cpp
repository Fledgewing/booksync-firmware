// SPDX-License-Identifier: GPL-3.0-or-later
#include "FontAssets.h"

#include <Logging.h>
namespace booksync {
bool FontAssets::enterFonts(FontAssetPorts p) {
  if (sequence_ == UINT64_MAX) return false;
  view_ = {};
  view_.epoch = ++sequence_;
  view_.revision = 1;
  view_.open = true;
  queued_ = false;
  if (!p.catalog || !p.catalog(p.context, 0, view_) || view_.count > view_.rows.size()) {
    view_.scene = FontAssetScene::Error;
    return true;
  }
  return true;
}
void FontAssets::retireFonts(uint64_t e) {
  if (e != view_.epoch) return;
  queued_ = false;
  view_ = {};
}
CommandStatus FontAssets::submitFonts(FontAssetRequest r) {
  if (!view_.open || !r.epoch || r.epoch != view_.epoch || r.revision != view_.revision)
    return CommandStatus::Unavailable;
  switch (r.action) {
    case FontAssetAction::Back:
      queued_ = false;
      view_.open = false;
      break;
    case FontAssetAction::Pick:
      if (view_.scene != FontAssetScene::List || r.value >= view_.count) return CommandStatus::Unavailable;
      view_.picked = r.value;
      break;
    case FontAssetAction::Apply:
      if (view_.scene != FontAssetScene::List || view_.picked >= view_.count || queued_)
        return CommandStatus::Unavailable;
      wanted_ = view_.rows[view_.picked].key;
      view_.scene = FontAssetScene::Loading;
      queued_ = true;
      break;
    case FontAssetAction::UseBuiltin:
      if (view_.scene != FontAssetScene::Error) return CommandStatus::Unavailable;
      wanted_ = 0;
      view_.scene = FontAssetScene::Loading;
      queued_ = true;
      break;
    case FontAssetAction::Retry:
      if (view_.scene != FontAssetScene::Error) return CommandStatus::Unavailable;
      view_.scene = FontAssetScene::List;
      view_.count = 0;
      break;
    case FontAssetAction::Page:
      if (view_.scene != FontAssetScene::List || r.value >= ((view_.total + 2) / 3)) return CommandStatus::Unavailable;
      view_.page = r.value;
      view_.count = 0;
      view_.picked = 0;
      break;
  }
  ++view_.revision;
  return CommandStatus::Accepted;
}
bool FontAssets::workFonts(FontAssetPorts p) {
  if (!view_.open) return false;
  if (view_.scene == FontAssetScene::List && !view_.count) {
    if (!p.catalog || !p.catalog(p.context, view_.page, view_) || view_.count > view_.rows.size())
      view_.scene = FontAssetScene::Error;
    ++view_.revision;
    return true;
  }
  if (!queued_) return false;
  queued_ = false;
  if (!p.apply || !p.apply(p.context, wanted_, view_.catalog)) {
    LOG_ERR("BSC4", "Font could not be applied");
    view_.scene = FontAssetScene::Error;
  } else {
    view_.scene = FontAssetScene::List;
    view_.count = 0;
  }
  ++view_.revision;
  return true;
}
}  // namespace booksync
