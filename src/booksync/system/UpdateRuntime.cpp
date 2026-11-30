// SPDX-License-Identifier: GPL-3.0-or-later
#include "UpdateRuntime.h"

#include <Logging.h>
#include <Memory.h>

#include <atomic>
#include <limits>
#include <memory>

#include "UpdateEmbedded.h"
#include "UpdateNetwork.h"
#include "Upgrade.h"
#include "Worker.h"
#include "activities/RenderLock.h"
#include "booksync/services/UpdateBinding.h"
namespace booksync {
namespace {
using namespace update;
uint32_t nextOwner = 0;
bool attemptedThisBoot = false, reconciledThisBoot = false;
#ifdef SIMULATOR
UpdateScenarioPorts scenario{};
#endif
class UpdateSession final {
 public:
  const uint32_t owner;
  bool ready = false, visible = true, restarted = false;
  std::atomic<uint64_t> painted{0};
  Diagnostics diagnostics;
  NativePort native;
  UpdateNetwork source;
  Update policy;
  UpdateFlow flow;
  static Device initialize(NativePort& port, bool& ready) {
    ready = port.initialize();
    return port.device();
  }
  static Context state(void* p) {
    auto& self = *static_cast<UpdateSession*>(p);
    Context out;
    out.presentation = {networkAdmission().isReading(), self.visible, false};
    out.home = self.visible && !out.presentation.reading;
    out.activationReady = retainedUpgradeReady();
    out.activationRecovery = upgradeRecoveryRequired();
#ifdef SIMULATOR
    if (scenario.slots) {
      out.activationReady = true;
      out.activationRecovery = false;
    }
#endif
    out.networkBusy = networkAdmission().busy();
    out.displayReady = networkDisplayReady();
    return out;
  }
  static void attempted(void*) { attemptedThisBoot = true; }
  static NativeConfig configuration(Descriptor build, UpdateSession* self) {
    NativeConfig c{build, update_signature::kRootHex, self, state, attempted};
#ifdef SIMULATOR
    if (scenario.slots) {
      c.build = scenario.config.build;
      c.root = scenario.config.root;
    }
#endif
    return c;
  }
  static version::Identity identity() {
#ifdef SIMULATOR
    if (scenario.slots && scenario.product) return {scenario.product, ""};
#endif
    return {version::product(), update_pick::versionOf(version::releaseTag())};
  }
  UpdateSession(uint32_t id, HalUpdateIo& io, Descriptor build)
      : owner(id),
        native(io, configuration(build, this)),
        source({initialize(native, ready), update_pick::Channel::Preview}
#ifdef SIMULATOR
               ,
               scenario.transport
#endif
               ),
        policy(native.ports(), native.device(), diagnostics),
        flow(policy, source.ports(), identity(), update_pick::Channel::Preview) {
  }
  uint64_t cookie() const {
    const auto rev = flow.updateValue().revision;
    return rev <= UINT32_MAX ? (uint64_t(owner) << 32) | rev : 0;
  }
  UpdateView value() const {
    auto value = flow.updateValue();
    value.revision = cookie();
    return value;
  }
  bool command(UpdateRequest request) {
    if (!ready || !visible || !request.revision || request.revision != cookie() ||
        (attemptedThisBoot && request.action != UpdateAction::Back && request.action != UpdateAction::Later))
      return false;
    if (request.action != UpdateAction::Back && request.action != UpdateAction::Later &&
        painted.load() != request.revision)
      return false;
    request.revision = flow.updateValue().revision;
    return flow.submit(request);
  }
  void tick() {
    if (!ready || !visible) return;
    const auto shown = painted.load() == cookie() ? flow.updateValue().revision : 0;
    const auto screen = flow.updateValue().screen;
    const auto context = state(this);
    if (!restarted && policy.receipt().phase == Phase::AwaitBoot && shown &&
        (screen == UpdateScreen::Restart || screen == UpdateScreen::RollbackProgress) && context.home &&
        context.activationReady && !context.activationRecovery && !context.networkBusy && context.displayReady) {
      if (flow.submit({UpdateAction::Restart, flow.updateValue().revision})) restarted = true;
    }
    // Source selection is immutable only after the sole producer and its lease
    // have joined. Bind those exact selected bytes before F32 preflight.
    if (screen == UpdateScreen::Check && !networkWorkerRunning() && !networkAdmission().busy())
      native.selectRelease(source.selection());
    flow.tick(shown);
  }
};
static_assert(sizeof(UpdateSession) <= 20 * 1024);
// Session buffers exceed either ESP task stack. One fallible foreground lifetime
// allocation, reused through the flow and freed only after sole-worker join.
std::unique_ptr<UpdateSession> session;
}  // namespace
bool beginUpdates() {
  if (session || nextOwner == UINT32_MAX || networkAdmission().isReading()) return false;
  Descriptor build;
  bool metadata = embeddedDescriptor(build);
  HalUpdateIo* io = &deviceUpdateIo();
#ifdef SIMULATOR
  if (scenario.slots) {
    build = scenario.config.build;
    io = scenario.slots;
    metadata = true;
  }
#endif
  if (!metadata) {
    LOG_ERR("UPDATE", "Executing image has no supported update descriptor");
    return false;
  }
  auto candidate = makeUniqueNoThrow<UpdateSession>(++nextOwner, *io, build);
  if (!candidate || !candidate->ready) {
    LOG_ERR("UPDATE", "Cannot initialize bounded update session");
    return false;
  }
  session = std::move(candidate);
  bindUpdates({session.get(), [](void* p) { return static_cast<UpdateSession*>(p)->value(); },
               [](void* p, UpdateRequest r) { return static_cast<UpdateSession*>(p)->command(r); }});
  bool recovered = false;
  if (!attemptedThisBoot && !reconciledThisBoot) {
    recovered = session->flow.recover();
    reconciledThisBoot = true;
  }
  if (!recovered && !attemptedThisBoot) {
    // Selection workspace already belongs to the serial source. A cached record
    // remains provisional until NativePort/F32 re-inspect the actual image.
    if (session->source.restoreSelection()) {
      const auto& source = session->source.selection();
      session->native.selectRelease(source);
      recovered = session->flow.restore(source);
    }
    if (!recovered) session->flow.submit({UpdateAction::Check, session->flow.updateValue().revision});
  }
  return true;
}
void endUpdates() {
  bindUpdates({});
  session.reset();  // UpdateFlow drains source before its borrowed ports disappear.
}
void workUpdates(bool visible) {
  RenderLock lock;
  if (!session) return;
  if (!visible) session->painted.store(0);
  session->visible = visible;
  session->tick();
}
void acknowledgeUpdateFrame(uint64_t revision) {
  if (session && session->visible && !networkAdmission().isReading() && networkDisplayReady() &&
      session->cookie() == revision)
    session->painted.store(revision);
}
bool updateAwaitingBoot() { return attemptedThisBoot; }
#ifdef SIMULATOR
bool updateScenarioBoot() {
  if (session) return false;
  attemptedThisBoot = reconciledThisBoot = false;
  return true;
}
bool updateScenarioPorts(UpdateScenarioPorts ports) {
  if (session) return false;
  scenario = ports;
  return true;
}
#endif
}  // namespace booksync
