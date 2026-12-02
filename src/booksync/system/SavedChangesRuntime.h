// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
namespace booksync {
void savedChangesTick(uint32_t now);
void savedChangesSyncSettled(uint32_t confirmedChanges);
}  // namespace booksync
