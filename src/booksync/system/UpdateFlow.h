// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Update.h"
#include "booksync/interface/Updates.h"

namespace booksync::update {
// Private service port, never exposed to UI. VerifiedFeed means the complete
// response, transport policy, feed signature and withdrawals all passed F30.
// Download completion proves byte count only; F32 inspects the locked image.
enum class Transfer : uint8_t { Pending, VerifiedFeed, Downloaded, Network, Space, Layout, Signature, Root, Cancelled };
struct FlowPorts {
  void* context;
  bool (*check)(void*);
  bool (*download)(void*, const Feed::Release&);
  Transfer (*poll)(void*, Feed::Release* candidate, size_t& done, size_t& total);
  // Synchronously drain the producer before returning. No callbacks after cancel.
  void (*cancel)(void*);
};
// One main-loop owner; snapshot is a bounded published value. submit queues only;
// tick executes outside paint. No heap, tasks, URLs or signing input in UI values.
class UpdateFlow final {
 public:
  UpdateFlow(Update& policy, const FlowPorts& ports, version::Identity installed, update_pick::Channel channel);
  ~UpdateFlow() { cancel(); }
  UpdateFlow(const UpdateFlow&) = delete;
  UpdateFlow& operator=(const UpdateFlow&) = delete;
  const UpdateView& updateValue() const { return view_; }
  bool submit(UpdateRequest);
  // Serial runtime passes the revision only after a successful real foreground
  // render. UI has no access to this executor or its presentation proof.
  __attribute__((used, noinline)) void tick(uint64_t presentedRevision = 0);
  bool recover();
  // Cached selection is provisional until F32 re-inspects the actual bytes.
  bool restore(const Feed::Release&);
  // Only the private owner may resume a still-pinned authenticated offer, after
  // rechecking its signature and mutable card capacity on return from a child.
  bool resumeOffer(const Feed::Release&, bool noSpace);
  const Feed::Release* childSelection() const { return offered_ ? &release_ : nullptr; }

 private:
  void show(UpdateScreen);
  void result(Result, UpdateScreen success, bool returning = false);
  void cancel();
  Update& policy_;
  FlowPorts ports_;
  version::Identity installed_;  // Immutable build strings outlive service.
  update_pick::Channel channel_;
  // Reused feed selection; never placed on the small ESP task stack.
  Feed::Release release_{};
  UpdateView view_{};
  UpdateAction pending_ = UpdateAction::Back;
  bool queued_ = false, transfer_ = false, downloading_ = false, staged_ = false, offered_ = false,
       writeAttempted_ = false, returnSelected_ = false;
};
static_assert(sizeof(UpdateFlow) <= 1280, "Keep the reused update selection bounded on C3");
}  // namespace booksync::update
