// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace booksync {
class Account;
class ServerAdapter;
// Shared worker-only join using the existing Wi-Fi credential store.
bool connectLibraryNetwork(bool (*allowed)());
bool recoverLibraryCopiesAtBoot();
void initializeLibrarySync(Account&, ServerAdapter&);
// Main loop, outside paint. Continues polling even when Home/reader changes.
void librarySyncTick();
bool librarySyncBusy();
// Credential changes must cancel and drain the borrower before retiring slots.
bool drainLibrarySync();
}  // namespace booksync
