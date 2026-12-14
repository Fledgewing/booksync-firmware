## [Unreleased] - 2026-12-06

### Changed

- Home on the X3, X4 and X4 Pro is a new card Home built to be read at arm's length. The status bar shows the time in large bold digits and a drawn battery with its percentage. Below it are a few full-width cards: the book you are reading, your streak and this week, Sync, and Also reading. A Home, Library, Settings tab bar puts every area one tap away. On X3, press Up for Library and Down for Settings. Cards keep their size while data loads. A card with no data says what to do, such as "Sync to load your books", and a never-synced list still opens. Home now refreshes the panel once per change. Its second page, Insights, holds the remaining reading stats.

- Every BookSync page now has one header: a large Back button, a gap from the top edge, and the page title once in large bold. The small "BookSync" brand line, the subtitle and the small caption above each title are gone. The Library hub shows Discover and Recently added as large covers with "All (N)" only when the count is known, then Catalog, Authors, Series and On card as large full-width rows. Browse library and Grouped by series use the same rows and header. Retry appears only when a shelf failed, not while it loads. Book details shows the cover beside the title and hides author, series, description and rating when they are not saved instead of listing them as missing.

- Home on the X4 and X4 Pro shows the approved widget grid again, with only the centred page name in the footer (no Back or tap hints) and a short "--:--" when the clock is not set. Swipe up from the bottom edge, tap the header, or press Right to open Settings; swipe sideways to turn Home pages. The X3 card Home uses the same centred page footer.

- Every BookSync screen on the X3, X4 and X4 Pro now follows one layout standard: a gap below the screen edge before the header (Full sync, Book details, Account, welcome and notice pages no longer start at the very top), a bold full-size Back link, library captions and counts at a readable minimum size instead of 12 px grey-looking text, larger Home widget labels, and a "No books here yet." message on an empty Series view.

- Settings uses one page frame on the menu and every leaf: the same Back header, a top margin below the screen edge, and full-width 62 px rows with bold labels, values on the right and dividers. Long menus page with a bottom pager instead of shrinking rows.

- Store the bundled Bitter Regular reader font losslessly compressed in firmware, preserving the font and its cache identity while restoring OTA flash reserve.

- Normal library refresh uses a fast delta with a timestamp overlap, author/ID census and library-move detection. Tag/genre-only edits and equal-count opaque-list swaps remain Full refresh repairs.

### Added

- Catalog refresh can use validated compressed responses on PSRAM readers, reducing transfer bytes while retaining bounded memory and framing checks.

### Fixed

- Kindle desktop basic-flow tests now cover pairing, the existing sync-login form, catalog search, verified EPUB download/open and saved progress against fixtures only. Queued form credentials survive caller cleanup; repeated saved positions no longer block later captures. Full account sign-in and statistics remain unavailable.

- Kindle test bundles include Private connection QR pairing, use KOReader's loader check to guide package selection, and supply real daemon network fixtures for plugin contract tests.
- Opening the Library right after a sync on the X3 no longer leaves the reader short of memory with a large catalog. After a sync the X3 has little memory to spare, and the Discover and Recently added shelves needed more than it had. On the X3 the Library now shows only Catalog, Authors, Series and On card, in the same rows and style as before, moved up to where the shelves were. On the X3, Series in the Library is a plain list of series rather than cards with book previews. The X4 Pro keeps both shelves; they now keep only the eight books they show instead of a full 24-book page and a full search result, and if Recently added cannot get its memory the hub still shows Discover and says Recently added is unavailable.

- Going from the Library back to Home after a Full refresh no longer takes 15 to 30 seconds on the X3, X4 and X4 Pro. After a new catalog landed, Home counted which saved books are on the card by reopening the catalog index and data files for every book, tens of thousands of card operations on the screen's own loop. It now keeps those files open for each short batch of books and closes them before handling the next button press.

- Screens no longer freeze for about six seconds when a sync starts (at boot, every 15 minutes, or from Sync now). Opening the reading history used to check every one of its 782 possible file slots on the SD card, about 4,000 card lookups, while Home and every screen change waited for the card. It now reads the folder once and checks only the slots that exist. The battery history does the same.

- On the X4 Pro, Settings, its pages and the Home gesture return to the Home already on screen instead of rebuilding it, and library lists with placeholder covers use the fast black-and-white refresh instead of a slow grey one that also forced a full-screen flash on the next screen.

- The Home Sync card no longer says "Could not show this widget's data" after a sync finished while the reader clock was not yet set; it says "Library sync complete".

- On the X3, opening On card from the Library hub no longer runs the reader short of memory. The books on the card open as their own list, and the hub frees its memory until you go back.

- On the X4 Pro, Home no longer goes blank while a sync runs. Sync frees Home's cards for memory; Home now shows a "Syncing library..." card until they return.

- On the X4 Pro, Authors and Series open faster after the first time. The sorted lists are kept until the next sync instead of being rebuilt from every book on each open.

- On the X4 Pro, joining saved Wi-Fi for a sync now sets the clock. Home's time, This week, Streak and Today no longer stay empty after a successful sync.

- A sync that starts after the Tailscale connection has been quiet for a while no longer fails with a connection timeout when the server has already dropped the old WireGuard session. The reader now makes the server confirm the session with a fresh handshake first, which takes a fraction of a second, instead of sending into a dead session for 15 seconds.

- On the X3, a sync no longer leaves small Wi-Fi and TLS objects inside the screen memory it borrows, which could leave too little contiguous memory when the sync finished. The device now checks that the borrowed block comes back whole and logs an error if it does not.

- Sync over Tailscale on the X4 Pro no longer drops the WireGuard handshake when the relay queue fills at start-up (the cause of "Host is unreachable" after upgrading from 0.11). A failed sync now says why: "Couldn't reach your server over Tailscale", "Couldn't connect to Wi-Fi" or "Sync stopped before it finished", instead of ending silently. Setting the clock no longer starts Tailscale, which had left too little memory for the next Wi-Fi scan.

- Upgrading from 0.11.4 (build 1166) keeps saved Wi-Fi: a saved network whose password is not plain text, or a saved network 0.11 could no longer read, no longer makes 0.12 drop every saved network. Readers already on an earlier 0.12 build recover their Wi-Fi on the next boot, and the 0.11 files are never changed.

- On the X4 Pro, a library refresh whose secure connection needs more than its reserved 64 KiB now borrows spare PSRAM instead of stopping with a memory error. The X3 keeps its strict reserve.

- Preserve the cached server route and NVS spare pages when adapting a Pro snapshot for X3 emulator qualification, without changing the retained identity.

- Draw Series list pages with one grayscale display activation, avoiding a second full refresh when opening a series.

- Prepare large saved-library query directories in small, visible steps while Home remains responsive; reuse compact metadata and sorted selections when opening and paging author, reading-state and recently added lists.

- Open and page unfiltered saved All books, Authors and Series views from bounded page reads and checked browse directories instead of rescanning the catalog for each page. Reuse those directories after an unchanged refresh.
- Restore vertical swipe paging in Library lists, including slower swipes, and complete native grayscale list redraws in one display activation.
- Split Library screen storage into smaller fallible allocations for constrained readers, and avoid retaining file-transfer hints during metadata-only query/index work.

- Share bounded catalog and queue string codecs across field capacities to retain the firmware flash reserve without changing wire formats or capabilities.

- Bound fingerprinted catalog comparisons to the measured native index section, retaining the fast-delta path without prefetching unrelated payloads. Cover both current and legacy reference formats.

- Keep the verified state CRC across reloads and avoid publishing sync-index/cache metadata from deferred reader statistics, preventing synchronous SD writes under the reader render lock. Simulator reader-loop monitoring now reports stalls even below an earlier boot maximum.

- Read-only catalog decoding checks the exact buffered record end without rewinding the file, reducing SD operations while preserving checksums and append recovery.

- Sequential catalog joins reuse the proven position of their retained reader, avoiding redundant SD seeks while preserving checked fallback after other probes.

- Saved-library queries reuse their settled page instead of keeping a second maximum-sized page, leaving more internal memory for constrained readers after networking.

- Large library refreshes avoid rereading stored data between decoding steps, without another heap buffer.

- PSRAM readers keep short-lived native inspection and delivery metadata out of internal packet memory; constrained readers retain their existing allocation policy.

- Catalog joins reuse a validated reference across repeated aliases and follow either feed direction, reducing SD reads without changing publication files.

- Signed emulator gates wait on the existing shared key lease without polling windows that let later gates repeatedly overtake them.
- Boot reads an RTC-only UTC calendar without substituting retained system time; display readers keep the preferred system clock and missing RTC hardware cannot establish RTC provenance.

- Constrained Home screens release storage for widgets excluded by their existing profile, preserving contiguous heap after refresh without changing enabled widgets.

- Retained catalog reads share their bounded payload window across the compact index and row, preserving both checksums while avoiding a duplicate SD prefetch and seek.

- Switching Library pages or cancelling a pending query clears its old result without reporting a storage failure; genuine query failures remain errors.

- Copied synthetic loaded tours restore capture permission only after origin and identity validation, and reject existing targets.

- A validated lookup with no server binding keeps the local capture pending without reporting a transport error; malformed and uncertain replies remain errors.

- Interrupted emulator cases retain an explicit failed result instead of inheriting the preceding case during cleanup.

- Saved catalog queries reuse idle path storage for buffered metadata reads, reducing small SD operations without another allocation.

- Catalog refresh narrows validated numeric lookup brackets for gapped IDs, avoiding a full index search after each near miss.

- Emulator qualification shares the upstream identity lease and records the runner bytes actually executed when another worker updates the shared checkout.

- Emulator refresh timing includes early recovery before the selection marker, preventing an understated end-to-end result.
- Native Library retains touch paging controls, black digits in gray placeholders, and complete titles inside their text slots.
- Compact widget/status typography stays separate from native screen sizing; wrapped download explanations leave room for their actions.
- Integration CI installs the retained host dependencies and uses platform-appropriate dead-code linker flags, while keeping strict visual and memory checks.


- Signed emulator gates detect concurrent copies of the same network identity and replay interrupted attempts from fresh state.

- Native simulator profiles no longer require the physical-only network-control HAL header.

- Refresh inventories local match-journal routes once per stable worker phase, avoiding repeated missing-file recovery while retaining complete binding checks.

- Native refresh and stack-budget checks use the current borrowed-scratch API and memory helper include path.

- Shuffled catalog metadata probes a validated numeric-position hint before binary search, reducing inventory seeks without using row aliases as identity.

- Unchanged catalog payload comparisons reuse bounded read prefetch without rewriting published bytes.

- Home omits cached statistics, personal, award and dust payloads when those widgets are already excluded by the selected build profile.

- Home allocates the layout editor workspace only for an explicit edit, with safe failure and retry.

- Empty native history no longer retains a 5.5 KiB decoding buffer; nonempty history admits one buffer for its read-only walk and releases it at the end.

- Emulator gates record numeric heap watermarks at screen transitions and stop live refreshes beyond the 30-minute ceiling.
- Catalog Full and fast delta refreshes reuse only clean, fully consumed connections within an unchanged ownership/trust session. Errors and ownership changes close TLS before releasing borrowed trust. Numeric phase ledgers include connection and handshake counts.
- Constrained readers preserve foreground heap headroom while restoring the framebuffer after refresh, including heaps with separate free regions.
- Home keeps native-history and directory-scan scratch out of its warm allocation and uses a separate bounded path record, reducing contiguous memory required after networking. Small S3 workspaces retain PSRAM allocation instead of consuming internal packet memory.
- Home and Library short touch or Confirm activations run fast delta refresh. Hold for one second for Full refresh. First sync, older baselines and required repair offer Back / Full refresh with Back selected.
- Counted book labels use “book” for one item across Home, Library, Series and refresh progress.
- Reduce Library memory on X3 by releasing scan buffers after use and keeping saved-library restore within a smaller allocation.
- Emulator gates wait for host CPU headroom before control operations, keeping oversubscribed hosts from exhausting control deadlines while retaining the guest-time and heap limits.

- Device clocks apply the configured UTC offset to synchronized system time, and catalog pagination keeps unknown totals open while more rows remain.

- Library releases its cached presentation beneath Book detail and restores the same navigation on return, reducing the foreground peak on X3.

- Refresh catalog reads coalesce small fields using existing scratch memory while preserving exact record boundaries and checksums.

- Refresh workers reuse generation-scoped catalog readers, removing repeated SD opens and payload-header reads while retaining per-row integrity checks.

- Synthetic emulator gates verify consistent numeric catalog totals and page sizes before using an existing fixture.

- Library queries budget ranking storage for the visible page and avoid a remote-row buffer in local lists; catalogs above 10,000 books remain queryable within the storage limit.

- Covered Home and Library screens release regenerable widget/query workspaces before opening a child, preserving the page and navigation while giving X3 enough room for Book detail.

- Emulator stall diagnostics retain executable exception PCs and numeric causes while discarding data registers and fault addresses.

- X3 initializes persistent network control before lending framebuffer memory, so long-lived tasks cannot split the block needed to restore the display.

- Local-file refresh inspection has a budgeted 8 KiB internal worker stack, preventing a pre-request stack overflow; inspection proof storage is retained only for the local scan.

- Catalog payload encoding coalesces small field writes into existing 512-byte scratch blocks without changing on-card bytes or publication barriers.

- Ordered inventory joins check the next exact compact reference before binary search, reducing small SD reads while preserving sparse and reordered lookup.

- Catalog work no longer retains an unused 2 KiB memo buffer or the completed archive setup owner; read-only sweep phases reuse their existing buffers.

- Emulator gates enforce refresh guest-time budgets and can reuse a validated isolated 10,020-book synthetic shape without reseeding it.

- Catalog inventory lookup borrows idle journal scratch to preserve metadata, avoiding a retained duplicate metadata row on X3.

- Refresh reuses its catalog and binding workspaces during local-copy checks, avoiding a second large allocation on X3 while preserving standalone downloads.

- Inventory and metadata checkpoints share one serialized worker buffer while retaining separate durable cursors and the existing publication order.

- Compact catalog indexes keep only reference scratch during refresh; legacy records and Library summaries reserve their larger codec buffer when needed.

- Emulator stall probes select each CPU explicitly, so dual-core diagnostics report both execution locations.

- Storage free-space checks maintain FAT cluster counts instead of repeatedly scanning the card.

- Emulator checks preserve process exit status and fixed control-failure diagnostics before cleanup without retaining private console or register contents.

- Emulator refresh checks retain the main-loop completion result when the progress screen clears between samples or the next scheduled sync starts.

- Queued TCP packets release Wi-Fi receive buffers immediately, so a missing packet can still arrive during long Tailscale refreshes.

- Emulator gates retain externally interrupted attempts and retry the affected scenario from fresh state, preserving valid independent results without retrying firmware failures.

- Full refresh reports completed local-copy checks between catalog passes, so large libraries do not appear stalled at 83%.

- Long Library refreshes stay awake through background publication and teardown, then resume the configured idle-sleep timeout.

- Tailscale keeps relay routing until direct discovery proves the return path, and restores the relay when a direct path goes silent.

- Tailscale renews a silent established tunnel after unanswered data instead of waiting for its keys to expire.

- Emulator gates wait for other tests using the same signed-in identity, reject externally interrupted runs, and stop before upgrading an interrupted baseline.

- Tailscale path discovery and direct-to-relay roaming preserve valid sessions; only traffic requests initiate new sessions.

- Emulator Pro setup wakes initial USB sleep without waiting on a stopped guest clock.

- Sync response bodies allow bounded direct-to-relay recovery without widening connection/header deadlines or accepting incomplete responses.

- Refresh bounds the internal Wi-Fi transmit queue while retaining its receive window and radio capabilities.

- X3 keeps bounded radio queues while refresh uses the released framebuffer for catalog work.

- Long Tailscale jobs can establish a later connection after relay reconnect or key renewal while preserving the initial startup deadline.

- Browse on a text-only Home page now opens the on-device catalog through the existing route.

- Emulator acceptance verifies Library and Book detail navigation, retained post-upgrade refresh, coherent progress, real synthetic server traffic and private copied-state isolation.

- Long series and author display labels keep valid UTF-8 and show truncation without stopping refresh or changing group identity.

- Tailscale refresh no longer waits for a persistent control task to exit before connecting; Pro returns control-session memory between finite jobs.

- Anthologies with more than eight authors no longer stop catalog refresh; their display summary marks omitted names.

- X3 releases cached Home data while refresh borrows its display memory, then restores the saved page after network teardown.

- Catalog refresh reuses row storage and allocates native delivery buffers only while those phases need them; Pro metadata uses PSRAM.

- Canceled refresh responses close cleanly without misreporting intentional navigation as a transport failure.

- Retire stopped Tailscale sessions on Pro so canceled refreshes can finish navigation.

- Home allocates position-decoding scratch only for saved records and reuses a bounded buffer that grows with validated data.

- HTTP catalog reads preserve their streaming chunk size without placing a 2 KiB buffer on the small sync-worker stack.

- Opening refresh progress preserves its running background job; queued navigation waits for teardown without repeatedly dispatching the requesting screen.

- Failed sign-ins distinguish wrong credentials, an unreachable server and other HTTP replies, without exposing private server details.

- Upgrade notice headings reserve their measured line height, preventing overlap with the following explanation.

- Failed or cancelled TCP setup no longer retains a TLS method allocation and pins the sync TLS arena.

- First-time upgrade and sync authority creation no longer reports missing current records as publication errors; damaged existing records still fail validation.

- Large Library refreshes store compact records and reuse unchanged payloads, reducing SD writes while preserving durable page resume and the prior published catalog.
- Refresh screens distinguish step counters from overall progress, omit uncalibrated time estimates, keep one Back control, and explain how memory-pause recovery works.
- UI boundary checks no longer misclassify qualified calls and local initializers; Settings translation identifiers stay in the composition root.

- Library refresh resumes durable pages after interruptions while keeping the prior complete catalog available. Start over resumes a valid stage and bypasses a quarantined one.
- Memory recovery shows Preparing before one saved warm restart, then pauses cleanly if memory is still unavailable. Refresh screens show saved-book counters, named steps and a smoothed estimate with progress that never moves backwards; touch screens omit button hints.

- Library Sync reserves catalog and TLS workspaces before connecting on every reader, reports memory shortages with Retry, and keeps the saved catalog available.
- Large catalog refreshes avoid full-row binary-search reads and support up to 20,000 streamed books without a whole-library RAM buffer.

- Settings lists only real destinations; Previous restart appears only when a saved restart report exists, and onboarding/confirmation screens are never menu items.
- The X3 simulator Home preview now supplies the same saved-book fixture data as Pro and checks that Continue Reading, Shelf and Browse load through the real C3 widget loader.

- BookSync uses one cancelable 30-second Tailscale startup window and keeps private connection and storage values out of logs.
- S3 transfers keep copy workspaces in PSRAM and report local memory failures distinctly from server connection failures.
- Home, Library and Settings use the 0.11 native text and row spacing; Home cards fit their content, touch pagers omit button hints, and Device settings uses full-width rows without the old subtitle or crowded action buttons.

- BookSync restores older MAC-obfuscated BookOrbit sign-ins, activates the imported service when no choice was saved, and reports import outcomes without credential details.
- Home uses larger native text, paged cards, a visible Settings button, the reader clock, and touch swipes. Touch screens omit button hints; button-device hints are centred.
- Settings uses full-row physical touch targets with paging instead of shrinking rows.

### Added

- Experimental Kindle tooling now answers the BASIC Library contract, exports real daemon fixtures, retains reading-progress intents across reconnects, and builds paired offline install bundles with a private Tailscale supervisor. Device acceptance and the plugin pairing QR action remain pending.

- Kindle host tooling gains a basic private-socket daemon for saved sync sign-in, catalog browsing/search, book details and verified EPUB downloads, with a device-bound encrypted vault and SOCKS5/TLS transport. Physical Kindle and KOReader UI integration remain pending.

- Kindle foundation work now has a host-only POSIX storage port, durable local IPC receipts, fault tests, and a service portability audit. No Kindle device support or firmware behavior changes are introduced.
- Optional numeric refresh ledgers separate network, storage and phase work without retaining account or book data.


- Add a fail-closed BookSync 0.12 emulator gate with copied-state upgrade, refresh, screen and settings-stress evidence.

- BookSync supports manual native server account sign-in, saved-session checking and refresh, expiry and retry through its Library adapter. Passwords are transient; sessions use the existing credential store. Back rejects late results. Phone approval awaits a supported issuer contract.
- Normal BookSync sync refreshes remote progress for every saved, matched book. Newer remote percentages appear in Library and Continue reading; remote 100% or finished state marks the book finished locally without moving its reading position.

- Reset BookSync settings restores Home widgets/options and reminders together, with confirmation, retry and failure states. Native reading/device preferences, PIN, files, original upgrade records, unsent changes, sign-ins, Wi-Fi and pairing are preserved.

- BookSync Settings offers Saved changes, capacity warnings, reconciliation status and an older-software warning on X4 Pro, Classic and X3. Counts come from validated journals, review uses the existing sync owner, and full queues keep unconfirmed work and access to saved books.
- Add a complete C5 host-suite command covering all Recovery and Index tests and their build/font contracts.

- BookSync Settings adds restart reports, recovery export and one-start basic settings, plus optional getting started and Home-only upgrade news. Reports stay local and exclude sign-in secrets; saved reading and settings remain intact.

- BookSync gains a local restart-report service with five-report retention, redacted card export, deletion and durable getting-started checkpoints.
- BookSync Settings adds compact, viewport-paged About diagnostics with unavailable fields hidden and privacy-confirmed support export, plus a direct Screen calibration entry.

- Simulator navigation coverage verifies Home → Settings → Wi-Fi and Private connection on all three BookSync profiles.

- BookSync Settings offers Wi-Fi, private-network pairing and relay-region screens with keyboard entry, explicit credential saving, manual approval checks and safe Back/cancel behavior.

- BookSync Connections has a bounded service contract for Wi-Fi, private pairing and relay choices; retired screens reject late commands and results.
- BookSync adds owned device controls, a settings code, card/USB ownership screens, saved-font selection and reader dictionary tools. TXT search runs in bounded steps, preserves the reading place on cancel and opens exact matches; unsupported formats explain their limitation.
- New X4 Home layouts start with the approved Home, Library and Stats pages; existing saved layouts remain unchanged. Library plugins can provide named smart scopes and optional Word definitions and book origins.
- BookSync Updates checks the Preview feed, verifies downloads for this reader, installs with visible progress, and reports the next boot. Compatible signed previous versions can be selected without removing saved books. X4 Pro, Classic and X3 use the owned Settings flow.

- BookSync adds owned device controls, a settings code, card/USB ownership screens, saved-font selection and reader dictionary tools. TXT search runs in bounded steps, preserves the reading place on cancel and opens exact matches; unsupported formats explain their limitation.
- BookSync Settings adds restart reports, recovery export and one-start basic settings, plus optional getting started and Home-only upgrade news. Reports stay local and exclude sign-in secrets; saved reading and settings remain intact.

- BookSync gains a local restart-report service with five-report retention, redacted card export, deletion and durable getting-started checkpoints.
- Library can remove a saved book while retaining its reading sidecars, protect open or replacing files, and restore the held copy with Undo.

- Library can save reading status for an arbitrary catalog book, with journaled native position ordering, held Undo and stale-choice protection.

- Library can explicitly download a saved remote catalog EPUB using the shared verified transfer worker, with cancellation, resumable link errors and an offline path lookup for the completed copy.
- BookSync Library Details keeps the caller’s page and book focus, shows saved offline metadata, and opens verified local files. Book actions use the shared verified download worker, journaled reading status with Undo, and protected local-copy removal.

- BookSync sync checks verified local EPUB copies for same-edition updates while reading is closed. Replacement keeps native progress, bookmarks, highlights and settings at the original path, with offline rollback recovery after interruption.
- BookSync Library sync runs on its network worker after choosing the service and saving credentials, with Wi-Fi, manual Sync and bounded periodic triggers. It retains the saved catalog offline and scopes new native statistics, annotations and state to their original account. Remote positions are retained pending reader integration; finish delivery remains disabled pending its native intent and apply ports.

### Changed

- Storage uses the shared READY / NEEDS ATTENTION status captions and decimal free/total GB sizes. Missing, unreadable and nearly full cards need attention.
- SD language installation shares repeated translation-key prefixes in firmware while preserving existing language files and cached translations.
- BookSync C4 provides a compact owned Settings hub on X3 within its firmware reserve; S3 profiles retain the full native Settings escape. This C3 scope choice awaits maintainer acceptance.
- BookSync 0.12 keeps native Settings on S3 and native web Settings on every profile. Moving the remaining controls into BookSync Settings is planned for a later release. Native About, calibration and frontlight schedule/time entries share the BookSync screens.

- SD language installation shares repeated translation-key prefixes and derives metadata hashes only when opening/installing languages, reducing firmware tables while preserving existing files, exact key validation and cached translations.
- Language metadata uses compact flash records and shares identical English text, keeping the complete Settings, recovery and Updates vocabulary within the C3 firmware reserve without changing saved language caches.

- SD language installation shares repeated translation-key prefixes and derives metadata hashes only when opening/installing languages, reducing firmware tables while preserving existing files, exact key validation and cached translations.
- Storage uses the shared READY / NEEDS ATTENTION status captions and decimal free/total GB sizes. Missing, unreadable and nearly full cards need attention.
- BookSync omits retired native plugin web delivery, OPDS web APIs and unused theme UI from firmware; old theme choices fall back to Lyra while local plugin capture and sleep artwork remain available.
- Phone sign-in is removed for 0.12; sign in on the reader with username and password.

- BookSync Home builds a profile-specific widget registry: X3 retains Continue reading, Book list and Browse within the unchanged firmware reserve; X4 keeps the approved compact widget set. The Home editor offers only built widgets.

### Security

- Tailscale approval links, keys and raw control-plane payloads are excluded from serial and retained diagnostic logs. Earlier retained log contents are discarded.

### Fixed

- Recover firmware update headroom by storing native Inter UI glyph metrics losslessly, preserving every glyph and rendered pixel.

- Library sync errors retain saved-catalog context and check age, use one focus marker, and match the server-failure wording. Sync-widget Retry uses the shared secondary-action typography.

- C3 navigation keys cancel a network wait while its framebuffer is parked, then apply once to the same screen after safe network drain.

- Library sync reports an unreachable server separately from a server that is busy or starting up. The first failed request stops the run; Retry starts a new attempt without silent automatic retries.

- Book details synthetic jacket text keeps whole words at a readable minimum size inside its border.
- Home widget placement uses focused move/size, Done and Back controls instead of key-mapping prose. Back is the initial choice; movement is applied only by pressing its control.

- Home specimen captures keep Sync now focused and use the correct Recently added total.

- Library file-choice button size labels use the bold face for readable action text.

- Library file-choice button size labels and number keys use the bold face for readable action text.

- Library file-choice size labels and number keys use the bold face; All links retain heavier action ink.
- Series count entry uses focused buttons for Back, Review and count adjustments; canceling queued work defaults to Back.

- Library and Series Back actions, file-choice size labels and number keys use the bold face; All links retain heavier action ink.

- Grouped Series selected headings use square focus corners.

- BookSync outlined and filled action labels share the heavier ink weight on every profile; compact pills retain readable label stems.

- Pro primary action labels use heavier ink for better contrast.

- Library dialog regression captures retain background and foreground focus checks across shared layout variants.

- Library downloads keep their own progress without leaving Home normal sync stuck as running.

- Combined Library sync preserves connection-health probes, Home sync feedback and the Settings Updates entry alongside About and Calibration.
- Book details preview artwork keeps the complete jacket title inside its border.

- Book details reuse Library transfer commands, expose bounded metadata paging and distinguish missing files from native reader open failures.
- Library download dialogs hide the inactive list’s focus marker; Series reading totals align with the other counters.

- Library download dialogs restore their gray offset shadows; Series action labels, queue captions and long-preview rows align with the approved specimens, and grouped Library headings retain sufficient bold ink.

- BookSync Library and Series verification keeps native cover dependencies behind host seams and enforces the isolated UI boundaries.
- Keep valid saved account sessions readable after restart while rejecting undecodable credentials and unvalidated session envelopes.

- Reject unreadable saved credentials instead of displaying or retaining binary password data; re-enter the affected login.

- Account host validation uses registered test commands for standalone and fixture-driven programs, and reports known conditional coverage without hiding new skips or failures.

- Connections keyboard labels use the shared heavier key-label ink.

- Private pairing retains its large, unobscured low-error-correction QR, with a readable sign-in caption below the tile and clear of Check.

- Saved Wi-Fi joins allow the same 15-second association window as manual joins.

- On PSRAM-equipped readers, Tailscale software packets and socket receive buffers preserve the internal RAM needed by Wi-Fi during Library refresh.
- Settings code entry uses a focused keypad on button devices; Back returns without editing a digit, and navigation never changes the code.

- Simulator Controls captures wait for the current focus render before reading the framebuffer.
- Settings-code recovery puts the deletion steps above Back and offers the optional USB-drive note only on Pro.

- Forgot settings code explains SD-card recovery using /settings-code.bin, preserving books, progress and sign-ins; existing codes migrate safely and damaged code files keep settings locked.
- Display settings hide unsupported sunlight fading fix on X4 Pro and X4 Classic; X3 retains it.

- Preserve sleep charging-overlay regression coverage alongside BookSync's deferred sleep requests.
- Sleep preview artwork keeps its small embedded captions crisp on solid backing instead of dithering through the lettering.

- X4 Pro and Classic prepare Cover sleep artwork when opening a book, then use only that saved artwork at sleep, with the native default when it is missing or damaged; X3 keeps native sleep.
- BookSync Library sync stops after a rejected sign-in, asks for sign-in again, and backs off for one minute after server throttling. Further books and phases share the same stop condition. Rejected credentials stay blocked across restart until they change.


- BookSync outlined and filled action labels share the heavier ink weight on every profile; compact pills, keyboard labels and plain Back actions retain readable label stems.

- Pro primary action labels use heavier ink for better contrast.

- BookSync widgets share public focus geometry without depending on private native components; typography inputs are covered by the complete boundary and host checks.
- Account sign-in validation runs the complete host suite, including saved-credential and device-index integrations.
- Keep Home focus/page-navigation regression fixtures and Continue/Recommended pixel oracles aligned with the approved default layout.

- Match Reading goal, Finish forecast and Reading streak numeral sizes, and retain the Reading buddy owl’s full outline and feature strokes.

- Run UI, server and isolated include contracts with Home’s complete host validation.
- BookSync download dialogs show selection only in the foreground; X4 Series reading counters use the approved spacing. The starter Home simulator fixture supplies its known six-hour sync result when composed with a Sync tile.

- BookSync widgets share public focus geometry without depending on private native components; typography inputs are covered by the complete boundary and host checks.
- Include Index, native-cover, layout and file-publication contracts in Home’s complete host validation, alongside caption and packed-font checks.

- BookSync keeps its existing pixels and glyph coverage while storing built-in font metrics more compactly to recover firmware reserve.
- Series preview and review labels preserve the approved “Size unknown” wording.


- Keep Word’s lookup touch area on its attribution row without saved context, and keep Buddy metadata clear of its saved-age footer.

- Run every Home widget host test through one command and keep Retry and Glyph geometry checks aligned with the approved layouts.

- Keep Home saved-age and Finish captions, Buddy metadata and Quick control labels complete and legible after native font migration.

- BookSync small captions retain legible stems and crossbars at native pixel sizes; Home clock digits use native 34px semibold glyphs.
- Series download cards restore the approved heading inset and saved-state helper size; count dialog icons align with their headings and review destinations align to the right.

- BookSync Series keeps its approved centered X3 actions alongside other screens’ left-aligned actions; Library and Home keep their own approved error wording.

- BookSync Library pagination remains compatible with combined integration boundary checks without changing displayed counts.

- BookSync’s saved-index host checks build against Library’s native-cover composition without linking device drivers or the EPUB parser.

- BookSync Series uses regular count-entry digits and medium-weight grouped book captions, while retaining bold row titles and queue totals.

- BookSync list-row titles use bold on every profile; shared role weights retain bold action labels, exact semibold widget labels and regular Word terms.
- Retain the complete header Back control across all saved-change and settings-reset states on each device profile.

- BookSync uses less font flash without changing its rendered glyphs, and matches Classic action strokes and rounded focus rings to the approved designs.
- BookSync Library and Series use the approved icons, synthetic artwork, light-gray modal dimming, centered actions and Cancel focus; canceled queue rows remain plain.

- BookSync Library and Series align their content, focus outlines and row spacing with the approved screens after the shared typography update.
- Account paragraphs retain the approved wrapping on wider X3 canvases, keeping status rows and actions at their intended positions.

- Account screens follow the shared typography's title/body/action margins and correct the docked keyboard divider and button-keyboard focus offsets.
- BookSync saved-change and reset screens use the shared heading/body/action spacing, the intended button focus surrounds, and native gray queue separators.
- Fix recovery dependencies in the host Library index test.

- Keep recovery and read-only Storage compiler stack-frame checks active on X3.
- Card transfer keeps the outlined “Please wait” header bold while controls are paused.

- Pairing uses a full-size sign-in QR panel with readable labeling and no tiny raw URL.
- Device Settings exposes Wi-Fi and Private connection on every reader, including X3, while preserving settings-code protection and the X3 native-settings boundary.

- BookSync Connections follows the shared body-weight role when measuring and drawing the name-entry instruction.
- Simulator card-transfer captures preserve the initial Cancel focus before navigating to Start transfer.

- BookSync list-row titles use bold on every profile; shared role weights retain bold action labels, exact semibold widget labels and regular Word terms.
- Recovery controls use the shared Classic stroke and focus geometry.

- BookSync X3 primary actions retain their arrow prefix while a list row or keyboard cell has focus; PIN and search keys use the approved rounded focus ring.

- BookSync uses less font flash without changing its rendered glyphs, and matches Classic action strokes and rounded focus rings to the approved designs.
- Recovery screens share the approved title/body/action spacing, preserve the Classic summary wording, and use the specified button outlines and light-gray row rules.

- BookSync Connections shows readable relay-region names and keeps pairing actions beside a compact, scannable approval QR.

- BookSync Connections shows readable relay-region names and keeps scannable pairing codes and links within the intended action spacing.

- BookSync Connections aligns keyboard footer labels and button-keyboard focus rings with the mockup.

- BookSync Connections uses the shared typography flow for consistent caption, title, body and control spacing.
- BookSync device controls restore specimen focus, code placeholders, calibration previews and card-font choices.

- BookSync device, security, card and reader controls use the shared heading and spacing layout; dictionary definitions open with Back to book focused.
- Keep Home widget state sentences on one readable subtitle line, separate saved-age labels from year totals, and restore Classic Dust and expanded-year contours.

- Keep Home widget rendering independent of native translation and styling headers, use backend-neutral named-list interfaces, and restore isolated Library/cover worker host builds.

- Preserve the approved outlined battery header icon, bold Moon and Year-ago units, semibold Lists captions and bold Achievements denominator.

- Match Home widget unit sizes, chart captions, provenance, quote/calendar artwork, Buddy message legibility and Light state copy to their approved specimens.

- Align Home achievement captions and glyph metadata with their specimens; use shared semibold and regular widget roles for labels, values, excerpts and Home status time.

- BookSync list-row titles use bold on every profile; shared role weights retain bold action labels, exact semibold widget labels and regular Word terms.
- Align Classic Light’s no-frontlight copy to its specimen and bind composed streak dots to the approved seven-day sample. Home focus uses the shared Classic outline geometry.

- BookSync uses less font flash without changing its rendered glyphs, and matches Classic action strokes and rounded focus rings to the approved designs.
- Sync and reader controls share the approved circular refresh artwork at both icon sizes.

- Keep Library’s free-space caption on one line beside its approved-length storage track.

- Saved ages keep Battery estimates, Light controls and Moon forecasts in their ready rows, and Year ago keeps its complete age caption.

- Keep the complete saved-age caption visible on Clock and render the approximation sign at native caption size.

- Align Home statistics, route groups and expanded battery details with the approved card geometry. Saved age no longer displaces provenance or chart baselines; the X3 editor keeps its specimen footer height.

- Stack Home widget parity on the shared typography roles, retain text fitting and cover replay, and restore Dust’s approved refresh icon. The earlier chevron deviation is withdrawn.
- BookSync update download, install and previous-version progress values use the approved large bold size.

- BookSync update workers retain their strict compiler stack-frame checks on X3 builds.

- BookSync list-row titles use bold on every profile; shared role weights retain bold action labels, exact semibold widget labels and regular Word terms.
- BookSync font coverage checks now include the minus sign used by device controls when stacking update support.

- BookSync uses less font flash without changing its rendered glyphs, and matches Classic action strokes and rounded focus rings to the approved designs.
- Update screens use shared title/body/action spacing and retain visible progress and paused controls with the shared typography.

- Keep the full BookSync page indicator visible and cover numbers crisp with native gray or a clean monochrome halo.

- BookSync shares corrected title and sans metrics, dotted lowercase i glyphs, dialog and action spacing, and light-grey missing-cover placeholders across its screens.
- BookSync Series retains compact three-group browsing and count-unknown saved membership, and shows the complete refresh-before-downloading warning on X3.

- BookSync Library uses four-level gray for cover thumbnails, with small-size tone tuning and readable title captions.

- BookSync Library preserves cover proportions and filters cached dithering before final-size rendering; grayscale cached covers retain midtones.

- BookSync Library uses cached native covers or titled serif placeholders, clean numbered row thumbnails, aligned Back/title baselines and known author page totals.
- Missing book titles and hash identifiers use the neutral “Untitled” label.

- BookSync Library publishes synced server-wide author, series and collection totals and verified linked-copy counts, retaining saved totals offline. Primary-series groups show honest partial labels.

- BookSync Library shows an explicit empty shelf for a complete zero result and omits unverified collection counts. Simulator checks exercise Back from every Library state.
- BookSync Series and its grouped Library entry show known clock and battery values in the approved status strip without inventing unknown values.
- BookSync Series keeps Review/Start actions outlined, keeps the ordinary Review action visible for invalid counts, uses compact file-choice rows, and aligns error/Retry spacing with the approved screens.
- Account screens use button navigation hints on Classic/X3, the approved manual keyboard grid, and the approved expiration copy. Busy-state review captures wait for the live signing-in screen.

- Signed-in Library accounts show Sync and Catalog as available when the server adapter supports them, while preserving separate connector authorization.
- Failed recovery exports now open the read-only Storage screen. Back keeps the original failed report and Try again remains available. Storage also opens from Settings.

- Exported recovery reports stay out of the saved-book catalog.

- A panic restart returns to Home without reopening the failing reader/font path or replacing reading with a crash overlay. The saved book target is preserved, and restart reports open from Settings.
- BookSync Connections focuses Turn on and Done on private-connection status screens and keeps X3 primary actions marked while navigating network and relay lists.

- BookSync Connections restores inline Classic/X3 keyboard grids, places approval status above phone sign-in, and uses the approved X3 network recovery messages.

- BookSync Connections keeps the sign-in QR while approval is pending on all readers and restores the Pro touch keyboard’s square dock, delete and confirm keys.

- BookSync Connections detects captive portals through the configured Library server without third-party probes.

- Simulator touch injections retain their hold duration for settings-code recovery checks.

- BookSync device controls restore the approved calibration spacing, PIN cells, instruction box and numbered X3 settings label, no-light and card-reader explanations, the paused USB header badge, search keyboard placement, and chapter/page search destinations.

- BookSync Home offers device Settings and Sync now on X4 Pro, X4 Classic and X3, with visible sync progress and results.
- User-started Wi-Fi selection, clock sync, downloads and file transfers hold typed network service leases across nested screens. Foreground C3 Wi-Fi retains the display with small radio buffers; reading still refuses networking.
- BookSync Reminders and Rest your eyes use separated headings, readable two-line rows, branded Back navigation and rounded actions on X4 Pro.
- BookSync service choice uses the approved getting-started context and keeps touch rows free of button focus outlines.

- BookSync Home matches the approved page labels and markers, keeps widget failure reasons readable beside Retry, and uses separator rows and prose navigation in the text editor. Recommended keeps its complete title on both X4 profiles. Parity fixtures now exercise the requested widgets and unsaved states.

- This week now shows the rolling seven days ending today. Graphical Home covers retain quiet four-level grayscale through the shared Library image pipeline, preserving small cover lettering.

- Preserve histogram bar heights when displaying saved age instead of compressing the data chart.

- Align Pages read’s divider and second column with the approved grid, and bound Library’s expanded divider to its count/caption group.

- Reserve Quick controls’ heading space for saved age so stale controls keep their full size.

- Separate Light’s saved-age caption from its meter, retain the literal approved unsupported reason, and exercise Classic empty/off specimens independently of hardware absence.

- Keep finish-forecast attribution inline and reserve the complete measured-pace suffix using rendered glyph advances.

- Draw continuous histogram and monthly chart baselines across zero, unknown, and inter-bar slots.

- Capture each approved overview with its own first page selected while testing real paging separately.

- Use button navigation hints on button-only Home overview footers.

- Restore the inset Retry button border on highlight, device, sync, and time widgets.

- Light retains saved age with a device-unavailable reason, names its zero-percent off state, and has focused Classic parity captures.

- Highlight attribution keeps one Saved highlight label and an inline Open book link, with saved chapter metadata only when it exists.

- The parity gallery captures all six Classic smart-scope states and all three Classic composed pages instead of leaving those comparisons unavailable.

- Home uses the compact battery gauge, approved control symbol and inline Word lookup caption. Stale Battery, Sync, Clock, Buddy and Streak retain their original provenance and chart evidence alongside the saved age.

- Small Home covers retain grayscale until the final-size area filter and quiet quantizer; capture fixtures preserve the approved cover lettering instead of pre-dithering it.

- Widget Retry targets, wrapped state reasons and saved-age captions share an inset that keeps their ink and borders inside the card.

- Classic Home widgets use one rounded outer focus style across capability profiles; read-only specimens retain their approved exception.

- Every Home widget shares the complete source-off and source/device-unavailable explanations.

- Home simulator specimens use the pinned approved widget samples, including exact heatmap evidence, quoted text and illustrative moon/glyph values; production providers remain independent of capture data.

- This week now shows the rolling seven days ending today, retaining bar geometry when stale and scaling weekday labels with expanded charts. Read-only statistics cards keep selection outlines for Retry states. Graphical Home covers retain quiet four-level grayscale through the shared Library image pipeline, preserving small cover lettering.

- BookSync Home matches the approved page labels and markers, keeps widget failure reasons readable beside Retry, and scales the X3 text editor to the approved spacing, separator rows and prose navigation. Recommended keeps its complete title on both X4 profiles. Parity fixtures now exercise the requested widgets and unsaved states.

- BookSync widget text retains complete ascenders and descenders in large titles, values and wrapped messages on Pro, Classic and the retained X3 text paths. Shared font metrics place text inside its existing clip instead of cutting letter bottoms.

- Home captions retain small letter strokes and correct fallback glyphs, stale Continue reading keeps its cover, and overview pages retain their clock, battery and navigation hints. Monthly charts outline past months and fill the current month; year charts use the compact dot style.

- BookSync Home separates editor controls from the placement grid and gives touch page actions two readable rows. Compact widgets use the existing compact BookSync text faces; Library keeps local counts useful before catalog data arrives, publishes card capacity outside rendering, names unavailable storage, and retains complete storage captions. Removal asks for confirmation with Keep focused first; Word of the day now paints its word instead of a Browse fallback.
- BookSync installation and previous-version selection show a percentage and progress bar; installation, return and restart display paused controls instead of Back navigation.

- Back to book opens the saved reader ahead of optional Home notices. Update child screens release their session and revalidate on return; a press from Installing cannot dismiss a newly reported result.

- BookSync Home offers full device Settings and Sync now on X4 Pro, X4 Classic and X3, with visible sync progress and results.
- User-started Wi-Fi selection, clock sync, downloads and file transfers hold typed network service leases across nested screens. Foreground C3 Wi-Fi retains the display with small radio buffers; reading still refuses networking.
- BookSync Reminders and Rest your eyes use separated headings, readable two-line rows, branded Back navigation and rounded actions on X4 Pro.
- BookSync service choice uses the approved getting-started context and keeps touch rows free of button focus outlines.
- Failed recovery exports now open the read-only Storage screen. Back keeps the original failed report and Try again remains available. Storage also opens from Settings.

- Exported recovery reports stay out of the saved-book catalog.

- A panic restart returns to Home without reopening the failing reader/font path or replacing reading with a crash overlay. The saved book target is preserved, and restart reports open from Settings.
- BookSync update downloads authenticate the complete feed and staged image, retain validated downloads for later installation, and drain their existing worker on cancellation. The owned Settings screens use these verified results.

- BookSync update prerequisites validate signed board/layout metadata and read back the inactive firmware slot before boot selection. Return requires an exact signed compatibility authorization; the owned update flow displays the verified results.

- BookSync update preflight distinguishes a missing trust root and rechecks staged bytes before confirmation and installation. The service and hardware port feed the owned update screens.

- BookSync Library uses its approved plain ‹ Back header link beside the page title.
- BookSync’s main-size Lists widget keeps the complete book-count caption visible inside the card.

- BookSync account simulator checks no longer require an undeclared Pillow installation.
- BookSync Library restores large page-title headers, screen-specific footer labels and the approved square message actions while retaining rounded filter chips.

- BookSync Home retains an independently saved account best-streak record when native history is unavailable.

- BookSync Home keeps every installed widget reachable in Add through Classic button focus and Pro touch scrolling.
- BookSync account, sign-in, upgrade and service-choice screens now share branded headers, separated rows, regular body text and correctly placed actions; manual sign-in actions are stacked, and waiting no longer shows a QR or link.
- BookSync Continue reading uses the approved compact X4 hero, a focused Resume action and distinct missing/off/unsupported/stale/error states. Estimates stay unknown until saved provider evidence exists. X3 retains its text presentation.
- BookSync Library matches the compact cover, count-tile, grouped-list and download layouts, preserves saved-list titles, and checks production text geometry on all three simulator profiles.

- BookSync captures reader progress before a bounded sleep drain even with plugins disabled, retires stale sleep presentation ownership on return, and preserves native sleep screens while new artwork awaits approval.
- BookSync stats cards no longer reduce sibling shelves to too few books when a Home page contains many summaries; the combined C3 row budget stays bounded.

- BookSync keeps the saved best-streak value visible alongside its stale age, and distinguishes an unknown best from zero.

- BookSync Series and its Library entry now use the approved compact layout, shared navigation controls, readable download sizes, and non-overlapping member and download rows on X4 Pro, X4 Classic and X3.
- BookSync Series keeps secondary actions outlined and restores its screen-specific footer labels while account screens retain their approved footer.
- BookSync Series uses its approved plain Back link and outlined download-preview actions without changing FK account chrome.

- BookSync Home widgets no longer pulls the retired native Settings screen graph into button images; X3 uses a bounded Settings entry and X4 keeps its spatial editor. Physical symbol guards reject regressions.

### Added
- Add independent compact Home viewport regression checks for approved X4 card sizes, native bezel bounds, custom grids and X3 retention.

- BookSync sync transport streams bounded lifecycle requests and complete replies, protects annotation deletion evidence across chunks, and retains uncertain finish writes for reconciliation.

- BookSync retains previously trusted server certificates for verified sync connections, scoped to their saved host and refreshed after changes or removal.

- BookSync prepares live native annotation capture and projection with exact EPUB source anchors, scoped producer ownership and power-cut replay; worker activation follows separately.

- BookSync prepares restart-safe native annotation projection with exact scoped identities, preserving unrelated bookmarks, highlights and deletion queues; live sync scheduling follows separately.
- BookSync Home adds the compact Gathering dust card on X4 Pro and Classic, with verified local eligibility, cached covers, Open and Next, and explicit missing or unknown-date states.

- BookSync can publish verified local acquisitions that have no observed opening through Library, with restart-safe Next selection and explicit unknown file age; native reader history stays unchanged. The Gathering dust UI follows separately.

- BookSync retains annotation application identities and durable per-row results across restart, advancing frozen sync batches only after acknowledgement; live native mapping and scheduling follow separately.

- BookSync can project a saved native reading day from a year ago through Library, retaining unknown coverage and exact book identity without changing reader history.
- BookSync Home adds compact saved-account Achievements on X4 Pro and Classic, with explicit unknown dates and progress, stale evidence and account isolation; X3 keeps the widget disabled.

- BookSync can retain authorized account achievement summaries for offline Home presentation, preserving unknown, off and unsupported data without deriving awards from native reading.
- BookSync can observe a first local acquisition after verified publication and durable linking, and verify the saved source in bounded closed-file steps for later Home projections.

- BookSync Home adds compact account Reading goal and measured Finish forecast cards on X4 Pro and Classic, with explicit missing evidence and automatic clock/date freshness.
- BookSync Home adds the approved main and optional detailed Battery cards on X4 Pro and Classic, keeping unproven discharge estimates explicitly unknown.

- BookSync Home adds compact When you read and Reading records widgets on X4 Pro and Classic, with local-hour history and explicit per-record source availability.
- BookSync Home shows a compact daily saved highlight on X4 Pro and Classic, with an explicit Open book action and independent source/error states.

- BookSync Home adds compact Clock/date and approximate Moon phase widgets on X4 Pro and Classic, with independent empty, off, unsupported, stale and oversized-data presentations; X3 keeps these widgets disabled.
- BookSync can publish daily native saved highlights through Library without changing original clipping files; incomplete, scoped and oversized captures stay explicit.
- BookSync Home adds the compact current-book Next stop route on X4 Pro and Classic, with honest unknown pace and a scrolling widget chooser.

- BookSync prepares a bounded current-book chapter route from the native reader’s TOC and measured timing, preserving unknown pace and retiring old-book observations.
- BookSync retains opaque native bookmark identities and deletion versions, preserves unrelated clipping rows during closed-file projection, and durably spools complete annotation replies before application; live annotation scheduling follows separately.
- BookSync Home adds the approved Glyph of the day on X4 using the actual built-in serif face and an established local date; unsupported fonts never appear as replacement samples.
- BookSync adds the compact Sync now Home widget on X4, using the neutral Sync action and explicit connection/freshness states; it never substitutes catalog Refresh.
- BookSync Home adds Quick controls and X4 Pro Light tiles with checked native values, explicit control targets and isolated unavailable states.

- BookSync Home adds Word of the day on X4 Pro and Classic from exact saved lookups, with an existing native dictionary action and no extra history writer.

- BookSync prepares a bounded daily word from native saved lookup captures without copying history into another store or writing lookup results twice.
- BookSync gains shared branded headers with bold Back capsules, two-sided choice/version footers, separator rows, sections and rounded action layouts for X4 Pro, X4 Classic and X3 presentations.
- BookSync Book list uses the approved compact nine-preset previews and top-right All counts on X4; the saved-source list keeps paging, Back and unavailable actions offline. X3 retains its text Home.
- BookSync retains device-scoped native battery measurements for measured reading/standby estimates, preserving unknown intervals and interrupted writes. The Home card follows separately.
- BookSync Home adds the approved static Reading buddy on X4 Pro and Classic using proven reading time on this reader, with explicit missing and known-zero states.
- BookSync Home adds approved Discover and Recommended for you cards with independent saved-source states, Another, and source-scoped All navigation on X4 Pro and Classic. New cards remain off on X3.

- BookSync Home adds approved compact Library and Lists cards on X4 Pro and Classic, with main/optional sizes, explicit saved-data states and approved Library navigation.


- BookSync publishes timezone-aware clock and date values only after live or retained clock provenance is known; a persisted expiry floor cannot produce a Home clock.
- BookSync adds compact Series pages and exact next-1–10 download review on X4 Pro touch, X4 Classic buttons and X3, with offline/Back behavior, frozen file choices and restart-safe account-scoped queues through Library.
- BookSync Home adds compact Today and Pages read summaries on X4 Pro and Classic, keeping native/account time separate and counting timed page visits rather than unique printed pages. X3 remains unchanged.
- BookSync Home adds Year in reading and Monthly reading on X4 Pro and Classic, including the optional larger year heatmap and explicit unknown dates. X3 remains unchanged.
- BookSync Home adds compact This week and Reading streak summaries on X4 Pro and Classic, with explicit missing/off/stale/error states and unchanged X3 availability.
- BookSync exposes checked battery and frontlight values and queues native Wi-Fi, night and rotation controls through Library; stale commands cannot change newer device state.
- BookSync adds Settings → Reminders with local bedtime and eye-rest editors, explicit Save/Back controls, and unknown-clock or storage recovery states on Pro, Classic and X3.

- BookSync can read saved native word lookups through a bounded capture seam, preserving full Unicode lookup targets and reporting missing, partial, changed or oversized sources without altering reader history. The Home Word widget follows separately.

- BookSync adds the approved compact Library and scoped/grouped lists on touch, buttons and X3 text, with explicit offline download consent, cached file choices, cancel/resume states and Back restoration. The live catalog/download facade remains a separate integration.

- BookSync prepares bounded Book list previews for all nine presets, preserving saved ordering/counts and year/account evidence; new compact widget presentation remains a separate increment.

- BookSync adds shared position conflict, reset, override and decline policy with durable account/edition isolation and stale-answer rejection; late consent uses the existing one-draw reading exception. Live transport and reader presentation remain deferred.
- BookSync adds account-isolated authenticated catalog transport behind Library, with bounded response spooling and rejection of incomplete or revoked responses; automatic sync scheduling follows separately.
- BookSync preserves immutable account- and source-bound native observations for live sync, with independent source identities and restart-safe match/statistics evidence; worker scheduling follows separately.
- BookSync retains immutable state/progress captures and applies closed-book replies with account, source, manual-status and override checks; native reading places stay unchanged, and automatic scheduling follows separately.
- BookSync presents local bedtime and eye-rest sheets through a one-use reminder gate, preserving the current page and saving position before explicit Sleep. Held keys, page turns and gestures cannot select Sleep.

- BookSync admits verified updates only at Home after reading, activation recovery and network/display ownership are clear; local boot receipts prove completion or interruption, and previous-version returns require current durable-state compatibility proof. The installer remains offline with fake ports.
- BookSync Home can create, name and reorder pages on X4 Pro touch and Classic buttons with revision checks and atomic saves. The Pro naming keyboard stays docked at the bottom; X3 page editing remains disabled.
- BookSync distinguishes live synchronized, accepted RTC and validated deep-sleep time from a stale persisted expiry floor, so bedtime scheduling can wait for a known clock.
- BookSync journals finish, status and rating intents behind confirmed outgoing position delivery, preserving uncertain results and restart-safe Undo; new recovery presentations and live delivery remain off.
- BookSync adds the approved account states and manual/phone sign-in presentations on X4 Pro, Classic and X3, with masked transient input, explicit Check and closed-form epoch guards; the offline adapter continues to report account sign-in as unsupported.
- BookSync adds bounded local bedtime and eye-rest scheduling, durable claims and snoozes, and validated atomic reminder storage behind Library; approved presentation follows in a separate R1 slice.

- BookSync selects saved personal reading records with stable provider precedence and deterministic picks, and projects local/account reading statistics with explicit coverage and overlap-safe Today watermarks.
- BookSync Home supports snapped widget movement, supported-size cycling and cancelable carry/drop on X4 Pro touch and Classic buttons, saved as one revision-checked atomic edit.
- BookSync adds the approved three-profile library-service picker with epoch-scoped selection and a secret-free account projection. Setup navigation integration remains deferred.
- BookSync checkpoints reading-progress delivery and fetch through its single sync owner, retaining uncertain outcomes and raw locators across restarts; fake-server coverage leaves position decisions and reader movement to the next slice.
- BookSync prepares verified in-place copy updates, deferring open books, retaining the old EPUB for rollback and preserving native reading, annotation and sidecar state across interrupted replacement. Live scheduling remains deferred.
- BookSync prepares account- and artwork-revision-scoped cover references after paint, with bounded JPEG thumbnails and quiet completion for closed views; live catalog screens remain deferred.

- BookSync captures bounded timestamped reading-page history and checkpoints stats batches through its sole sync owner, retaining explicit coverage gaps and reconciling uncertain uploads without counting reading time twice; live delivery remains deferred.
- BookSync Home supports local add/remove/reset widget edits on X4 Pro and Classic, with revision checks and atomic saves. X3 provides the approved Home widgets list in Settings, with safe remove/reset choices and storage/no-space recovery.
- BookSync checkpoints read/unread/finished state and ratings through its single sync owner, preserving uncertain deliveries, explicit clears and deferred native writeback across restarts; validated against a fake server.
- BookSync prepares verified same-path downloads with explicit Resume after interruption, progress and Cancel, space checks, and quiet completion for departed views; live download screens remain deferred.
- BookSync checkpoints bounded highlight, note and bookmark exchanges under its sole sync owner, retains pending deletions through restart and defers remote application until the book closes; validated against a durable fake server.
- BookSync adds bounded offline filter, counted facet, series and grouping projections, with explicit unsupported results when saved metadata cannot answer a query.

- BookSync activates retained credentials, Wi-Fi and Tailnet identity with recoverable checkpoints, preserves native reader and legacy files, and records a once-only pending upgrade notice through Library. The approved once-only Welcome to BookSync 0.12 notice waits for Home; Now dispatches neutral sync, while Later and Back dismiss it.

- BookSync streams server catalog and manifest records with fixed memory bounds, rejects incomplete or revoked responses, and preserves the prior offline index after interrupted refreshes.
- BookSync commits account-scoped catalog generations only after complete refreshes, coalesces refresh requests under one network lease, and keeps closed Home views quiet after cancellation or late completion.
- BookSync checkpoints verified local-to-server book matches under its sole sync owner, preserving native captures and reconciling uncertain results after restart; validated against a fake server with account and edition isolation.
- BookSync Home hosts Continue reading, Shelf and Browse widgets from one bounded offline batch, with independent failure cards and touch, button and X3 text presentations.
- BookSync audits legacy Tailnet identity in place without rewriting NVS or regenerating keys; incomplete, unknown and corrupt state remains untouched for later upgrade recovery. Activation uses the retained upgrade checkpoint.
- BookSync prepares read-only import of legacy sync, acquisition and Wi-Fi credentials, retaining originals and unresolved formats across repeated boots; activation uses the retained upgrade checkpoint.
- BookSync separates product versions from source provenance, preserves legacy bridge upgrades, and selects device-specific Stable, RC and Preview candidates while excluding test artifacts.

- BookSync preserves shared Home layouts and device-class overrides across interrupted saves, retaining unknown widgets and damaged layouts while falling back safely.
- BookSync allows one sync owner at a time, preserves offline work across owner changes, and checkpoints uncertain phase delivery for safe reconciliation; validated with a toy adapter only.
- BookSync account workers isolate account, sync and acquisition logins, reject stale account epochs, erase captured secrets and clear account sessions locally on sign-out while preserving independently configured connector logins; adapters report unavailable permissions and attestation requirements explicitly.
- BookSync ports signed update feed parsing and release trust verification, with offline tests that reject corrupt or wrong-device images. Live feed checks and installation remain deferred.

- BookSync CI records per-device image, static-memory, partition and symbol baselines with informational deltas, and gates offline reader capture/restart plus network admission in every simulator.

- BookSync streams the local SD catalog into recoverable generations and publishes bounded offline Library windows, with native reading capture provenance and invalidation.

- BookSync locally journals reader opens, page/source anchors, native reading time and sessions, highlights and bookmarks without changing native saves or sending network requests.
- BookSync presentation tickets settle once, reject stale account epochs, and retire without canceling durable work; reading stays quiet except for approved live position consent.
- BookSync bounds network, TLS, catalog, cover and worker lifetimes, defers work when the largest internal RAM block is too small, and safely leases the C3 display outside reading. Eligible S3 data uses PSRAM first; flash/NVS workers retain internal RAM stacks.

- BookSync durable lifecycle journal preserves offline work and phase checkpoints across restarts, blocks unsafe writes at capacity, and never evicts unacknowledged entries.
- BookSync separates canonical book identities from account-scoped aliases and preserves native EPUB/XTC anchors across reflow and reopen.

- BookSync atomic SD publication keeps a complete prior file available after interrupted writes, full cards and read-only recovery.
- BookSync owned Tailnet transport with preserved pairing identity, DNS/core-lock protection, and service leases that refuse connection while reading.

- BookSync CI builds three device and three simulator profiles, runs retained host and offline reader smoke tests, and enforces the shared 128 KiB application reserve without publishing releases.
- BookSync synthetic legacy SD/NVS fixtures and preserved-reader host/simulator regression baselines for migration work.
- BookSync firmware boundary guards, a complete source-role inventory, and offline Library/adapter contracts for the upcoming owned interface. Reader behavior remains unchanged.

### Changed

- BookSync retires native account/sync settings, progress/stats/clipping uploads, plugin event delivery and sleep-time networking. Local reader saves and capture, Wi-Fi and ordinary USB file transfer remain available.
- BookSync now owns cold boot and Home with a minimal offline shell that opens the last local book and receives reader Back. Native Home/catalog entry routes and Home theme renderers are removed from device builds; reader, list and sleep styling are retained.

### Fixed

- BookSync preserves unrecognized Home widget IDs during rendering and editing, including IDs that share an installed widget’s name prefix.

- BookSync projects valid Home layouts without requiring a device-class override group.
- Upgrading cannot format unsupported NVS or generate fallback Tailnet keys. Forgotten imported logins, Wi-Fi credentials and dismissed upgrade notices cannot revive through automatic legacy or backup recovery.
- BookSync reliably notifies Library views when their first query snapshot is published.

- BookSync firmware CI reuses cached PlatformIO packages across configuration changes and retries package installation after transient release-download failures.

### Added

- A compact A year ago Home card on X4 Pro and X4 Classic, showing captured historical reading with explicit unknown and saved states.

## [v2.0.0] - 2026-11-24

### Added

- Support BOOX Picco and EEGO Reader A4 with touch, frontlight controls, and USB Drive support. Picco also supports its slide switch and tilt page turns.
- Connect a reader to a computer running a compatible version of Inky to sync reading progress over USB. Reading stats and clippings can also sync using the computer’s internet connection.
- Sync a selected EPUB’s progress or XTC’s reading stats from Library or File Browser. Sync Books under File Transfer covers the entire SD card. Both folder and whole-card sync include XTC stats, and compatible servers batch folder requests.
- Use `Sync Reading Stats` or `Sync Clippings` to sync those independently of reading progress. After the initial catch-up, stats uploads send only changed books. Clippings sync both ways across local EPUBs.
- Configure the sync server type and custom authentication headers. Compatible servers can receive ISBN, ASIN, and series metadata when sharing is enabled.
- Track active reading time by local day and see today’s total and a 7-day average under This Device. CrossPoint Sync can combine daily reading and streaks from multiple devices while keeping local totals separate.
- Browse OPDS 2 JSON catalogs, groups, facets, descriptions, and indirect EPUB links alongside Atom feeds. OAuth and LCP fulfillment are outside the supported subset (CrossPoint #3629).
- Preview scrollable OPDS book descriptions before downloading and discover searches through linked OpenSearch descriptions. Search can use Basic authentication when requested, with credentials withheld from the initial request.
- Set each OPDS server’s download folder and optionally use its filenames to match reading progress across devices. Downloads fall back to the chosen filename format when the option is off or the server supplies an unsafe or missing name.
- Enable SD card plugins in `Settings > System` and open Plugins from Home. Plugins support browser interfaces, on-device catalogs, sign-in, and download folders. The optional Plugin Hub discovers, installs, and updates compatible plugins. Hold Confirm or long-press an installed plugin to open its uninstall prompt (CrossPoint #4100).
- Install and edit interface language packs from SD. Missing strings fall back to English. Browser editors and release downloads use a versioned English template and compatibility catalog.
- Download Azerbaijani, Bosnian, Bulgarian, Indonesian, Norwegian Bokmål, and Persian for the interface. Only English is built in.
- Install, update, or remove EPUB hyphenation packs. English is built in, and affected book layouts rebuild after a pack changes.
- On your first upgrade to v2.0.0, What’s New explains how to install interface languages and hyphenation packs. It also shows where to enable SD card plugins and sync reading stats and clippings with CrossPoint Sync. Reopen the screen from `Settings > System > Release Notes`.
- On ESP32-S3 readers, install static OpenType fonts from SD or the web uploader, including CFF fonts with .otf or .ttf extensions. EPUBs can also use embedded publisher fonts, including Adobe-obfuscated fonts, through `Off`, `Ignore Body Font`, and `All Text` modes. Variable fonts and collections remain unsupported (CrossPoint #3646, #3717).
- Render EPUB drop caps, borders, shading, fieldsets that span pages, preserved whitespace, and more CSS selectors. Scalable fonts support mixed sizes within a line, and X3/X4 scale their loaded bitmap fonts for larger publisher text (CrossPoint #3891).
- Choose grayscale or black-and-white EPUB images independently of text smoothing, globally or per book. EPUBs also display non-interlaced GIFs, using the first frame of an animation. The web uploader can keep embedded fonts when optimizing an EPUB.
- Choose Normal, Dark, or Darker text with smooth edges and add ruled lines in three shades to EPUB and plain-text books. EEGO has a two-tone text option.
- Adjust word spacing from −4 to +4 and character spacing from −5 to +5, with live previews in Reader settings and the in-book Font menu. When `All Text` is set for Publisher Fonts, the font name is displayed as the reader Font Family.
- Drag EPUB text selection handles on touch devices and use the floating Look Up and Clip toolbar.
- StarDict dictionaries can be read directly from compressed files with a matching uncompressed index, including alternate spellings and long definitions.
- Open chapter selection from a shortcut, Quick Action, or touch gesture in EPUB and XTC. See the current chapter in the button reader menu and X4 Pro drawer, jump to a percentage in XTC/XTCH, and quickly see finished EPUBs and XTCs by their checkmarked icons in the File Browser.
- Set text size and choose Icon + %, Icon Only, or % Only for each status bar. Hide either reader bar while keeping its slots, or center its items in one row with a separator. Chapter Progress Percentage is available for either bar on-device and in web settings.
- Calibrate screen edges in `Settings > Display > Screen Calibration` to keep content clear of the bezel. Calibration stays with the device when changing SD cards.
- Use Home/Reader shortcuts on touch devices, assign separate long-press actions to the front Left and Right buttons, and assign Rotate Page 180° to more buttons and chords. Existing shared long-press assignments carry over.
- Option to toggle menu navigation to the old legacy mode vs. the new directional mode.
- On supported devices, adjust Tilt Sensitivity or use either tilt direction to advance one page.
- Swipe left on File Browser, Library, or bookmark rows to reveal Delete. The reader asks before removing an item (adapted from CrossPoint #3712).
- Use a UI Fallback Font for missing menu and dialog characters, independently of the reading font.
- Layer a transparent sleep image over the current book cover with Cover Overlay (CrossPoint #3770).
- See hardware, display, firmware, FreeInk SDK revision, storage, and memory details in About. Export local support JSON with selected diagnostics and preferences. Optional EPUB overrides are anonymized, and identifiers, credentials, and reading history are excluded.
- Choose whether holding a word opens its definition, saves a clipping, or shows the action toolbar. Dictionary lookup tries other installed dictionaries when the selected one has no match (#966).

### Changed

- `Settings > System > KOReader Sync` is now `Sync Server`. Reading Stats and Clippings are opt-in under `What to Sync` and require server support.
- English is the only built-in interface language. Download other languages through Language settings. On PSRAM-equipped devices with small factory data partitions, including X4 Pro, language and hyphenation packs can use an SD cache without repartitioning.
- Battery display is now set per status bar and carries over the old Hide Battery % preference.
- Page buttons act on press when they have no long-press action. The reader’s long-press threshold is now 600 ms (down from 700 ms).
- Home appears with fewer refreshes after wake, closing a book, or leaving a menu. Cover grids use less temporary memory and refresh once after missing covers are prepared. Home, Library, and sleep screens avoid unnecessary reading-progress cache writes (adapted from CrossPoint #3848).
- Large EPUBs index, open, and resume faster through fewer SD reads, larger writes, quicker stylesheet and font preparation, and smaller chapter-cache directories. CJK books benefit from faster SD-font preparation. Percentage jumps skip preceding-chapter scans, and S3 defaults to Incremental indexing while honoring saved choices.
- EPUB layout reuses CSS and font data and uses less temporary memory for parsing, line breaks, and chapter anchors. X3/X4 read fewer glyphs from SD, S3 can prepare upcoming text while idle, and TXT indexing releases its scratch memory when done (CrossPoint #3948, #4040, #4118, #4126).
- Decode monochrome covers, boot images, and sleep images faster. Lyra Carousel can reuse one cover decode for both background thumbnails. EPUB pages without text skip text smoothing, and display-sized optimized images skip a redundant copy. PSRAM devices can decode JPEGs and PNGs without temporary SD extraction when memory permits.
- Save EPUB progress with fewer SD writes. Periodic reading-stat checkpoints run after five minutes of active reading and wait for a one-second pause after page input and rendering. Session-end, sleep, and restart saves still run.
- Move OPDS Browser into File Transfer. Refresh Calibre upload progress every four seconds and reserve two WebSocket connections for File Transfer.
- Use clearer web dialogs, dropdowns, and upload feedback. Plugin files skip redundant transfers through ETags, and plugin automation waits until a job starts to allocate job storage (CrossPoint #3984, #4090, #4193, adapted from CrossPoint #4085 and #4288).
- Make dictionary lookups quicker, move definition pagination to the bottom right, and add a close button on touch devices. Use side-by-side number pads in landscape and consistent labels for covers, time sync, shortcuts, and loading.
- Reduce font lookup and kerning memory use and validate TTFs faster. Tuned firmware builds omit unused Arduino, Bluetooth, and Zigbee components (adapted from serialx and CrossPoint #3831, #3838, #3857).
- Reopen EPUBs with many chapters faster by reading cached chapter offsets together.

### Fixed

- Fix an occasional reboot when putting an X3 or X4 to sleep with plugins enabled (#973).
- Index EPUBs faster when many table-of-contents entries point to the same chapter file or chapter files are stored out of reading order.
- Credit EPUB and XTC reading to the correct local day across midnight. Preserve live stats if a save fails, retry updates after SD errors, and finish pending saves before sleep, reader restart, or USB Drive handoff.
- Preserve unreadable stats and offer to restore them from a verified backup. Keep daily, manual, and clockless backups separate and prune numbered backups in the correct order beyond 999.
- Sync EPUB positions more accurately in bare body text, nested markup, deep chapters, and the first chapter. Use the configured Document Matching method and each book’s render-mode cache, accept percentage-only positions, and skip uploads when a position cannot be mapped. Return to the original Library or File Browser view after context-menu sync (CrossPoint #3923 and #4472, CrossInk #853).
- Keep highlights tied to the original EPUB passage after changing font, spacing, orientation, or layout, including tight line spacing. Sync stable source positions, upgrade verifiable older clippings, and preserve nearby text and ruled lines (#893, #931).
- Preserve words split across styles at high character spacing and keep authored hyphens in partial EPUB clippings (#968).
- Use less temporary memory when assembling EPUB clippings, with no change to saved text.
- Preserve clippings and bookmarks across failed loads and interrupted rewrites. Open long bookmark lists with less memory and recover missing book titles and authors after moving EPUBs to Read (#892, #945).
- Keep publisher CSS working in low memory. Preserve spacing in long paragraphs, center chapter ornaments and image-only paragraphs as intended, align grouped headings and subtitles, and honor hidden section breaks (CrossPoint #3875 and #4032, CrossInk #856 and #940).
- Fix EPUB drop caps with nested spans or mixed-case selectors and keep words intact as text returns to full width. Honor body text size, align fallback glyphs, and draw image-backed dividers (adapted from CrossPoint #4173, and CrossInk #962).
- Keep words intact across EPUB text chunks and nested quotes or headings, with the latter adapted from yassine-cc (CrossInk #844 and #886). Wrap at dashes without splitting dash runs (adapted from Phạm Bình An, CrossPoint #3883) and render thin, hair, and other Unicode spaces without missing-character boxes.
- Match TrueType, OpenType, and SD-font measurements to the drawn text and preserve CrossPoint’s normal word spacing on import. Honor more publisher heading sizes within the SD-font memory budget and avoid repeated reads when indexing mixed-size text. Affected EPUB layouts rebuild automatically (CrossPoint #3985 and #4431, the latter adapted from gkaindl, and CrossInk #952 and #954).
- Keep the selected SD font after temporary load failures, retry font downloads by touch or button, and report incomplete lists. Damaged glyphs display as blanks with a reinstall warning. Builds without a custom font host download from GitHub Releases (CrossPoint #4091 and #4101, CrossInk #855).
- Include more currency and letterlike symbols, the minus sign, and combining accents in generated Latin-ext SD fonts (Stefan VanBuren, CrossPoint #3801, and CrossPoint #4358).
- Prevent page-turn crashes while EPUB chapters load or at the end of a book. Open EPUB Contents at the current subchapter, resolve links to chapters with duplicate filenames, and keep protected EPUBs readable after moving or renaming (adapted from CrossPoint #3946, #4472).
- Keep EPUB images detailed in Dark Mode and on redraw. Preserve pale artwork, inline PNGs, and text edges on illustrated pages, and use portrait dimensions in the web uploader. Retry image sizing with a lower-memory fallback, discard failed image cache writes, and regenerate affected progressive JPEG covers (YACP 4bfcfb4, CrossPoint #3918, and CrossInk #907).
- Fit and crop custom sleep BMPs correctly, including small images on X3, and preserve detail when scaling large sleep and boot images. The sleep shuffle picks up new files after SD or USB copies and cycles through the entire set without immediate repeats, including across sleep and restart (adapted from CrossPoint #4185 for CrossInk #925).
- Preserve Dark Mode in Page Overlay sleep and suppress the extra shortcut it could trigger. Clear retained sleep images when X3 wakes without a Quick Resume frame, limit Sunlight Fading Fix to supported X3/X4 panels, and fall back to a full refresh on SSD2677 Sticky displays when previous-frame memory is unavailable.
- Avoid an X4 Pro startup crash after KOReader sync and stabilize X4 battery readings across page turns (#904, #938).
- Restore bottom-edge Home swipes outside books, allow page-turn taps near reader screen edges, and carry a touch selection onto the next page when a held finger drifts slightly. Add a touch Select button to the Nearby File Transfer folder picker (#850).
- Recognize French contractions and distinguish dictionary words or alternate spellings that share long prefixes. Honor page-turn power shortcuts in definitions and keep book text clear of button hints.
- Keep reader previews usable in landscape and on touch devices, measure top margins from the header, and keep settings clear of the version footer.
- Show Sleeping and slow-open Loading feedback, keep the reader awake for slow OPDS download results, and prevent redraw races during Calibre naming, OPDS navigation, and settings popups.
- Keep device and web settings in sync for Cover Grid availability and show complete web shortcut lists. Confirm Reset TTF Defaults and report save failures. Ask before setting a sleep cover from the image viewer and show complete translated prompts (CrossPoint #3994, #4097).
- Keep system resource folders out of Library regardless of name casing while retaining ordinary TXT and Markdown books.
- Make large and interrupted book, font, and WebDAV transfers more reliable. Resume or restart safely, use less memory during HTTPS and OPDS downloads, and restore the X3/X4 catalog position after completion or cancellation. OPDS releases partial catalogs on errors and explains authentication, cross-origin, server, and connection failures (adapted from FreeInk SDK #154 and #155 via CrossPoint #4167, and CrossPoint #3872).
- Connect to TLS 1.3 servers using SHA-384 certificate signatures.
- Keep File Transfer responsive when uploads or browser requests stall or fail. Remove incomplete uploads, preserve files after failed WebDAV replacements, report failed copies and web settings saves, and route captive-portal probes without intercepting WebDAV writes (CrossPoint #4472).
- Keep web dialogs open when a selection drag ends outside them, keep font notifications visible while scrolling, and normalize accented filenames on upload and duplicate checks (adapted from CrossPoint #3931, #3961, #3984).
- Retry saved Wi-Fi after scanning, and show clear Forget and Cancel choices on button devices.
- Keep multibyte network names and masked password previews intact (CrossPoint #4079, #4106).
- Keep Nearby and firmware transfers responsive during storage checks and let USB waits yield to other tasks. Preserve serial screenshots and pre-crash logs, including after low-power USB interruptions (CrossPoint #3737).
- Hide tilt controls when the sensor cannot support page turning or fails its startup check, while keeping saved preferences (CrossPoint 8fc2b66 and #4078).
- Make EPUB highlight handles easier to grab and keep them following your finger across lines during e-ink refreshes, including when you lift to look up or clip the selection.
- Reduce repeated SD card reads when indexing EPUBs with ruled lines and a custom reader font.
- Dither EPUB illustrations only after resizing, with separate output for Gray and B&W (including Night Mode).
- Readest and other plugins can send several queued reading sessions on one sleep instead of one per sleep.
- Preserve existing books, fonts, settings, and reading positions when SD saves or transfers are interrupted. Keep USB Drive mounted while the computer sleeps and finish pending writes before ejecting.
- Explain SD card startup errors and show how to reconnect the card or check its filesystem.
- Make reading progress sync more reliable on large SD libraries. Reuse saved book paths to avoid repeatedly scanning the card.
- Keep large EPUB drop caps sharp by drawing them at their intended size.
- Show the Back button hint while viewing EPUB footnotes on button-only readers.
- Releasing Power after starting Picco no longer selects a menu item on the first screen.

## [v1.6.1] - 2026-10-03

### Added

- Assign a physical-button-only Home/Reader shortcut that returns from nested reader menus directly to the open book, and otherwise returns Home.
- Turn reading stats tracking on or off for the whole device or individual EPUB and XTC books, while keeping saved history and Time Left estimates.
- Assign separate short-press and long-press actions to the Left/Up and Right/Down side buttons; existing side-button layouts migrate to matching individual actions.
- Assign a side-button shortcut to flip the reading screen 180°, alongside clockwise and counterclockwise turns.
- TTF font support on ESP32-S3 devices. Whole-point sizes from 8pt to 22pt will be automatically available.
- Library replaces Recent Books with a searchable book list, and adds various book metadata sort options.
- Assign Library to power, long-press, button-chord, Home-button, or Quick Actions shortcuts to open the book list directly.
- Customize the top and bottom reader status bars separately, including item positions and progress bars, in EPUB, TXT, and XTC books. Each bar can be previewed where it appears while reading.
- Assign actions to upward and downward slides along either screen edge on touch devices.
- View a selected book's reading stats from its Library or File Browser action menu.
- Reset a book's reader settings from the in-reader Settings tab.
- View chapter pages and book progress in the X4 Pro frontlight drawer while reading.
- Add a Cover Grid Home theme on devices with PSRAM, showing the current book and six recently opened books.
- Show small EPUB images within the surrounding text line instead of separating them from the paragraph.
- Sort web portal files by name or size, browse folder images from the preview, and control file dialogs with Enter and Escape.
- OPDS catalogs show category book counts and clearer folder names.
- EPUB headings and whole text blocks can use different font sizes with built-in scalable fonts and TTF fonts on ESP32-S3 devices.
- Add a Display toggle to swap Library and File Browser on the Minimal and Dashboard home screens.
- Choose Clock, Date, Battery, or Empty for the left, center, and right of the Display status bar; dates are also available in reader status bars and follow the selected date format.

### Changed

- Set Power short-press and long-press to Sleep, Wake, or Sleep/Wake separately; holding Power can always wake the device. Chord shortcuts and the home button can also now sleep the device.
- Brightness and warmth gestures now respond while you drag, with longer swipes allowing finer one-point adjustments.
- Text drawing resolves clipping and screen rotation once per glyph, reducing work when painting menus and book pages.
- Library reuses its index on return visits and after waking from sleep, and refreshes after file changes instead of scanning the card every time.
- Home reads saved EPUB progress and chapter metadata without opening or indexing the book, and stops saved-item checks after the first file.
- Optional EPUB background work yields immediately when rendering is busy, keeping input polling responsive.
- SD-card fonts share identical character lookup tables across styles, reducing memory use and repeated card reads.
- EPUB reader menus now share five tabs across devices. X3, X4, and X4 Classic gain live font and margin previews, Reading Stats, and in-book transfer options.
- The on-screen keyboard now uses wider outlined keys with clearer spacing on touch and button devices.
- Long status titles shorten faster when they do not fit the screen.
- Leaving an EPUB or TXT reader releases rebuildable font buffers for other screens.
- Global reader spacing and margin controls now show a live text preview on touch and button devices; the font preview also includes the Latin sample text.
- Font previews now separate the sample text from the font name with a horizontal line.
- Menu buttons now follow the device layout: Left/Right switch tabs and Up/Down select rows in reader menus and global settings.
- The KOReader Sync progress choice now shows remote and local progress as clear cards with large percentages, progress bars, and an "Ahead" marker on the further position.
- Saving unchanged reading statistics and session state avoids unnecessary SD card writes.
- Large secure downloads reuse their receive buffer to reduce repeated allocations.
- The web portal uses less firmware space when the pinned esbuild minifier is available.
- Built-in fonts use less firmware space while preserving their supported characters, ligatures, kerning, and rendered appearance.
- SD-card reads keep filesystem metadata cached separately from book and font data to reduce repeated card access.
- Repeated EPUB progress saves avoid rewriting identical positions and Home percentages.
- Restoring a position in a long EPUB chapter reads its page lookup table in small batches.
- Library searches skip reading completion history for books that do not match the search.
- Library scans count the books found so far and can be cancelled with Back or a tap, keeping the previous Library. A card with more books than the Library can hold now says so instead of reporting a generic failure.
- Library keeps book metadata as each EPUB is read, so a cancelled or interrupted scan resumes where it stopped instead of starting over.

### Fixed

- Touch keyboards keep up with faster typing by polling during screen updates and avoiding extra key-highlight redraws.
- File Transfer choices no longer appear preselected when opened on a touch device.
- EPUB paragraphs now inherit first-line indentation from HTML and body styles while retaining paragraph-level overrides.
- Saved clipping lists now show a scrollbar when more clippings are available below the visible rows.
- EPUB Safe Mode no longer pins inherited fonts and page layout as personal book settings.
- The X4 Pro Home button now steps back through dictionary lookup, chapter selection, and nested settings instead of jumping to Home.
- OPDS downloads now use the first listed author for filename templates when a catalog also lists translators or other contributors.
- Retain the CSS spacing supplied by empty inline spans.
- Improve stability when connecting to Wi-Fi for update checks and KOReader authentication on X4 Pro.
- Crash reports now identify the primary CPU core, show task names when available, preserve both cores' backtraces, and include the firmware ELF hash needed to decode them.
- Release clipping index memory after closing a book or clearing its clippings.
- Keep clipped text, exported excerpts, and chapter titles on complete characters when shortened.
- Keep clipping-selection button hints from covering book text.
- Changing a reader font with incremental indexing now returns after the current reading position is ready, instead of waiting for the whole chapter to be re-indexed.
- Release builds use the pinned PlatformIO core during nested ESP-IDF configuration.
- Adding the sleep moon to the last screen no longer flashes white in night mode.
- Waking the reader skips the intermediate loading icon refresh.
- Screenshot folder names keep complete non-English characters when shortened.
- Longer power-on instructions wrap on the finished update screen.
- Sticky now records periodic heap and PSRAM statistics over its ROM logging path.
- RTL EPUBs use reading-order swipe and tap directions.
- Korean text keeps natural syllable spacing when justified and wraps by word.
- Footnote choices can be selected directly on the reading page, with a list fallback for links without a visible target.
- Changing global font or page layout settings from the pull-down panel on touch devices now updates the open book when it inherits those settings.
- KOReader authentication now rejects unexpectedly large server responses to avoid crashes.
- EPUBs rewritten with alternate XML namespace prefixes now open normally instead of jumping straight to End of Book.
- Global font previews load all letters and punctuation in the Latin sample instead of showing missing-character diamonds.
- Touch keyboard key hit-testing no longer waits for a screen refresh on devices with TTF support.
- Touch keyboards show consistent brief key feedback while keeping fast typing responsive.
- Server connection errors during manual stats uploads no longer appear as Wi-Fi failures.
- Folder progress sync follows the global Smart or Ask setting and rebuilds missing book metadata instead of silently skipping saved progress.
- Skip a failed book during folder sync and continue with the remaining books, with failed books counted in the summary.
- Carousel Home screen reuses cached cover artwork after reading and prepares other positions only when viewed, while keeping progress, reading time, and menu choices current.
- Sleep entry skips unnecessary pauses. PSRAM devices show independent sleep screens before saving reader progress, and Direct grayscale images skip an unused decode.
- Renaming books in the web portal preserves reading progress, stats, bookmarks, clippings, reader settings, and cached content.
- Side-button Orientation Aware, optional keyboard layouts, and the XTC reader's touchscreen and reading stats settings now show toggle switches instead of Yes/No or On/Off labels.
- In-book setting choices now open with the current value highlighted and visible, including fonts and font sizes.
- Changing the Home theme or UI scale through the frontlight drawer no longer leaves overlapping covers or stale controls.
- Fix filename-based KOReader sync failing at split-chapter boundaries in optimized EPUBs that already contain sync mapping data.
- Quick Resume wakes without a full-screen clearing flash when the saved page can be restored.
- Discard stale SD-card cache contents after a failed read to prevent incorrect reads or later writes.
- Back and Home can cancel an active HTTP book or font upload and remove its incomplete file.
- BMP images with extended headers now use the correct palette colors, and incomplete palettes are rejected.
- Touch gestures remain responsive while File Transfer is serving requests.
- Closing a settings submenu restores its row and scroll position.
- The image viewer redraws correctly after menus and the frontlight panel close.
- Previous-page and chapter shortcuts do nothing when already at the beginning of an EPUB or XTC book.
- Reader shortcuts and the frontlight panel save the current reading position before flows that can restart the device.
- Short upscaled images are cached after decoding instead of being repeatedly decoded on refresh.
- OPDS asks before replacing books, validates completed downloads, checks available space, and preserves the old book if a transfer or replacement fails.
- Holding Power to wake from sleep no longer also opens Quick Actions or runs a reader shortcut.
- Recently opened Library books appear without waiting for a full scan, and books with saved history remain in the recent list.
- USB Drive restarts preserve the frontlight state.
- German date-setting labels are translated.
- EPUB metadata indexing uses bounded scratch memory for books with very large chapter counts.
- OPDS pagination returns to the parent catalog correctly, and rename dialogs keep file extensions outside the initial selection.
- Correct X3 battery capacity calibration when the fuel gauge still uses its factory default or an oversized learned capacity.
- Reopen EPUBs on the last page read after following in-book links, and retain the three most recent Back destinations across closing, sleep, and KOReader sync. Transient footnote previews still return to their immediate reading page.
- On X4 Pro and Sticky, Library indexes up to 32,767 books instead of failing on cards with more than 4,096.
- On X3 and X4, Library also indexes up to 32,767 books. Sorting uses the SD card once a library outgrows a fixed memory buffer, so a large library uses no more memory than a small one.
- Keep EPUB text visible after changing TTF rendering options through the frontlight drawer settings.
- Preserve reading time already accumulated when turning off EPUB or XTC reading stats.
- Editing reading stats dates from the frontlight drawer or the XTC reader menu no longer counts the current session's reading time twice, and closing the drawer keeps this session's page turns and reading pace.
- EPUB text re-lays out after changing TTF rendering options from the frontlight drawer even when leaving with the Home/Reader shortcut.
- Support the second X4 Classic display panel variant.
- The frontlight drawer stays within the screen at large UI scales.
- Nested EPUB paragraphs and blocks keep inherited bold and italic styles.
- Sync Progress from the File Browser shows one loading notice and returns to the same folder and selection.
- Keep saved clock and date status-bar positions when the clock is temporarily unavailable at startup.
- Stay in Settings if there is not enough memory to open TTF Rendering.
- Translate month names in Library date headings and device dates.

### Security

- OPDS and download logs hide URL tokens, fragments, and embedded credentials.

## [v1.6.0] - 2026-09-21

### Added

- EPUBs with stable page numbers can jump directly to a specific stable page from the reader menu.
- Hidden folders can be created using the web file manager now when prefixed with a dot.
- Choose whole numbers, one decimal, or two decimals for the book progress percentage in status bar settings.
- Two-finger Screen Rotation can be turned off in Settings > Controls > Taps & Gestures on multi-touch devices.
- Go to % and Go to Stable Page use a numeric keypad for typing an exact destination, including decimal percentages. Touch devices use the keypad exclusively; button-only devices keep the slider by default and hold Confirm/Select to switch to the keypad.
- Files can be renamed from the File Browser action menu while keeping reading progress, bookmarks, clippings, and recent-book entries linked to the new name.
- Firmware builds can include only selected UI languages to reduce flash usage while preserving English fallback.

### Changed

- PNG, XTC, and image-dithering scratch buffers use fewer heap allocations to reduce fragmentation.
- The shared settings catalog keeps its initial allocation instead of retaining unused vector capacity.
- SPI SD-card transfers are batched through the ESP32 hardware FIFO for faster reads.
- SD-card font prewarming releases temporary lookup buffers before allocating large glyph bitmaps.
- UC8179 grayscale images use a slightly longer waveform for stronger midtone separation.
- EPUB image preparation writes extracted data in chunks and reuses two cached images on PSRAM readers.
- Font menus and the web portal use a persistent catalog that loads one family's details at a time, preventing crashes with larger font collections.
- Web portal pages reuse browser-cached content after checking for firmware updates.
- Rapid queued EPUB page turns defer text anti-aliasing and image loading until the final page, making intermediate turns faster.
- Grayscale sleep screen images use the panel's direct grayscale waveform where supported, which folds the base frame into the grayscale pass instead of refreshing the screen separately first.

### Fixed

- The web EPUB optimizer now accepts books that use standard Adobe or IDPF font obfuscation, while leaving DRM-protected books unchanged.
- Frontlight schedule time pickers now use the compact number keypad from Go To screens.
- X4 Classic's left/right tilt direction labels now match the physical page-turn direction.
- Touch keyboards no longer show button-only hold and navigation hints.
- The web settings page no longer offers the Up + Down shortcut on devices that cannot use it.
- OPDS Wi-Fi selection and search entry stay awake while the user is actively choosing or typing.
- USB Drive exits cleanly when a connected host is unplugged without ejecting first.
- EPUB ordered lists show numbers, respect marker-free styles, and retain their container indentation.
- EPUB chapter layout releases rebuildable font caches first, reducing low-memory failures on X3/X4.
- KOReader Sync uploads retain exact text-node positions, including zero offsets and UTF-8 text.
- Saved clipping highlights now retain Focus Reading's custom-font glyphs instead of showing replacement characters.
- EPUB dictionary lookup can select an individual part of a hyphenated word.
- Short Power-button frontlight and touchscreen shortcuts in EPUB books no longer run the configured long-press action.
- Silent restarts now preserve the frontlight state instead of applying wake or schedule settings.
- The Home button now returns from Status Bars to the previous menu instead of leaving the reader.
- OPDS book downloads can follow secure redirects without sharing catalog credentials with the download host.
- Larger EPUB stylesheets work on PSRAM readers, including rules that hide duplicate images.
- JPEG-heavy EPUBs can use PSRAM for decoding on supported readers, leaving internal memory available for reading.
- Importing CrossPoint settings preserves tap and swipe modes without carrying over a stale reader touchscreen lock.
- Saved clippings no longer highlight unrelated single words at page boundaries when matching text after a layout change.
- Quick Lock sleep now respects the configured short Power-button wake behavior.
- Quick Lock now clears when the device wakes after an automatic sleep timeout.
- EPUB content marked with the HTML hidden attribute no longer appears in the reader.
- EPUB paragraphs without source indentation no longer gain a synthetic first-line indent.
- End-of-book selection remains consistent during concurrent redraws.
- Image dithering reports low-memory failures instead of aborting during buffer allocation.
- The debugging monitor plots CrossInk heap and PSRAM logs separately; ZIP failures identify the affected EPUB entry.
- Many progressive JPEG images that store brightness and color in separate scans now render instead of appearing blank.
- PNG sleep overlays preserve four evenly spaced grayscale levels on supported displays.
- Exiting Calibre Wireless on X4 now returns Home with one clean screen refresh instead of repeated blank flashes.
- Manage Fonts no longer crashes after Wi-Fi connects on ESP32-S3 readers.
- Editing font settings from the top drawer's global settings within a book now applies those changes when no per-book font settings exist.
- Per-book reading stats now write to a backup file first.
- Paragraph-alignment previews remain available on text-heavy pages instead of disappearing when the preview sample is full.
- Quick Actions assignments stay visible in button-combo settings, and X4 Classic can use the Up + Down shortcut.
- Sync Progress from the reader menu opens KOReader setup when credentials have not been configured.
- Button-combo settings no longer offer Sleep because the same combo cannot wake the reader.
- EPUB variation selectors no longer appear as missing-glyph boxes after otherwise supported symbols.
- Cancelling Word Spacing on button readers no longer briefly changes the slider value.
- The File Browser now displays decomposed Hangul and accented filenames copied from macOS correctly.

## [v1.5.1] - 2026-09-10

### Added

- Xteink X4 Pro and X4 Classic support, including device-specific firmware and USB Drive access; X4 Pro also supports direct USB file transfers.
- The built-in EPUB optimizer can keep cover art in color while still resizing it to a reader-safe baseline JPEG.
- Custom BMP boot screens, selected in the File Browser or rotated from `/bootscreen` or `/.bootscreen`; sleep screens can also be selected from any folder.
- Quick Lock, assignable button combinations, and shortcuts for Previous Page and Nearby Position Sync. Quick Actions can also be assigned to Power + Up and X4 Pro Home-button gestures.
- Configurable touch page-turn gestures, pinch-to-resize text, two-finger rotation and swipe actions, and a tap-to-hide reader status bar.
- Selectable keyboard layouts, switchable from the keyboard's language key.
- Clippings from dictionary lookups on touch devices, plus selection of text inside EPUB tables.

### Changed

- Touch EPUB readers use a half-height, five-tab menu. Sticky opens the menu with a swipe up and book details with a swipe down; X4 Pro frontlight controls include reading stats and reader shortcuts.
- Screen margins have separate Top/Bottom and Left/Right controls, adjustable up to 200 pixels.
- Night Mode applies system-wide on ESP32-S3 devices; frontlit readers can disable periodic full-screen refreshes.
- Waking keeps the sleep screen visible until the reader or Home is ready, unless a custom boot screen is enabled.
- Font choices show available point sizes, Download Fonts replaces the font-manager label, and Wi-Fi passwords are visible during entry.
- Reader controls, shortcut pickers, touch targets, and File Browser settings are easier to reach; Book Options is last in the button reader menu.
- EPUB indexing, image decoding, fonts, and reading-state updates use fewer resources; the web optimizer prefers natural boundaries when splitting chapters.

### Removed

- The undocumented X4 Pro power-button double-click frontlight toggle.
- Built-in reader-font emoticons and hand gestures; SD-card fonts retain emoji fallback support.

### Fixed

- Clipping highlights stay aligned after font changes, retain multi-paragraph text, and remain readable in Dark Mode. Selection stays on its final page, and browsing saved clippings responds reliably.
- Dictionary lookup respects landscape controls and selected fonts, handles repeated lookups more reliably, and returns to the reader cleanly when dismissed.
- EPUB tables retain column widths and wrap long labels; mixed-direction text, Arabic/Persian shaping, ruby annotations, and footnote styling render correctly.
- EPUB contents links, split-chapter navigation, footnote resumes, and end-of-book exits preserve the intended reading position.
- Large EPUBs, image pages, and SD-font preparation recover more safely from limited memory and SD read errors.
- XTC/XTCH page turns no longer overlap, tables of contents show all entries, and covers retain their grayscale detail. TXT font-size controls and Home progress work reliably.
- Quick Resume, custom sleep images, transparent overlays, and X3/X4 wake refreshes avoid blank screens, grid artifacts, and lingering images.
- Long-press shortcuts no longer trigger an extra action on release; Quick Actions, Quick Lock, and Dark Mode shortcuts respond consistently.
- Touch scrolling, page gestures, font-download cancellation, and reader settings behave reliably across orientations and UI scales.
- KOReader Sync preserves orientation and settings, handles missing remote positions, and avoids repeated screen flashes during network transitions.
- Nearby sync, OPDS search, file listings, and image actions handle input and errors more reliably; Calibre Wireless shows the full IP address.
- S3 sleep, charger detection, and power-button wake behavior are more reliable. USB Drive recovers from storage failures, USB transfers avoid watchdog errors, and updates reject firmware for a different board.
- Book-specific settings stay separate from global defaults, and Recent Books and KOReader credentials survive network restarts.

## [v1.5.0] - 2026-08-08

### Added

- X4 Pro readers can lock the Home button while reading, with a Power-button shortcut to toggle it.
- End-of-book suggestions can now be opened directly by tapping their rows on touch devices.
- Quick Actions lets readers assign up to five favorite reader commands to one Power, Back, or Menu shortcut.

### Fixed

- EPUB tables now lay out a row at a time in both Incremental and Full Section indexing, keeping regular tables readable without whole-table buffering.
- Touch support for Seeed Studio Sticky
- Nearby File Transfer can send EPUB, TXT, XTC, XTCH, PNG, and BMP files directly between two CrossInk devices without a Wi-Fi network.
- Recent Books and image-file long-press actions can send files directly to a nearby CrossInk device.
- Dictionary lookup and lookup history
- EPUB books can use a dedicated SD-card dictionary font while keeping a different reader font.
- EPUB books can set a dedicated dictionary font size independently of the reader font size.
- Dictionary font and size defaults can be set globally from Settings > Reader > Font Options, with per-book choices still taking precedence.
- Reusable dictionary SD-font builder with IPA coverage and per-family ZIP packaging
- RTC-enabled devices can now choose the date format and numeric separator shown in headers from Settings > System > Device.
- The web EPUB optimizer now splits oversized chapters into memory-friendlier sections before sending them to the reader.
- Reader indexing can now use `Incremental` or `Full Section` mode globally or per book; changing modes keeps the current chapter readable and applies when the next chapter needs indexing.
- Look Up Word can now be assigned to short- and long-press Power button shortcuts.
- EPUB readers can now choose from five word-spacing levels, from normal through extra-wide.
- EPUB inline-image pages on X3 now use the grayscale-aware display base before the image grayscale overlay, reducing the moment where images appear too dark before settling.
- EPUB publisher small-caps styling now renders ASCII lowercase text as smaller capital letters without needing extra font files.
- When incremental EPUB indexing runs out of memory at the first unindexed page, the reader now silently restarts once and resumes the book with a fresh heap.

### Changed

- PSRAM-equipped readers now keep EPUB grayscale and image-cache working buffers in external memory, preserving more internal RAM for layout and reducing repeated SD reads on image pages.
- Reader font sizes now persist as actual point sizes, keeping the closest matching size when font families or installed files change.
- SD-card fonts now include the built-in reader fallback stack for common symbols, emoji, and selected CJK glyphs while retaining Noto Sans fallback coverage.
- Downloadable SD-card fonts are now rendered with the same darker anti-aliasing as the built-in reading fonts.
- Full-section EPUB indexing now prepares one-page chapters and direct jumps to a chapter's last page, while avoiding repeated checks after the next chapter is ready.
- EPUB grayscale rendering now reuses its 8 KB strip buffer across stable pages, reducing repeated heap allocation and release during long reading sessions.
- Reading progress is now saved in batches during ordinary page turns, immediately after layout changes, and when leaving a book, reducing repeated SD-card writes without carrying stale pagination into the next session.
- SD-card font discovery now waits until a custom font is selected or font settings are opened, reducing SD-card work during normal startup with built-in fonts.
- EPUB page turns using SD-card fonts now prepare the next page's glyphs while the reader is idle.
- Dictionary lookups now reuse open index files for stem matching, reducing repeated SD-card work after a miss.
- The web file manager now batches directory listings into fewer network packets, improving large-folder response time.
- Firmware releases now identify the supported device type: X3/X4 or Seeed Sticky.
- Image-heavy EPUB chapters now index by reading image headers first and extract each full image only when its page is shown.
- EPUB books with repeated byte-identical stylesheets now parse each unique stylesheet only once when building caches.
- SD-card fonts now reuse their page-sized glyph buffers, reducing heap fragmentation during long reading sessions.
- Firmware builds now prioritize usable heap over oversized system timer stacks and maximum WiFi throughput, leaving more memory for reading and network operations.
- Downloaded-font size range options now show their actual point-size ranges instead of firmware build names.
- KOReader Sync and authentication, OTA updates, and OPDS browsing now restart into a lightweight network mode that leaves reader and Home data unloaded, providing more contiguous memory for WiFi and secure connections.
- The web file manager can now delete non-empty folders recursively and, when hidden files are shown, remove hidden or system-managed SD card items after confirmation.
- SD-font, OPDS catalogs, and other unneeded settings now stay out of memory while reading unless their settings are open.
- EPUB books can now keep more saved clippings without loading every clipping's text into memory while reading.

### Removed

- The font download manager no longer offers a Download All action; fonts can still be downloaded individually or updated together.

### Fixed

- Book menu tab navigation, popup scrolling, customized Reading Stats hints, and short button presses after low-power mode now work reliably.
- Sleep screens now honor the current orientation, avoid X4 transition flashes, fall back to a valid wallpaper when needed, and handle low-memory image decoding without rebooting.
- Choosing Set Cover uses the selected image in place, and Home no longer repeatedly generates missing EPUB covers.
- Finished-book suggestions are now collected before an EPUB is moved to `/Read`.
- Manage Fonts now opens and scans large catalogs more safely on X3/X4, reports low-memory failures instead of restarting, and returns to Font Options when cancelled.
- Network screens refresh cleanly on X4; long errors wrap correctly; saved Wi-Fi networks and KOReader connections recover more reliably after restart or a missing address.
- Translated Wi-Fi and clock labels no longer truncate text or time values, and clock sync no longer risks a reboot while saving settings on memory-constrained X3/X4 devices.
- KOReader Sync no longer crashes during time setup, re-triggers while connecting, or loses precise EPUB positions; CrossPoint-only data stays on the official CrossPoint Sync server.
- Firmware updates reject images for the wrong chip family, and saved Wi-Fi settings safely handle concurrent access and corrupted values.
- EPUB opening, reflow, and background indexing now handle fragmented memory more safely, retry recoverable work, remain responsive to input and setting changes, and show useful errors instead of rebooting or silently returning Home.
- Low-memory EPUB grayscale and sleep rendering now fall back safely without leaving stale display content.
- Full-section indexing preserves more memory for large chapters and cancels speculative work on page turns, keeping the reader responsive.
- SD-card font and clipping work now release temporary data at the right time, preserving memory for reflow, dictionary use, covers, and thumbnails on X3/X4.
- EPUBs with book-specific built-in fonts no longer load an unnecessary global SD-card font, and custom fonts retain ligatures.
- EPUB styling choices apply before style caches load; CSS-heavy books use less temporary memory; and disabling Embedded Style consistently skips unused stylesheet work.
- EPUB layout now keeps CJK ruby and spaces, Russian paragraph continuations, Focus Reading, underline/strikethrough runs, and right-to-left text correct.
- EPUBs with flowing `<br> ` elements, image-led or decorative chapter headings, unsupported images, and dense final pages now lay out without excess gaps, clipping, dropped images, or misleading low-memory warnings.
- EPUB footnote and cross-reference previews now show complete notes, including targets in the middle of a paragraph.
- Saved EPUB positions, clipping highlights, and selections now stay accurate after font, orientation, or indexing changes; selections also remain readable in dark mode and on memory-tight pages.
- Dictionary misses can switch dictionaries without leaving the reader, and dictionary read failures now report an error instead of a false “not found.”
- Reader popups, KOReader Wi-Fi labels, Lyra battery headers, and the sleep message now remain correctly oriented and positioned.
- Manual refreshes preserve EPUB and TXT text anti-aliasing; XTC and XTCH status bars show the configured time-left estimate.
- Watchdog panics with captured diagnostics open crash reporting, while reset-only events return normally; power-button wake timing no longer depends on SD-card startup.
- The web file manager and uploads now handle simulator/device ports and stalled connections safely; unsupported settings stay hidden, and the optimizer removes empty chapter stubs without breaking table-of-contents links.

## [v1.4.0.1] - 2026-07-28

### Added

- Updates to support Xteink device detection so the correct display panel driver is used.

## [v1.4.0] - 2026-07-10

### Added

- Dashboard UI theme for the Home screen, showing the current book cover and reading stats.
- Nearby Position Sync for sending or applying the current EPUB position between two CrossInk devices over ESP-NOW.
- Web EPUB optimizer support for CrossInk location metadata, so optimized EPUBs can keep better progress and stable page numbers.
- Reading Stats support for XTC and XTCH books, including reader menus, Home and sleep screen stats, mark finished, delete stats, and preserving stats when clearing book caches.
- Web file manager image previews, so PNG, JPEG, BMP, GIF, and WebP files can be viewed inline before downloading.

### Changed

- Large EPUBs, SD-card font-heavy books, and cover thumbnails now open, index, and generate more reliably under low-memory conditions.
- Home and sleep screens now load more cover and thumbnail data only when needed, reducing reader startup work and reusing cached cover data where possible.
- Built-in reader font choices have been reduced to Lexend Deca and Bitter, reducing firmware size while keeping fallback glyph coverage.

### Removed

- Teensy firmware builds are no longer produced for releases or release candidates.

### Fixed

- EPUB render-mode and Safe Mode toast messages now clear reliably, even when the reader is low on memory.
- EPUB Reading Stats no longer drops unsaved page-turn counts after viewing the stats screen mid-session.
- KOSync is more reliable with many SD-card fonts installed, reducing low-memory failures during secure sync requests and uploads.
- Web file manager actions now handle filenames with special characters safely and reject unsafe rename characters before saving.
- Auto Turn interval settings and related action prompts opened from long-press shortcuts now stay open after releasing the shortcut button.
- EPUB footnote previews no longer show clipped status-bar labels or misleading reader progress indicators, and clipping selection now works from footnote previews.
- Font selection no longer reopens the font preview after choosing a font.
- EPUB chapters with stale publisher style data now rebuild it instead of opening without the book's styling.
- Large SD-card font EPUBs no longer overlap characters after font or line-spacing changes, and clipping selection can fall back to a built-in UI font when needed.
- EPUB cover and thumbnail generation is more reliable with custom SD-card fonts selected and optimized books under low-memory conditions.
- Web EPUB optimizer now preserves more PNG and SVG artwork on-device, including transparent PNGs, dividers, and images in malformed or XML-declared chapters.
- Unsupported SVG images in EPUB chapters are now skipped silently instead of triggering low-memory image warnings.
- Nearby Position Sync now silently restarts back into the reader after using ESP-NOW, matching other WiFi sync flows and reducing post-sync memory fragmentation.
- EPUB page cache loading now uses fewer small heap allocations, reducing fragmentation-related reader failures.
- EPUB grayscale page turns on X3 now use the grayscale-aware display base, reducing the moment where new text appears too dark before the anti-aliased overlay finishes.
- EPUB chapters with many inline anchors, footnote links, malformed XHTML, large publisher styles, or SD-card fonts are less likely to fail or get stuck on the indexing screen.
- EPUB opening and image rendering now recover from more low-memory conditions instead of rebooting, including landscape image pages and books that need lighter render modes.
- EPUB clipping selection now follows right-to-left line order when selecting Hebrew and other RTL text.
- Lyra Carousel no longer shows a blank carousel after returning from WiFi-related File Transfer screens and moving between the menu row and book row.
- Generated SD-card font packages now include the same core glyph coverage as built-in reader fonts.
- Manage Fonts no longer crashes while loading or reloading large SD-card font lists.
- Minimal Home no longer swaps to another recent book when returning from Settings when Back button is mapped to the first button.
- Cancelling a font download now stops on the first Cancel button press instead of needing several presses.
- The `Inverted` sleep cover filter now keeps book covers unchanged on Minimal and Dashboard sleep screens while switching the background to white.
- Rare EPUB open or thumbnail crashes during ZIP decompression are fixed.

## [v1.3.4] - 2026-06-24

### Added

- File Browser now indexes large SD-card folders so directories with many books can be browsed without loading every filename into memory at once.
- EPUB text clipping with saved highlights, clipping lists, and Kindle-style `/My Clippings.txt` export.
- `Create Clipping` is now available as a reader shortcut for short/long Power, long-press Menu, and long-press Back actions.
- Per-book EPUB options for font, layout, styling, reading aids, and render modes, including `CrossInk Default`, `Balanced`, and `Light` modes for difficult books.
- Arena allocator (`lib/Memory/Arena.h`) for burst-then-discard allocation patterns - reduces heap fragmentation during EPUB parsing and page layout over long reading sessions.
- Optimized EPUBs now store location metadata at `META-INF/x-locations.json`.
- X3 SD-card writes now use the RTC for file timestamps when the clock is available.

### Changed

- The EPUB reader menu now splits the growing menu into 3 screens, labels per-book settings as `Book Options`, and avoids showing duplicate `Orientation` controls.
- The `Inverted` sleep cover filter now flips Minimal and Reading Stats sleep screens to black text on a white background.

### Fixed

- Quick Resume no longer shows a blank page after EPUB next-chapter indexing.
- Calibre Wireless transfer status no longer stacks the last received-file message on top of the upload percentage.
- X3 Tilt Direction now labels left/right choices as `Left-Right` and `Right-Left`, with existing left/right preferences migrated to keep the same physical tilt behavior.
- EPUB layout now honors publisher page-break CSS, avoids stretching justified spaces before closing punctuation, and keeps large CSS rule sets in a smaller disk-backed lookup cache.
- EPUB first-open conversion now uses more compact OPF manifest lookups and streams cover-wrapper parsing to avoid large temporary heap buffers on books with huge manifests.
- EPUB chapters that run out of memory now retry with `Balanced`, `Light`, and final `Safe Mode` rendering before showing an error, apply the same fallbacks during next-chapter pre-indexing, and let book action menus reset a book's reader settings if Safe Mode still cannot open it.
- EPUB reader font-size changes now restore the current chapter position by content instead of jumping far backward after re-indexing.
- Reading Stats now use the reader's last live book time-left estimate instead of showing a separate fallback estimate.
- Per-book reading stats now migrate compatible legacy `stats.bin` files into the `stats_v5.bin` flow instead of resetting when only the old filename exists.
- Lyra Carousel Home menu rendering now avoids extra label allocations that could crash builds under low memory.
- Lyra Carousel Home cover refresh no longer risks a reboot when memory is tight after returning to or selecting a recent book.
- EPUB image-heavy chapters no longer risk a reboot while saving their reading cache under low memory.
- TXT readers now stay open when pressing a page-turn button at the end of the file.
- Long-press reader shortcuts that open another screen no longer close or confirm it again when releasing the shortcut button.
- RoundedRaff's header battery icon and percentage now sit lower to avoid clipping at the top edge.
- Lyra Carousel now keeps the Home header current when rendering the menu or restoring cached carousel frames, preventing stale battery and clock values while navigating between books.
- Web file manager multi-delete now handles larger selections without failing after a small batch.
- Portuguese EPUBs now use Portuguese hyphenation rules instead of leaving long words unhyphenated when Hyphenation is enabled.
- Progressive JPEG EPUB covers now render more smoothly in generated cover and thumbnail BMP assets.
- EPUB section layout now flushes long text runs earlier when Focus Reading or Guide Dots are enabled, reducing low-memory failures on difficult books.
- Footnotes in EPUBs with very large shared notes sections no longer cause long stalls when opened.
- Firmware updates now follow GitHub asset redirects before streaming the install.
- Tiled grayscale rendering now serializes display transfers on the shared SPI bus to avoid display glitches during SD activity.

## [v1.3.3] - 2026-06-13

### Added

- `File Browser Display` in `Settings >  System >  Files & Cache` for choosing one-line or two-line file browser rows across all themes, while preserving Minimal users' existing two-line display on upgrade.
- `Hide File Extension` in `Settings >  System >  Files & Cache` for expanding file-browser filenames by hiding the right-side extension label.
- Device Name in Settings > System > Device for customizing the KOReader Sync and Nearby Stats Sync device label.
- Additional shortcut options and new ability to add custom shortcuts for Long-press Back Action.
- Delete Reading Stats actions in the EPUB reader and book action menus for clearing one book's stats without deleting its cache.

### Changed

- CrossInk settings now save to `/.crosspoint/crossink-settings.json`, with a one-time fallback migration from `/.crosspoint/settings.json`, so switching between firmware builds is less likely to reset preferences.
- The X3 clock visibility setting is now phrased as `Hide Clock`, with existing `Show Clock` preferences migrated to the matching hide behavior.

### Fixed

- RoundedRaff's date shown in settings now sits lower on X3 devices instead of overlapping the battery.
- Clear Bookmark List now asks for confirmation before deleting a book's bookmarks.
- Clear Reading Cache now preserves per-book reading stats while continuing to leave all-time reading stats untouched.
- Moving finished EPUBs to `/Read` now consistently preserves reading progress, per-book stats, bookmarks, and resume state.
- Book settings option lists now return to the submenu they were opened from when pressing Back.
- Lyra Carousel now refreshes its cached Home icon row after OPDS, Reading Stats, or Bookmarks icons appear or disappear.
- KOReader Sync failure screens now wrap long error messages and shut down WiFi cleanly before returning to the book.
- Sleep Screen > Cover now generates the current book cover on demand instead of falling back to the dark sleep screen when the setting is changed after opening a book.
- File Browser now previews PNG images instead of trying to open them as EPUBs, and hides common macOS and Windows metadata files.
- File Browser now refreshes immediately after falling back to the root folder from a stale saved path.
- File Browser now stops loading oversized folders before low memory can crash the device and shows a memory error instead.
- TXT reader long-press Power page turns now work when Long Power Button is set to Page Turn.
- SD-card font read failures no longer risk a reboot while cleaning up the failed file read.
- Page Overlay sleep screens no longer force EPUB chapters to re-index after waking.
- Page Overlay sleep screens now use the current screen as the overlay background outside the reader instead of trying to rebuild a stale book page.

## [v1.3.2] - 2026-06-10

### Added

- Current date in the top-right Settings header on X3 devices.
- Dark Reader Mode for EPUB and TXT reading screens, plus shortcut actions for the power button and front-button long press.
- File Browser long-press folder action for choosing a custom sleep-image folder instead of only `/.sleep` or `/sleep`.
- Expanded X3 Reading Stats, including streaks, time charts, editable dates, all-time backups, reset controls, an idle-time threshold, and the `Minimal Stats` sleep screen.
- `Reset Reading Pace` in the EPUB reader menu when Time Left is enabled, for clearing only the time-left pace estimate while keeping book reading stats.

### Changed

- Display, Reader, and Controls settings now open list menus instead of cycling through options one by one.
- The X3 clock visibility setting is now phrased as `Hide Clock`, with existing `Show Clock` preferences migrated to the matching hide behavior.
- Reading time and time-left pace tracking now ignore page intervals longer than the configured idle-time threshold.
- Web portal pages now use shared templates, stylesheet, and logo assets, reducing on-device page size and improving browser caching.
- Already-cached EPUBs now open directly to the first page without an extra book-loading popup refresh.
- Reader font-size choices now show point sizes like `10 pt` instead of names like `Tiny`.

### Fixed

- Inverted reader menus now honor orientation-aware side-button navigation.
- EPUB book time-left estimates now wait for more session pace samples and use a progress-based floor after pace data exists, reducing swings from unusually short or long pages.
- Deleting an EPUB book cache now preserves that book's reading stats and pace data.
- X3 clock settings now have clearer UTC offset editing, and `Sync Date/Time` can use saved WiFi networks automatically.
- Home, Lyra Carousel, WiFi setup, and SD-card font flows now release memory more aggressively to avoid freezes or crashes on constrained builds.
- Vietnamese settings labels no longer show replacement diamonds after generated translation offsets shifted.
- KOReader Sync now lands correctly at chapter starts and shows more specific connection guidance.
- EPUB bookmarks saved under the old unstable path hash now show up again, including for books moved to `/Read`.
- SD-card font downloads now use versioned direct S3-hosted HTTP endpoints with CRC validation, avoiding GitHub release redirects and ESP32-C3 TLS stalls when loading the font catalog.
- EPUB text blocks now keep the book's alignment style when an inline image appears before the text.

## [v1.3.1] - 2026-05-28

### Added

- EPUB reading-position improvements, including bookmark anchors, bookmark preview snippets, and optional chapter/book time-left estimates.
- Nearby Reading Stats sync with separate totals for this device and all synced CrossInk readers.
- Per-server OPDS filename settings so downloaded books can use either Author - Title or Title - Author.
- EPUB render heap diagnostics that include the largest allocatable block, not just total free heap.

### Changed

- Moved the X3 reader clock into a new top-centered status bar and moved clock settings to Settings > System > Device.
- Reworked Display, Reader, Controls, in-reader options, and larger System settings groups so related options open as submenus.
- Improved OPDS and font download responsiveness by reducing progress-update overhead and temporarily disabling WiFi power saving during transfers.
- Book selection now shows a loading popup before EPUB indexing or cache loading begins.
- Delayed the automatic finished-book prompt until the reader leaves the chapter where they reach 99%.

### Fixed

- WiFi settings screen now keeps the displayed MAC address consistent with the router-visible WiFi address.
- Reader UI issues with inverted menu button hints, Lyra Carousel popups, and Auto Page Turn interval persistence.
- Web uploads and KOReader Sync progress saves now preserve progress, stats, settings, and valid resume data for refreshed book files.
- OPDS low-memory handling now shows a specific parser-buffer memory message and releases SD-card fonts before catalog loading.
- EPUB cache, CSS, table, SD-card font, and allocation failure paths now recover, retry, or stop cleanly under low memory instead of opening unstyled pages, failing unnecessarily, or risking a reboot.
- EPUB text with invisible word-joiner characters no longer shows replacement diamonds for missing font glyphs.
- Clarified the low-memory EPUB image warning so it says some or all images may be missing.

## [v1.3.0] - 2026-05-21

### Added

- Back/Cancel support while downloading books from OPDS catalogs.
- Recent Books long-press menu in both List and Grid views with delete, cache delete, completion, and remove-from-recents actions.
- Minimal sleep screen option that shows the current book cover and reading progress on a dark background.
- More detailed WiFi connection debug logs for scans, selected networks, status changes, disconnect reasons, and timeouts.
- 9pt `Itty Bitty` reader font size, plus build flags for omitting Itty Bitty and Large reader font assets in size-constrained firmware variants.
- In-reader confirmation message when a shortcut turns tilt-to-turn on or off.

### Fixed

- WiFi and OPDS connection-flow edge cases: manual Settings connections now show the connected status before continuing, copied or corrupted saved-password files are rejected before use, OPDS retries show loading before requests, and large OPDS feeds fail safely under low memory instead of rebooting.
- Reader and Home UI polish issues, including landscape status-bar settings, missing Vietnamese labels, File Browser and Lyra Carousel icon alignment, cover thumbnail artifacts, and duplicate Home progress/stat loading.
- EPUB cache and low-memory handling now use stable cache folder keys, migrate older cache folders where possible, rebuild stale section caches, lay out very long text blocks earlier, stream table fallback content when heap is tight, and clarify the warning text.
- Sleep-entry, network, and SD-card font download reliability improvements: cached sleep-screen assets are reused, OPDS pages idle normally after load, the X3 tilt sensor sleeps outside the reader, WiFi power saving is disabled during transfers, WebDAV stack usage is lower, longer stalls are tolerated, interrupted font files are retried, and active reader fonts are freed when needed.
- Remaining reader service edge cases, including an XTC chapter selector crash on memory-constrained builds, SD-card font size selection, SD-card font-size shortcuts skipping manually installed sizes, and KOReader Sync login compatibility with self-hosted servers that return valid JSON on success.

### Changed

- Modified upstream "page-as-sleep" behavior into a new `Sleep Screen >  Quick Resume` option, which also keeps `Quick Resume on Timeout` on, and renamed the timeout-only toggle.
- Improved reader and browser menu behavior by moving the Footnotes shortcut above Select Chapter, wrapping long book titles in action menus, and reducing progress-screen repaint work during OPDS and SD font downloads.

## [v1.2.11.1] - 2026-05-15

### Changed

- Removed Medium font size from `xlarge` build to get it below the size limit

### Fixed

- Lyra Carousel is now included by activating the build flag `DCROSSINK_ENABLE_LYRA_CAROUSEL=1`

---

## [v1.2.11] - 2026-05-14

### Added

- New personal theme: "Minimal"
- Custom sleep timer picker so `Time to Sleep` can be set from 1 to 30 minutes instead of cycling fixed presets.
- In-reader Controls shortcut for customizing buttons without leaving the book.
- Bookmark cleanup shortcuts: hold Select on a bookmark to delete it, or hold Open on a book in Bookmarks to clear that book's bookmark list.
- Confirmation message after deleting a book's cache from the reader or File Browser.
- File Browser long-press action for deleting an EPUB or XTC book's cache.
- Downloaded-font size range setting so SD-card fonts can use compact, default, or large point-size sets.
- File Browser long-press action for marking EPUB books as finished or unfinished.

### Changed

- Hardened deep sleep entry by shutting WiFi down before waiting for the power button to be released.
- Raised the web file-transfer filename limit from 100 to 150 bytes so longer uploaded filenames are preserved.
- Made the in-reader Reader Options menu include the same Reader settings and actions as Settings > Reader.
- Split SD-card font descriptions and supported languages into separate lines in the font download screen.

### Fixed

- Inline EPUB images no longer disappear in landscape when their bottom edge slightly overlaps the screen margin.
- Reduced unnecessary low-memory image suppression for JPEG-heavy EPUB chapters and added CSS heap diagnostics during chapter rebuilds.
- Allowed wider inline JPEG images in EPUBs to render when they still fit the total pixel and heap safety limits.
- SD-card font picker no longer reopens immediately after selecting a font from Settings > Reader > Font Family.
- In-reader font-size changes now work for SD-card fonts.
- In-reader SD-card font changes now rebuild the current EPUB page layout consistently.

## [v1.2.10] - 2026-05-11

### Added

- `Recent Books View` setting so the dedicated Recent Books screen can switch between the classic list and a 3x3 cover grid.
- More flexible reader controls, including orientation-aware front/side button settings, nav-only or all-button front inversion, tilt page turn shortcuts, and side-button long-press rotation actions.
- Per-session auto page turn interval picker with values from 5 to 120 seconds.
- File Browser Home/Back long-press action for toggling hidden files and folders.
- EPUB rendering and diagnostics improvements, including visible `<hr> ` separators and heap logs around section rebuilds, image extraction, page serialization, and sleep-cache rebuilds.
- Reader font coverage for block redactions, black-square ornaments, Greek category letters, and turned-comma punctuation (PR #104).
- Simulator tools for testing sleep/wake behavior and smoke-testing common screens and EPUB reader menus.

### Changed

- Reduced Controls settings section spacing so the grouped controls fit better on X3 screens.
- Made front reader long-press actions trigger when the hold delay is reached while normal page turns still trigger on release.
- Used the fast EPUB spine/TOC indexing path for books with 300+ spine entries so heavily split books build `book.bin` faster on first open.
- Allowed the web file manager and WebDAV to browse dot-prefixed hidden files when hidden files are enabled, matching the device file browser.

### Fixed

- Reader button and shortcut behavior, including X3 power-button wake filtering, folder delete long-press timing, and WiFi scan/connect screens that could not be exited while work was in progress.
- RoundedRaff home-menu, keyboard, and button-hint rendering issues so Settings remains reachable and compact labels no longer overlap or disappear.
- Font and glyph handling now reduces persistent SD-card font advance-cache memory, releases optional font caches before image extraction only when heap is tight, and shows a visible replacement symbol when compact UI fonts lack `U+FFFD`.
- KOReader Sync authentication diagnostics and an in-reader sync crash, including clearer handling when a server or proxy returns non-JSON content.
- EPUB text rendering for redactions, whitespace-only XHTML text nodes, simple black CSS span backgrounds, list bullets in `<li> <p> ...</p> </li> ` items, and very long base64-like text runs.
- EPUB image, thumbnail, and section-rebuild stability so image-heavy chapters use less temporary memory, scale images more reliably, avoid stale dimensions, and suppress optional image work earlier under heap pressure.
- EPUB low-memory and cache safety now skips optional next-chapter indexing and sleep-page cache rebuilds when heap is tight, fails safely with a malformed-book warning and Home exit path, rebuilds incompatible fork-written caches, and handles low-memory CSS parsing, truncated SD writes, invalid serialized strings, and failed temp-cache promotion.
- Home no longer crashes after clearing reading cache when the source EPUB cache is missing.
- Reader prewarm behavior now skips image decoding, keeps mixed-style font glyphs cached together, and avoids section rebuilds for render-quality-only option changes.
- Concurrent render/storage crashes are avoided by serializing `GfxRenderer` scratch-buffer access, shared SPI bus access, and failed SPI lock cleanup.
- Recent Books, EPUB/XTC thumbnail caches, deleted-folder metadata, and XTC cover scaling now keep cached book data in sync and grid covers fill their slots correctly.
- Simulator build configuration now lets SDL2 and simulator-provided network/OTA shims compile cleanly.

---

## [v1.2.9.1] - 2026-05-03

### Changed

- Cleaned up EPUB table rendering by removing synthetic row/cell labels and defaulting table cells to readable left alignment
- Allow simple EPUB tables with full-width note rows so a single `colspan` cell spanning the whole table no longer forces the entire table back to paragraph fallback

### Fixed

- Power-button shortcut conflicts outside the reader so reader-only actions fall back to `Confirm` while Sleep, Refresh, Screenshot, Sync Progress, and File Transfer remain real power actions.
- Potential crash when using `Go to %` in EPUBs.
- Potential crash when entering sleep with Page Overlay enabled if the cached EPUB page data is invalid.
