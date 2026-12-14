// SPDX-License-Identifier: GPL-3.0-or-later
#include "LibraryAccount.h"

#include <Arduino.h>
#include <Logging.h>
#include <Memory.h>

#include <atomic>

#include "AccountScreen.h"
#include "LibrarySync.h"
#include "NetworkPhase.h"
#include "Worker.h"
#include "activities/RenderLock.h"
#include "booksync/interface/Library.h"
#include "booksync/reader/Bridge.h"
#include "booksync/services/AccountSignIn.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/services/ServerAdapter.h"
namespace booksync {
namespace {
#if FREEINK_FB_PSRAM && !defined(SIMULATOR)
HeapObject<AccountSignIn> flow;
#else
std::unique_ptr<AccountSignIn> flow;
#endif
Admission::Token tls;
std::atomic<bool> canceled{false};
bool active = false;
uint32_t now() { return millis(); }
bool permit() { return !canceled.load() && networkAdmission().permitted(); }
void run(void*) {
  if (permit() && connectLibraryNetwork(permit) && permit()) flow->run(permit);
}
}  // namespace
void initializeLibraryAccount(Account& authority, ServerAdapter& adapter) {
  if (flow || active) return;
  auto* port = adapter.accountSignInAdapter(authority);
  if (!port) return;
  // Optional foreground/worker lifetime mailbox, <=2560 bytes. It must survive
  // both tasks and cannot live on their small stacks; absent on retained-only
  // adapters. One allocation reused across all attempts, no per-frame churn.
#if FREEINK_FB_PSRAM && !defined(SIMULATOR)
  flow.init(MemoryPool::Psram, *port);
#else
  flow = makeUniqueNoThrow<AccountSignIn>(*port);
#endif
  if (!flow) {
    LOG_ERR("BSA", "Account workspace allocation failed");
    return;
  }
  bindLibraryAccountSignIn(flow.get(), now);
}
void libraryAccountTick() {
  if (!flow) return;
  if (active) {
    if (!pollNetworkWorker()) return;
    tls.reset();
    if (!networkAdmission().finish()) return;
    active = false;
    RenderLock lock;
    if (canceled.load()) {
      const auto& v = flow->signInView();
      flow->action({v.account.ticket, v.form, AccountAction::Cancel}, offlineLibrary().accountView(), now());
    }
    if (flow->settle(offlineLibrary().accountView(), now())) {
      reader::setCaptureContext({});
      publishAccountView(flow->signInView().account);
    }
  }
  {
    RenderLock lock;
    flow->observe(offlineLibrary().accountView(), now());
    if (!flow->busy() || networkAdmission().busy()) return;
    const auto& view = flow->signInView();
    if (!accountFormWorkFrameReady(view.form, view.revision) || !flow->takeWork()) return;
  }
  // Admission may park/drain the renderer on C3. Never hold RenderLock while
  // asking its owner to release the sole framebuffer.
  canceled.store(false);
  if (networkAdmission().begin(TAILNET_JOB_PAIRING) == AdmissionResult::Admitted) {
    tls = networkAdmission().acquire(Resource::Tls);
    if (tls && startNetworkWorker(run, nullptr)) {
      active = true;
      return;
    }
    tls.reset();
    networkAdmission().finish();
  }
  LOG_ERR("BSA", "Account worker unavailable");
  RenderLock lock;
  flow->launchFailed(offlineLibrary().accountView(), now());
}
bool libraryAccountBusy() { return active || (flow && flow->busy()); }
void cancelLibraryAccount() {
  canceled.store(true);
  if (!flow) return;
  RenderLock lock;
  const auto& v = flow->signInView();
  flow->action({v.account.ticket, v.form, AccountAction::Cancel}, offlineLibrary().accountView(), now());
}
}  // namespace booksync
