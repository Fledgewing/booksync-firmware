# Approved Home Battery

Battery uses one cached Library value and one geometry renderer on X4 Pro and
Classic. Its main size is 1×1; the approved optional size is 2×2. Explicit span
values prevent a saved custom grid from silently changing presentation. A small
saved cell keeps its placement and exposes no invisible Retry. X3 admits neither
size. There is no list destination, All link, mode picker or new battery control.

The main card retains known percentage, including zero, and a conditional usual-use
estimate. The optional card adds reading-only and standby-only remaining time,
measured percentage/hour rates, seven-day observed use and the proven last-charge
local weekday/time. Every unavailable metric remains unknown. Charging/external
power and power-unknown states never claim battery-only remaining time. Existing
X4 power drivers do not currently prove external-power absence; that limitation
keeps estimates unknown without hiding a checked charge level.

The Home-lifetime worker reads the separate BSB1 journal outside paint, at most
one recovery segment or one observation per work tick. It closes each file before
returning. It never creates, repairs, migrates or writes historical files. Native
capture remains the sole producer and shares the existing 30-second device sample.
Clock or device-namespace retirement clears previous historical facts immediately.
Minute/device revisions reproject cached facts without rescanning the journal.

The fallible worker allocation is at most 3 KiB and is released on Home exit. It
holds analysis state that is too large for the main-task stack. Reused render
geometry is 244 bytes and bounded captions are activity-owned; no filesystem,
source selection, sensor read or allocation occurs during paint. All fixed bytes
are charged alongside other visible widgets in the single page request.

Verification includes 39 independent projection/geometry/worker/Host/Library cases,
all approved states at both sizes in each X4 simulator profile (20 scenes/profile),
and an X3 exclusion scene. Fault fixtures cover corrupt/future files, gaps,
interrupted recovery, unknown time/power, zero level, charge transitions and total
seven-day drops greater than 100% across multiple charges. The actual source
prerequisite has its own analysis/capture/journal tests and simulator scenarios.

Hardware follow-up: on Pro and Classic add the main card, then the optional 2×2
card. Check a known zero level, unknown clock/power, a saved smaller custom grid,
source errors and isolated Retry. Sleep/resume and charge while reading native
EPUB/TXT/XTC files; original controls and reader progress must remain unchanged.
Keep unknown estimates until native power evidence and sufficient measured history
exist. Measure internal free/largest heap and task high-water marks on both devices,
plus PSRAM on Pro. No cache reset is needed. No device or serial port was used.
