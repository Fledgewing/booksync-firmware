// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>

#include "TailnetNetPhase.h"
static int changes = 0;
extern "C" void tailnet_service_changed(void) { ++changes; }
int main() {
  assert(!tailnet_service_permitted());
  tailnet_set_reading(true);
  assert(changes == 0);
  assert(!tailnet_service_acquire(TAILNET_JOB_PAIRING, true).epoch);
  tailnet_set_reading(false);
  auto first = tailnet_service_acquire(TAILNET_JOB_PAIRING, true);
  assert(first.epoch && tailnet_service_permitted() && tailnet_display_park());
  tailnet_set_reading(false);
  assert(changes == 2 && tailnet_service_permitted());
  assert(!tailnet_service_acquire(TAILNET_JOB_TRANSFER, true).epoch);
  tailnet_set_reading(true);
  assert(!tailnet_service_permitted() && !tailnet_display_park());
  tailnet_set_reading(false);
  assert(tailnet_service_job() == TAILNET_JOB_NONE);
  auto second = tailnet_service_acquire(TAILNET_JOB_TRANSFER, false);
  tailnet_service_release(first);
  assert(changes == 5);
  assert(second.epoch != first.epoch && tailnet_service_permitted() && !tailnet_display_park());
  assert(tailnet_service_wait_permitted());
  tailnet_service_cancel_waits(first);
  assert(tailnet_service_wait_permitted());
  tailnet_service_cancel_waits(second);
  assert(!tailnet_service_wait_permitted());
  assert(tailnet_service_permitted());  // Wi-Fi hold remains until clients drain.
  assert(!tailnet_service_acquire(TAILNET_JOB_CATALOG, false).epoch);
  tailnet_service_release(second);
  tailnet_service_release(second);
  assert(!tailnet_service_permitted());
  assert(!tailnet_service_acquire(static_cast<tailnet_service_job_t>(0), true).epoch);
  // Radio control warm-up: only a prepared, not yet active owner, and never a
  // permit to run the service. Activation, release and reading all end it.
  assert(!tailnet_service_begin_warmup().epoch && !tailnet_service_warming());
  auto prepared = tailnet_service_prepare(TAILNET_JOB_CATALOG);
  auto warm = tailnet_service_begin_warmup();
  assert(warm.epoch == prepared.epoch && tailnet_service_warming() && !tailnet_service_permitted());
  assert(tailnet_service_job() == TAILNET_JOB_NONE && !tailnet_display_park());
  tailnet_service_end_warmup(warm);
  assert(!tailnet_service_warming());
  warm = tailnet_service_begin_warmup();
  assert(tailnet_service_activate(prepared, true) && !tailnet_service_warming() && tailnet_service_permitted());
  assert(!tailnet_service_begin_warmup().epoch);
  tailnet_service_end_warmup(warm);
  assert(tailnet_service_permitted());
  tailnet_service_deactivate(prepared);
  tailnet_service_cancel_waits(prepared);
  assert(!tailnet_service_begin_warmup().epoch);  // draining owner
  tailnet_service_release(prepared);
  prepared = tailnet_service_prepare(TAILNET_JOB_CATALOG);
  warm = tailnet_service_begin_warmup();
  tailnet_service_release(prepared);
  assert(!tailnet_service_warming());
  prepared = tailnet_service_prepare(TAILNET_JOB_CATALOG);
  assert(!tailnet_service_warming());  // a stale mark never carries over
  warm = tailnet_service_begin_warmup();
  tailnet_set_reading(true);
  assert(!tailnet_service_warming() && !tailnet_service_begin_warmup().epoch);
  tailnet_set_reading(false);
  assert(!tailnet_service_warming());
}
