# Native dated personal-reading source

This prerequisite extends the existing four-kind personal-reading publication
with real native “A year ago” observations. The widget renderer follows separately.
UI still reads one cached Library value and never selects a source or opens a file.
No native progress/cache format, reader interaction, timer, sync writer or persisted
history is changed.

The source reads the original BSP1 dated page observations and F09 BSO1/BSO2 open
metadata. An open ID locates metadata; a hash only locates possible index joins.
Every join compares the complete native path. Bound observations additionally
require the saved complete source identity. A missing relevant mapping retires the
whole candidate pool because an unseen book could be the winner. Missing history
and gaps never become a claim of zero reading.

The historical window is the same local calendar day one year earlier. February
29 clamps to February 28. Native historical timezone rules supply each midnight,
including 23/25-hour DST days; current ClockStatus and zone evidence must agree.
Each positive visit is capped at 24 hours, clipped to the half-open date window,
and summed independently, matching the selected companion behavior. Overlapping
visits are not unioned. The largest sum wins, with the complete native path as a
stable tie key across index rescans. The latest visit, then persisted row order,
supplies stop position. TXT/XTC pages become one-based display values; an EPUB
spine-local page never becomes a fictional whole-book page.

Read-only PageJournal recovery is a separate API from native writer recovery. It
never creates directories or repairs files. Each step validates at most one
segment; the final step also rechecks the tail/cap marker. Recovery scans through
possible holes before publishing readiness. Original and backup selection retain
the existing future-version and integrity rules. The native writer's recovery and
append path keep their existing behavior.

The fallible, Home-lifetime dated workspace is at most 16 KiB. Its fixed arrays
hold at most 64 open mappings and totals, one full native index row, one metadata
decode buffer and the current tie path. These are too large for a task stack;
there is no full catalog/path array, per-row allocation or retained file handle.
A tick reads one bounded metadata/index/visit unit. Ten thousand catalog rows are
processed cooperatively, with a separate collision-work limit. The shared
PersonalWorker releases this workspace before beginning the optional highlight
locator, so the two large workspaces are not allocated together.

Verification covers 27 new independent cases: 20 dated-source/publication cases
six read-only recovery/native-behavior cases and one historical-timezone retirement case, plus retained personal, Library and page-journal
regressions. Fixtures cover actual hash collisions, a changed index order, 10k
books, midnight clipping, duplicate visits, latest stop, leap day, DST, missing
mappings, corrupt/future bytes, gaps, unknown clock and account-scope rejection.
Native simulator probes exercise seven actual-HAL cases per profile. A later
Year ago widget PR adds its independent rendering/state/profile scenes.

Hardware follow-up: on Pro and Classic capture native reading with known time,
then verify the saved date/book/time/position when that historical date is selected.
Retire the clock or change timezone and confirm old facts disappear until the
worker republishes. Keep original files intact through corrupt/future/capped
history and missing mappings. Check EPUB position remains unknown when only a
spine-local page exists. X3 must not install the widget. Measure internal free and
largest heap blocks and task high-water marks; PSRAM on Pro is separate. No cache
reset is required, and no device or serial port was used for this change.

The existing PageJournal append routine is unchanged and retains its measured 288-byte Pro frame. Compiler stack reports include all journal methods; the new dated worker is gated at 256 bytes. Original reader publication and recovery behavior stay covered by the retained journal tests.

The latest captured whole-book fraction is published independently of a page stop. EPUB chapter pages remain unknown, while a validated BSP1 fraction supplies a known percentage, including zero. Two independent cases verify 37% with no page stop and known 0%. The provider suite now contains 22 cases; the slice adds 29 cases including journal recovery and Library retirement.
