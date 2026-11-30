# User-started network service admission

ActivityManager acquires a typed foreground lease before a network activity's
`onEnter()`. Wi-Fi selection shares its parent's job (CLOCK, TRANSFER, UPDATE or
CATALOG); standalone Wi-Fi provisioning uses PAIRING. Keyboards do not end the
parent phase. Activity destruction releases the last foreground reference after
clients and transports have been closed. Admission failures skip setup, loop,
render and derived cleanup and return a cancelled result.

The manager checks for an open reader throughout the stack before admission.
Entering reading revokes the epoch as before; returning from a child recalculates
admission so closing a book restores non-reading access. The shared Admission also excludes
background Library jobs, uses the existing internal-heap floors and retries failed
transport shutdown from the main loop. No additional heap allocation is introduced
by the ownership bookkeeping (two activity flags and one shared reference count).

Foreground screens must paint while Wi-Fi runs. They retain the one framebuffer
and publish **no release proof**; the C3 radio uses its small tier. Only a lease
with actual framebuffer-release proof may select the larger parked tier or start
C3 MicroLink control. Background Library phases still park the C3 framebuffer,
drain transport before restoration and use PSRAM framebuffer policy on S3.

CLOCK is the sole new job: time synchronization fits none of pairing, transfer,
catalog or firmware update. This is runtime state, with no persisted schema change.

## Call-site audit (base 06e66e2fd)

Search: `git grep -n -E 'WiFi\.(mode|begin|scanNetworks)|esp_wifi_init'` and the
same search inside the pinned SDK (`f7fa9b6871192ea27d8aa37a03beaa749462c3ab`).
Lines refer to the base where unchanged; teardown lines are included for completeness.

| File and lines | Operation | Lease / disposition |
| --- | --- | --- |
| `src/activities/network/WifiSelectionActivity.cpp:356,365,672,723,725` | STA, async scan, connect | Standalone PAIRING; otherwise shares network parent's typed job |
| Same file `:304,319` | OFF | Within picker lease; last owner also drains radio |
| `src/activities/network/CrossPointWebServerActivity.cpp:261,310` | STA / AP file transfer | TRANSFER, including nested picker |
| `src/activities/settings/AssetDownloadActivity.cpp:66,76` | STA / OFF | TRANSFER |
| `src/activities/settings/FontDownloadActivity.cpp:197,211` | STA / OFF | TRANSFER, including nested picker |
| `src/activities/settings/OtaUpdateActivity.cpp:99` | STA | UPDATE, including nested picker |
| `lib/hal/HalSyncNetwork.h:37,38` | STA / join | LibrarySync's CATALOG worker lease (`LibrarySync.cpp:78`), including welcome/manual/periodic sync |
| `freeink-sdk/libs/network/NearbyTransfer/src/NearbyTransfer.cpp:139,180` | STA / OFF for ESP-NOW | NearbyBookTransferActivity's TRANSFER lease; SDK unchanged |
| `src/activities/CatalogActivity.cpp:34` | OFF | CATALOG; inherited by PluginHubInstall and simulator-only OPDS browser |
| `src/activities/settings/PluginHubInstallActivity.cpp:130` | OFF | Inherited CATALOG |
| `src/activities/settings/ClockSyncActivity.cpp:41` | OFF; NTP itself does not initialize Wi-Fi | CLOCK spans picker and NTP |
| `src/activities/settings/SettingsActivity.cpp:1600` | OFF after picker | Teardown only, picker lease already released |
| `src/booksync/system/Bootstrap.cpp:281` | OFF control | Teardown only, idle-service gate; no Home menu edits |
| `src/booksync/system/NetworkPhase.cpp` | OFF | Admission drain before typed lease release |
| `lib/hal/HalPowerManager.cpp:64` | OFF | Sleep teardown after admission drain; never starts radio |
| `lib/hal/HalWifi.cpp` | `esp_wifi_start` wrapper / OFF comment | Transmit-power hook downstream of admitted Arduino initialization |
| `tailnet/shim/TailnetWifiMem.c:232` | Wrapped `esp_wifi_init` | Rejects every unleased init; larger buffer tier additionally checks release proof |
| `src/activities/network/NearbyStatsSyncActivity.cpp:261,294` | STA / OFF | Retired, excluded by all build profiles |
| `src/activities/reader/NearbyBookPositionSyncActivity.cpp:788,812` | STA / OFF | Retired, excluded by all build profiles |
| `src/activities/network/StatsUploadActivity.cpp:69,231` | OFF | Retired, excluded by all build profiles |
| `src/activities/reader/KOReaderSyncActivity.cpp:78` | OFF | Retired, excluded by all build profiles |
| `src/simulator/PluginSmokeTest.cpp:447–463` | Synthetic STA / begin | Retired simulator fixture, excluded by all profiles |
| `src/simulator/SimulatorSmokeTest.cpp:9585–9586,9819` | Synthetic STA / begin / AP | Legacy simulator fixtures only; native fake has no real driver |

`WiFi.begin` mentions in comments/logs and the `esp_wifi_init` linker-wrap build
flag are not additional starts. Arduino's driver implementation is third-party;
all its initialization is covered by the linker wrapper above.

There is **no Tailscale sign-in activity or navigation factory on this base**.
The retained shim exposes pairing APIs, but no firmware UI calls them. This fix
therefore does not claim to add or verify a Tailscale sign-in screen. Cached
Tailscale service use continues under the existing typed Library worker phases.

## Verification

Run `test/simulator/wifi_service_lease.py` with each of `x4-pro-simulator`,
`x4-classic-simulator` and `simulator-X3` after building that profile. Synthetic
APs exercise the production Settings action, Reminders clock route, scan results,
connect, nested parent lifetime, cleanup, refusal with a reader on the stack and
recovery after closing that reader.
The first picker lease assertion fails on unmodified main, whose native Wi-Fi
fake otherwise masks the real-device driver rejection.

Host admission tests cover retained C3 framebuffer/no release proof and reading
revocation alongside existing worker park/drain/restore faults. The stack contract
checks the real `esp_wifi_init` refusal and larger-tier proof conditions.

No devices are accessed by these checks. Maintainer hardware follow-up: on X4 Pro,
X4 Classic and X3, use Settings Wi-Fi and Reminders Connect to Wi-Fi, confirm AP
results and connection, run manual clock sync and welcome sync, then test STA/AP
file transfer and cancellation. Confirm no lease-refusal log for those operations
and no network start when a book remains open. C3 foreground phases must log the
small tier; worker phases may use the parked tier only after display teardown.
No EPUB cache reset is needed. Simulator results do not qualify ESP32 heap budgets.
