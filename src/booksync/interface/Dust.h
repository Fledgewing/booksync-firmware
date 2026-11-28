// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Models.h"
#include "booksync/interface/TimeWidgets.h"
namespace booksync {
struct DustWidget {
  TimeCardStatus status{sizeof(DustWidget)};
  BookRow book{};
  uint64_t totalBytes = 0, nextToken = 0;
  uint32_t files = 0, fileAgeDays = 0;
  bool fileAgeKnown = false;
  void clear() {
    status = {sizeof(DustWidget)};
    book = {};
    totalBytes = nextToken = 0;
    files = fileAgeDays = 0;
    fileAgeKnown = false;
  }
};
static_assert(sizeof(DustWidget) <= 320);
}  // namespace booksync
