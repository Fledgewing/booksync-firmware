// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Protocol.h"
#include "booksync/interface/Library.h"
namespace booksync::posix {
constexpr uint64_t ReaderCapabilities = 4;  // basic reader schemas, no progress push
void dispatchLibrary(void*, const ipc::Message&, ipc::Message&);
}  // namespace booksync::posix
