// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "DownloadJobs.h"
namespace booksync {
enum class CopyState : uint8_t { Missing, Current, Old, Ambiguous, Unverifiable };
// Worker-only policy over F08/F18 match evidence. One durable pending book uses
// the F23 journal/worker, never a second writer or UI/network client. Schedule at
// non-reading sync opportunities. The caller retains rejected discoveries;
// an admitted/paused run stays journaled for retry. Ports must prove the target
// document is closed, including beneath Home/panels; missing proof fails closed.
class CopyJobs {
 public:
  CopyJobs(storage::PublishPaths journal, Admission& admission, DownloadPorts ports,
           DownloadExecution execution = DownloadExecution::Owned)
      : jobs_(journal, admission, ports, execution) {}
  __attribute__((noinline)) static CopyState classify(const DownloadSpec&, const storage::BindingView*, size_t);
  // Main-loop recovery runs under the caller's SD writer/open exclusion, before
  // exposing a queued path to the reader. No open book/job; never activates
  // networking or parks the display to restore an old filename.
  __attribute__((noinline)) bool recover(storage::ScopeView scope, DeliveryTicket current);
  bool recoverAny(DeliveryTicket current) { return jobs_.recoverAny(current) && jobs_.restoreReplacement(current); }
  bool retireComplete(DeliveryTicket owner) { return jobs_.retireComplete(owner); }
  storage::ScopeView scope() const { return jobs_.scope(); }
  __attribute__((noinline)) uint64_t start(const DownloadSpec&, const storage::BindingView*, size_t, DownloadSource&,
                                           DeliveryTicket);
  uint64_t acquire(const DownloadSpec& spec, DownloadSource& source, DeliveryTicket owner) {
    return jobs_.start(spec, source, owner);
  }
  void cancel(uint64_t id, DeliveryTicket owner) { jobs_.cancel(id, owner); }
  bool resume(uint64_t id, DownloadSource& source, DeliveryTicket current) { return jobs_.resume(id, source, current); }
  void tick(DeliveryTicket current) { jobs_.tick(current); }
  const DownloadSpec& selection() const { return jobs_.record_.spec; }
  bool firstAcquisition() const { return jobs_.record_.previous == storage::Revision{}; }
  bool busy() const { return jobs_.busy(); }
  DownloadStatus status(DeliveryTicket current) const { return jobs_.status(current); }
  DeliveryResult result(uint64_t id, DeliveryTicket current) const { return jobs_.result(id, current); }

 private:
  DownloadJobs jobs_;
};
static_assert(sizeof(CopyJobs) <= 4096);
}  // namespace booksync
