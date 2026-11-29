// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace booksync {
void prepareDustCaptureBoot();
// Main task, render excluded, immediately before native SD shutdown.
void captureDustSleep();
}  // namespace booksync
