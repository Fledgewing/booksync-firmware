# 0.11 network defect audit on 0.12

Audited against the read-only combined `combo-0.12-r5` checkout and the C1
integration branch. NetworkPhase originated in F11 (9b18682ec); foreground
ownership is integrated by C1 from #114 (dc36f2669). C1 #124 owns this integrated
repair, without rebasing or changing another draft PR.

## D1: applies to software packet storage

Both versions pin MicroLink ca6ea5c02dfabe47404b95fa1a7a5abe3bb334d4.
Orbify #308 does not advance that gitlink: its library repair is a counted
build-local transformation, so sharing the component does not supply it.
The pinned ml_net_io.c:169/185/209, ml_derp.c:779/1004 and ml_wg_mgr.c:1992
use default malloc. The old tailnet_build.py compiled them without transformation.

The repair ports the counted transformations for all 3/9/2 malloc sites and
Arduino NetworkClient RX, and wraps the software lwIP heap. PSRAM-capable
profiles allocate strictly externally; PSRAM failure returns failure without
spending the internal Wi-Fi/DMA reserve. Existing consumers own/free every
allocation through the existing heap pointer ABI. No task stack, radio DMA
allocator, dependency checkout or gitlink is changed. Source drift fails closed.

PacketMemoryTest uses #308/build-967's connected envelope: 16,936 internal free,
four 1,536-byte software TCP packets, two 1,344-byte queue copies, 1,436-byte
socket RX, 2,196 internal retained bytes and two additional 2,048-byte DMA blocks.
The original domains leave 376 bytes and fail the 8,192-byte reserve; the fixed
policy leaves 10,644 bytes, or 9,620 with an extra 1,024-byte transient. No stack
credit is claimed. These are host-modeled bytes, not ESP32 measurements.
PacketSourceContract checks actual pinned inputs, coverage, drift and idempotence.
`test/simulator/packet_memory.py` additionally compiles the real allocation policy
against the pinned simulator capability allocator, with the same 16,936/7,156
connected cap, 2,292-byte fragmentation cap, PSRAM envelope and DMA burst as
#308. It checks the original default-malloc policy fails and the fixed policy
completes with 10,644 bytes free / 2,292 largest and a 9,620-byte minimum. With
fragmentation enforced the original policy cannot allocate the complete burst;
it leaves 2,424 bytes with a 1,012-byte largest block. PSRAM absence also fails
closed. The simulator dependency remains unmodified.

Startup differs from 0.11: Worker.cpp uses a 6,144-byte internal stack rather
than the old 16 KiB stack, one admitted worker owns the full sync lifetime, and
DeviceHttp rechecks internal free/largest memory before requests and after trust
loading. Its conservative 32/16 KiB admission floors are retained. A workload
below those floors defers; this audit does not lower them to force a refresh.
No blanket simulator heap calibration is introduced: Memory.cpp still reports
native metrics as unavailable. The connected model is scoped to PacketMemoryTest.

## D2: cancellation absent; short association budget applies

LibrarySync.cpp retains admission and resource tokens until worker join.
GOT_IP changes Tailnet state, not cancellation or admission ownership. There is
no 0.11 prepareTailnetStart callback interrupting saved Wi-Fi association here.
However HalSyncNetwork.h used 10 seconds while HalConnections.h uses 15 seconds.
The shared saved-join HAL now uses 15 seconds. NetworkSequenceTest compiles that
physical HAL against a clock/radio double: a 12-second association succeeds even
when GOT_IP lowers memory to the D1 envelope. The same test failed at 10 seconds
before the fix. Cancellation and timeout remain bounded and tested.
The combined checkout's SavedWifi.cpp delegates to the same HAL.

## D3: does not apply; existing service owner covers the wait

LibrarySync.cpp:98-102 joins the worker before releasing resources and finishing
admission. TailnetResolver.cpp:78 waits inside that worker. Admission::storageIdle
requires both no owner and tailnet_service_idle; DeviceRuntime.cpp:23/62 gates
Wi-Fi control on it. NetworkPhase.cpp:41-48 additionally waits for MicroLink
shutdown before WIFI_OFF. There is no refresh pause path releasing a separate
Wi-Fi hold while its handshake continues. Adding a second Tailnet owner would
compete with the existing sole phase owner.

NetworkSequence.TailnetHandshakeOutlastsFormerIdleWindowWithWorkerLease passes
unchanged before and after the repairs: GOT_IP, transport memory pressure and
12 seconds of pending handshake keep the admitted station and reject idle
ownership. Completion releases tokens and then drains the owner. Explicit
cancellation is also exercised. This host sequence uses the production Admission,
TailnetNetPhase and physical join helper; radio/control-plane I/O is doubled.
It does not qualify live authentication or an ESP32 heap watermark.

## Verification

Run the complete command in connections-service.md, including all three guards,
plus each documented simulator scenario and the three physical firmware size
checks. Run the scoped connected model after installing the Pro simulator:

```sh
python3 test/simulator/packet_memory.py --output reports/packet-simulator.json
```

This runs both original/fixed domains and PSRAM-absence variants. The packet and network sequences are registered in that full host suite.
For the original policy comparison, build PacketMemoryTest without the fixed
allocator object and BOOKSYNC_PACKET_FIXED; its default-domain fixture reproduces
the prior malloc sites and fails the same reserve assertions.

Maintainer hardware check (no device used for this audit): on X4 Pro, start Sync
from Wi-Fi off with saved credentials and paired Tailscale; allow a slow join,
then a handshake longer than five seconds. Expect association to survive GOT_IP,
Wi-Fi to stay up through the transport wait, and refresh to complete or report a
bounded failure. Repeat connected refresh and cancellation; inspect internal
free/largest blocks, task stack high-water marks and PSRAM separately. Repeat
ordinary saved/manual joins on X3 and X4 Classic. No EPUB cache reset is needed.
