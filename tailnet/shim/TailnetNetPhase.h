// SPDX-License-Identifier: GPL-3.0-or-later
// Worker-only transport admission. F11 supplies display ownership; no activity IDs,
// navigation, display allocation or restart is permitted in this module.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {
  TAILNET_JOB_NONE = 0,
  TAILNET_JOB_PAIRING = 1,
  TAILNET_JOB_TRANSFER,
  TAILNET_JOB_CATALOG,
  TAILNET_JOB_UPDATE,
  TAILNET_JOB_CLOCK
} tailnet_service_job_t;
typedef struct {
  uint32_t epoch;
} tailnet_service_lease_t;
// Fail closed until runtime explicitly reports that reading is inactive.
void tailnet_set_reading(bool reading);
// One owner; display_released is the runtime's proof of C3 framebuffer ownership.
tailnet_service_lease_t tailnet_service_acquire(tailnet_service_job_t job, bool display_released);
void tailnet_service_release(tailnet_service_lease_t lease);
// Runtime publishes C3 display proof after the HAL release succeeds.
tailnet_service_lease_t tailnet_service_prepare(tailnet_service_job_t job);
bool tailnet_service_activate(tailnet_service_lease_t lease, bool display_released);
void tailnet_service_deactivate(tailnet_service_lease_t lease);
bool tailnet_service_permitted(void);
// Permitted and the job talks to the library server. Clock sync only needs
// NTP: a tunnel started for it took the Pro's internal heap to 2 KB.
bool tailnet_service_tunnel_wanted(void);
// Named radio warm-up for a prepared, not yet activated owner: the driver's
// once-per-boot control objects are created before C3 lends its framebuffer.
// It never makes the service permitted; activation, release or reading ends it.
// Returns the prepared lease it marked, or a zero epoch.
tailnet_service_lease_t tailnet_service_begin_warmup(void);
void tailnet_service_end_warmup(tailnet_service_lease_t lease);
bool tailnet_service_warming(void);
// Cancel blocking waits while retaining the lease and transport hold until clients drain.
void tailnet_service_cancel_waits(tailnet_service_lease_t lease);
bool tailnet_service_wait_permitted(void);
// Local recovery gate: no reading, prepared lease or active service. Read-only;
// the main-loop caller still owns storage/reader-open exclusion.
bool tailnet_service_idle(void);
bool tailnet_display_park(void);
void tailnet_display_unpark(void);
tailnet_service_job_t tailnet_service_job(void);
// Cached-start decision retained from the transport shim; never restarts.
enum { TAILNET_CATALOG_NONE = 0, TAILNET_CATALOG_ALLOW_CONTROL = 1, TAILNET_CATALOG_CACHED_ONLY = 2 };
enum {
  TAILNET_CATALOG_PENDING = 0,
  TAILNET_CATALOG_CACHED = 1,
  TAILNET_CATALOG_CONTROL = 2,
  TAILNET_CATALOG_REFUSED = 3,
  TAILNET_CATALOG_FAILED = 4
};
void tailnet_catalog_connect(bool allow_control);
int tailnet_catalog_result(void);
#ifdef __cplusplus
}
#endif
