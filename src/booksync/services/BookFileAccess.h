// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
namespace booksync {
struct BookFileAccess {
  bool (*closed)(const char*) = nullptr;
  bool (*entropy)(uint8_t*, size_t, void*) = nullptr;
  uint64_t (*now)() = nullptr;
  bool (*idle)() = nullptr;
};
void bindBookFileAccess(BookFileAccess);
bool bookWriterIdle();
bool bookFileClosed(const char*);
bool issueBookIdentity(uint8_t*, size_t);
uint64_t bookObservationTime();
}  // namespace booksync
