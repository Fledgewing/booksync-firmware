// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace booksync {
// Worker-only, under the existing typed network lease. Uses the existing device
// credential store; does not create, duplicate, migrate or log credentials.
bool connectSavedWifi(bool (*permitted)());
}  // namespace booksync
