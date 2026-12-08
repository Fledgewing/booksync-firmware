# 0.12 r6 emulator fix round

Both complete `tools/emu012 all` commands pass with observed child exit 0.
The exact firmware source is `bcdde394c`; the final binaries and qualification
receipts are in `~/booksync-review/dl/dev012-r6/{x4-pro,default}/`.
The real Pro account is retained from build 1025; X3 uses an owned synthetic
10,020-book account because the Pro peer cache cannot transfer to C3.
Original signed-in snapshot integrity passes for both commands.

## Final exact artifacts and gate results

| Profile | Application binary | SHA-256 |
| --- | --- | --- |
| x4-pro | `~/booksync-review/dl/dev012-r6/x4-pro/firmware.bin` | `d738570ad771a8869e690cbbfe9b23a74e3891f978d8e56c4e1a7ccf4b83e855` |
| default | `~/booksync-review/dl/dev012-r6/default/firmware.bin` | `897c8447eff574c53b350c238146dd13bc065f770dff7e4b81e0b4487b44355c` |

| Device | Scenario | Result | Internal min / largest B | Guest / host s |
| --- | --- | --- | ---: | ---: |
| x4pro | upgrade | PASS | 35,524 / 29,684 | 895.792 / 3638.511 |
| x4pro | full-refresh | PASS | 35,524 / 29,684 | 841.748 / 3212.543 |
| x4pro | screens | PASS | 70,180 / 31,732 | — / 332.497 |
| x4pro | settings-no-wifi | PASS | 132,860 / 90,100 | 141.800 / 561.339 |
| x4pro | settings-wifi | PASS | 70,296 / 31,732 | 193.757 / 728.325 |
| x4pro | settings-failed-sign-in | PASS | 73,956 / 40,948 | 166.573 / 593.935 |
| x3 | upgrade | PASS | 33,052 / 28,336 | 717.680 / 1306.151 |
| x3 | full-refresh | PASS | 33,032 / 27,636 | 718.268 / 1287.308 |
| x3 | screens | PASS | 33,312 / 27,636 | — / 226.394 |
| x3 | settings-no-wifi | PASS | 67,568 / 61,428 | 164.127 / 393.998 |
| x3 | settings-wifi | PASS | 33,244 / 19,444 | 212.249 / 473.855 |
| x3 | settings-failed-sign-in | PASS | 36,120 / 20,468 | 186.438 / 422.320 |

Both refresh scenarios per profile settle on the main loop with result 0/catalog 1,
no restart, progress within 60 guest seconds and the unchanged 32,768/16,384 B
heap floors. Both Pro scenarios prove WireGuard ready and use the existing
read-only BookOrbit plugin API. Upgrade proves build-1025 boot and retained
login/Wi-Fi without re-entry. Host timings exclude shared-identity lease wait.

Pro completed 20 settings cycles (7/7/6), with 30 connected guest HTTP
successes and one rejected guest HTTP 401. X3 completed the same 20 cycles,
with 18 connected successes and one guest 401. All six screen images per
profile and the five-image populated Pro tour are visually reviewed, with
image hashes in their `visual-review.json` receipts.

Evidence roots:

- `~/booksync-review/captures/emu012/20261207-140018-93564/x4pro/`
- `~/booksync-review/captures/emu012/20261207-135847-92957/x3/`
- `~/booksync-review/captures/emu012/20261207-140020-93615/x4pro/loaded-tour/`

Remaining limits: real X3 Tailnet pairing is unproven; its existing 52,272-byte
framebuffer lease pauses repaint during network work, with progress and display
restoration checked. X4 Classic is blocked by the missing S3 Classic machine.
The non-gating Library singular-count wording `1 books` remains on both profiles.

For hardware verification, use these exact application binaries on the matching
profiles. Test retained-sign-in upgrade, then Settings → Sync now → Full,
Library → Book detail and Device settings; expect terminal completion, restored
navigation and no credential re-entry. No cache reset is required by these
format-preserving fixes. This agent performed emulator checks only.

The sections below retain the investigation and historical failures by exact
source/hash. Their older “current” headings do not override the final table.

## Current `bcdde394c` X3 qualification

Exact default binary:
`897c8447eff574c53b350c238146dd13bc065f770dff7e4b81e0b4487b44355c`.
Evidence: `~/booksync-review/captures/emu012/20261207-135847-92957/x3/`.

| Scenario | Result | Internal min / largest B | Guest / host s |
| --- | --- | ---: | ---: |
| Upgrade from synthetic 1025 | PASS | 33,052 / 28,336 | 717.680 / 1306.151 |
| Independent full refresh | PASS | 33,032 / 27,636 | 718.268 / 1287.308 |
| Six screens plus connected progress fixture | PASS | 33,312 / 27,636 | — / 226.394 |
| No-Wi-Fi settings, 7 cycles | PASS | 67,568 / 61,428 | — / 393.998 |
| Connected settings, 7 cycles | PASS | 33,244 / 19,444 | — / 473.855 |
| Rejected-sign-in settings, 6 cycles | PASS | 36,120 / 20,468 | — / 422.320 |

Both refreshes settle on the main loop with result 0/catalog 1 and no restart.
Upgrade proves the old boot plus retained login/Wi-Fi imports. Each complete
10,020-book refresh records 459 guest HTTP successes. Connected stress records
18 guest HTTP successes; rejected stress records one guest HTTP 401. The
observed whole-command exit is 0, not a partial-scenario verdict.

This is an owned e2e account. Real X3 Tailnet pairing remains unproven because
the retained Pro peer cache exceeds the C3 format bound (740 versus 280 B).
The existing 52,272-byte C3 framebuffer lease pauses repaint during networking;
worker progress and display restoration are checked. The non-gating `1 books`
wording remains in `screens/library.png`.

The exact combined Pro binary
`d738570ad771a8869e690cbbfe9b23a74e3891f978d8e56c4e1a7ccf4b83e855`
passes the supplemental populated tour: **592.022 guest / 2129.673 host s**,
minimum/largest **70,552/32,024 B**, observed exit 0. Five selected images are
inspected and hashed, including populated All books and Book detail. Evidence:
`~/booksync-review/captures/emu012/20261207-140020-93615/x4pro/loaded-tour/`.
This does not replace the required real retained-account gate.

## Current Pro upgrade result on `bcdde394c`

The real 10,020-book upgrade refresh passes in **895.792 guest / 3638.511
host seconds**: internal minimum **35,524 B**, largest **29,684 B**, main-loop
result 0/catalog 1, no restart, retained login/Wi-Fi imports and WireGuard ready.
The old build-1025 baseline boot also passes. This is 4.208 seconds under the
900-second target. The independent refresh and remaining cases also pass, as
recorded in the final table above.

Evidence: `~/booksync-review/captures/emu012/20261207-140018-93564/x4pro/upgrade/`.
No signed-state screenshot is taken. The exact binary's inspected synthetic
reference is `20261207-140020-93615/x4pro/loaded-tour/loaded-all-books.png`.


## `f16116732` X3 transient contiguous-heap failure

The exact default binary
`6c11229a32ed6a45707df0184b2bbfc82e891e57634c17b76a9b12b9a71f55a8`
passes upgrade and independent full refresh at **719.760 / 719.623 guest
seconds**, minimum **32,992 / 33,036 B**, largest **28,336 B** in both cases,
and **1303.179 / 1306.717 host seconds**. Both settle on the main loop with
result 0/catalog 1 and no restart. This does not qualify the whole command:
the later progress fixture fails `progress-fixture-internal-block-floor`.

```text
[13265] [ADMISSION] worker joined: internal free=96840 largest=34804 psram free=0 stack never-used=3684 bytes
[21319] [MEM] heap free=43364 total=222664 min=33364 maxAlloc=16372
[31350] [MEM] heap free=76100 total=222664 min=33364 maxAlloc=45044
```

Evidence is `~/booksync-review/captures/emu012/20261207-124117-44866/x3/`;
the six synthetic screens are inspected. `screens/refresh-progress.png` fits
cleanly, but neither that image nor the passing refreshes overrides the failed
heap verdict. Settings stress is not reached. The existing singular-count
copy finding remains in `screens/library.png`.

Investigation found a separate avoidable foreground-query peak:
`Queries` retains both its ranked rows and a fixed 24-row `QueryResult` copy.
The frozen target ELF reports **18,112 B** for the engine, including **9,792 B**
of duplicate row storage. The next fix retains only settlement metadata and
copies rows from the existing selected page into caller-owned results. It adds
no allocation, changes no public result layout, and preserves complete-page
capacity. This reduces the known query budget; a fresh focused emulator replay
must establish its effect on the transient contiguous-block failure.

All **38 query tests** and the production query stack contract pass. New
regressions enforce a sub-9-KiB engine budget, independent repeat copies with
complete counts/metadata and cleared tails, plus pending/restarted/cancelled
publications. No framebuffer, widget, result capacity or acceptance threshold
is disabled or reduced.

The `cd9718322` rebuild confirms **8,320 B** for `Queries`, versus 18,112 B
before; the public result remains 9,904 B. The focused screens/progress replay
passes at **33,236/27,636 B** over **202.797 host seconds**, including the
previously failing transition. It is deliberately a partial invocation, not an
`all` qualification. Its later full runs were superseded by the checked cursor
optimization, with explicit interrupted receipts. No result from those
unfinished commands qualifies the binary.

## Historical `c2e6d4461` candidate

| Profile | Firmware SHA-256 | Qualification |
| --- | --- | --- |
| default / X3 | `acc3a8781b00b8144096e340f1c81c132709dc62590b89101d7d2fbdbe2c34c3` | Complete synthetic 10,020-book all exits 0; real Tailnet not proven |
| x4-pro | `d863f73a2c6e6380348962f0075966763c102a7717254b36822d8de4e4147426` | Real signed-state all exits 1: timing only, 921.255 guest s |

The new candidate reuses a validated 32-byte reference during repeated/reversed
catalog joins and places cold native metadata explicitly in PSRAM on Pro. The
C3 allocation policy is retained; its target Index is 232 B and catalog frame
16,976 B, respectively 32/64 B larger than before. See the final sections in
[emu-refresh-speed.md](emu-refresh-speed.md) for causes and host regressions.

## Historical `713d0e483` qualification

The complete X3 synthetic gate exits 0. The real Pro complete command exits 1
at upgrade: terminal result 0/catalog 1, no restart, **983.527 guest seconds**,
**3692.310 host seconds**, minimum **32,084 B**, largest **29,684 B**. It fails
`internal-heap-floor` and `refresh-time-budget`; neither refresh completion nor
the separate loaded tour qualifies this binary. Evidence is retained under
`~/booksync-review/captures/emu012/20261207-083653-95827/x4pro/`.

Numeric log evidence (the low watermark falls at the native transition):

```text
[301843] [REFRESH] R012 phase=2 us=179801166 cpuUs=53798449 httpUs=60180321 requests=102 received=422529
[302934] [REFRESH] R012 phase=4 us=1061550 cpuUs=370068 httpUs=526639 requests=1 received=50
[310157] [MEM] heap free=47160 total=231428 min=32084 maxAlloc=29684
[983527] [SYNC] result=0 catalog=1
```

No screenshot is taken from the signed state. Its UI evidence is the separate
guarded synthetic tour (`*-50974/x4pro/loaded-tour/`), reviewed without layout
faults. The signed snapshot integrity check passes.

The prior `f536dbea4` X3 command failed its later progress fixture at a
16,372 B largest block despite both passing refreshes. Completing storage
ownership for already-excluded Home cards reduces the actual C3 host from
8,256 to 7,168 B. The focused replay passes at **33,272/27,636 B**; its deliberate
`--only screens` exit 1 cannot qualify a whole build. Fresh complete gates remain
required. Detailed failure evidence and the unchanged thresholds are below.

The older `82f8567cf` X3 invocation completed upgrade and separate full refresh
in **786.965 / 787.127 guest seconds**, with minimum/largest
**33,084/19,628 B** and **33,048/19,628 B** respectively. It was deliberately
interrupted only after both refresh cases completed, because the final candidate
also fixes expected foreground-query cancellation logging. Its case results
remain valid measurements, but its interrupted `all` command does not qualify a
binary. `superseded.json` records that distinction in its capture directory.

## Historical `137d2b35b` attempts

The frozen `137d2b35b` default binary passed the complete synthetic X3 invocation (exit 0), including both 10,020-book
refreshes. A fresh complete Pro invocation then used the shared runner identity
lease. The preceding uninterrupted upgrade failed on a complete HTTP 503; it
remains failed and is retained below.

The real Pro 8 KiB-stack/gzip diagnostic reached metadata row 8,700, then
received an incomplete status -1 response and settled Unreachable; minimum
35,460 B / largest 29,684 B. It did not reach native inspection, so it neither
proves nor disproves the stack fix on the real TLS path. The earlier 6 KiB
stack overflow remains a separate established finding. The synthetic X3
upgrade on `99371eeff` received a complete HTTP 500 at metadata row 1,600
and failed without any heap-floor violation (33,484 / 20,120 B). Its separate
full-refresh diagnostic failed when guest-clock control stopped advancing near
1,080 guest seconds, with minimum 33,392 / largest 31,264 B. None of these
failed attempts is turned into a pass.

An external live emulator was confirmed to have the same WireGuard key as the
signed snapshot, using an in-memory comparison. The Pro transport failures above
therefore require an exclusive-identity replay before attributing them to firmware.
The adapter now waits for such a process and invalidates any late overlap. It never
stops another worker and retains numeric evidence only. Original failed verdicts
remain unchanged.

Current per-phase timing, byte budgets and source-level mechanisms are recorded
in [emu-refresh-speed.md](emu-refresh-speed.md). Historical attempts below retain
their original verdicts; they do not qualify the latest firmware.

## Historical `137d2b35b` gate progress

X3 upgrade from the owned synthetic build-1025 baseline passes with 459 guest
HTTP 200 responses, retained login/Wi-Fi imports, no job restart and main-loop
`result=0 catalog=1`. Minimum/largest are 32,964/19,628 B; host elapsed is
1,754.625 seconds. Selection-to-terminal is 784.238 guest seconds. The stronger
boot-to-terminal timing audit is **791.350 guest seconds (13.19 minutes)**.
`upgrade/timing-audit.json` retains that stricter evaluation without changing
the original result. The separate cold full-refresh scenario also passes; the complete table follows below.

Both profiles have passed the six-screen tour and all 20 settings cycles. X3
connected/rejected stress records 17 guest HTTP 200s / one guest 401; Pro records
24 / one. The Pro signed-in attempt was interrupted by a newly started external
guest with the same WireGuard key, proven by in-memory comparison. Evidence is
`~/booksync-review/captures/emu012/20261207-000742-66665/x4pro/inconclusive-upgrade-1/`;
minimum/largest were 35,560/29,684 B and host elapsed was 343.665 seconds. The
fixed adapter verdict is:

```text
shared-identity-interference
[EMU-ISOLATION] retained interrupted attempt; retrying fresh state
```

Its numeric receipt names external PIDs 77492/77498 and a key-match boolean,
never key bytes or process arguments. No signed screenshot was permitted. It
remains inconclusive; it was superseded by the fresh shared-lease invocation. No firmware fault
or success is inferred from that interrupted attempt.

The timer now counts dedicated guest boot through first main-loop success.
`sync selected` follows scope recovery and previously understated the interval.
Boundary regressions reject a late selection that would hide an overrun, and
stop an unfinished guest beyond 1,800 seconds even without a selection marker.
All 54 adapter/isolation tests pass. Existing in-flight runs keep their original
results; qualification additionally applies the stronger timing audit to their
captured terminal timestamps. No firmware bytes or thresholds change.

## Current Pro upstream-error finding

The shared-lease invocation at
`~/booksync-review/captures/emu012/20261207-012904-49573/x4pro/`
passed the six-screen tour and all 20 settings cycles. Its uninterrupted
build-1025 upgrade then failed after 25 successful inventory responses on a
complete HTTP 503. Minimum/largest were **35,572/29,684 B** over 271.220 host
seconds, with no job restart, identity interference or emulator-control failure.
The first main-loop result was ServerBusy at guest 81.557 seconds:

```text
[81148] [HTTP] Framing status=503 bytes=20 complete=1 aborted=0 callback=0 resource=0
[81151] [ERR] [CATALOG] stopped=1 site=52
[81214] [REFRESH] R012 phase=1 us=70315336 cpuUs=18340642 httpUs=35795607 requests=26 received=710146
[81557] [SYNC] result=6 catalog=0
```

This proves a complete upstream error response; its cause and private body are
not inferred. No signed-in screenshot is retained under the privacy policy.
The failed invocation exits 1 and does not qualify this binary. No firmware
retry or acceptance exception was added to conceal the failure. A fresh real
full-refresh diagnostic and a fresh complete invocation use the same immutable
binary; their results must stand independently.

## Historical receive-ownership investigations

## Receive-ownership candidate under test

Firmware source `84936a4a91e093933b1878b5289cc5a77cf81053` is pushed.
The immutable Pro binary SHA-256 is
`d084c68463be5881387d27e173993dfc3a125f5510d46da6812fe98eda48cebb`;
default is
`17e08f0c833e233c497c36c74b31fbdc1ceb7633dbbaa332f20072f66642560e`.
Both PlatformIO builds pass (81.619 / 94.630 seconds), and six related host
checks plus 32 adapter / three isolation-observer tests pass.

The first completed invocation with the new monitor uses adapter `7801f647b`
and capture root
`20261206-001020-44247/x4pro/`. Its tour passes (80,728 / 42,996 B,
309.548 host seconds; two guest HTTP 200 responses), no-Wi-Fi settings passes
seven cycles (133,236 / 90,100 B, 535.929 seconds), and connected settings
passes seven cycles (72,584 / 32,756 B, 722.015 seconds; 16 guest HTTP 200s).
The six current screens are visually reviewed, with hashes in
`screens/visual-review.json`. Rejected-sign-in stress also passes six cycles
(76,248 / 42,996 B, 595.838 seconds), with one guest HTTP 401 and the expected
terminal sign-in reason. The uninterrupted upgrade then failed on a complete
HTTP 503 response at
inventory 4,600 (37,296 / 31,732 B; 341.747 host / 117.854 guest seconds,
zero job restarts). Sign-in and Wi-Fi imports and the old-build boot passed.
The full-refresh case was consequently not run. The signed-in snapshot
integrity check passed. This invocation exits 1 and remains failed. No terminal
screenshot was retained for this server-error case; its evidence is the
sanitized log and structural response receipt.

Sanitized evidence in `upgrade/firmware.log`:

```text
[112151] [HTTP] Framing status=200 bytes=187831 complete=1 aborted=0 callback=0 resource=0
[114413] [HTTP] Framing status=503 bytes=20 complete=1 aborted=0 callback=0 resource=0
[114416] [ERR] [CATALOG] stopped=1 site=52
[114487] [ADMISSION] worker joined: internal free=63940 largest=31732 psram free=5425892 stack never-used=520 bytes
[114727] [SYNC] result=6 catalog=0
```

`server-response-structure.json` classifies the 20-byte body as a known generic
reverse-proxy response indicating no available backend; body content and private
values are excluded. This is a complete server response, unlike the previous
candidate's incomplete-body stall. A later credential-free, read-only health
probe returned HTTP 200 (`server-health-probe.json`). No firmware retry was
added to hide the 503. A fresh same-binary complete invocation is running at
`20261206-033309-49322/x4pro/`; it must pass independently. Earlier failures and
positive external interruption receipts remain retained. A process-bound host
idle-sleep assertion ends with the new invocation; no persistent power setting
is changed.

The independent 10,020-book Pro synthetic diagnostic at
`20261206-022441-9820/x4pro/synthetic-full-refresh/` passes on the exact Pro
binary above: **72,536 / 31,732 B**, 11,489.312 host / 2,397.039 guest seconds,
459/459 guest HTTP 200 responses and zero restarts. Its first target job settled
in the main loop at guest 2,392.013 seconds with `result=0 catalog=1`; the last
sample is genuinely Idle, rather than a fabricated Complete sample. The
terminal screenshot and hashed visual-review receipt show the still-foreground
upgrade notice, with no blank display or heading/body overlap. This diagnostic
uses an owned e2e identity without Tailscale and does not replace either required
real signed-in scenario. Its diagnostic driver deliberately exits 1 regardless
of the scenario outcome, so its actual `result.json` is the evidence of PASS.

In the fresh required invocation at `20261206-033309-49322/x4pro/`, the tour and
all 20 settings cycles pass. The tour is visually reviewed (80,728 / 42,996 B;
306.901 host seconds); no-Wi-Fi stress passes seven cycles (133,236 / 90,100 B;
529.863 seconds); connected stress passes seven (72,564 / 31,732 B; 730.312
seconds; 17 guest HTTP 200s); rejected-sign-in stress passes six (76,268 /
42,996 B; 600.787 seconds; one actual guest HTTP 401). After waiting for a live
conflicting identity lease, the 1025 Pro baseline boot passes (158,948 /
118,772 B; 65.609 seconds). Its first private attempt reached inventory 6,600
before another external controller paused it. `inconclusive-upgrade-1/` records
37,304 / 31,732 B over 565.326 host / 178.089 guest seconds and positive
isolation ownership; it is not a firmware failure or PASS. Its old baseline is
retained alongside it. A subsequent controller has also paused the fresh replay
baseline. The adapter waits for release and never uses an interrupted baseline
to launch the upgraded application. Both required private scenarios remain
unqualified.

The final uninterrupted attempt in `20261206-033309-49322/x4pro/` failed
at the transition from completed metadata to reading-state acquisition. It
recorded **35,796 / 31,732 B**, 3,322.842 host / 771.828 guest seconds, zero
job restarts, successful sign-in/Wi-Fi imports, WireGuard-ready events and no
external interruption. The last HTTP responses were complete 200s. The next
CLI `wait` step failed at guest 771.828 seconds; `subprocessFailure.step=hmp`
previously named the command's last requested step, not the failing step.
There is no captured panic or terminal sync result. Original snapshot integrity
passes. This invocation exits 1; required full-refresh was not run.

This is an unresolved emulator-control/process failure, not a proven firmware
cause. The adapter now retains the first observed QEMU process exit code and
whether it preceded requested teardown, plus the launcher status at command
failure. Only numeric status and a boolean are persisted. Two regressions prove
unexpected exits are distinguished from requested teardown and cannot be
rewritten by later cleanup. No firmware retry or acceptance relaxation was
added. A new same-binary gate is required with this diagnostic instrumentation.
No failure screenshot was retained for the private case.

The exit-observer invocation at `20261206-091223-26626/x4pro/` also fails at
the same metadata/reading transition: **37,608 / 31,732 B**, 3,320.852 host /
768.481 guest seconds, zero job restarts and no external interruption. All
four independent scenarios pass again. QEMU remained alive at command failure
(`launcherExitCode=null`) and exited normally after requested teardown
(`emulatorExit={code:0,beforeStopRequest:false}`). This excludes an observed
unexpected QEMU process exit; it does not establish a firmware cause. No panic
or terminal sync result was captured. The original snapshot remains unchanged.

The next diagnostic retains fixed CLI failure categories rather than error
text, and asks the existing private monitor for running/sleep state, guest clock
and executable program counters before teardown. Other register contents are
never retained. Privacy regressions inject private error/register text and
verify it cannot enter the projected evidence. These probes do not alter any
acceptance floor, timeout or firmware behavior.

The optional current default diagnostic at
`20261206-001020-44245/x3/` fails with the immutable default artifact above.
It used the 1025 e2e baseline and 10,020 books. Its final internal minimum /
largest sampled block were **11,708 / 6,644 B**, over 4,271.122 host seconds /
2,138.870 guest seconds, with zero job restarts and 459/459 guest HTTP 200s.
The minimum is 21,060 B short of the gate and the block floor is 9,740 B short.
The worker reached Complete/100%, but main-loop settlement never occurred:
framebuffer restoration remained leased and the terminal image is blank.
No feature or threshold was disabled to hide this failure.

The first complete invocation at `20261205-230927-68856/x4pro/` was
intentionally interrupted by this agent while connected stress was starting,
so the final invocation can include exact fixed RX error projections. Its
partial results remain evidence, not complete qualification.

A separate fresh upgrade diagnostic at `20261205-230806-67308/x4pro/`
passed both previous inventory cutoff points, completed inventory and reached
at least 1,500 metadata records. Its observed minimum / largest sampled block
were 37,336 / 32,024 B. This agent stopped it to release the shared identity for
the complete required gate. Its `agent-interruption.json` marks it inconclusive;
these intermediate observations are not a terminal PASS. Neither final output
directory has been populated.

## Previous required Pro candidate (failed)

Firmware source `5648dc948671d34bf178f03a69d9eb92781dec20`, immutable Pro
SHA-256 `b0a1fb2c50065b400689d7f51c3d52b4342094446ce54839303d2e23fc44d608`.
The complete invocation uses replay-capable adapter `578e0cdb3` and capture root
`20261205-150107-99051/x4pro/`. It is **not yet qualified**. Final bins have not
been promoted; build artifacts remain under `dl/dev012-r6/work/` until the
required gate succeeds.

The first private upgrade attempt reached inventory 10,020 before a verified
external identity controller paused it. It is retained as
`inconclusive-upgrade-1/` with its 1025 baseline sibling; the replay-capable
adapter waits for release and starts that scenario from a fresh copy. The four
independent synthetic scenario passes remain accepted. This interruption is
not a firmware failure or a qualifying network result. Its partial result
records login/Wi-Fi imports and successful old boot, zero job restarts,
37,280 B internal minimum and 31,732 B largest sampled block over 794.250 host
seconds (219.468 guest seconds). Those figures are inconclusive, not PASS.

Subsequent retries have also been paused by positively identified external
isolation controllers. Every completed interrupted attempt is retained under
`inconclusive-upgrade-*/`, with its own old-build baseline; the current
interrupted attempt is archived when its controller releases it. The adapter
does not resume an externally paused process or treat partial imports, heap
samples, or inventory completion as a private-scenario PASS.

| Profile / scenario | Previous candidate result | Internal minimum B | Largest sampled B | Host seconds |
| --- | --- | ---: | ---: | ---: |
| Pro six-screen tour | PASS, visually reviewed | 80,204 | 42,996 | 307.214 |
| Pro no-Wi-Fi settings, 7 cycles | PASS | 133,212 | 90,100 | 533.908 |
| Pro connected settings, 7 cycles | PASS; 16 guest HTTP 200 responses | 65,284 | 31,732 | 767.475 |
| Pro rejected-sign-in settings, 6 cycles | PASS; guest HTTP 401 recorded | 76,052 | 42,996 | 607.735 |
| Pro 1025 upgrade and retained refresh | FAIL: incomplete HTTP 200 body | 34,872 | 26,612 | 437.038 |
| Pro signed-in full refresh | Not run: preceding required scenario failed | — | — | — |
| Optional X3 synthetic full refresh, 10,020 books | FAIL: heap floors and blank display after worker completion | 11,720 | 3,956 | 4,109.988 |
| X4 Classic | Blocked: no compatible emulator machine | — | — | — |

Current default artifact:
`a3cb52c35982a0f52674f0bb7d1a55af14b7ba254b04d6d33a0d30a8a1b084b3`.
Its complete synthetic evidence and terminal image are under
`20261205-140437-23906/x3/full-refresh/`; it is unqualified and is not the
required overnight profile. The detailed fix notes below retain earlier
candidate failures and their status at the time; this table is the current
candidate verdict for the previous artifact.

## Uninterrupted retained-state failure after isolation cleared

The accepted 1025 baseline passed in 61.385 host seconds (158,948 B internal
minimum, 118,772 B largest sampled block). The upgraded application imported
login and Wi-Fi, brought WireGuard up and received repeated complete HTTP 200
catalog pages without re-entry. It then received only 2,366 bytes of a later
HTTP 200 body and timed out after the unchanged 45-second body-idle policy.
The all command exited 1. There were zero job restarts, no panic and no recorded
identity interruption in this attempt. No other emulator frontend was running
when the failed command ended. This is retained as a genuine failed gate,
not automatically retried or relabeled as identity interference.

Evidence: `20261205-150107-99051/x4pro/upgrade/firmware.log`, `result.json`
and `refresh-monitor.jsonl`. Private-state screenshots are disabled; the
reviewed six-screen fixture remains in the sibling `screens/` directory.
Sanitized excerpt:

```text
[136287] [HTTP] Framing status=200 bytes=2366 complete=0 aborted=0 callback=0 resource=0
[136290] [ERR] [HTTP] Response incomplete; no body cursor published
[136290] [ERR] [CATALOG] stopped=1 site=52
[136361] [ADMISSION] worker joined: internal free=54248 largest=26612 psram free=5419032 stack never-used=520 bytes
[136471] [SYNC] result=5 catalog=0
```

The relay's rate diagnostics ceased during the receive stall, but their source
emits them only while traffic flows; this alone does not prove its task blocked.
A numeric TCP-window/queue diagnostic is the next investigation step. No timeout,
heap gate or genuine-error allowlist has been relaxed. Final binaries remain
unpromoted.

The diagnostic-only replay uses the same immutable Pro binary and capture root
`20261205-195723-97775/x4pro/`. Its exact ELF matches the checked TCP structure
layout. It reads only TCP state, window/queue counters and pointer-presence flags
while briefly pausing its own guest; endpoint address fields and payloads are
never requested. Early samples take about 0.3–0.4 host seconds. It has completed
inventory and reached metadata 1,600/10,020 without reproducing the stall;
34,900 B internal minimum remains above the floor. This is an investigation,
not an accepted full all gate, and the failure cause remains unresolved.

## Superseded C7 candidate results

Firmware source is `c7dd07d90701`; subsequent changes affect only test control
and documentation. The fresh complete Pro attempt uses adapter commit
`14c0a98c5`, capture root `20261205-112103-46760/x4pro/`, and exact firmware
SHA-256 `6af3dc1f14fa6b08fa583011c9d3e54fcc3929d207eaad611a3ed65dda162b42`.
It is **not qualified**: the additional 10,020-book synthetic run reproduced
automatic sleep cancelling final publication. Its waiting private-state work was
stopped as superseded (exit 143); earlier results and an explicit failed summary
remain retained. Neither private-state scenario was run in this attempt.

| Profile / scenario | Result | Internal minimum B | Largest sampled B | Host seconds |
| --- | --- | ---: | ---: | ---: |
| Pro tour, including progress fixture | PASS | 126,884 | 86,004 | 271.366 |
| Pro no-Wi-Fi settings, 7 cycles | PASS | 133,212 | 90,100 | 479.675 |
| Pro connected settings, 7 cycles | PASS | 65,108 | 31,732 | 718.771 |
| Pro rejected-sign-in settings, 6 cycles | PASS | 76,052 | 42,996 | 601.296 |
| Pro 1025 upgrade and retained refresh | Not run: candidate superseded | — | — | — |
| Pro signed-in full refresh | Not run: candidate superseded | — | — | — |
| Pro additional synthetic full refresh, 10,020 books | FAIL: idle sleep | 65,044 | 31,732 | 2,723.537 |
| X3 optional synthetic full refresh, 10,020 books | FAIL | 25,464 | 22,516 | 1,170.784 |
| X3 remaining scenarios on this exact binary | Not run | — | — | — |
| X4 Classic | Blocked: no compatible S3 Classic emulator machine | — | — | — |

Connected stress records 16 guest requests and 16 HTTP 200 responses. Rejected
stress records one guest request and one HTTP 401, plus the expected service
rejection result. These are owned synthetic-proxy receipts, not host health
checks. All six actual tour screenshots are visually reviewed; Home is
`screens/tour-home.png`, not the initial upgrade-notice `screens/home.png`.
The current X3 default binary is
`eaae160bb188cb175c9e7bc977010463f496754fc9e1e5c3ec0cce55574c66b3`;
its failed result and byte deficits are detailed below.

Inspection note: source searches included fixed synthetic emulator network
constants. It contained no real-account addresses or credentials.
Subsequent network setup inspection was restricted to redacted/numeric fields;
no such constants are reproduced in this report.

## Requested fixes and verification map

| Work item | Cause and change | Regression and emulator evidence |
| --- | --- | --- |
| Inventory 0%, TLS retention, repeated activity pushes | Failed TCP setup leaked an SDK TLS method; queued navigation dispatched its requester repeatedly. Transfer TLS ownership only after TCP setup; process pending navigation before redispatch and allow a progress observer to keep its job. | Production allocation-failure/cancellation and ActivityManager dispatch tests; both final real Pro refresh cases settle successfully above the heap floors. |
| 1025 publication-open error and retained connectivity | First publication incorrectly opened missing current authority files. Check existence before validation, while still rejecting corrupt existing files. | 14 FilePublish tests, including absent current/backup rejection; the final real Pro 1025 app-only upgrade proves imports, Wi-Fi, WireGuard and terminal refresh. |
| Upgrade notice overlap | A 25-pixel heading advanced only 16 pixels. Measure and paint each wrapped block with the same paragraph layout. | Six production simulator Now/Later/Back flows across Pro/X3; inspected notice and actual tour captures. |
| Pro packet-allocation exception | A 2 KiB HTTP body buffer consumed a large part of the sync task's stack; the fault persisted with the reviewed Wi-Fi RX/reset patches. Reuse a fallible client-owned buffer outside the task stack. | Actual production reader frame drops from 2,160 to 96/80 bytes; allocation, framing and 8,193-byte body regressions. Both final profile gates remain panic-free with the reviewed patched QEMU. |
| X3 memory and teardown | Multiple phase workspaces and idle display caches overlapped network work; bound their lifetimes, lazy scratch, streaming row ownership and radio queues. Historical deficits and the final bounded owners are documented below; the current X3 gate passes. | Production 10,020-book/three-pass workload, Library park/restore and allocation-failure tests. The historical 11,720-byte failure remains recorded; the current complete synthetic X3 gate passes all floors and restores its framebuffer. Real X3 Tailnet remains unproven under the overnight Pro fallback. |
| Library/Book detail tour | Text-only Browse intent was not delegated to the actual Library route. Fix delegation and verify each destination before capture. | 63 Library/index tests and actual local publication fixture; six permitted screenshots reviewed, including `tour-home.png`, Library and Book detail. |
| Connected/rejected stress proof | Host health checks did not prove guest requests. Record responses at an owned synthetic proxy; inject a scoped 401 only there. | Adapter regressions plus 20-cycle gate requiring actual guest HTTP 200 and 401 receipts. Never send rejected sign-ins to the real account. |
| Sign-in reasons | 0.12 discarded transport/HTTP reasons. Port the bounded reason enum and status; translated screens distinguish credentials, reachability and other HTTP replies, logging fixed reason codes only. | 42 account/service and nine password/reason tests; synthetic rejected-sign-in gate verifies HTTP 401 and the service rejection result. |

Additional bounded transport recovery changes and their negative regressions
are detailed below. Shared-identity overlap invalidates a network attempt; it
must not be used to attribute a transport failure to firmware.

## Background refresh must count as activity

The same C7 Pro binary completed inventory and all 10,020 metadata records on
the e2e server, then failed during final publication at 70%, done 5,200. There
were 180 guest requests and 180 HTTP 200 responses, 65,044 B minimum internal
heap, 31,732 B largest sampled block and zero job restarts. At 625.656 guest
seconds it was paused, not complete. Evidence:
`20261205-120150-10605/x4pro/synthetic-full-refresh/` under the capture root,
including `firmware.log`, `result.json`, `refresh-monitor.jsonl` and
`synthetic-terminal.png` (visually inspected: the actual sleeping screen).
`emulator-pin.json` verifies the reviewed RX/reset-patched emulator.

Sanitized excerpt:

```text
[621435] [SYNC] result=2 catalog=1
[623807] [ERR] [MAIN] Automatic reading-stats backup failed before deep sleep
```

The inactivity reset in `src/main.cpp` accounted for foreground activities but
not the independently running Library owner. Its ten-minute timer expired while
finishing; normal sleep drain revoked and cancelled that owner. Active Library
work now resets the existing idle timer and keeps normal CPU frequency until
publication and teardown settle. It uses the existing `librarySyncBusy()` query,
adds no allocation, and leaves explicit sleep/cancellation behavior intact.

Regression: `BackgroundSyncIdleSleep` compiles the actual production inactivity
and timeout blocks. The unchanged source aborts the test at the old cutoff;
the fix passes 24 minutes of background work, a full idle interval after join,
the existing foreground veto and a disabled idle timeout. Both fixed and normal
idle behavior are checked. The emulator catalog scenario must now be repeated
on the rebuilt binary; the failed run is not discarded or allowlisted.

Human check after the complete gate: set a short idle timeout, start a long
refresh from Home, leave it untouched, and expect completion before the normal
idle interval begins. A deliberate Power sleep must still cancel and drain.

## Local-copy verification needs actual row progress

The rebuilt `726f60152429` default binary
`5ab6d487a07510aea9d8f27f188e02c7487e433d5aac05c546c59bca85fbab84`
stays awake beyond ten minutes and completes two catalog passes. It then fails
the optional X3 gate at 83%, with 11,724 B minimum internal heap, 3,956 B largest
sampled block, 2,359.741 host seconds, zero restarts and no identity interruption.
Evidence: `20261205-125357-91447/x3/full-refresh/` under the capture root,
including `firmware.log`, `result.json` and `refresh-monitor.jsonl`. Its
`home.png` is an initial synthetic capture; no terminal failure image was
produced. The monitor's last unchanged record is:

```json
{"guestSeconds":1188.967,"phase":5,"done":20040,"total":40080,"percent":83,"running":1}
```

The finishing counts describe catalog verification passes, not an index build.
Between the second and final passes, `LiveCopies::run` scans every published row
for a possible local replacement. It had no progress callback. Its roughly
19 KiB cursor/evidence owner overlaps the retained catalog owner on C3; S3 copy
workspaces use PSRAM. The X3 memory deficit remains separately unresolved:
21,044 B below the internal-minimum gate and 12,428 B below the sampled-largest
gate. These values do not establish that the feature cannot fit on X3.

The scan now reports only rows actually completed, including rows without a
local copy, and never completes unvisited rows after cancellation. Five bounded
finishing units per book account for the four verification feeds and the local
walk. Later inventory requests use the already published count until the server
provides their total, preserving completed work in the counter. Only actual
percentage advances checkpoint recovery state; there is no per-row recovery I/O
or timer heartbeat. No owner allocation or seven-word observation layout changes.

Regression: the actual production coordinator test fails before the change
(83%, done 2/4 after the complete one-row walk), then passes with 85%, done 3/5.
Cancellation retains only completed work. Eighteen acquisition and 56
catalog/progress tests pass, including a 10,020-book progress sequence and the
unknown-total transition. Twenty-one adapter tests pass; a four-hour host wait
still fails after 61 guest seconds without work. The host ceiling is increased
to accommodate three large catalog passes; heap and guest-time gates are intact.

The superseded Pro run `20261205-125303-89922/x4pro/` passed the tour and all
20 stress cycles (80,228/42,996 B tour; 133,212/90,100 B no Wi-Fi;
65,092/31,732 B connected; 76,028/42,996 B rejected). It also booted 1025,
imported login and Wi-Fi without input, and reached 4,100 metadata records over
the retained connection. Lowest observed free/large samples were
41,628/32,024 B; these are samples, not a completed scenario's watermark result.
That partial upgrade was explicitly marked superseded and its owned processes
cleaned up (exit 137), with sanitized firmware log and failed summary retained.
It cannot qualify the binary. The separate synthetic Pro diagnostic remains
independent evidence; a fresh complete gate is required for the new fix.

Human check after the gate: leave a large refresh untouched through its local
copy checks. Completed checks must advance between the catalog passes; cancel
must stop without claiming unvisited rows. No cache reset is needed.

The independent superseded Pro diagnostic also reproduces this gap cleanly:
`20261205-125303-89923/x4pro/synthetic-full-refresh/`, exact Pro binary
`f96c6e81d835003484f65ca9c909a6d79d9fff7c042e3ffc74024727d99bdc58`.
Its only failure is `progress-stalled`, at done 20,040/40,080 and 83%, with
65,072 B internal minimum, 31,732 B largest sampled block, zero job restarts,
and 306 guest requests / 306 HTTP 200 replies. Elapsed: 5,968.891 host seconds;
last guest sample 1,363.416 seconds. No firmware error line or packet-allocation
panic was reported. `synthetic-terminal.png` is the inspected retained upgrade
notice behind the background worker, not a rendered error dialog. The numeric
monitor log is the failure evidence; `emulator-pin.json` binds the reviewed
patched emulator. This confirms the shared progress defect on Pro while keeping
the separate X3 memory failure distinct.

## External interruptions retry only the affected fresh-state scenario

The `5648dc948671` Pro attempt `20261205-140235-22347/x4pro/` passed its tour
and all 20 stress cycles, then booted the copied 1025 baseline (158,948 B minimum,
118,772 B largest, 57.841 host seconds). A new external isolation controller
paused its adapter and upgraded guest during private-state boot. The independent
receipt observer positively recorded that interruption. Its imported login and
Wi-Fi markers, sanitized log, failed summary and receipt are retained; only
its own disposable process tree was cleaned up (exit 137). This is inconclusive
firmware evidence, not a passing upgrade and not an independent transport fault.

Repeated controllers can start after long gaps, so testing only for an active
controller before cloning cannot guarantee a complete private-state window.
The wrapper now stops continuing a session once its recorded suspension is
observed, while always permitting owned-session cleanup. It archives that
attempt's log/capture folders and private state, waits cooperatively, then
retries only the affected scenario from the immutable baseline. Earlier valid
independent cases remain accepted within the invocation. Summary evidence
includes every archived attempt. Genuine firmware/setup failures stop the gate
without retries; zero requires all planned scenarios to have valid passing
results. No external process is resumed or signaled.

Regressions: an interrupted 1025 boot is archived, cloned fresh and booted again
before launching 0.12; cleanup is allowed while normal commands are refused;
a genuine heap-floor failure executes once and remains failed. Twenty-three
adapter and three observation-only ownership/isolation tests pass. A common
lease across runners is still the upstream generalization needed.

## Current default artifact: worker completes, display restoration still fails

Exact default binary:
`a3cb52c35982a0f52674f0bb7d1a55af14b7ba254b04d6d33a0d30a8a1b084b3`
from firmware source `5648dc948671`. The optional synthetic X3 replay
`20261205-140437-23906/x3/full-refresh/` now crosses the former 83% gap and
processes all 10,020 books through all three catalog passes and the local-copy
walk. The last worker observation is phase 6, done/total 10,020/10,020, 100%,
running false, at 2,060.518 guest seconds. There are 459 guest requests and
459 HTTP 200 responses, zero restarts and no identity interference.

It still **fails**, with 11,720 B internal minimum and 3,956 B largest sampled
block, in 4,109.988 host seconds / 2,061.548 measured guest seconds. Main-loop
settlement is not reached: the framebuffer cannot be restored. The inspected
`synthetic-terminal.png` is a blank panel, not a successful Home screen.
The worker's Complete record alone must not be described as a successful device
handoff. `result.json`, `firmware.log`, `refresh-monitor.jsonl` and the permitted
terminal image retain the evidence. The source snapshot integrity check is true.

Sanitized excerpt:

```text
[2057092] [ADMISSION] worker joined: internal free=97776 largest=42996 psram free=0 stack never-used=1808 bytes
[2061566] [ERR] Framebuffer restore deferred; display remains leased
```

Observed deficits remain 21,048 B against the internal-minimum gate and
12,428 B against the sampled-largest gate. After join there is enough aggregate
free memory, but the 52,272 B framebuffer needs 9,276 B more contiguous space
than the observed 42,996 B block, before allocator overhead. No feature or
threshold is disabled to hide these failures. This default binary is unqualified;
the authorized required profile remains Pro. Retained real X3 Tailscale pairing
is still unproved. A new real sign-in is not awaited for the overnight gate.


## Missing first-publication authorities

`FilePublish::validateCurrent` attempted to open an absent current file and logged
an I/O error. The upgrade's first probes are `/.booksync/import/state-0` and
`state-10`; the first sync probes its new `/.booksync/scope-<lookup>.authority`.
Absence now returns false before opening. Existing corrupt/unreadable currents
still fail validation, and no backup is substituted.

Regression: `FilePublish.MissingCurrentIsNotOpenedAndNeverBorrowsBackup`; all
14 FilePublish tests pass. The rebuilt Pro copied signed-state boot probe passes
with no publication-open errors (117,796 B internal minimum / 77,812 B largest).
Evidence: `20261205-014723-21162/x4pro/probe/` under the existing capture root.
This boot check is not yet proof of retained connectivity or complete refresh.

Human hardware check after the complete emulator gate: app-only upgrade a
synthetic paired reader; expect import restored and no publication-open errors.
No cache reset is required.

## TLS method lifetime

The SDK created a wolfSSL method before cancellable TCP setup. TCP failure or
cancellation returned without giving that allocated method to a context. A leaked
method in the task-owned TLS arena prevented cleanup. SDK commit `65cce8e` creates
the method only when ownership transfers immediately to `wolfSSL_CTX_new`; the
pinned wolfSSL implementation also consumes it on context-construction failure.

Regression: extracted production connection tests cover ten failed TCP attempts
and cancellation with zero live method allocations. SecureNet bulk, hostname,
resource and record-reservation suites pass. X4 Pro firmware builds. Emulator
refresh validation is ongoing; this fix alone is not a passing refresh claim.

Human hardware verification after the gate: interrupt a synthetic server TCP
connection, retry refresh, and expect no retained TLS-arena cleanup warning.

## Upgrade notice layout

The notice advanced section headings by 16 pixels although the font line is
25 pixels. All blocks now use the same measured paragraph layout for paint
and vertical advance, including wrapping. The geometry trace now starts a
separate frame for Home's custom header; otherwise the preceding notice and
following Home appeared to overlap in the test trace.

Regression: actual production simulator Now/Later/Back flows pass measured-ink
container and intersection checks on both Pro and X3 (six scenarios). Both
notice screenshots were visually inspected: no heading/body overlap or clipping.
Evidence: `r6-notice-after/{x4-pro-simulator,simulator-X3}/upgrade-notice/now/`
under the capture root. `BOOKSYNC_TEST_OUTPUT` keeps test artifacts outside
the pre-existing reports. Emulator upgrade capture remains part of the gate.

Human check after the gate: app-only upgrade and inspect the notice on Pro/X3;
all headings must sit above their explanations with both actions fully visible.

## Private sign-in failure reasons

The 0.12 service discarded transport status and the failed screen always used
generic copy. Ported 0.11 SignInReason classification into a pure interface:
missing credentials, allocation failure, malformed reply, unreachable, 401/403,
then other HTTP reply. The joined view retains only a reason enum and a bounded
HTTP status. Retry clears both. Manual 403 is now a credential rejection rather
than an unsupported-service screen. Native session-expiry behavior is preserved.
The screen uses translated Wrong username or password / Server not reachable /
Server answered HTTP <n>. Logs contain only the fixed reason word.

Regression: 42 account/service tests and nine password/reason tests pass, including
classification priority, TCP failure, 401/403/429/500, malformed replies, allocation
evidence, status bounds, no adoption on failure and cleared retry state. Pro
firmware builds. Emulator rejected-sign-in coverage remains pending server proof.

Human verification after the gate: on the synthetic server try an invalid
password, unavailable server and HTTP 503; expect the three corresponding
messages and fixed reason log codes, with no private values in logs.

## Navigation during sync

ActivityManager continued dispatching the requester while a pending transition
waited for network teardown. Its repeated push attempts generated errors and
could replace a destination. It now processes the pending transition and yields
until it finishes. A refresh progress observer can be pushed without cancelling
its background job; observer entry reads no storage and starts no I/O. Other
navigation retains normal cancellation/drain behavior.

Regression: the compiled production dispatch prefix holds Push/Pop/Replace and
deferred returns for three teardown ticks without dispatching the requester.
The Pro replay `20261205-020615-33634/x4pro/full-refresh` has zero repeated
pending-activity errors and zero TLS-retention warnings, versus 163 repeated
activity errors in the preceding run. It still fails for incomplete HTTP body,
low internal minimum and unfinished teardown; this is not a green gate.

Human verification after the gate: start sync then open its progress screen;
progress must continue. Back to another screen must cancel and join cleanly.

## HTTP reader stack

Both fixed and close-delimited SDK body readers placed a 2 KiB buffer on the
6 KiB sync task's deep TCP/allocator call chain. The same catalog panic recurred
with the Wi-Fi RX/reset emulator patches, with `readFixed` in the decoded chain.
SDK `42fc7d7` owns one fallible buffer per client and reuses it across requests,
retaining 2 KiB reads without task-stack storage.

Regression: actual production-reader host frames fall from 2,160 bytes (negative
control fails the 512-byte ceiling) to 96/80. Bulk tests cover failed allocation,
retry, no per-page churn and exact fixed/chunked/close bodies beyond 8 KiB.
SecureNet suites pass. Patched-emulator replay
`20261205-021453-41153/x4pro/screens` has no panic and joins with 1,792 bytes
never used. It still fails catalog access/navigation, so this does not qualify
full refresh. The evidence supports firmware stack pressure, not a claim of
complete emulator fidelity.

Human verification after the gate: page a large synthetic catalog repeatedly
on Pro; expect no task-stack canary exception and complete response framing.

## Home position workspace

ProgressView embedded a maximum 16 KiB payload in every Home owner, even with no
position records. It now allocates only after a validated current/backup size is
known, grows geometrically (512 bytes through the same 16 KiB maximum) and reuses
the buffer. PositionStore revalidates size/binding and rejects a short buffer
without replacing output. Full-format and backup recovery semantics are retained.

Regression: six ProgressView tests and 87 position-policy/store tests pass,
including absent data, growth/shrink, exact-size and short buffers, backup
selection, maximum locators and publication cuts. ProgressView stays below
2 KiB before any saved payload exists. The copied 0.11→0.12 X3 replay
`20261205-023806-64339/x3/full-refresh` has internal minimum 37,352 bytes and
largest block 32,756 bytes, up from 9,500/17,396. It still asserts during Wi-Fi
initialization and reaches no server, so the gate is not qualified.

Human verification after the gate: Home must retain native reading position
with no saved remote record and show a newer saved remote percentage correctly
after reopening Home. Large/unknown position locators must remain intact.

## Tailnet teardown ownership

A stopped full-profile MicroLink context was destroyed only inside the C3 build
branch. The lazy Pro worker could therefore never retire, and the activity
transition waited forever after the sync worker had already joined. Context
retirement now applies to both profiles; live or incompletely stopped contexts
remain owned. A WireGuard-ready marker is emitted only after the existing tunnel
success predicate, with no endpoint or identity data.

Regression: compiled production reconciliation tests cover full/lite successful
stop, incomplete stop, subsequent retirement and idempotence. The previous source
fails the full-profile case. Pro replay `20261205-025910-73398/x4pro/full-refresh`
now reaches a terminal memory result after joining; the former indefinite wait
is gone. This is teardown evidence, not a successful refresh claim.

Human check after the gate: cancel a synthetic refresh while Tailscale connects;
return navigation must complete after transport shutdown, with no restart.

## Intentional HTTP cancellation

A revoked navigation lease was reported as an incomplete response and catalog
transport error, even though closing the spool was the expected cancellation
path. Cancellation now propagates through the HTTP/catalog interfaces separately
from failed framing and HTTP rejection. A partial body is still never published.
Manual 401/403 remains a real permission failure; its stress expectation requires
proxy evidence of a guest request and a 401 plus the terminal SignInRequired result.

Regression: 45 HTTP and 24 catalog tests pass, including cancel during body read,
zero partial-body publication, successful retry, and preserved genuine HTTP 401,
allocation and incomplete-framing failures. Emulator stress is still being rerun.
Human check after the gate: leave a slow synthetic refresh and then retry; expect
clean cancellation with no partial catalog, and a healthy request on retry.

## Bounded sync phase owners

Catalog joining retained two complete file-hint rows although inventory lookup
needs only one row and a metadata backup. It now reuses the decode row and saves
only metadata during the checked lookup. Native delivery/status scratch is lazy,
returned before catalog passes, and empty source sweeps skip the 32/24 KiB phase
payloads. Explicit plaintext origins return the unused TLS arena; HTTPS and
unrecognized schemes retain TLS reservation. S3 metadata/scratch has strict PSRAM
ownership, while C3 keeps fallible internal allocation and every format limit.

Regression: actual production catalog/resolver, 10,020 books and three passes,
completes 459 requests at a 39,000-byte application allocation cap. Peak falls
from 44,648 to 37,392 bytes. Native-phase lifetime tests cover empty and canceled
work, queued evidence, buffer reuse and catalog retirement; empty-sweep tests
cover skips/errors/cancel and reader closure. PSRAM ownership tests cover release
and failure without an internal fallback. HTTP-origin policy tests keep missing
or unknown schemes on TLS. The X3 emulator now completes framed catalog pages;
its connected minimum still falls below the gate, so this is not a passing X3 claim.

Human verification after the gate: refresh an empty reader, then one with queued
reading changes, over HTTP and HTTPS. Both must preserve the prior saved catalog
on interruption and reconcile queued evidence without lowering memory floors.

## C3 display lease also parks Home caches

The worker borrowed the framebuffer but retained both Home's index/model owner
and its copied widget publication. Those regenerable caches competed with Wi-Fi
startup. Under the existing render lock, the exclusive display lease now closes
the local scan and retires both owners. It reconstructs saved state and the Home
page only after network shutdown and framebuffer restoration. Navigation away
retires the restore intent. Sign-in, settings and durable journals are separate.
The smaller Pro ProgressView owner also explicitly uses PSRAM.

Regression: all 62 actual Library/index host tests pass, including park/restore,
no stray reacquisition and navigation retirement. Extracted production activity
hooks cover a Home below a progress observer, page retention and idempotence.
X3 available RAM at park rises from 100,296 to 146,816 bytes. The 10,020-book
synthetic emulator now joins Wi-Fi and pages both feeds instead of asserting
with 80 bytes left during event registration; independent connected minimum is
still below 32,768 bytes and remains an unqualified diagnostic.

Human check after the required gate: on X3 start refresh from a different Home
page, then return after completion/cancel; the saved page and index must reload
without a second framebuffer, changed credentials or a cache reset.

## Anthology author lists

A complete first manifest response stopped with CatalogError::Oversized because
one book had 32 authors and the normalized display row stores eight. This is
presentation text, not identity or transfer evidence. The parser now validates
and consumes the whole list, keeps eight bounded display names and marks omitted
names with an ellipsis. Row size and on-card format do not grow. File, format,
identity, URL, JSON depth, page and byte bounds remain strict. Failure diagnostics
retain a numeric source site as well as the fixed reason code, never field data.

Regression: the 32-author three-byte-read fixture fails before the fix and passes
after it; malformed omitted entries still fail, as do excess transfer formats.
All 26 catalog tests pass. A copied signed Pro replay now reads subsequent
manifest pages instead of failing on the first anthology. Only response lengths
and array counts were inspected; no private titles, authors or field values were
printed or saved outside the disposable emulator state. Full gate is in progress.

Human check after the gate: refresh a synthetic anthology with 32 authors, inspect
its bounded author summary and open another book; no enumeration failure or
changed download identity is expected.

## Control session ownership and Pro radio budget

`microlink_control_busy` means the coordinator task is alive, including the
persistent Pro long-poll. Waiting unconditionally in `tailnet_ensure_peer`
consumed the entire 30-second startup window before requesting a WireGuard
handshake. Only one-shot control is now drained. A cached peer's first tunnel
attempt also reserves time for an actual fresh-map retry within the same window.
Pro uses the pinned library's existing cached/one-shot control and shared
relay/WireGuard task topology; direct UDP remains enabled. The finite service no
longer retains a 12 KiB coordinator stack throughout catalog work. Pro radio
buffers are bounded at 2 static RX, 4 dynamic RX/TX and 3 management buffers,
with AMPDU TX off and an RX BA window no larger than the receive budget.

Regression: compiled production peer admission covers persistent control,
one-shot drain and cancellation. The cached-peer test proves map refresh and
retry finish in 10.7 seconds within the original 30-second window. Actual pinned
task descriptors retain every service role and save 17,920 internal stack bytes;
production radio-wrapper tests verify caps, immutable caller configuration and
lease refusal on both profiles. Copied signed Pro now reports WireGuard ready
and complete HTTP 200 pages without re-entry; measured minimum/largest are
34,884/31,732 bytes. The current run subsequently failed a new TCP connection,
so complete-refresh qualification remains pending. Evidence:
`20261205-034604-97529/x4pro/full-refresh/` (private captures disabled).

Human check after the required gate: refresh over Tailscale, then rotate a
synthetic server peer's session and refresh again. Expect bounded reconnect,
clean cancellation and retained direct/relay functionality without sign-in.

## Long series display labels

The next private catalog failure was a 120-byte series display name copied into
a 96-byte summary. Series names now use the bounded UTF-8 display-copy policy;
the exact series alias remains unchanged. Truncated names and series labels
carry an ellipsis, while the existing title flag retains its prior semantics.
No transfer URL, format, identity or record-size bound is relaxed.

Regression: long series and multibyte author fixtures both fail before the fix;
all 28 catalog tests pass afterward, including exact series identity, UTF-8
boundaries, malformed omitted names and strict transfer bounds. The preceding
Pro replay reached 3,800 inventory records with 34,880/31,732-byte internal
minimum/largest before this failure. Evidence:
`20261205-035433-4274/x4pro/full-refresh/`; only numeric lengths were inspected.
Human check after the required gate: refresh a synthetic book with a long series
label and open that series; the shortened label must retain the correct group.

## Adapter acceptance and visual navigation

The external runner remains unchanged. The adapter now supports the C3 LTO
progress symbol, verifies matching ELF bytes, reads the seqlock sequence twice,
records per-scenario samples and rejects restarts after the job boundary. Setup
provisions the emulator AP before the old upgrade boot. Layout captures use a
local generated EPUB and a separate connected progress fixture. The Pro pager
is traversed until Library is verified, then its actual Library card and On card
tile are selected before opening Book detail. The X3 route uses its Browse card.

Thirteen adapter tests pass, including privacy projection, private state refusal,
ELF mismatch, torn progress samples, exact expected 401 qualification and copied
NVS/C3 bootloader preservation. The proxy records actual guest arrivals and 401
headers independently of response-body completion. A shared signed-identity lock
prevents parallel instances of this adapter from moving the same node endpoint.
All six Pro captures in `20261205-035009-1358/x4pro/screens/` pass and were visually
inspected: no overlaps, clipped text, raw paths or stuck loading placeholders.
The intentional offline/not-saved labels describe the fresh local fixture.
Connected and rejected stress, upgrade and full refresh remain required.

## Text-only Browse intent

The X3 tour proved Browse remained on Home despite a valid local book. The
text-only widget submits `Intent::BrowseOnDevice`, but the actual Library
composition did not handle that intent. It now delegates to the existing
on-device source route, with no extra allocation or I/O in input dispatch.

Regression: the real Library test fails before the fix and all 63 index/Library
tests pass afterward, including one-shot route consumption and preserved
unsupported-source behavior. The emulator's physical Browse action is rerun
against the rebuilt candidate. The earlier Pro all run was stopped after its
passing six-screen phase so the final gate can use the current firmware.
Human check after the gate: on X3 focus Browse and press Confirm; expect the
on-card catalog, then hold Confirm on a book to open Book detail.

## Reconnect after the initial startup window

An independent long-job regression found that `sessionLeft()` kept measuring
from MicroLink start forever. After 30 seconds, an established peer needing a
new handshake had no recovery budget. Initial DNS/control/first handshake still
share the same bounded startup window. Only after a tunnel has actually worked
does a later TCP connection get a bounded reconnect window. Starting MicroLink
again clears that established state; failed initial startup cannot renew itself.
This adds one atomic flag and no allocation or unbounded retry.

Regression: the production peer-admission test fails before the fix at 45
seconds after an established tunnel, then passes. It also rejects an expired
never-established session, preserves cancellation, and keeps the existing
single-deadline tunnel tests passing. The full-refresh emulator scenario covers
longer jobs against the same signed-in server. This does not attribute the
previous isolated TCP timeout to this cause without packet evidence.
Human check after the required gate: keep a large refresh running beyond the
initial startup period and repeat after a temporary relay disconnect; expect
bounded recovery without restarting or asking for credentials.

## C3 parked radio queues

The parked role still requested 3/8/8 radio buffers, treating the released
framebuffer as extra networking RAM. Catalog owners now occupy that storage.
The role uses the same 2/4/4 and three management-buffer budget as the ordinary
C3 role and the tested Pro profile. This keeps static DMA buffers internal,
AMPDU RX enabled and the BA window within its receive budget; it bounds queue
memory rather than disabling a feature or changing heap thresholds.

Regression: the production radio-wrapper test fails before the change when the
parked role exceeds its new cap; both C3 and Pro roles pass afterward, including
lease refusal and immutable input configuration. The maximum queued reduction
is roughly 12.8 KiB across RX/TX plus about 2.6 KiB static/management storage;
actual low-water marks must come from the rebuilt emulator run. The preceding
C3 diagnostic minimum was 21,916 bytes, 10,852 below the unchanged gate.
Human check after the required gate: page a large synthetic catalog on X3 under
ordinary and congested Wi-Fi, checking complete responses, progress and heap.

## Internal TX burst budget

The complete upgraded Pro replay reaches later inventory pages but its live
internal minimum falls to 32,460 bytes, 308 below the unchanged floor. The radio
wrapper still allowed four internal dynamic TX frames. Requests are serialized,
and retaining a four-frame TX burst spends about 3.2 KiB more than two frames.
Both C3 and Pro now cap TX at two while retaining four dynamic RX frames, two
static DMA RX buffers, AMPDU RX and the receive BA window. TCP backpressure and
retransmission retain delivery semantics; no networking feature is disabled.
This is a queue budget change, not attribution of every low-water allocation
to a captured driver call stack.

Regression: the production wrapper test rejects the previous four-frame budget
and passes with two; it also requires unchanged RX capacity and AMPDU RX,
immutable caller configuration and lease refusal. The maximum queued saving is
about 3.2 KiB; the next rebuilt full gate must measure actual watermarks and
terminal success. Evidence for the preceding deficit: live upgrade run
`20261205-043707-27166/x4pro/upgrade/` under the capture root.
Human verification after the required gate: refresh a large synthetic catalog
over congested Wi-Fi, checking bounded progress and complete response framing.

The preceding upgrade also ended at inventory record 9,400 with complete prior
HTTP 200 bodies followed by status -1 / zero body bytes, CatalogError::Unavailable
(site 52), result 5. Login/Wi-Fi import and WireGuard were proved; job restarts
were zero. A fixed `tcp-connect-failed` diagnostic now distinguishes TCP setup
from TLS/body framing without retaining hosts, addresses or arbitrary labels.
Fourteen adapter regressions pass, including idempotent fixed TCP projection and
rejection of unknown labels. The TX cap is not claimed as this transport error's
root cause. Private screenshots are intentionally absent.

## Transport and runner diagnostics

The two-frame Pro replay satisfies the heap floor (34,884 B minimum / 26,612 B
largest) but stops after 6,800 records: HTTP 200, 21,880 body bytes, incomplete
framing, then CatalogError::Unavailable. This is distinct from the earlier
TCP-setup failure. No partial body cursor is published. Relay read/write/reconnect,
connection/disconnection and direct-path expiry now emit only fixed event codes
and uptime before the private library-log sink discards all format arguments.
Nineteen Connections tests and the firmware privacy scan pass; existing private
log suppression is retained. The adapter also projects existing TLS read failure
codes and heap numbers without arbitrary prose.

A separate failed monitor step had an unknown guest timestamp, causing the
reporter to replace the original failure with TypeError. Numeric samples now
exclude unknown timestamps; sixteen adapter tests pass. Outer errors retain
exception type/source line and bounded subprocess categories, never exception
messages. A subsequent unchanged-startup replay reaches 5,200 records before
its deliberately short 360-second diagnostic timeout. A sleep/startup cause is
not established, so no firmware or startup workaround is claimed. Full gate
qualification is still pending the transport investigation.

The first runtime-only event attempt produced no relay events because the
MicroLink build deliberately compiles private logs out (`LOG_LOCAL_LEVEL=0`).
The event instrumentation therefore rewrites ten counted sites in build-local
source copies; it discards the entire original argument list before compiling.
Every other library log stays disabled, and the vendor checkout is unchanged.
The compiled regression proves all ten public codes survive with private logs
disabled and rejects a changed source anchor. No private string is evaluated
or passed to the event sink. The whole-firmware log privacy scan still passes.

## Body idle budget across direct-path fallback

Compiled event replay `20261205-054248-r6-relay-resume-ui/x4pro/resume-diagnostic/`
proves a direct path expires at 58.608 s while a response is stalled. HTTP 200
has delivered 49,904 bytes; its 15-second body deadline expires at 60.392 s,
leaving less than two seconds for TCP retransmission through DERP. There is no
relay read/write error or TLS read failure. This supports a mismatch between
the application's body-idle budget and the existing path recovery, rather
than attributing every earlier TCP timeout to the same cause.

The SDK now optionally separates body idle from connection/header timeouts.
BookSync sync allows 45 seconds of body idle, retaining its prior connection
and header policy, cancellation and exact framing. It does not retry requests
or publish partial spools. The emulator's 60-second row/phase progress gate,
heap floors and terminal-success requirement are unchanged. Sign-in memory
responses reset the override and keep their original policy. The SDK option
is enabled globally for BookSync to preserve a consistent class layout.

Regression: production SDK fixed/chunked/close bodies pause after three bytes
for 20 seconds. The default policy fails; the 45-second override completes
exactly one request with exact bytes. A copied production negative control
that ignores the override fails. Header deadlines stay 15 seconds; cancel
stops at 5 seconds, and a 50-second stall stops at 45 seconds without success.
All bulk/header/resume tests pass in default and opt-in builds. Body-reader
frames remain 96/80 bytes. The Xtensa non-user probe has unchanged 508-byte
class layout and text 9,981→9,977 bytes; opt-in adds one four-byte policy field,
no buffer. Emulator recovery and complete-gate qualification remain pending.
Human verification after the required gate: refresh over Tailscale, interrupt
a synthetic direct path while retaining relay reachability, and expect a
complete page within the unchanged 60-second progress gate, without re-entry.

## Initial Pro USB sleep and frozen guest clock

An old 1025 setup stopped advancing at 356 ms. This was initially attributed
to USB sleep, but a later observed OS-stopped CLI/shim/QEMU process group means
that attribution is not established. No new-firmware worker was running.
The initial RTC sleep/wake handler below is independently verified; it does
not address an OS-suspended host process group.
The local adapter now observes the modeled RTC deep-sleep property through
the existing private QMP watchdog connection. Only the initial POWERON boot
can receive one fresh Power edge; it retains the existing 1,500 guest-ms hold.
It does not auto-wake later sleeps or restart a running job. The observation
window and held-key cleanup are bounded by host time; network/progress gates
remain guest-time checks. The external runner is unchanged.

Regression: seventeen adapter tests pass, including a frozen 356-ms guest
clock, no wake while awake, exact one-shot/release behavior, no C3 input,
and refusal to auto-wake later sleep. Actual 1025 synthetic cold boot passes
with 157,348 / 118,772 B heap minimum/largest and 70.975 s host elapsed; its
log records one fixed EMU-WAKE marker and reset order 0x1 then 0x5. Evidence:
`20261205-061748-r6-oldboot/x4pro/oldboot-cold/`. The current private replay
reaches 9,800 inventory records; the failed old setup prevents qualification,
so the complete command must be repeated with this adapter.

## Remaining X3 diagnostic on the exact new binary

Default firmware SHA-256
`471dd1dae3daefa51bc0b5bbe4225d4ac6bad880015d266ce7bc6cf6713e7611`
(source `4152d4ae0f5d`) was tested with the X3 machine and a 10,020-book e2e
catalog. Evidence: `20261205-060403-72757/x3/full-refresh/`. It remains FAIL:
25,492 B internal minimum (7,276 B below the floor), 25,588 B minimum sampled
largest block, 1,159.174 s host / 671.764 s guest, no job restarts. Inventory
and metadata advance, but final progress stays at 70% / 8,400 records after
the worker joins. Framebuffer restoration repeatedly defers. At join there
are 97,804 B free but only a 30,708 B largest block. This X3 panel is 792×528
(pinned BoardConfig), so its single 1-bit framebuffer needs 52,272 B before
allocator overhead: that contiguous request is at least 21,564 B short.
The copied SD has ample free capacity; this is not a full-card explanation.
No feature or threshold was disabled to make this diagnostic green.

The earlier X3 layout run `20261205-043728-27294/x3/screens/` proves the Browse
intent now reaches On device (capture `library.png`), but Book detail still
cannot allocate its bounded workspace: 15,452 B minimum / 9,204 B largest.
Its failed detail capture is evidence of the failure, not a passing detail
screen. Pro remains the required signed-in gate under the user's explicit
fallback; a compatible real X3 sign-in/baseline remains needed for a future
real-account X3 gate. X4 Classic remains blocked by the missing S3 Classic
emulator machine.

## Path discovery must not establish sessions

The 45-second body budget alone does not qualify the gate. In
`20261205-062217-80547/x4pro/upgrade/`, inventory stops at 6,000 records after
multiple direct-expiry events at 152.899–155.045 s, relay write failure and
reconnect at 172.818 s, and incomplete HTTP 200 framing at 185.584 s. The
minimum/largest are 34,880 / 26,612 B. These event codes deliberately do not
identify peers, so multiple expiry events are not proof of one peer flapping.

The pinned manager's direct-pong handler establishes a new WG session even
though DISCO only discovered an endpoint. Its expiry handler also restarts
a handshake for an already-valid session. This couples background discovery
and route changes to expensive crypto and possible cross-region relay connects
on the shared I/O/manager task. Build-local, counted transformations now leave
a discovered endpoint available for an explicit request. A valid session roams
to DERP with the existing locked `wireguardif_set_endpoint` API, clearing both
current and future transport endpoints while preserving keys, send counters,
retry state and initiation timers. Direct UDP, peer discovery, inbound sessions
and the explicit TCP/UDP dual-path establishment API remain available. There
is no new allocation; the relay endpoint is one bounded local IP value.

Regression: compiled pinned production methods reject the old source, store
discovered endpoints without handshakes, preserve the explicit request's DERP
and direct handshake attempts, roam to DERP without changing session counters,
and return to Direct without re-establishment. Existing event/anchor/privacy
tests pass. The vendor checkout remains unchanged. This corrects a verified
path/session lifetime bug; the next emulator gate must still prove the large
refresh and cannot rely on a larger timeout as a substitute.
Human verification after the required gate: move a synthetic peer between a
working direct route and relay during a large refresh; expect uninterrupted
session identity/counters, bounded progress and complete publication.

## Host process-group suspension

During `20261205-065349-93846/x4pro/upgrade-old/`, the CLI, Python shim and
QEMU are all in OS `T` state in their owned process group, while the gate
parent is running. The stop lasts more than six host minutes. This is
separate from a guest RTC sleep and can invalidate live Tailscale/TCP timing.
Evidence: `host-suspension.json` in that scenario directory. The source of the
host signal is unknown; no other worker or process group was changed. Earlier
transport timing failures cannot be attributed uniquely to firmware while
this uncontrolled host condition existed. Verified firmware regressions remain
valid, but the complete emulator command must run again under supervision.

The adapter now checks its own isolated CLI process group from the parent and
resumes it if OS-stopped. Every resume is recorded as a numeric host time in
the scenario result; no guest reset, clock acceleration, transport retry or
threshold change is performed. Guest sleep still uses the RTC path. Eighteen
adapter tests pass, including stopping/resuming a real disposable child process
group, refusing unrelated groups and leaving exited/running processes alone.
The final report must disclose any recorded host resumes.

## Continued transport diagnosis after host supervision

The supervised `20261205-071102-5037/x4pro/upgrade` still fails with
34,884 B internal minimum / 31,732 B largest in 488.211 host seconds. Import
and WireGuard succeed, with no job restart, but inventory stops at 4,400.
The last response is HTTP 200, 151,546 body bytes, incomplete; no partial
body cursor is published. No relay disconnect or direct-expiry event precedes
this failure. The separate refresh also fails at 6,000 (37,324 / 31,732 B;
594.075 host seconds), so host resumption and the path fix alone do not qualify.
Private scenarios intentionally have no screenshots.

The build now projects the existing ten-second tunnel packet/drop/time counters
and four WireGuard handshake outcomes through numeric-only sinks. Neither
private library logs nor their arguments are enabled. Counted source anchors
and compiled event tests guard against pin drift; adapter privacy tests reject
extra prose. These are diagnostics, not a transport recovery claim. The heap
walker takes approximately 10–13 host milliseconds in the measured run; a
copy-free monitor diagnostic is being used to check measurement effects, not
to claim that those brief pauses explain the failure.

## WireGuard recovery after unanswered data

`wireguardif.c:1358` only considered an explicit handshake request, an aged
responder key, or an invalid active session. Established sessions had no
new-handshake timer after outbound data stopped getting authenticated replies.
That leaves a dropped path waiting for ordinary key expiry instead of repairing
it. This is a missing recovery mechanism, not proof of what first lost a packet.
The [WireGuard timer implementation](https://git.zx2c4.com/wireguard-go/tree/device/timers.go)
arms this recovery after outbound data and cancels it on authenticated input.

The counted build-local `tailnet/recovery_sources.py` restores the 15-second
decision under the existing WireGuard state lock, keeping five-second handshake
spacing, key lifetimes and invalid-session attempt caps. Retransmissions do not
postpone the first unanswered-data timestamp; empty keepalives do not arm it.
Authenticated incoming transport, including keepalives, cancels it. It reuses
the pinned keypair `last_tx` field, otherwise only initialized and unused, and
refuses source drift. No peer ABI, task, heap allocation or buffer changes.

Regression compiles the production decision and inserted state mutations:
before fails; after passes deadline, retransmission, cancellation, empty packet,
retry spacing, tick wrap, established explicit rekey and invalid-session give-up.
Emulator validation is pending. Fixed public event 15 records the recovery.

Human hardware verification after qualification: during a synthetic refresh,
interrupt the network briefly; expect bounded handshake recovery and either an
intact complete response or a clean failure without publishing a partial cursor.

## Direct endpoint trust and silent-path fallback

Required candidate `67fc30dd0be8` reaches all 10,020 inventory records but fails
metadata at 400/10,020 (31%): 34,884 B minimum / 31,732 B largest, 898.876 host
seconds, no job restart. Evidence: `20261205-074241-27042/x4pro/upgrade/`;
private screenshots remain disabled. Event 15 fires at 250.169 guest seconds,
but no successful recovery handshake follows before incomplete-body failure.
Small direct UDP packets appear in the counters while this happens.

`wireguardif.c:204` accepted any authenticated UDP source as its outbound
endpoint, independently of DISCO's validated candidate and trust timer. Thus
a one-way NAT path or a different peer source could silently replace the relay,
while the manager's `has_direct_path` flag remained false: its expiry fallback
never covered that address. The new-handshake timer also retried that same
silent direct route. Authentication proves the sender, not return reachability.

The build-local adapter now accepts learned direct endpoints only when they
match the DISCO-selected address and port. New-handshake recovery clears both
current and future endpoints to relay routing, retaining keys and discovery
candidates. Later successful discovery still enables direct UDP; no feature or
heap gate is disabled. Event 16 records silent-direct fallback without addresses.
No new allocations, peer fields or tasks are needed. This addresses a concrete
route-selection defect; the exact first dropped packet is not attributed.

Regression compiles the production endpoint learner before/after: old code fails;
new code preserves relay against unproved UDP, accepts validated direct roaming,
rejects mismatched ports/unusable underlays, preserves counters, and prevents a
stray packet undoing fallback. The recovery regression additionally requires both
endpoint copies to clear. Emulator qualification is pending on the rebuilt bin.

The copy-free-monitor comparison `20261205-073353-21215` was intentionally
stopped after complete inventory and metadata 200; it has no terminal-success
claim. Its repeated authenticated renewals and zero post-startup measured drops
are diagnostic evidence, not proof that heap walking caused earlier stalls.

Human hardware verification after qualification: refresh through Tailscale,
move a synthetic peer between networks, and verify relay recovery plus later
direct reconnection without re-entry or partial catalog publication.

## Remaining transport failure and clock comparison

Candidate `0a4687f64fe7` (`2989c1db…9109916`) still fails upgraded refresh at
4,000 inventory records: 34,888 / 31,732 B, 486.994 host seconds.
Evidence: `20261205-080858-43096/x4pro/upgrade/`. Its six reviewed screens pass
at 67,752 / 31,732 B in 331.298 seconds; 1025 setup passes at 158,948 / 118,772 B
in 64.145 seconds. This is not a qualified build.

A controlled diagnostic of the exact same bin used adaptive instruction-clock
pacing with accurate peripherals and `sleep=on`, without changing thresholds.
Guest/host clocks became approximately aligned, and later initiator handshakes
succeeded, but refresh still failed at 4,800 records (HTTP 200, 49,904 body
bytes, incomplete). Minimum internal heap fell to 32,456 B, below the gate.
Evidence: `20261205-082518-52063/x4pro/full-refresh/`. Therefore clock pacing
alone does not fix the failure; the acceptance runner retains its normal clock.
Neither failed run is discarded or promoted. Private screenshots remain off.

Receive diagnostics now cover missing key/peer, decryption, replay/stale state,
expired key and IP-input failure. Six numeric counters cost 24 static bytes,
without heap allocation, and print only first/power-of-two occurrences to bound
noise. Secondary relay read/write/idle/unreachable events and dropped handshake
responses are also projected as fixed codes. Private library arguments remain
compiled out. Production sink tests verify bounded output and invalid-code
rejection; generated-site tests verify all counted anchors and numeric codes.

## Host suspension of QEMU alone

The `20261205-083711-r6-receive-resume` replay stopped before firmware startup.
Process inspection showed the adapter, CLI and shim running (`S`), but its QEMU
child OS-stopped (`T`) in the same owned isolated process group for over three
host minutes. The leader-only guard missed this case. No network inference is
made from this replay; `host-child-suspension.json` records the observation.
The signal source remains unknown. Earlier transport timings may also have
host-suspension interference, so they do not uniquely identify a firmware cause.

The guard now checks only numeric process-group/state columns and resumes its
own isolated group if any member is OS-stopped. Ownership, live leader and
process-group checks remain mandatory; other groups are untouched. It records
every resume, without changing guest clocks, resets, network policy or gates.
Regression stops only a disposable child while its group leader keeps running,
then verifies recovery; existing unrelated/exited/running/whole-group cases also
pass. All 21 adapter tests pass. Fresh copied-state diagnostics must verify the
network after this host-supervision correction.

## Independent lease-bound host supervision

The fresh receive diagnostic `20261205-084158-60549` reached inventory 6,600
with clear receive-failure codes, then its guest clock stopped advancing.
Inspection showed the adapter itself and all emulator members OS-stopped.
An in-process guard cannot run while its parent is stopped. Its startup also
recorded hundreds of child resumes. CLI stdin is `/dev/null` and QEMU stdin a
pipe, ruling out the proposed inherited-terminal explanation. Signal-sender
tracing was unavailable without additional privileges; no sender is attributed.
This host-interrupted diagnostic is not a qualifying refresh.

`tools/emu012_host.py` now supervises `all` independently of that suspended
process tree. A pipe lease bounds its lifetime: EOF stops it, and normal exit
requires a shutdown acknowledgement. It holds no reader images or tool pipes.
It resumes only the adapter PID and registered isolated emulator groups whose
live leaders still have that adapter as their parent. It reads only numeric
process metadata and never sends messages or touches another worker's groups.
The top-level `host-supervision.jsonl` and per-scenario `externalHostResumes`
retain every action. Clocks, guest resets, network semantics and gate thresholds
are unchanged; QEMU guest sleep is not an OS-stopped process.

The real-process regression stops a disposable adapter and its registered child,
requires both to recover, rejects non-child ownership, and requires acknowledged
supervisor shutdown. This test and all 21 adapter tests pass. Normal firmware
qualification must still run from fresh copies with this supervisor.

## Initial wake window follows guest time

The clean `c7dd07d90701` build (`6af3dc1f…da162b42`) passes six reviewed
screens at 126,884 / 86,004 B in 298.123 seconds. Its copied 1025 setup passes
at 158,948 / 118,772 B in 111.040 seconds. The upgraded startup did not reach
a refresh verdict before this setup correction; evidence is retained at
`20261205-090226-72437/x4pro/upgrade/diagnostic-stop.json`. The independent
supervisor recorded both adapter and emulator suspensions.

The initial USB-sleep wake helper used a 30-host-second observation window.
Host suspension could expire that window while the guest had executed less
than a second, making the helper permanently ignore initial modeled sleep.
The window now uses the existing guest-clock observation (30 guest seconds);
it still requires the initial POWERON-only reset sequence and permits one
initial wake. Later guest sleep is not auto-woken. The same 1,500-guest-ms hold,
20-host-second release fallback, progress/network timeouts and heap floors
remain unchanged.

Regression now explicitly delays 31 host seconds with the guest still in its
initial second and requires wake; a real 31-guest-second sleep stays rejected.
All 21 adapter tests pass. This is a setup fix, not a firmware success claim.

## Confirmed shared-node interference; cooperative isolation

Another active 0.11 copied-state emulator had the same retained WireGuard public
key as the signed-in snapshot. The comparison read only the two NVS blobs in
memory and emitted a boolean; no key, identity value or digest was printed or
saved. The controller `/tmp/booksync-r11-isolated-gate-v7.py` explicitly matches
retained identities and SIGSTOPs competing emulators and their controllers. Its
live isolation receipt positively includes our failed adapter PID. Evidence:
`20261205-091451-11241/x4pro/upgrade/isolation-attribution.json`.

This explains the formerly unattributed OS stops. Resuming those processes was
the wrong response and permitted simultaneous use of one node identity, which
invalidates the network gate. The latest overlapping upgrade ended at metadata
1,800/10,020 (36%): 35,880 / 29,684 B, 1,297.829 host seconds, no job restart,
retained sign-in and Wi-Fi imported. Four unmatched-handshake responses and
unknown receiver packets preceded TCP setup failure. These observations are
retained, but cannot distinguish a firmware key-rollover defect from the now
confirmed competing identity. No additional TCP change was committed: the
initially considered MicroLink TCP API is not the active HTTP transport path.

All forced-resumption code is removed. Before signed-state work the adapter
waits for the verified live 0.11 isolation controller to release its receipt; it
does not edit, signal or reconfigure that worker. The independent helper is now
observation-only: it records any controller receipt naming this adapter or its
registered group and makes the scenario fail `shared-identity-interference`.
Affected scenarios require a fresh copy; firmware failures are not retried or
allowlisted. Existing per-identity locks still serialize 0.12 jobs. A common
lease across runners is the generalization needed.

Regressions cover waiting/release, live versus stale receipts, interruption
recording without any signaling, non-child rejection, and acknowledged observer
shutdown. Three isolation tests and 19 adapter tests pass. An exclusive gate is
now required before declaring the current firmware passes.

## Current default/X3 diagnostic on the final-source build

The exact default binary `eaae160bb188cb175c9e7bc977010463f496754fc9e1e5c3ec0cce55574c66b3`
(source `c7dd07d90701`) was tested against the synthetic 10,020-book e2e
library using the X3 machine and a copied 1025 synthetic baseline. It fails:
25,464 B internal minimum, 22,516 B largest sampled block, 1,170.784 host
seconds / 671.424 guest seconds, zero job restarts and no identity interruptions.
Evidence: `20261205-104518-96192/x3/full-refresh/` (`firmware.log`,
`refresh-monitor.jsonl`, `result.json`, and the synthetic `home.png`; no terminal
failure screenshot was produced). The gate remains unchanged.

Inventory and metadata advance, then finishing stalls at 70%, done 8,400.
Worker join reports 97,768 B free but only 42,996 B contiguous, with 1,824 B
stack never used. The X3 framebuffer is 52,272 B: its contiguous deficit is
9,276 B before allocator overhead. The aggregate internal minimum is 7,304 B
below the 32,768 B gate. The log repeatedly reports
`[ERR] Framebuffer restore deferred; display remains leased`. This current
default build is unqualified; no feature or threshold was disabled to make it
pass. These current measurements supersede the older default-build byte counts
for this artifact; they do not claim that a real X3 sign-in was transferred.

## Interrupted baseline stops before the app update

The current ordered Pro run `20261205-100706-79795/x4pro/` passed the tour
and all 20 synthetic stress cycles, then waited for the external identity lease.
It started the 1025 baseline when that lease ended. A new external isolation
controller subsequently paused its adapter and emulator; the observation-only
helper retained a receipt in `identity-isolation.jsonl`. No private screenshots
are taken. This attempt cannot qualify the candidate.

The adapter previously continued to the new app after an interrupted baseline
before eventually rejecting the overall result. It now copies that baseline's
failure and interruption receipts into the upgrade result and stops before
launching the new app. The orchestration regression supplies an interrupted old
boot and verifies exactly one emulator drive, a failed summary and retained
receipts. All 20 adapter tests pass. This is a test-control fix; the firmware
binary remains unchanged, and a fresh exclusive gate is still required.

The paused invalid attempt was explicitly marked failed and cleaned up by
terminating only its own disposable process tree (exit 137); the external
controller was neither changed nor signaled. Its failed summary and receipt
remain retained. The fresh complete attempt is
`20261205-112103-46760/x4pro/`. Its actual verified Home image is
`screens/tour-home.png`; the upstream initial `screens/home.png` shows the
upgrade notice. All six actual tour screenshots were visually inspected again
and their exact filenames are recorded in `screens/visual-review.json`.

## Receive-buffer ownership investigation

The uninterrupted numeric TCP diagnostic at
`20261205-195723-97775/x4pro/upgrade/` also failed, without an identity
interruption: 37,500 B internal minimum, 28,660 B largest sampled block,
469.143 host seconds / 156.259 guest seconds, zero job restarts. Inventory
reached 5,200 before an incomplete response. The outer relay TCP connection
retained out-of-order data and retransmitted four times, while the inner
HTTP connection had an open receive window. All direct discovery trusts
expired during the stall. This points below HTTP framing.

The pinned IDF 5.5.5 headers permit four TCP out-of-order pbufs. Our radio
configuration permits four dynamic RX buffers. Its zero-copy `wlanif_input`
path transfers the driver buffer to a custom pbuf; `esp_pbuf_free` releases
that buffer only when lwIP retires the pbuf. A full out-of-order queue can
therefore consume the entire receive pool and prevent the missing segment
from arriving. Sources: [wlanif_input](https://github.com/espressif/esp-idf/blob/v5.5.5/components/esp_netif/lwip/netif/wlanif.c)
and [custom pbuf ownership](https://github.com/espressif/esp-idf/blob/v5.5.5/components/esp_netif/lwip/netif/esp_pbuf_ref.c).
The IDF tag pins esp-lwIP `fd432e4ee2cfb7f7f1c7eb7227e0173412e7b84e`;
[its segment-copy implementation](https://github.com/espressif/esp-lwip/blob/fd432e4ee2cfb7f7f1c7eb7227e0173412e7b84e/src/core/tcp.c#L1676)
retains the pbuf reference, and TCP out-of-order insertion calls that function.
It does not detach the driver's payload into independent storage. The source
revision and boolean integration checks are retained as `RX-QUEUE-REFERENCE.json`
with the immutable work candidate.

`TailnetWifiRx.c` applies the SDK's L2-to-L3 copy ownership boundary to the
prebuilt library: each successful receive copies to a lwIP-owned PBUF_RAM
and immediately releases the driver buffer. Pro's existing software-packet
allocator places this CPU-only copy in PSRAM; C3 uses internal RAM. Neither
DMA buffers nor task stacks move. The extra copy is bounded by the received
frame, and independent packets need independent storage because TCP can
retain them beyond the callback. On failure, the caller still owns and frees
the driver buffer, exactly matching wlanif_input's NULL-return contract.

`WifiRxOwnership` compiles the production wrapper and exercises a retained
four-packet queue, a fifth receive, independent bytes after driver reuse,
allocation failure, copy failure, and invalid lengths. Its negative original
ownership case exhausts all four driver buffers. Six related host tests pass.
This establishes the ownership defect; a fresh required signed-in emulator
gate is still needed to establish that it resolves the observed relay stall.
No threshold, timeout, Wi-Fi feature or queue cap changes accompany this fix.

The Pro link map confirms both integration edges: prebuilt wlanif_input
references `__wrap_esp_pbuf_allocate`, and prebuilt pbuf allocation references
`__wrap_mem_malloc`. Numeric/boolean proof is retained with the candidate as
`RX-OWNERSHIP-LINK.json`; no live packet payload or endpoint was inspected.

Hardware verification after the emulator gate: on X4 Pro, install the app-only
update over signed-in build 1025, confirm retained connectivity, then run Library
Full refresh to completion with the internal heap floors unchanged. Verify Home
returns after completion and that Settings still opens and closes after a failed
sign-in against an owned test server. Agent verification uses emulator copies
only; no physical device or serial port is used.

## Terminal observation race after the large synthetic refresh

The Pro synthetic run under `20261205-204419-42718/x4pro/` reached main-loop
`result=0 catalog=1` at guest 2,398.829 seconds, with 65,280 B internal minimum,
32,024 B largest sampled block, and zero job restarts through that result.
Its next sampled progress view was cleared to Idle. The old monitor missed the
transient Complete/100% view, so it did not return. Because this emulated job
exceeded the existing 900-second periodic interval, a subsequent scheduled
refresh then started. This was scheduled work, not a reset or a retry of failure.
The original diagnostic was stopped after retaining the first result, numeric
heap observations, ingress-filtered log and a screenshot of the later periodic
work. It remains **unqualified**, with `terminal-observer-finding.json`; it has
not been relabeled as a successful required gate.

The adapter now anchors the target to its existing `sync selected` marker and
consumes its first main-loop settlement result. `LibrarySync.cpp:237–251`
publishes Complete/100%, finishes resource adoption, and then emits that result.
A raw worker Complete without settlement remains insufficient (including the
X3 display-restoration failure). The monitor preserves the real cleared or
subsequent-job samples rather than manufacturing a Complete sample. Earlier
successes are ignored; later successes cannot mask the target's failure.

Thirty-two adapter regressions pass, including cleared progress, delayed
adoption, stale/unanchored success, missing catalog publication, a subsequent
periodic job, and failure followed by later success. The guest 60-second stall
gate and both heap floors are unchanged. The prior required invocation at
`20261205-232802-83616/x4pro/` passed all four independent scenarios before this
agent interrupted it while waiting for the shared identity. Its private cases
had not started. A fresh complete invocation is required with this monitor fix.

## Current X3 failure: memory floors and framebuffer restoration

The 1025 synthetic baseline passed (128,024 / 114,676 B, 47.418 host seconds).
The upgraded default build reached all three 10,020-book catalog passes and
worker completion, without a publication-candidate-open failure, credential
error or restart. The minimum dropped during local-copy checks. At worker join:

```text
[2072820] [ADMISSION] worker joined: internal free=97776 largest=42996 psram free=0 stack never-used=1808 bytes
[ERR] Framebuffer restore deferred; display remains leased
```

The latter fixed error appeared 17,990 times while the monitor waited for
main-loop settlement. A 52,272-byte framebuffer needs at least 9,276 additional
contiguous bytes beyond the observed 42,996-byte block, before allocator
overhead, despite 97,776 bytes free in aggregate. The monitor rejected the raw
Complete/100% counter because there was no main-loop publication result.
The case fails both unchanged heap floors and end-to-end completion.

Evidence: `20261206-001020-44245/x3/full-refresh/{result.json,firmware.log,
refresh-monitor.jsonl,synthetic-terminal.png}`. The terminal image was directly
reviewed and is blank. This is optional under the user's retained-state fallback;
the current default binary remains unqualified, with no real X3 Tailnet pairing
proved. The Pro required gate is independent of this failed diagnostic.

The updated terminal monitor also passes a replay of the actual recorded Pro
large-library trace: 476 previously seqlock-validated samples, job start at
9.385 guest seconds and main-loop success at 2,398.829 seconds. The real last
sample is Idle, not a fabricated Complete. This is a host regression over
recorded emulator evidence, **not** a fresh required-gate pass. Its receipt is
`20261205-204419-42718/x4pro/synthetic-full-refresh/observer-replay/result.json`.

## 993 synthetic X3 control timeout (retained failure)

Evidence is `~/booksync-review/captures/emu012/20261206-224336-28875/x3/full-refresh/`.
The exact diagnostic binary is the frozen `work/delta-99371eeff/default` build.
After 3,165.531 host seconds the adapter reported two numeric control failures:

```text
guest-clock-host-timeout guestMilliseconds=5000 hostSeconds=55
guest-clock-host-timeout guestMilliseconds=5000 hostSeconds=55
```

The last guest-clock observation was about 1,080.411 seconds, after a local-copy
progress observation of 20,815/50,100 checks (83%). The control probe observed a
live guest but could not finish monitor inspection. The emulator exited zero
after the adapter requested teardown; that exit is not terminal refresh success.
There was no recorded identity interruption or heap-floor violation. The cause
is unclassified pending fresh evidence, rather than claimed as a firmware fix.
`home.png` is the safe synthetic initial capture; no terminal screenshot was
possible after monitor control failed. The result remains FAIL.

## Shared runner key lease integration

The shared runner now exposes `identity_lock` (`tools/emu-loop:1410`). The .12
adapter's independent global lock did not participate in that key-specific
lease, allowing a late overlapping node even though each runner serialized its
own calls. The adapter now uses the shared API around the complete two-boot
upgrade or full-refresh scenario, with the old lock only as a compatibility
fallback. Its live-process comparison remains for legacy callers.

The queued Pro owner 66665 was superseded with no active guest; its independent
screen/stress results and interrupted signed attempt remain under their original
capture directory with `superseded.json` and `qualified=false`. No external
worker was stopped. The fresh Pro gate uses the shared lease and the stronger boot-to-terminal
policy. X3's completed synthetic gate remains valid: that lease path is unused
for its e2e baseline, every recorded runner hash matches the loaded source, and
both captured terminal times pass the stronger audit. No firmware bytes changed.

The adapter also caches and executes the same runner source bytes at import.
Previously its later telemetry reread the mutable shared file to compute a hash;
that could misidentify which version ran. Host regressions cover shared-lease
wait/release, invalid identity rejection without fallback, legacy fallback, and
retaining the actual executed runner hash after a simulated file edit.

## Complete X3 qualification on the frozen candidate

Command: `tools/emu012 all <work/hints-137d2b35b/default/firmware.bin> --device x3 --x3-baseline e2e --fixture-state <owned shape>`.
The wrapper observed child exit 0, all six scenarios pass, and the original
signed snapshot is unchanged. Evidence is
`~/booksync-review/captures/emu012/20261207-000427-59194/x3/`.
`qualification-audit.json` and each `timing-audit.json` apply the stronger policy
without changing the original results. The synthetic account is not a real X3
Tailscale pairing; no such pairing is claimed.

| Scenario | Result | Internal min / largest B | Boot-to-complete guest s | Host s |
| --- | --- | ---: | ---: | ---: |
| screens | PASS | 34,748 / 19,444 | — | 235.515 |
| settings-no-wifi | PASS | 66,032 / 61,428 | — | 387.722 |
| settings-wifi | PASS | 33,088 / 19,444 | — | 522.011 |
| settings-failed-sign-in | PASS | 34,808 / 19,444 | — | 418.893 |
| upgrade | PASS | 32,964 / 19,628 | 791.350 | 1754.625 |
| full-refresh | PASS | 32,948 / 19,628 | 790.900 | 1536.536 |

Connected stress records 17 guest HTTP 200s; rejected-sign-in stress records one
actual guest 401. Each refresh records 459 guest HTTP 200s, no job restart and
first main-loop `result=0 catalog=1`. The six reviewed screenshots and their
hashes are in `screens/visual-review.json`. The exact default SHA-256 is
`a636ce391bd936107528aaa2490a95e2bd61574d989fde0b4aa63d2fadf59a6d`.

The earlier 993 upgrade's complete HTTP 500 remains a retained failure at
`~/booksync-review/captures/emu012/20261206-224334-28850/x3/upgrade/`.
It did not recur in either successful refresh above. No server or API change
is claimed as a fix. Its safe initial screenshot is `home.png`; the sanitized
log records framing status 500 followed by sync result 6 / catalog 0.

## X3 live display limitation (pre-existing policy)

The complete synthetic gate passes worker progress and terminal settlement. It
does not establish live C3 screen repaint during networking. `NetworkPhase.cpp`
already borrowed the sole framebuffer at baseline `a78aaa3e4`; this round keeps
that policy. While borrowed, the last progress frame stays on the display and
the in-memory progress counter continues. Completion/cancel joins the worker,
stops transport and restores the display. Pro's framebuffer is in PSRAM.

The X3 framebuffer is **52,272 B**. At network admission the cold run had
**51,908 B internal free / 49,140 B largest**, so retaining the framebuffer while
also keeping the 32,768 B floor would require **at least 33,132 B more internal
RAM**, plus allocator overhead, at that boundary alone. No live-display feature
is newly disabled and no threshold is relaxed. `display-budget.json` retains
the numeric evidence. Human X3 testing should expect this screen pause; the
791/790-second completion evidence is not a claim of continuous visible updates.

## Interrupted-case reporting correction

The superseded `b1219c5e2` X3 invocation was stopped by this worker after its
upgrade passed, while its next full-refresh case was running. The command exited
-2, so it never qualified. Proxy cleanup nevertheless wrote the preceding
upgrade result into `full-refresh/result.json`. That file is **not a full-refresh
measurement or PASS**. The original record is retained with a disqualifying
`interruption-audit.json` at
`~/booksync-review/captures/emu012/20261207-035029-52161/x3/full-refresh/`.
The valid upgrade case remains separate (786.822 guest seconds, 32,900/19,444 B).

The adapter now writes a fixed failed `scenario-interrupted` result before
rethrowing cancellation, so final cleanup cannot reuse a previous case. A host
regression injects Ctrl-C with a stale PASS already present, verifies the failed
case identity and confirms proxy cleanup. All 58 adapter/isolation tests pass.
This reporting fix changes no firmware bytes or qualification threshold. Every
qualified gate also requires its actual process exit 0, not a case JSON alone.

## Complete real before ledger and unmatched-file classification

The real `137d2b35b` diagnostic at
`~/booksync-review/captures/emu012/20261207-031341-6265/x4pro/full-refresh/`
settles in the main loop at **1,205.477 guest seconds (20.09 minutes)**, with
**34,520/29,684 B**, zero restarts and 4,672.672 host seconds. It fails the
900-second target and an `error-line`; it is not a qualified gate. Main-loop
settlement is `result=0 catalog=1`. Its complete numeric phase ledger is
`complete-phase-ledger.json`. No private screenshot is retained.

The error is the fixed literal `Match unavailable; captured evidence and pending
phase retained` during native inspection. `PhaseHttp` already distinguishes a
complete, validated absent binding through `matchAbsent()`. `LiveSync::drain()`
only permits an unavailable inspection match to coexist with terminal catalog
success when that exact absence proof is true; otherwise `pending_` prevents
completion. Thus the trace plus control flow identifies a normal missing
association, not a successful native acknowledgement or an inferred server body.

`MatchReply` now carries that existing typed absence proof to `LifecycleMatch`.
A valid empty/unmatched lookup logs informational `Match deferred reason=1` and
still returns Unavailable, retaining the exact pending capture without an ACK.
Contradictory proof, wrong hashes, malformed/incomplete replies and HTTP failures
retain their error/uncertain behavior. No matcher, endpoint, request, retry,
server or qualification allowlist changes. The new field is a transient reply
boolean; there is no allocation or retained memory owner.

All 16 lifecycle-match and 26 actual phase-HTTP cases pass. Tests observe log
severity and unchanged payload/checkpoint/acknowledgement, reject contradictory
absence proof, and verify that incomplete replies and HTTP 503 cannot claim
absence. The HTTP host target now includes the real memory-helper directory
before its older stub, matching its current `CopyWorkspace` dependency.
Rebuilt emulator confirmation remains required. Hardware: refresh with a local
file that is absent from the server, verify catalog success and the informational
reason, then associate/download the correct edition and retry native delivery;
no invented match or acknowledgement is allowed. No cache reset is needed.

## Loaded-catalog cancellation log finding

The guarded `82f8567cf` synthetic tour at
`~/booksync-review/captures/emu012/20261207-050509-19068/x4pro/loaded-tour/`
reaches All books and remote Book detail with `loadedScreensVerified=true`,
70,388/31,732 B and 2,293.833 host seconds. All four loaded screens were visually
reviewed and hashed; no overlap, clipped layout, raw path or debug placeholder
was found. Library's loading labels precede the navigation. The list scan is
long: a read-only probe observes query row 8,720/10,020 with admission released,
and the list subsequently populates. The numeric probe has no account data.

The command nevertheless exits 1 on this fixed error literal:

```text
[50573] [ERR] [BSQ] Query not published: %u
```

At the child-page request, `Queries::start()` cancels the still-running shelf
selection. `Queries::cancel()` called `finish(Unavailable)`, whose error log is
intended for real source/validation failures. The child scan then succeeds;
no error is being hidden by accepting its navigation. This attempt remains
failed and its screenshot review does not qualify the binary.

Cancellation now publishes the same unavailable/empty result through a private
publication helper without claiming a storage error. Actual failed completion
still uses the error-logging path. No allocation, fields, persisted format,
threshold or allowlist changes. All 36 query and 69 index/facade tests and the
query stack contract pass. The regression supersedes an active request and
cancels its replacement without errors, then proves a failed read remains an
error. A rebuilt complete gate and loaded-tour replay remain required.
Hardware: open Library, enter Catalog/All books while shelves are loading, then
return/change a filter during the scan; the old result must retire cleanly and
the new selection must publish. An actual storage fault must still fail visibly.


## Current populated-screen regression replay

The `f536dbea4` replay at
`~/booksync-review/captures/emu012/20261207-055628-80328/x4pro/loaded-tour/`
passes with `loadedScreensVerified=true`, no error reasons and
**70,364/31,732 B** internal minimum/largest. All four synthetic captures were
visually inspected and hashed in `visual-review.json`. The populated All books
rows and remote Book detail fit without overlap, clipped layout, raw paths or
debug placeholders. Offline metadata labels and missing-cover fallbacks are
truthful saved-state UI. The former cancellation-error attempt remains failed.
This supplemental tour alone does not qualify the required signed-state gate.


## X3 Home restoration contiguous-heap finding

The complete `f536dbea4` default command exits **1**. Its 10,020-book upgrade
and independent full refresh pass in **787.715 / 786.950 guest seconds**, with
**33,048/19,628 B** and **33,016/19,628 B** respectively. Its later progress-screen
fixture fails the unchanged largest-block floor at **16,372 B**, 12 B short;
minimum is **33,276 B**. This invalidates the whole invocation despite the
completed refreshes. Evidence is `~/booksync-review/captures/emu012/20261207-055510-79511/x3/`;
`gate-exit.json` records actual child exit 1. Screenshots are
`screens-progress/tour-home.png` and `screens-progress/refresh-progress.png`.
Both selected screenshots were visually inspected and fit without overlap or
clipped layout. The earlier boot `home.png` is a blank pre-Home capture and is
not the selected tour image.

```text
[13274] [ADMISSION] worker joined: internal free=96840 largest=34804 psram free=0 stack never-used=3684 bytes
[21328] [MEM] heap free=42404 total=222664 min=33276 maxAlloc=16372
```

This is post-worker Home fragmentation, rather than a lack of aggregate free
bytes. Home's widget controller still reserves payloads for its already-excluded
Next stop (224 B), battery (128 B), word (416 B), buddy (24 B), time (104 B),
device controls (88 B) and sync (48 B), totaling **1,032 B**, plus account tickets
and publication control. Existing feature flags now own those payloads, their
provider reads, reset code and public getter fallbacks. No widget flag or enabled
feature changes. The C3 host ABI shrinks **8,256 → 7,168 B (1,088 B)**; target
ELF also confirms 7,168 B. Both builds pass (47.52 / 63.89 host seconds).

The C3 budget/provider regression verifies a normal publication without any
excluded provider/account copies, null unsupported getters and a 7,200 B host
budget. Five explicit C3 Word-override cases retain real lookup/hit/publication
behavior; individual Year Ago and Highlight builds verify independent storage
and account guards. The 26 full Word and 31 full widget-host cases also pass,
for **63 passing targeted cases** and two override compilation checks. Firmware
must be rebuilt and the progress fixture replayed, followed by fresh complete
gates. Hardware: refresh an already signed-in X3, return to Home, open Settings
and Sync now, then Back; the Home cards and progress screen must remain usable
without losing contiguous heap. No cache reset is required.


The `713d0e483` focused screen replay passes both the tour and its fresh connected
progress fixture at **33,272/27,636 B**, compared with the failed fixture's
33,276/16,372 B. The largest-block change is an observed **11,264 B**, rather
than a claim that payload bytes and largest-block bytes change one-for-one;
allocator placement changes too. The smaller 7,168 B owner can fit in the
retired worker's 8 KiB stack-sized hole, unlike the old 8,256 B owner; that is a
size-based placement explanation, not a recorded allocation-address trace.
The targeted command deliberately exits 1 because `--only screens` is diagnostic.
Fresh complete default and Pro gates still determine final qualification.

Focused replay evidence: `~/booksync-review/captures/emu012/20261207-065954-49773/x3/`. Both `screens/result.json` and `screens-progress/result.json` pass; `partial-exit.json` records the intentional diagnostic child exit 1.


## Non-gating C3 list-count wording

The current synthetic one-book On-device list renders `1 books`. This is a copy/pluralization issue, not an overlap, clipped-layout, raw-path or debug-placeholder failure. Evidence: `~/booksync-review/captures/emu012/20261207-070435-51848/x3/screens/library.png`. All six current C3 captures were visually inspected and hashed in `screens/visual-review.json`. The wording is left unchanged during exact-binary qualification.


## Current `713d0e483` X3 complete gate

The complete invocation exits **0** on the exact frozen default binary
`b7f1a43cdbd7465b646b4210092c2e9bb6e94d5b7014c6c2976bf1ccf8cbb884`.
Evidence is `~/booksync-review/captures/emu012/20261207-070435-51848/x3/`.
`gate-exit.json` records actual child exit 0 and `baseline-integrity.json`
confirms the original signed-in snapshot is unchanged. All six selected
screenshots were visually inspected and hashed. The non-gating singular-count
copy observation above is retained. This owned e2e baseline has 10,020 books;
it does **not** prove a real X3 Tailnet sign-in. The required Pro gate is still
queued, so final artifact promotion/human handoff remain pending.

| Scenario | Internal min / largest B | Guest boot → success s | Host elapsed s | Additional proof |
| --- | ---: | ---: | ---: | --- |
| upgrade | 33044 / 28336 | 786.913 | 1462.178 | main-loop result0/catalog1; no restart; 459 guest 200 / 0 guest 401 |
| full-refresh | 33020 / 28336 | 786.960 | 1475.980 | main-loop result0/catalog1; no restart; 459 guest 200 / 0 guest 401 |
| screens | 33288 / 27636 | — | 221.616 | 6 selected captures + connected progress; 3 guest 200 / 0 guest 401 |
| settings-no-wifi | 67568 / 61428 | — | 388.497 | 7 cycles |
| settings-wifi | 33244 / 20468 | — | 474.703 | 7 cycles; 18 guest 200 / 0 guest 401 |
| settings-failed-sign-in | 36120 / 20468 | — | 427.630 | 6 cycles; 0 guest 200 / 1 guest 401 |

The complete 12-phase after ledger is in `full-refresh/complete-phase-ledger.json`; `phase-comparison-993-to-713.json` retains the numeric timing/I/O/filesystem comparison against the earlier incomplete baseline. Do not infer a total speedup ratio from that incomplete run.


The current Pro synthetic loaded tour also exits **0** on the exact `186d1d204ad62a6d2748c79dfcec260e22a499ea7ac198f7c4e84839ee6b09ae` candidate. Its four selected captures were visually inspected and hashed, without layout faults. It takes **601.141 guest / 2,262.914 host seconds**, at **70,388/31,732 B**. Evidence: `~/booksync-review/captures/emu012/20261207-070215-50974/x4pro/loaded-tour/`, including the actual `cli-exit.json` receipt. This supplemental tour cannot replace the required signed-state gate.


## Signed-key polling-window starvation

While the required Pro waiter remained queued, a different newly started gate
obtained the original shared key. The prior adapter retried the runner's
nonblocking lock every two seconds; releasing and retrying creates a window for
later arrivals. The runner checkout remains untouched. During entry to its real
identity context, a temporary module-local `fcntl` facade waits only on busy
files in the existing shared-key directory. The runner still derives identities
and chooses lock files; no additional identity parser or credential export is
introduced. State-copy contention still fails immediately. The facade is
restored before guest startup and on interruption; the stdlib binding is never
changed. This removes the polling window, without claiming OS-level FIFO order.

All 63 adapter/isolation cases pass, including a real second process holding the
key, a waiter that may not poll, ownership until explicit close, busy-state
rejection and interrupted-acquisition cleanup. The first new harness revision
also mocked subprocess cleanup's sleep; its mock was narrowed to the adapter
binding and the suite rerun successfully. Ruff passes. Only our still-queued
Pro invocation was interrupted to replay this test-only fix; no other guest was
stopped. Firmware source and immutable binary hashes remain `713d0e483`; the
already-passing synthetic X3 branch does not acquire a signed key. A fresh Pro
invocation must prove the required real-server scenarios; no final artifacts
are promoted before that complete exit 0. Upstream needs a public blocking
identity-lock option to replace this narrow adapter.

## Complete `c2e6d4461` X3 gate and Pro loaded tour

The exact default binary `acc3a8781b00b8144096e340f1c81c132709dc62590b89101d7d2fbdbe2c34c3`
passes the full command with an observed child exit 0. Its six synthetic screens
were inspected and hashed; original signed-state integrity passes. Evidence:
`~/booksync-review/captures/emu012/20261207-094701-48255/x3/`.

| Scenario | Result | Internal min / largest B | Guest / host s |
| --- | --- | ---: | ---: |
| Upgrade from synthetic 1025 | PASS | 32,988 / 28,336 | 782.448 / 1462.678 |
| Independent full refresh | PASS | 32,968 / 28,336 | 782.593 / 1446.730 |
| Six screens and connected progress fixture | PASS | 33,312 / 27,636 | — / 228.204 |
| No-Wi-Fi settings, 7 cycles | PASS | 67,568 / 61,428 | — / 398.263 |
| Connected settings, 7 cycles | PASS | 33,276 / 17,396 | — / 473.047 |
| Rejected-sign-in settings, 6 cycles | PASS | 36,120 / 20,468 | — / 416.525 |

Both refreshes settle on the main loop with result 0/catalog 1 and no restart.
Upgrade independently verifies the old boot and retained login/Wi-Fi imports.
Connected stress records 18 guest HTTP 200 responses; rejected stress records
one guest HTTP 401. This is an owned e2e account, not real X3 Tailnet pairing.
The existing 52,272-byte framebuffer lease still pauses C3 repaint during
networking; the work counter proves progress and Home restoration is checked.
The non-gating `1 books` copy finding remains visible in `screens/library.png`.

The exact Pro binary `d863f73a2c6e6380348962f0075966763c102a7717254b36822d8de4e4147426`
passes the supplemental synthetic loaded tour with observed exit 0: 605.538 guest
seconds, 2279.483 host seconds, minimum 70,364 B and largest 32,024 B. Five
selected images were inspected and hashed, including populated All books and
Book detail. Home/Library images retain truthful initial-loading states; Browse
shows 10,020 books, 2,725 authors and 1,482 series. Evidence:
`~/booksync-review/captures/emu012/20261207-094818-49126/x4pro/loaded-tour/`.
This does not replace its required real-account gate.

## `c2e6d4461` real Pro: memory passes, timing fails

The required command has an observed child exit **1**. Upgrade from 1025
proves retained sign-in, Wi-Fi and WireGuard without re-entry, and completes all
10,020 books with no restart. Minimum/largest are **35,568/29,684 B**; elapsed is
**921.255 guest / 3640.461 host seconds**. Only `refresh-time-budget` fails.
The old baseline boot separately passes in 66.548 host seconds. The original
signed snapshot is unchanged. Case evidence:
`~/booksync-review/captures/emu012/20261207-094817-49107/x4pro/upgrade/`.

```text
[920550] [REFRESH] R012 phase=9 us=181196418 cpuUs=58761327 httpUs=52818415 requests=102 received=422626
[921255] [SYNC] result=0 catalog=1
```

No signed-state screenshot is taken. The exact binary's synthetic UI reference
is `20261207-094818-49126/x4pro/loaded-tour/loaded-all-books.png`; its five
selected images are reviewed and hashed, not used to claim the real timing.
The failed full command stops here; its separate full-refresh and remaining
synthetic scenarios are not reported as passed.

The next fix shares an existing 512-byte buffer across the compact index and row
codecs, retaining both checksums and the exact logical extent. Comparisons keep
append-position recovery on failure. It adds a three-word stack cursor and no
heap, and preserves file format, padding and synchronization/commit order. Four
new I/O/integrity regressions plus the existing suites total 196 passing host
cases; all three stack/lifecycle contracts pass. New builds and full gates must
independently establish the remaining time reduction.

## `f16116732` real Pro: terminal success still misses 900 seconds

The real 10,020-book upgrade refresh completes in **902.294 guest seconds**
(**3001.300 host seconds**) with internal minimum **35,564 B**, largest
**29,684 B**, main-loop result 0/catalog 1 and no restart. The required command
exits **1**, solely for `refresh-time-budget`; being only 2.294 seconds over
the target does not qualify it. Retained login/Wi-Fi imports, the old 1025 boot
and WireGuard readiness all pass; the original signed snapshot is unchanged.
The exact Pro binary is
`59428ec3ec2ac494427dd8dfae8aab81581e175465665240125473bbe04b7db1`.

```text
[901602] [REFRESH] R012 phase=9 us=173494583 cpuUs=60259121 httpUs=59244108 requests=102 received=422658
[902294] [SYNC] result=0 catalog=1
```

Evidence: `~/booksync-review/captures/emu012/20261207-124352-45831/x4pro/upgrade/`.
All 12 completed phases and comparison with `c2e6d4461` are retained there.
No signed-state screenshot is taken. The same binary's inspected synthetic
reference is `20261207-124353-45845/x4pro/loaded-tour/loaded-all-books.png`.
The full invocation stops at this failed upgrade; its independent refresh and
stress cases are not passed. The later combined candidate must qualify itself
with fresh exact artifacts.
