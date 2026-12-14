// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Connections.h"
#include "booksync/services/RefreshProgress.h"
namespace booksync {
class Account;
class ServerAdapter;
// Shared worker-only join using the existing Wi-Fi credential store.
bool connectLibraryNetwork(bool (*allowed)());
bool recoverLibraryCopiesAtBoot();
void initializeLibrarySync(Account&, ServerAdapter&);
void initializeLibrarySync(Account&, ServerAdapter&, bool importedLogin);
// Main loop, outside paint. Continues polling even when Home/reader changes.
void librarySyncTick();
bool librarySyncBusy();
// Main-loop cached connector selection; worker-only probe with that captured ID.
uint32_t libraryConnectionOwner();
ConnectionHealth probeLibraryConnection(uint32_t owner);
// Credential changes must cancel and drain the borrower before retiring slots.
bool drainLibrarySync();
void prepareLibraryRefreshBoot(bool panic);
bool libraryRefreshBootPending();
RefreshView libraryRefreshView();
void libraryRefreshPainted();
void libraryRefreshHidden();
void libraryRefreshStartOver();
void libraryRefreshCancel();
#ifdef SIMULATOR
void setRefreshFixture(RefreshView);
void refreshMemoryFixture(bool spent);
void advanceRefreshFixture();
void refreshRestartProbeFixture();
#endif
}  // namespace booksync
