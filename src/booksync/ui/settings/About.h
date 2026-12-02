// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/About.h"
#include "booksync/ui/settings/SettingsList.h"
namespace booksync {
enum class AboutScene : uint8_t { Details, Scope, Confirm, Exporting, ExportResult };
class AboutPanel {
 public:
  explicit AboutPanel(AboutSource& source) : source_(source) { pageSize(RowsPerPage); }
  auto refresh(bool values = false) -> void;
  auto pageSize(uint8_t rows) -> void;
  uint8_t capacity() const { return capacity_; }
  uint8_t pageCount() const { return SettingsListPage::pages(fieldCount_, capacity_); }
  auto activateAboutPanel(uint8_t index) -> void;
  auto back() -> void;
  AboutScene scene() const { return scene_; }
  bool live() const { return live_; }
  bool includesBook() const { return includeBook_; }
  uint8_t page() const { return page_; }
  auto diagnosticCount() const -> uint8_t;
  const AboutRow& row(uint8_t i) const { return rows_[i]; }
  AboutStatus status() const { return status_; }
  static constexpr uint8_t RowsPerPage = 16;

 private:
  AboutSource& source_;
  std::array<AboutRow, RowsPerPage> rows_{};
  AboutStatus status_{};
  AboutScene scene_ = AboutScene::Details;
  uint8_t page_ = 0, capacity_ = RowsPerPage;
  std::array<AboutField, uint8_t(AboutField::Count)> fields_{};
  uint8_t fieldCount_ = 0;
  bool includeBook_ = false, live_ = true, rowsReady_ = false;
};
static_assert(sizeof(AboutPanel) <= 1648);
}  // namespace booksync
