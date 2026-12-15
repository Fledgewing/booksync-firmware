// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Admission.h"
namespace booksync {
// Runtime instance outlives every worker/token. Only main-loop service owners
// may begin/finish/acquire. Activities use the foreground lifetime API below.
Admission& networkAdmission();
void setNetworkReading(bool reading);
bool networkDisplayReady();
bool networkTunnelConnecting();
// Worker-only, scoped to this request's server, before HTTP/trust allocation.
bool prepareNetworkServer(const char* origin);
// Monotonic count of Tailscale server connections that got no WireGuard session.
uint32_t networkTunnelUnreachable();
void networkAdmissionTick();
// Main-loop activity owners share one phase across nested Wi-Fi/keyboard flows.
// The last owner releases only after its derived activity has closed clients.
bool acquireForegroundNetwork(tailnet_service_job_t job);
void releaseForegroundNetwork();
bool foregroundNetworkActive();
}  // namespace booksync
