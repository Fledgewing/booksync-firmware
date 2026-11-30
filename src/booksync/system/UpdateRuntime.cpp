// SPDX-License-Identifier: GPL-3.0-or-later
#include "UpdateRuntime.h"

#include <Logging.h>
#include <Memory.h>

#include <atomic>
#include <limits>
#include <memory>

#include "UpdateEmbedded.h"
#include "UpdateNative.h"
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
bool childPrepared = false, revisitResult = false;
std::unique_ptr<Feed::Release> childOffer;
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
  static const Device& initialize(NativePort& port, bool& ready) {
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
  __attribute__((noinline)) static NativeConfig configuration(const Descriptor& build, UpdateSession* self) {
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
  __attribute__((noinline)) UpdateSession(uint32_t id, HalUpdateIo& io, const Descriptor& build)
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
    value.canCheck = !attemptedThisBoot;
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
  __attribute__((noinline)) void restoreState() {
    bool recovered = false;
    if (!attemptedThisBoot && (!reconciledThisBoot || revisitResult)) {
      recovered = flow.recover();
      reconciledThisBoot = true;
      revisitResult = false;
    }
    if (!recovered && !attemptedThisBoot && childOffer) {
      const auto device = native.device();
      const auto& offer = *childOffer;
      if (update_signature::checkDownload(
              device.root, update_signature::kMinSerial, offer.tagName, offer.firmwareUrl, offer.firmwareSha256,
              offer.firmwareSigned ? offer.firmwareSignature : nullptr, device.stem) == update_signature::Result::Ok)
        recovered = flow.resumeOffer(offer, !source.spaceFor(offer.firmwareSize));
    }
    childOffer.reset();
    childPrepared = false;
    if (!recovered && !attemptedThisBoot) {
      // Selection workspace already belongs to the serial source. A cached record
      // remains provisional until NativePort/F32 re-inspect the actual image.
      if (source.restoreSelection()) {
        const auto& selected = source.selection();
        native.selectRelease(selected);
        recovered = flow.restore(selected);
      }
      // An explicit Check now action starts the first network request.
    }
  }
};
static_assert(sizeof(UpdateSession) <= 20 * 1024);
// Session buffers exceed either ESP task stack. One fallible foreground lifetime
// allocation, reused through the flow and freed only after sole-worker join.
std::unique_ptr<UpdateSession> session;
}  // namespace
bool beginUpdates() {
  if (session || nextOwner == UINT32_MAX || networkAdmission().isReading() || networkAdmission().busy() ||
      networkWorkerRunning())
    return false;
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
  session->restoreState();
  return true;
}
void prepareUpdateChild() {
  if (!session || !session->flow.updateValue().canLeave || networkAdmission().busy()) return;
  const auto screen = session->flow.updateValue().screen;
  revisitResult = screen == UpdateScreen::Success || screen == UpdateScreen::Interrupted;
  if (screen == UpdateScreen::Space && session->flow.childSelection()) {
    // <=1 KiB persists only across a read-only child. It cannot live on a task
    // stack; keep the large session/workspaces out of the child's lifetime.
    childOffer = makeUniqueNoThrow<Feed::Release>(*session->flow.childSelection());
    if (!childOffer) LOG_ERR("UPDATE", "Cannot preserve child return offer");
  }
  childPrepared = true;
}
void endUpdates() {
  bindUpdates({});
  if (!session || !childPrepared) {
    childOffer.reset();
    revisitResult = false;
  }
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
  childOffer.reset();
  childPrepared = revisitResult = false;
  return true;
}
bool updateScenarioPorts(UpdateScenarioPorts ports) {
  if (session) return false;
  scenario = ports;
  return true;
}
#endif
}  // namespace booksync
