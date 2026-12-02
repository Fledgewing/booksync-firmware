// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <HalDeviceInfo.h>

#include "booksync/interface/About.h"
namespace booksync {
// Owned by the foreground About activity. No process-lifetime workspace.
class AboutRuntime final : public AboutSource {
 public:
  void enterAboutRuntime();
  AboutRow aboutRow(AboutField) const override;
  AboutStatus aboutStatus() const override { return status_; }
  bool requestAboutExport(bool includeBook) override;
  bool workAboutRuntime();

 private:
  HalDeviceInfo::Snapshot snapshot_{};
  AboutStatus status_{};
  bool includeBook_ = false;
};
static_assert(sizeof(AboutRuntime) <= 160);
}  // namespace booksync
