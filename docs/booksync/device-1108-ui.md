# Device build 1108 repair port

This port follows the 0.11 X4 Pro test repair in BookSync PR 320. It applies to X4 Pro, X4 Classic and X3; Android is unchanged.

`src/booksync/system/ClockRuntime.cpp` previously called process `localtime_r` without applying the device's saved UTC offset. It now projects civil time from system UTC and the configured offset. `src/booksync/system/Bootstrap.cpp` previously preferred a separate RTC read for the native Home header; that header now consumes the same owned ClockStatus as the widgets, including 12-hour formatting. HAL calendar readers prefer a proven system clock, retaining RTC boot initialization when no source is known.

`src/booksync/ui/Catalog.cpp` already uses saved book, author and series counts. Its unknown-group path already displays `?`. The port extends that treatment to any paged result whose lower bound is exhausted while the source still reports more rows, avoiding a false final page.

The legacy “Full refresh done at” Home banner and disk-restoration path do not exist in this owned UI. The Sync widget's retained last-check age is library state, rather than a success announcement; it remains available. There is no legacy success banner to port or reintroduce.

Clock regressions execute the production runtime projection with process TZ forced to UTC and a configured Pacific offset. They cover winter midnight rollover, 12-hour formatting, unknown clocks and explicit offsets on both sides of spring/fall DST transitions. Automatic region/DST selection remains a separate design decision in the parent BookSync repair.

Boot uses an explicit raw-RTC calendar read, separate from the preferred UTC
display/calendar reader. A plausible retained system clock cannot stand in for
missing RTC hardware or hide the live RTC seed on a warm boot. The production
boot-call/HAL regression covers warm and cold clocks, missing/unreadable RTCs,
and continued system-clock display when no RTC exists.

Catalog tests cover known 10,020-book totals from the first page, unknown book totals, existing known-author totals and unknown group continuation. The workflow accepts this integration branch's pull requests so these exact heads receive the same read-only checks as main.

Enabling this branch's CI also exposed old visual fixtures using native screen
font roles for compact widgets. Those roles are now separate, preserving
14px values, 13px count captions and small status/cover metadata while native
Home and menus retain their device sizing. Native Series position references
are stored alongside the original mockup measurements after visual review;
the four-pixel tolerance, density floors and shadow checks remain unchanged.
