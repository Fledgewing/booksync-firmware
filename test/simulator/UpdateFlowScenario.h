// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>

#include <cstdio>
#include <cstdlib>

#include "../fixtures/update_install/FakeUpdate.h"
#include "booksync/system/UpdateFlow.h"

inline void runUpdateFlowScenario() {
  if (!std::getenv("BOOKSYNC_UPDATE_FLOW_SCENARIO")) return;
  using namespace booksync;
  using namespace booksync::update;
  using FlowTransfer = booksync::update::Transfer;
  struct Source {
    update_fixture::FakeUpdate& fake;
    FlowTransfer state = FlowTransfer::Pending;
    size_t done = 0, total = 0;
    unsigned checks = 0, downloads = 0, drains = 0;
    FlowPorts ports() {
      return {this,
              [](void* p) {
                ++static_cast<Source*>(p)->checks;
                return true;
              },
              [](void* p, const Feed::Release&) {
                ++static_cast<Source*>(p)->downloads;
                return true;
              },
              [](void* p, Feed::Release* release, size_t& done, size_t& total) {
                auto& s = *static_cast<Source*>(p);
                if (release) *release = s.fake.release;
                done = s.done;
                total = s.total;
                return s.state;
              },
              [](void* p) { ++static_cast<Source*>(p)->drains; }};
    }
  };
  unsigned checks = 0;
  bool ok = true;
  auto expect = [&](bool value) {
    ++checks;
    ok = ok && value;
  };
  auto command = [&](UpdateFlow& flow, UpdateAction action) {
    expect(flow.submit({action, flow.updateValue().revision}));
    flow.tick(flow.updateValue().revision);
  };
  auto offer = [&](UpdateFlow& flow, Source& source) {
    command(flow, UpdateAction::Check);
    expect(flow.updateValue().screen == UpdateScreen::Check);
    source.state = FlowTransfer::VerifiedFeed;
    flow.tick(flow.updateValue().revision);
    expect(flow.updateValue().screen == UpdateScreen::Ready);
    command(flow, UpdateAction::Download);
    expect(flow.updateValue().screen == UpdateScreen::Download);
  };
  {
    update_fixture::FakeUpdate fake;
    Source source{fake};
    UpdateFlow flow(fake.service, source.ports(), {"0.11.4", ""}, update_pick::Channel::Stable);
    offer(flow, source);
    source.done = 42;
    source.total = 100;
    source.state = FlowTransfer::Pending;
    flow.tick(flow.updateValue().revision);
    expect(flow.updateValue().percent == 42);
    command(flow, UpdateAction::Back);
    expect(flow.updateValue().screen == UpdateScreen::Ready && source.drains == 2);
    command(flow, UpdateAction::Download);
    source.done = source.total = fake.release.firmwareSize;
    source.state = FlowTransfer::Downloaded;
    flow.tick(flow.updateValue().revision);
    expect(flow.updateValue().screen == UpdateScreen::Check);
    flow.tick(flow.updateValue().revision);
    expect(flow.updateValue().screen == UpdateScreen::Confirm && fake.writes == 0);
    const auto stale = flow.updateValue().revision;
    command(flow, UpdateAction::Later);
    expect(flow.updateValue().screen == UpdateScreen::Deferred);
    expect(!flow.submit({UpdateAction::Confirm, stale}));
    command(flow, UpdateAction::Install);
    command(flow, UpdateAction::Confirm);
    expect(flow.updateValue().screen == UpdateScreen::Install && fake.writes == 0);
    expect(!flow.submit({UpdateAction::Back, flow.updateValue().revision}));
    flow.tick(flow.updateValue().revision);
    expect(flow.updateValue().screen == UpdateScreen::Restart && fake.writes == 1);
    expect(!flow.recover());
    command(flow, UpdateAction::Restart);
    expect(fake.restarts == 1);
    Update next(fake.ports, fake.device, fake.diagnostics);
    UpdateFlow recovery(next, source.ports(), {"0.11.4", ""}, update_pick::Channel::Stable);
    expect(recovery.recover() && recovery.updateValue().screen == UpdateScreen::Interrupted);
    command(recovery, UpdateAction::Return);
    expect(recovery.updateValue().screen == UpdateScreen::NoRollback);
    expect(recovery.recover());
    fake.compatible = true;
    command(recovery, UpdateAction::Return);
    expect(recovery.updateValue().screen == UpdateScreen::Rollback);
    command(recovery, UpdateAction::ConfirmReturn);
    expect(recovery.updateValue().screen == UpdateScreen::RollbackProgress);
    recovery.tick(recovery.updateValue().revision);
    expect(fake.writes == 2);
    fake.boot = fake.previous;
    Update returned(fake.ports, fake.device, fake.diagnostics);
    UpdateFlow completed(returned, source.ports(), {"0.11.4", ""}, update_pick::Channel::Stable);
    expect(completed.recover() && completed.updateValue().screen == UpdateScreen::Success);
  }
  for (auto error : {FlowTransfer::Network, FlowTransfer::Space, FlowTransfer::Signature, FlowTransfer::Root}) {
    update_fixture::FakeUpdate fake;
    Source source{fake};
    UpdateFlow flow(fake.service, source.ports(), {"0.11.4", ""}, update_pick::Channel::Stable);
    offer(flow, source);
    source.state = error;
    flow.tick(flow.updateValue().revision);
    expect(flow.updateValue().screen == (error == FlowTransfer::Network ? UpdateScreen::Network
                                         : error == FlowTransfer::Space ? UpdateScreen::Space
                                         : error == FlowTransfer::Root  ? UpdateScreen::Root
                                                                        : UpdateScreen::Signature));
    expect(fake.writes == 0);
    command(flow, UpdateAction::Back);
    expect(flow.updateValue().screen == UpdateScreen::Ready);
  }
  for (bool board : {false, true}) {
    update_fixture::FakeUpdate fake;
    Source source{fake};
    UpdateFlow flow(fake.service, source.ports(), {"0.11.4", ""}, update_pick::Channel::Stable);
    offer(flow, source);
    if (board)
      fake.image.board = Board::Classic;
    else
      fake.image.layout[0] ^= 1;
    source.done = source.total = fake.release.firmwareSize;
    source.state = FlowTransfer::Downloaded;
    flow.tick(flow.updateValue().revision);
    flow.tick(flow.updateValue().revision);
    expect(flow.updateValue().screen == (board ? UpdateScreen::Board : UpdateScreen::Layout));
    expect(fake.writes == 0);
  }
  LOG_INF("SMOKE", "BookSync update flow service %s checks=%u bytes=%u", ok ? "PASS" : "FAIL", checks,
          static_cast<unsigned>(sizeof(UpdateFlow)));
  std::fflush(nullptr);
  std::_Exit(ok ? 0 : 1);
}
