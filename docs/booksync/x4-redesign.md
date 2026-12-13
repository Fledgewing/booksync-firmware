# BookSync 0.12 on X4 Pro and X3: the card Home

This replaces the 0.12 widget grid as the Home on both e-ink readers. Earlier
mockups are not a reference for this design.

## Devices

| | X4 Pro | X3 |
| --- | --- | --- |
| Panel | 480 x 800, about 217 dpi | 528 x 792, about 227 dpi |
| Input | touch, plus side buttons | buttons only |
| Fonts used | Bitter Bold 36 px (Display), Inter 12 bold (Title), Inter 10 bold/regular (Label/Body) | the same; Display uses the ASCII-only compact Bitter face |

No new font is added. Display uses `BOOKSYNC_TITLE_FONT_ID`, which both
devices already ship for page titles, so arm's-length numbers cost no flash.

## Principles

1. **Readable at arm's length.** Nothing on Home is smaller than Inter 10 bold.
   The time, numbers and the current book use the 36 px Display or Inter 12 bold.
2. **Few, full-width cards.** A card is full width, except that two stat cards
   share a row. There are no third-width tiles.
3. **Fixed geometry.** A card's height depends only on its kind, never on
   whether its data has loaded. Loading data does not move anything on the
   panel.
4. **Every card says something.** Every widget that has no data shows a short
   instruction ("Read a book to start", "Sync to load your books"). It never
   shows a storage term or an empty box, and a never-synced list still opens.
5. **One refresh per change.** Home draws in black and white only. It has no
   grey cover pass and calls `displayBuffer` once per frame.

## Type scale

| Role | Face | Used for |
| --- | --- | --- |
| Display | Bitter Bold 36 px | Clock in the status bar, stat values |
| Title | Inter 12 bold | Current book, card headings, active tab, Sync now |
| Label | Inter 10 bold | List rows, menu tiles, card eyebrows, other tabs |
| Body | Inter 10 | Status lines and empty-state instructions |

## Status bar (50 px)

- **Left:** the time in Display. It shows `--:--` until the clock is set.
  Joining saved Wi-Fi now starts SNTP, so a reader without an RTC gets the time
  on its first sync.
- **Right:** a drawn battery cell, with the percentage in Title next to it.
- **Centre:** indexing progress, shown only while the catalog is being prepared.
- A 2 px rule runs underneath. Tapping the battery half opens Settings.

## Home cards

| Shape | Height | Kinds | Content |
| --- | --- | --- | --- |
| Hero | 160 | Continue | Eyebrow, the title on up to two Title lines, a progress bar and % |
| Stat | 120, paired | Week, Today, Streak, Pages, Year, Monthly, Forecast, Goal, Clock, Battery... | Label, then the value in Display |
| Action | 96 | Sync | Last sync time or the exact issue, and a Sync now pill (a long press runs a Full refresh) |
| List | 224 | Shelf, Lists, Discover, Recommended, Browse | Heading with a chevron, and three rows of 56 px with % |
| Menu | 200 | Library, Quick controls, Light | 2 x 2 tiles of 64 px |

Cards that do not fit start the next screen of the same page. A chevron above
the tab bar shows that more cards are below or above.

The default layouts fit one screen on both panels, which a host test checks:

- **Home:** Continue; Streak and This week; Sync; Also reading.
- **Insights:** This week and Today; Streak and Pages; Year; Monthly; Forecast
  and Goal.
- **X3 (C3 build):** Continue, Recently added, and the local Library (Browse).

The Library page was dropped, because the Library tab is the catalog hub.
Saved layouts are never rewritten.

## Navigation

The tab bar is 64 px: **Home | Library | Settings**. Every area is one tap
away.

- **Home** shows the page name (Home or Insights) with page dots. Tapping it
  while it is active turns to the next page, or returns to the first card screen.
- **Library** opens the catalog hub: Discover, Recently added, All books,
  Authors, Series, and On card.
- **Settings** opens the Settings menu.
- **Gestures:** swipe left or right to turn pages, and up or down to scroll
  cards. Swipe up from the bottom edge to open Settings. Tapping a card heading
  opens the whole list, and tapping a row opens that book.

On X3 the tab bar is an indicator:

| Button | Action |
| --- | --- |
| Right / Left (menu Down / Up) | Move focus through cards and rows; past the last card it turns the page |
| Confirm | Opens the focused item; a long press on Sync runs a Full refresh |
| Down | Settings |
| Up | Library |

Focus is drawn as a 4 px card outline, or as an inverted row or tile.

On X3 the hub's On card tile opens a separate compact book list. The hub
releases its full-size query blocks while that list is open, which keeps the
C3 above its internal heap floor. The X4 Pro browses On card inside the hub.

## Other screens

Settings, its subpages, Library lists, Book details, and Sync now / Full
refresh share `BookSyncPresentation::screenFrame` and one header:

- A 24 px top gap, then a large outlined **Back** capsule (44 px target) and a
  rule. No product name and no subtitle line.
- One page title below it, in Display (34 px bold) when it fits on one line.
  The title is never repeated as a second heading.
- 56 px rows with the same Inter roles as the card Home.

**Library hub.** Same header (Back capsule, 30 px bold "Library"). Two shelf
cards (Discover, Recently added) with a 30 px bold heading, "All (N) ›" only
when the count is known, and covers without under-cover captions. Below them,
four full-width rows (Catalog, Authors, Series, On card) with the count on
the right. A shelf that cannot load says why and has a large Retry pill. No
dash placeholders.

**Book details.** The cover sits beside a large title. Author, series and
description are shown only when saved; missing fields are hidden, never
listed as "not saved". The status line shows only what is known.

## Data: why Home sections showed nothing

- **Home froze for about 6 s on every entry.** Journal recovery probed all
  782 segment slots on the SD card on the main loop. The speed work (#156,
  `storage/SegmentSlots.h`) now lists the folder once; this branch uses it.
- **Network phases park Home, and the X4 Pro showed it blank.** Every sync
  start parks Home's widgets and the local library to free internal RAM
  (`NetworkPhase.cpp` `park()`). The X3 does not repaint Home then, but the
  X4 Pro keeps its framebuffer and does, so it painted a status bar and tab
  bar with no cards for the whole sync. Keeping the widgets would cost the
  internal RAM the sync needs (the device log reached 31 KB free), so Home
  now draws one "Syncing library..." card while parked and its cards return
  when the sync ends.
- **No clock on the X4 Pro.** The X4 Pro's clock was still unknown after a cold-boot sync, because sync joined Wi-Fi
  without starting SNTP. The clock stayed unknown, so every dated stat
  (This week, Streak, Today) stayed in its "not saved" state.
  `LibrarySync.cpp` `joinSavedWifi` now starts the trusted-time sync whenever
  saved Wi-Fi joins, on PSRAM builds only. The X3 keeps its RTC time, and
  SNTP's allocations would land at its sync heap low point.
- **Server-backed lists are NotSaved until a catalog sync succeeds.** The old
  card printed "Not saved yet" and ignored taps. The card now says "Sync to
  load your books", and tapping it opens the destination, which loads on
  demand (`WidgetHost::dispatchWidget`).
- **Stats need reading history, and Goal needs server stats.** Their empty
  state says what to do ("Read a book to start", "Sync to load your goal").

## Library speed (X4 Pro)

Measured with `tools/emu012_switch_timing.py` on the 10,020-book fixture, 3
rounds each. Every page costs one 593 ms fast refresh, the same for the hub,
Catalog, Authors and Series: no grey refresh is involved, so covers stay. The
extra time on Authors and Series was the query: each open gathered and sorted
all 10,020 books (about 460 ms for Authors, 390 ms for Series) because the hub
shelves replace the directory's single saved selection. Plain Authors and
Series lists are now kept sorted for the life of the directory
(`QueryDirectory` `GroupMemo`), so only the first open after a sync pays the
sort. First to settled frame, before -> after (rounds 2-3): Authors 1067 ->
643 ms, Series 965 -> 598 ms (0.11: 617 / 600). The first open after a sync
is unchanged (about 1070 / 970 ms); making that one fast needs the sort moved
off the open (precomputed when the directory is built), which is query-engine
work left for a follow-up.
