// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
namespace booksync {
void initializeRecovery(bool panic, uint8_t resetCategory);
void workRecovery();
bool basicRecoveryActive();
}  // namespace booksync
