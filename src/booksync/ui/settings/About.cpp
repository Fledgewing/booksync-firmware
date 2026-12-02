// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/settings/About.h"
namespace booksync {
uint8_t AboutPanel::diagnosticCount() const {
  const auto remaining = fieldCount_ - page_ * capacity_;
  return remaining < capacity_ ? remaining : capacity_;
}
void AboutPanel::pageSize(uint8_t rows) {
  capacity_ = rows >= 1 && rows <= RowsPerPage ? rows : RowsPerPage;
  page_ = 0;
  fieldCount_ = 0;
  for (uint8_t i = 0; i < uint8_t(AboutField::Count); ++i) {
    const auto row = source_.aboutRow(AboutField(i));
    if (row.value[0]) fields_[fieldCount_++] = AboutField(i);
  }
  refresh(true);
}
void AboutPanel::refresh(bool values) {
  status_ = source_.aboutStatus();
  if (scene_ == AboutScene::Exporting && status_.exportState != AboutExportState::Pending)
    scene_ = AboutScene::ExportResult;
  if (values || !rowsReady_) {
    for (uint8_t i = 0; i < diagnosticCount(); ++i) rows_[i] = source_.aboutRow(fields_[page_ * capacity_ + i]);
    rowsReady_ = true;
  }
}
void AboutPanel::back() {
  if (scene_ == AboutScene::Details)
    live_ = false;
  else if (scene_ != AboutScene::Exporting)
    scene_ = AboutScene::Details;
  includeBook_ = false;
}
void AboutPanel::activateAboutPanel(uint8_t index) {
  if (!live_) return;
  switch (scene_) {
    case AboutScene::Details:
      if (index == 0) {
        page_ = (page_ + pageCount() - 1) % pageCount();
        refresh(true);
      } else if (index == 1) {
        page_ = (page_ + 1) % pageCount();
        refresh(true);
      } else if (index == 2) {
        includeBook_ = false;
        scene_ = AboutScene::Scope;
      } else if (index == 3)
        back();
      break;
    case AboutScene::Scope:
      if (index == 0)
        back();
      else if (index == 1 || (index == 2 && status_.bookAvailable)) {
        includeBook_ = index == 2;
        scene_ = AboutScene::Confirm;
      }
      break;
    case AboutScene::Confirm:
      if (index == 0)
        back();
      else if (index == 1) {
        if (source_.requestAboutExport(includeBook_))
          scene_ = AboutScene::Exporting;
        else {
          status_.exportState = AboutExportState::Failed;
          scene_ = AboutScene::ExportResult;
        }
      }
      break;
    case AboutScene::ExportResult:
      back();
      break;
    case AboutScene::Exporting:
      break;
  }
}
}  // namespace booksync
