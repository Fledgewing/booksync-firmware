// SPDX-License-Identifier: GPL-3.0-or-later
#include "BookFileAccess.h"
namespace booksync {
namespace {
BookFileAccess access;
}
void bindBookFileAccess(BookFileAccess value) { access = value; }
bool bookWriterIdle() { return access.idle && access.idle(); }
bool bookFileClosed(const char* path) { return path && path[0] && access.closed && access.closed(path); }
uint64_t bookObservationTime() { return access.now ? access.now() : 0; }
bool issueBookIdentity(uint8_t* out, size_t count) { return access.entropy && access.entropy(out, count, nullptr); }
}  // namespace booksync
