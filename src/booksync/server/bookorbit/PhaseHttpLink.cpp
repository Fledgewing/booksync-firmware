// SPDX-License-Identifier: GPL-3.0-or-later
#include <Logging.h>
#include <Memory.h>

#include "LifecycleFinish.h"
namespace {
// One fallible worker owner holds the wire cursor and its finish handler. Both
// exceed the task's small local-buffer policy and share a session lifetime.
struct PhaseOwners {
  booksync::server::PhaseHttp transport;
  booksync::server::LifecycleFinish finish;
  PhaseOwners(booksync::Account& account, booksync::storage::ScopeView scope, const booksync::server::HttpLogin& login,
              booksync::server::PhaseDevice device, booksync::server::FinishNative& native, char* arena,
              size_t capacity, char* output, size_t outputCapacity, booksync::server::PhasePayload::Permitted permitted)
      : transport(booksync::server::deviceHttpPort(), login, device, arena, capacity, permitted),
        finish(account, scope, native, transport, output, outputCapacity) {}
};
static_assert(sizeof(PhaseOwners) <= 3584);
}  // namespace
// Full-link budget root only. F46c2 constructs optional owners on the admitted
// serial worker; no startup, paint or device task calls this root.
extern "C" booksync::PhaseOutcome booksync_phase_http_link(
    booksync::Account& account, booksync::storage::ScopeView scope, const booksync::server::HttpLogin& login,
    booksync::server::PhaseDevice device, booksync::server::FinishNative& native,
    const booksync::SyncWriterToken& token, const booksync::FinishRequest& request, char* arena, size_t capacity,
    char* output, size_t outputCapacity, booksync::server::PhasePayload::Permitted permitted) {
  auto owner = makeUniqueNoThrow<PhaseOwners>(account, scope, login, device, native, arena, capacity, output,
                                              outputCapacity, permitted);
  if (!owner) {
    LOG_ERR("BPH", "Cannot allocate phase owner");
    return booksync::PhaseOutcome::Unavailable;
  }
  return owner->finish.run(token, request);
}
