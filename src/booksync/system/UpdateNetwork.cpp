// SPDX-License-Identifier: GPL-3.0-or-later
#include "UpdateNetwork.h"

#include <Arduino.h>
#include <Logging.h>

#include <cstring>

#include "../../../lib/hal/HalUpdateTrust.h"
#include "SavedWifi.h"
#include "Worker.h"
namespace booksync::update {
UpdateNetwork* UpdateNetwork::active_ = nullptr;
UpdateNetwork::UpdateNetwork(const FetchConfig& config
#ifdef SIMULATOR
                             ,
                             FetchIo scripted
#endif
                             )
    :
#ifdef SIMULATOR
      scripted_(scripted),
#endif
      fetch_(config, transport()) {
}
UpdateNetwork::UpdateNetwork(const Device& device, update_pick::Channel channel
#ifdef SIMULATOR
                             ,
                             FetchIo scripted
#endif
                             )
    : UpdateNetwork(FetchConfig{device, channel}
#ifdef SIMULATOR
                    ,
                    scripted
#endif
      ) {
}
bool UpdateNetwork::permitted() {
  if (!active_ || active_->cancelled_.load() || !networkAdmission().permitted()) return false;
#ifdef SIMULATOR
  if (active_->scripted_.context && active_->scripted_.permitted &&
      !active_->scripted_.permitted(active_->scripted_.context))
    return false;
#endif
  return true;
}
bool UpdateNetwork::progress(void* p, size_t bytes) {
  auto& self = *static_cast<UpdateNetwork*>(p);
  self.received_.store(bytes);
  return permitted();
}
FetchIo UpdateNetwork::transport() {
  return {this,
          [](void* p, const char* url, const char* spool, size_t maximum, bool firmware) {
            auto& self = *static_cast<UpdateNetwork*>(p);
#ifdef SIMULATOR
            if (self.scripted_.context)
              return self.scripted_.open(self.scripted_.context, url, spool, maximum, firmware);
#endif
            return self.http_.open(url, "GET", {}, nullptr, 0, spool, maximum, permitted, halUpdateTransportRoots(), {},
                                   {3, firmware ? p : nullptr, firmware ? progress : nullptr});
          },
          [](void* p, char* out, size_t count) {
            auto& self = *static_cast<UpdateNetwork*>(p);
#ifdef SIMULATOR
            if (self.scripted_.context) {
              const int n = self.scripted_.read(self.scripted_.context, out, count);
              if (n > 0 && self.downloading_) self.received_.fetch_add(size_t(n));
              return n;
            }
#endif
            return self.http_.read(out, count);
          },
          [](void* p) {
            auto& self = *static_cast<UpdateNetwork*>(p);
#ifdef SIMULATOR
            if (self.scripted_.context) return self.scripted_.finish(self.scripted_.context);
#endif
            return self.http_.finish();
          },
          [](void* p) {
            auto& self = *static_cast<UpdateNetwork*>(p);
#ifdef SIMULATOR
            if (self.scripted_.context) {
              self.scripted_.close(self.scripted_.context);
              return;
            }
#endif
            self.http_.close();
          },
          [](void*) { return permitted(); },
          [](void* p) -> uint64_t {
            auto& self = *static_cast<UpdateNetwork*>(p);
#ifdef SIMULATOR
            if (self.scripted_.context) return self.scripted_.freeBytes(self.scripted_.context);
#else
            (void)self;
#endif
            const auto total = Storage.totalBytes(), used = Storage.usedBytes();
            return used <= total ? total - used : 0;
          }};
}
FlowPorts UpdateNetwork::ports() {
  return {this, [](void* p) { return static_cast<UpdateNetwork*>(p)->begin(false, nullptr); },
          [](void* p, const Feed::Release& r) { return static_cast<UpdateNetwork*>(p)->begin(true, &r); },
          [](void* p, Feed::Release* r, size_t& done, size_t& total) {
            return static_cast<UpdateNetwork*>(p)->poll(r, done, total);
          },
          [](void* p) { static_cast<UpdateNetwork*>(p)->cancel(); }};
}
bool UpdateNetwork::begin(bool download, const Feed::Release* selected) {
  if (running_ || active_ || networkWorkerRunning() || networkAdmission().busy()) return false;
  if (networkAdmission().begin(TAILNET_JOB_UPDATE, false) != AdmissionResult::Admitted) return false;
  tls_ = networkAdmission().acquire(Resource::Tls);
  parserToken_ = networkAdmission().acquire(Resource::Catalog);
  cancelled_.store(false);
  received_.store(0);
  downloading_ = download;
  expected_ = selected ? selected->firmwareSize : 0;
  if (selected)
    selection_ = *selected;
  else
    memset(&selection_, 0, sizeof(selection_));
  result_ = Transfer::Pending;
  active_ = this;
  if (tls_ && parserToken_ && startNetworkWorker(run, this)) {
    running_ = true;
    return true;
  }
  active_ = nullptr;
  tls_.reset();
  parserToken_.reset();
  networkAdmission().finish();
  LOG_ERR("UPDATE", "Update worker admission failed");
  return false;
}
void UpdateNetwork::run(void* p) {
  auto& self = *static_cast<UpdateNetwork*>(p);
  bool connected = false;
#ifdef SIMULATOR
  connected = self.scripted_.context != nullptr;
#endif
  if (!connected) connected = connectSavedWifi(permitted);
  if (!permitted())
    self.result_ = Transfer::Cancelled;
  else if (!connected)
    self.result_ = Transfer::Network;
  else if (!Storage.exists("/.booksync") && !Storage.mkdir("/.booksync"))
    self.result_ = Transfer::Space;
  else
    self.result_ = self.downloading_ ? self.fetch_.download(self.selection_) : self.fetch_.check(self.selection_);
  self.http_.reset();  // Release SDK/TLS workspace before the main-loop join.
}
Transfer UpdateNetwork::poll(Feed::Release* out, size_t& done, size_t& total) {
  done = received_.load();
  total = expected_;
  if (running_) {
    if (!pollNetworkWorker()) return Transfer::Pending;
    tls_.reset();
    parserToken_.reset();
    if (!networkAdmission().finish()) return Transfer::Pending;
    active_ = nullptr;
    running_ = false;
  }
  if (out && result_ == Transfer::VerifiedFeed) *out = selection_;
  if (result_ == Transfer::Downloaded) done = total = expected_;
  return result_;
}
void UpdateNetwork::cancel() {
  if (!running_) return;
  cancelled_.store(true);
  // Draining is synchronous: the session cannot be destroyed/replaced while
  // the sole worker still owns its clients, staged file or borrowed callbacks.
  while (!pollNetworkWorker()) delay(1);
  tls_.reset();
  parserToken_.reset();
  // Admission has static lifetime and retries teardown on the main loop. All
  // session callbacks/resources are already drained; a radio stop failure must
  // not freeze Back forever. New jobs remain refused while teardown is pending.
  networkAdmission().finish();
  active_ = nullptr;
  running_ = false;
}
}  // namespace booksync::update
