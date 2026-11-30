// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>

#include "../../../lib/hal/HalHttp.h"
#include "NetworkPhase.h"
#include "UpdateFetch.h"
namespace booksync::update {
class UpdateNetwork final {
 public:
  explicit UpdateNetwork(const FetchConfig& config
#ifdef SIMULATOR
                         ,
                         FetchIo scripted = {}
#endif
  );
  // Keep feed-configuration assembly out of the C3 session initializer frame.
  __attribute__((noinline)) UpdateNetwork(const Device&, update_pick::Channel
#ifdef SIMULATOR
                                          ,
                                          FetchIo scripted = {}
#endif
  );
  ~UpdateNetwork() { cancel(); }
  FlowPorts ports();
  bool spaceFor(size_t bytes) { return fetch_.spaceFor(bytes); }
  bool restoreSelection() { return fetch_.stored(selection_); }
  const Feed::Release& selection() const { return selection_; }
#ifdef SIMULATOR
  static bool sourcePermittedForScenario() { return permitted(); }
#endif

 private:
  bool begin(bool download, const Feed::Release*);
  Transfer poll(Feed::Release*, size_t&, size_t&);
  void cancel();
  FetchIo transport();
  static bool permitted();
  static void run(void*);
  static bool progress(void*, size_t);
  static UpdateNetwork* active_;
  Admission::Token tls_, parserToken_;
  HalHttp http_;
#ifdef SIMULATOR
  FetchIo scripted_{};
#endif
  UpdateFetch fetch_;
  Feed::Release selection_{};
  std::atomic<bool> cancelled_{false};
  std::atomic<size_t> received_{0};
  size_t expected_ = 0;
  Transfer result_ = Transfer::Pending;
  bool running_ = false, downloading_ = false;
};
static_assert(sizeof(UpdateNetwork) <= 12 * 1024);
}  // namespace booksync::update
