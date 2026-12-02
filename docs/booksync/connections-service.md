# Connections service (C1)

`interface/Connections.h` exposes bounded cached values, a screen epoch and a
publication revision through Library. A screen must retire its epoch on exit.
One pending command coalesces repeated input; a result must match epoch,
revision, action and selected ID. Late results never reopen a retired screen.
The main-loop facade owns policy; no UI accesses radio, identity or server APIs.

The independent `services/Connections` state machine is host-tested before its
presentation. `system/ConnectionsRuntime` composes the existing Wi-Fi credential
store, radio HAL, retained Tailnet shim, #114 service leases and the single
network worker. No competing transport owner or framebuffer is added. Cached
reads and command submission do no I/O. Storage operations run outside paint;
network operations use the existing admitted worker. Reading refuses admission.
A current-epoch paint acknowledgment precedes admission, including the C3
framebuffer loan. Cancellation retires delivery first and joins the worker before
reusing its mailboxes. Failed transport drain keeps ownership for retry.

Wi-Fi passwords enter a write-only 98-byte input, are removed from the caller
on acceptance or refusal, and never enter a published view. A new password is
held in one runtime slot only until explicit Save/Not now or retirement. Save
uses the existing `WifiCredentialStore`; it does not introduce another secret
store. Foreground scans/joins keep the small-tier radio and the one framebuffer.

Pair/Check/Unpair use PAIRING admission. C3 pairs through the parked worker;
the screen receives the public approval URL only after join and display restore.
Only HTTPS links on the retained Tailscale login authority are accepted. Manual
Check remains explicit; the local sign-in presentation expires after ten minutes
and requires a fresh session. This is a local presentation deadline, not a claim
about the control server's token lifetime. Unpair waits for the retained joined
flag to clear and reports failure if reset or teardown is incomplete.

Region views contain at most four public region records per page, selected by
ID, with enum checks for automatic/match-library/fixed. The shim stores the last
stopped map in its existing NVS namespace as `relay_regions`: version byte 1,
count byte (0–32), followed by 32 ten-byte entries (little-endian uint16 ID and
an eight-byte NUL-terminated ASCII region code). Exact length, version, count,
IDs, duplicate IDs and labels are validated. Invalid originals are retained;
only a valid changed map replaces them. Persistence happens after MicroLink
stops, before C3 frees its context. This is public routing metadata, not identity.
Relay mode/fixed ID commit together before the cached choice is published.
The frozen F03 identity helpers remain byte-identical; new UI writes use a
separate fallible flag seam tested for open/set/commit failures.

Sensitive log formats are dropped before formatting or forwarding to serial or
the retained ring. The old approval-URL log is removed, and the ring's magic is
advanced so pre-fix entries are not exposed. No private keys/passwords/approval
URLs are added to logs. Raw MicroLink control/crypto diagnostics are suppressed
because anonymous JSON fields and map snippets can contain keys or approval
links; the shim retains its bounded state/heap/error messages. Constrained
ISR/cache-disabled log calls return in IRAM before inspecting strings or taking
a log lock. Dependency logs are also compiled out; owned shim diagnostics keep
their independent INFO level.

The service/runtime use fixed bounded mailboxes instead of per-frame allocation;
the UI allocates its cache and QR workspace once for its foreground lifetime.
View resets clear caller-owned fields in place: embedded GCC otherwise creates
a 544-byte aggregate temporary. Standalone pinned C3/S3 compilation measures
service frames at 16–48 bytes; full image gates remain required.
Actual image size, compiler stack frames and the unchanged 131,072-byte reserve
must be measured for each physical image. Simulator heap numbers do not qualify
ESP32 internal RAM, largest-block or task watermark budgets.

On C3, restoring the full Settings entry makes native configuration and its
foreground control factories reachable. Those activity/component objects join
the existing application LTO cohort so shared implementations and unused
branches can be removed. They have no ISR/IRAM entries. Native reader, HAL/SDK
and every strict frame-gated product object retain their prior policies; crypto
hot-path optimization is unchanged. Shared translation-prefix storage is reused
from C4 without changing language cache identity. The reserve stays 131,072 bytes.

## Verification

Run the complete host area suite from the repository root (after a firmware
build has installed and patched Arduino-wolfSSL):

```sh
python3 tools/test/test-connections-area.py --wolfssl-internal '.pio/libdeps/default/Arduino-wolfSSL/src/src/internal.c'
```

This builds every executable and runs every registered case in Connections,
Admission (including both memory profiles and Worker), Device Index, Live
Adapter/HTTP, Tailnet, Version and Language Cache. It also runs retired-writer,
UI/server boundary rejection and include/link closure contracts, plus the full
SecureNet parser, hostname-evidence and record-reservation host tests. There
are no case-name filters. `--cmake-arg=-DNAME=VALUE` can reuse dependency caches.
The complete command includes all three boundary gates below. Each can also be
run separately from the repository root:

```sh
python3 tools/test/test-ui-boundary.py
python3 tools/test/test-server-boundary.py
python3 tools/test/test-library-contract.py
```

The public geometry header and font inventory are provided by shared
typography #130. Connections retains only its own file classifications and
simulator include edges. A failed gate keeps the complete command failing
while independent checks continue; no failed or blocked check counts as a pass.

For the retained 0.11 defect sequences, also run the scoped connected-memory
model (after installing the Pro simulator dependency):

```sh
python3 test/simulator/packet_memory.py --output reports/packet-simulator.json
```

See `network-011-audit.md` for the original/fixed heap evidence, saved association
budget and the existing Tailnet-wait ownership proof.

Also run `test/simulator/connections.py`, `home_menu.py`,
`connections_navigation.py` and `wifi_service_lease.py` on each of
`x4-pro-simulator`, `x4-classic-simulator` and `simulator-X3`, and
`test/simulator/connections_qr.py` against the regenerated gallery (including
the longest link at 2 px per module). The synthetic Tailnet port is
compiled only for the simulator and still passes results through Library,
admission, worker join, epoch checks and the real screen. It cannot qualify live
Tailscale control-plane authentication. Captive detection follows the settled coordinator contract: after an IP is
assigned, only the selected Library connector is probed through its adapter.
The private adapter uses its server's existing public `/api/v1/health` endpoint
without credential headers or following redirects. A redirect, HTML instead
of the API reply, or a verified TLS hostname mismatch produces the captive
view. DNS, timeout, untrusted issuer and generic TLS failures do not. With no
selected configured connector there is no probe and no captive result. The
simulator uses a local HTTP server returning a redirect through the actual
HAL, adapter and worker rather than injecting a captive view.

C3 joins with a configured connector use the parked lease and a TLS token for
the health request; unconfigured joins retain the foreground Wi-Fi lease.
Worker completion releases TLS before teardown and framebuffer restoration.
The radio then rejoins under the existing small foreground lease before the
Wi-Fi result is published, keeping Ready/Save/captive backed by an actual station.
The existing unsaved slot survives that handoff and is wiped on captive/failure;
only explicit Save writes the existing credential store. Credential retirement
waits for this borrower to join, including after Back retires its screen.
The opt-in SDK hostname-evidence signal preserves certificate verification and
does not retry a proven identity mismatch. Its fork commit is pinned by the
firmware gitlink; no upstream PR is created. The existing health route is
verified in the server's `health.controller.ts`, `health.constants.ts` and
`main.ts` prefix; protocol routing remains private to the adapter.

Maintainer-only hardware follow-up (no device is used by this change): from
Home → Settings, scan/join on X4 Pro, Classic and X3; test hidden SSID, wrong
password, Save/Not now, cancellation and forgetting. Reboot after Save and verify
the existing store reconnects. Pair with the displayed QR/live link, manually
Check before and after approval, then test expiry, Unpair and re-pair. After a
normal private Library sync, choose automatic/match-library/a fixed region,
reboot, and confirm the choice and saved regions. Back must return to its
origin, reading must refuse radio work, and failed teardown must not restore the
C3 framebuffer early. Inspect internal free/largest heap and task stack margins;
on S3 inspect PSRAM separately. No EPUB cache reset is needed.
