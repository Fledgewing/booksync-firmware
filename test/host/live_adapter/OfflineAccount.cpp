// Test-only composition: offline/connector tests never activate account transport.
#include "booksync/server/bookorbit/LiveAdapter.h"
namespace booksync::server {
AccountSignInAdapter* LiveAdapter::accountSignInAdapter(Account&) { return nullptr; }
bool LiveAdapter::revokeAccount() { return true; }
}  // namespace booksync::server
