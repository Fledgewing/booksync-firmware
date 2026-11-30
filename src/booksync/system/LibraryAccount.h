// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace booksync {
class Account;
class ServerAdapter;
void initializeLibraryAccount(Account&, ServerAdapter&);
void libraryAccountTick();
bool libraryAccountBusy();
void cancelLibraryAccount();
}  // namespace booksync
