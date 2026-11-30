// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace booksync {
class ServerAdapter;
void initializeLibraryAccount(ServerAdapter&);
void libraryAccountTick();
bool libraryAccountBusy();
void cancelLibraryAccount();
}  // namespace booksync
