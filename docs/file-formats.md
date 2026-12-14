# File Formats

These formats describe the SD-card cache files under `/.crosspoint/epub_<hash>/`.
All POD fields are written in the ESP32 little-endian representation used by
`Serialization.h`; strings are length-prefixed UTF-8 unless a format notes a
fixed-size char buffer.

## 0.12 incoming completion and displayed progress

These records live under `/.booksync`, outside the native EPUB cache. Existing
native book/global stats layouts and native position files do not change; no
EPUB cache reset is needed.

`local-completion{,.tmp,.bak}` is the F20 device-local write-ahead transaction.
`BCF1` has a 52-byte header: magic (0), previous/completed booleans (4/5),
optional finish year `uint16_t` (6), month/day (8/9), pending boolean (10), zero
reserved byte (11), previous/resulting global completed counts `uint32_t`
(12/16), book counter UUID (20), and global counter UUID (36). The native cache
path follows (1–128 bytes), then a four-byte little-endian FNV-1a checksum over
all preceding bytes; total maximum 184 bytes. F06 publishes pending before
changing native stats, checks counter identities, applies absolute counts, then
publishes settled. Recovery precedes another completion or global reset.
Incoming completion has no outgoing-position dependency and writes no locator.

`native-<digest>.reading{,.tmp,.bak}` uses one F07 entry: exact server/account,
`local-reading-v1` document, 64-byte source UUID/edition/SHA tuple, and 40-byte
`BRL1` checkpoint. Offsets are magic (0), observed UTC `uint64_t` (4), page/pages/
seconds `uint32_t` (12/16/20), stats-known byte (24), zero reserved bytes (25–31),
and native-open revision `uint64_t` (32). Native close observations and archived
captures populate it; older native revisions never replace newer observations.
This is presentation evidence, never a position-delivery receipt.

`native-<digest>.matched{,.tmp,.bak}` is a one-entry F07 lookup of an existing,
confirmed F18a capture/match receipt. Every consumer rechecks scope, complete
source tuple, retained path and closed file SHA. It does not acknowledge work.
The existing catalog binding walk backfills retained receipts, including multiple
local editions of one remote book; the sweep walks saved files independently of
catalog row ambiguity.

`native-<digest>.sweep-progress` and `.sweep-state` (with F06 generations) are
disposable one-entry F07 memos. Their payload is a fresh independent 16-byte
run nonce plus the 64-byte source tuple; server/account and progress/state kind
also match exactly. The checkpoint is an attempt marker, actual `BSP1`/`BSS1`
read-only reply, or reference to an already published projection. They suppress
repeated transport only within that run and never acknowledge lifecycle phases
or establish outgoing commit proof. Old-run memos may be removed; projections,
match authority and outgoing lifecycle journals may not.

`rejected-<digest>.sync{,.tmp,.bak}` persists rejected sync credentials. `BAR1`
is magic plus a 32-byte length-framed SHA-256 credential fingerprint and a
four-byte FNV-1a checksum (40 bytes total). The routing digest covers connector
origin/user, while the fingerprint additionally covers the sync secret and
optional authorization fields. Neither contains raw credentials. An unchanged
fingerprint refuses transport across reboot; changed credentials allow another
attempt. Unreadable rejection evidence fails closed.

## Server reading streak

`/.crosspoint/server_streak_<source>.bin` caches the combined CrossPoint Sync
calendar. `<source>` is the MD5 of the server base URL, a newline, and sync
username; no password is stored. The version 1 payload is 99 bytes: version
(`uint8_t`), anchor day since 2000-01-01 (`uint32_t`), 92 history bytes (bit N is
anchor minus N days, LSB first), and longest streak (`uint16_t`). The shared
`SyncFiles` writer appends CRC32 for a total of 103 bytes, publishes through
`.tmp`, and retains `.bak` for interruption/corruption recovery.

This is a replaceable server snapshot. Streak displays combine it with local
history when Reading Stats sync is enabled for the matching account. It is never
merged into `global_stats.bin`, uploaded as device history, or exported through
Nearby. Existing stats/cache versions stay unchanged; no cache reset is needed.

## Bound native annotation recovery records

F46 adds private records for newly bound annotations. These records are not an
import of historical settings, native queues or reading history. Paths are routing
hints; every load validates the complete account, server, source book UUID,
edition UUID, source SHA-256, annotation kind and, where applicable, native UUID.
The worker must separately prove its closed-source lease and producer authority.
No EPUB cache reset is needed. Existing native files remain original evidence.

`BUI1` archives a new annotation's producer claim. Its 104-byte header contains
magic (0), native-open `uint64_t` (4), kind byte (12), three reserved zero bytes,
16-byte native UUID (16), book UUID (32), edition UUID (48), source SHA-256 (64),
server/account byte lengths as two `uint16_t` values (96), and FNV-1a checksum
(100). Nonempty server/account bytes follow, each at most 128 bytes. The checksum
covers bytes 0–99 followed by the body; the maximum file is 360 bytes. A second
native-open claim cannot silently reuse the UUID. Claims originate in the new
bound reader journal; an existing native UUID alone grants no ownership.

`BNR2` retains one scoped native annotation's canonical protocol row and its
projection preparation. Its 184-byte header contains magic/total/FNV-1a at
0/4/8, state/kind bytes at 12/13, two reserved zero bytes, native user generation
at 16, native UUID at 24, book/edition/source identity at 40/56/72, exact native
file SHA-256 before/after at 104/136, three `uint16_t` scope/document lengths at
168, old/new BAR1 byte lengths as `uint32_t` at 174/178, and two reserved zero
bytes. The three nonempty scope strings (at most 128 bytes each), optional old
BAR1 and mandatory new BAR1 follow. Each BAR1 is independently checked and at most
32 KiB. State 0 is native, 1 prepared, 2 applied, 3 retained remote data that
could not be applied, and 4 an acknowledged local deletion whose native queue
may be retired. The worker reads BNR1 states 0–2 and writes BNR2; states 3–4
require BNR2. A rejected row retains canonical remote identity without a
native-file hash or application acknowledgement and withholds complete-key
deletion authority. Native state has no old row or file hashes. Remote states retain canonical acknowledgement fields without
claiming remote acknowledgement. A synced `.row` sibling is only temporary
serialization scratch: it is overwritten from retained input, never adopted as
authority after restart.

`BNI1` is a monotonic sorted routing inventory, bounded to 2048 native UUIDs.
Membership never grants ownership; every selected producer claim or replica
validates its complete scope/source/kind/document tuple. Its 92-byte header
contains magic/total/FNV-1a at 0/4/8, kind at 12, three reserved zero bytes,
UUID count at 16, book/edition/source at 20/36/52, three scope/document byte
lengths at 84/86/88 and two reserved zero bytes. Three nonempty strings of at
most 128 bytes follow, then strictly increasing nonzero 16-byte UUIDs. The
checksum covers all bytes after offset 12. The closed worker streams this
inventory instead of retaining a directory reader alongside a leaf reader or
allocating an in-memory UUID list. Missing-current recovery is explicit;
a corrupt current file is retained without overwrite.

`BNL1` retains the per-kind closed native-file transaction. Its 176-byte header
contains magic/total/FNV-1a at 0/4/8, pending/known/deletion-retirement flag bits
at 12, kind at 13, three scope/document `uint16_t` lengths at 14, native user
generation at 20, book/edition/source identity at 28/44/60, native before/after
SHA-256 at 92/124, target UUID at 156 and four reserved zero bytes. The three
scope strings follow, each nonempty and at most 128 bytes. Pending transactions
require an exact target. Stable transactions have equal before/after hashes.
Retiring an acknowledged scoped clipping deletion has its own retained operation
bit so restart cannot mistake cleanup for an ordinary remote deletion.

BNR1/BNR2/BNL1 checksums cover all bytes after offset 12. Their nonzero generations
cannot wrap. A zero native-file hash means positively verified absence, never a
failed read or missing source identity. Unknown changed native bytes cannot
complete a prepared transaction. Ordinary reads inspect only current files;
explicit backup recovery requires the expected complete tuple and native hash
(or the exact retained BUI1 input), and never overwrites a corrupt current file.
Publication rechecks admission and retains uncertain generations on failure.

`src/booksync/server/bookorbit/recovery.py <copied-record>` inspects BUI1, BNR1/BNR2, BNI1
and BNL1 with bounded reads and prints only format, byte count and validity.
It makes no repairs and prints no account, locator, note or passage bytes.

Closed native projection streams v6 bookmark and v7 clipping records without
allocating the native index. The preparation callback must durably record exact
before/after intent before promotion. Staging, promotion and backup retirement
each require a directory/volume barrier. Exact UUID/scoped-key matching preserves
unrelated records and queued deletions. Unsupported old formats defer without
rewriting them. Deletion retirement requires separate positive acknowledgement;
it cannot remove legacy keys or a key still present in live native records.

## Bookmark file safety

Bookmark files under `/.crosspoint/bookmarks/` read versions 2–6. Version 6
retains the version 5 fields, adds an eight-byte native mutation version to
the header, then appends a 16-byte opaque row UUID to each record. No EPUB cache reset is required. Older readers that
do not understand version 6 refuse the file rather than migrate it backwards.

The header is one version byte, a little-endian `uint16_t` count, then title,
author and book path as three length-prefixed strings (`uint32_t` byte length),
then a little-endian `uint64_t` native mutation version. Bound native user writes
advance this version, saturating at its maximum; remote projections preserve it.
A tracked store retains an empty count-zero file after deletion, so replay can
detect a later native deletion even when no rows remain. These markers are hidden
from bookmark lists and do not consume the active-book scan limit. The in-memory
record buffer does not grow. Unbound stores retain their existing deletion behavior.
Version 6 records are 140 bytes:

| Offset | Bytes | Value |
|---:|---:|---|
| 0 | 2 | Native spine index |
| 2 | 4 | Native progress float |
| 6 | 4 | Existing timestamp field, with unchanged semantics |
| 10 | 48 | Native chapter title |
| 58 | 2 | Native paragraph anchor |
| 60 | 64 | Native snippet |
| 124 | 16 | Opaque row UUID; all zero means unbound |

An optional bound-session issuer supplies independent UUIDs only for new native
actions. A missing or failed issuer leaves the new row local. Existing version 5
files are not rewritten merely by loading; an explicit native mutation writes
version 6 and preserves old rows as zero UUIDs. Loading older versions retains
their existing native migration behavior. Equal coordinates or text never mint
ownership. Removing and re-adding the same visible bookmark creates a new UUID.
Native saves and four-source rename/rollback retain existing UUID bytes.

Loaded records remain 128 bytes: the two existing alignment gaps hold a 32-bit
source-file offset/tag, not an identity. The UUID stays on SD and is copied using
one reusable source reader during publication. A successful write updates offsets;
a failed write retains the original offsets and recoverable source generation.
Neither these offsets nor the native file's path/hash are identity evidence.

Writes go to `<file>.tmp`, are checked, synced and closed, then replace the
primary through the shared atomic-file publisher. `<file>.bak` retains the
previous primary until publication completes; reads recover it after an
interrupted publication. Header scans ignore temporary files and can recover
backup-only stores.

Home header scans reject title, author or book-path fields over 1024 bytes.
Direct loads stream unused metadata and compare the stored path in 64-byte
chunks. Record counts and remaining file bytes are checked before a fallible
record allocation. A failed complete load or legacy merge disables editing and
saving for that session, preserving both source files until a successful
reload. This also fails closed on corrupt canonical files rather than replacing
them with a potentially incomplete legacy subset.

## Settings: menu navigation

`menuNavigation` in `/.crosspoint/crossink-settings.json` selects Directional
(`0`, the default) or Classic (`1`) button navigation in global Settings and
the EPUB reader menu. This is a global preference, shared with the in-reader
Controls screen. Missing or invalid values retain the current value, which is
Directional on startup. The setting uses the existing JSON export/import and
support-preference paths; no binary cache change or cache reset is required.

## Settings: status bar visibility and text size

`statusBarTextSize` in the settings JSON selects Small (`0`, Inter 8), Medium
(`1`, Inter 10), or Large (`2`, Inter 12) for both reader status bars. Missing
values retain Small; invalid values fall back to the default. Larger sizes
reserve additional reading space through the existing layout dimensions, so
EPUB layout caches rebuild automatically when those dimensions change. No
binary cache format change or manual cache reset is required.

`displayStatusBarTextSize` uses the same three values independently for the
global header status lane, configured under Settings > Status Bar. Missing or
invalid values default to Small. Global header height and available menu space
follow this size; reader pagination is unaffected.

`readerStatusBars.top.hidden` and `readerStatusBars.bottom.hidden` are optional
booleans. Missing values default to `false`. Hiding a bar preserves all of its
slots and options, removes its text and progress lane from reader geometry, and
reflows EPUB/TXT around the saved text position. XTC preserves its fixed-layout
page and clears the displayed status strip. These fields round-trip through
settings export/import and the web status-bar editor.

`readerStatusBars.top.centered` and `readerStatusBars.bottom.centered` are
optional booleans (Center Status Bar). Missing values default to `false`. When
`true`, that bar draws every non-empty slot as one centered row in slot order.
`readerStatusBars.top.separator` and `readerStatusBars.bottom.separator` pick the
glyph between items: bullet `•` (`0`), en dash `–` (`1`), or `|` (`2`). Missing
or invalid values fall back to the bullet. Bar height and reader pagination are
unaffected. These fields round-trip through settings export/import and the web
status-bar editor.

`readerStatusBars.top.battery`, `readerStatusBars.bottom.battery`, and the root
`displayBatteryStyle` select how a Battery slot renders in that bar: Icon + %
(`0`), Icon Only (`1`), or % Only (`2`). Invalid values fall back to Icon + %.
When a key is missing, it is migrated once from the legacy
`hideBatteryPercentage` value (Never, In Reader, Always): Never keeps Icon + %
everywhere, In Reader uses Icon Only for reader bars only, and Always uses Icon
Only everywhere. `hideBatteryPercentage` is no longer written.

Word Spacing preserves saved values `0..4`. Values `5..8` encode levels `-1..-4`; sliders display levels `-4..4`. Negative levels reduce the natural word gap by 20% per step, retaining at least one pixel. Positive levels retain their existing 10-pixel increments. The byte layout and cache identity are unchanged.

## TXT `index.bin`

Version 9 rebuilds page offsets for ruled rows centered on the main letter body. Its binary layout matches version 8.

Version 8 rebuilds page offsets for the one-pixel shift in ruled text. Its binary layout matches version 7.

Version 7 rebuilds page offsets for the updated ruled baseline. Its binary layout matches version 6.

Version 6 appends two signed 32-bit values after the page count and before page offsets. Ruled pages store their viewport height and requested row height in pixels. Unruled pages store -1 and 0.

Version 5 adds signed `characterSpacing` (-5..5) after the source file size in the index header. A changed spacing value or older version rebuilds pagination around the stored text position. Home reads this same header before displaying reading progress.

## TXT `progress.bin`

Each TXT cache stores a six-byte progress record: a little-endian `u16` page
number followed by a little-endian `u32` source-file byte offset. The format is
unchanged. A save during font reindexing writes `0xFFFFFFFF` for an unknown
offset, retaining the page number and compatibility with older readers.

Reopening prefers an in-range offset to preserve text position when the status
bar geometry changed while the book was closed. Offset zero is valid only for
page zero; a zero offset with a later page, an out-of-range offset, or a legacy
short record falls back to the saved page number. The loader tolerates existing
two- and four-byte page records. The stored page is clamped to the rebuilt index.

## `epub_<hash>/links.bin`

The EPUB reader writes followed-link Back history on clean exit (Home, sleep,
or reader replacement for sync). The record has a one-byte depth (1–3), followed
by that many pairs of little-endian `u16` spine index and `u16` page number,
oldest first: 5, 9, or 13 bytes. Empty history removes the file. A transient
footnote preview resumes at its immediate origin and omits that final entry;
earlier full-section links remain in the record.

On open, the reader checks the exact length and each spine index, closes the
file, and deletes it before adopting the history. Malformed records are also
consumed. A later clean exit rewrites the current stack; an unclean shutdown
cannot revive history from a previous session. This new sidecar does not change
EPUB layout cache formats. As with in-memory Back history, changing font or
layout may shift the destination page.

## `/.crosspoint/home_carousel_cache_<index>.bin`

### Version 7

Lift the carousel artwork to leave room for the reading details above the menu.
Version 6 snapshots rebuild automatically; the binary layout is unchanged.

### Version 6

The v1.6.1 release normalizes development version 8 to version 6, one step
after v1.6.0. The new per-position filenames and artwork cache keys prevent
reuse of older combined snapshots.

Each Carousel position has a disposable snapshot containing only cover artwork,
titles and position dots. Progress, reading time, header, menu icons and button
hints are drawn live after restoration. Each file contains a `CarouselCacheHeader`
followed by one full framebuffer. The header's `frameCount` records the number of
recent books used to compose the artwork, rather than the number of stored frames.
The key tracks ordered book paths, titles, cover paths, thumbnail availability and
image polarity, rather than reading progress or statistics.

Frames are rendered and saved only when viewed; returning Home does not prepare
other positions in advance. The development version 7 combined
`home_carousel_cache.bin` is removed after the first successful write. Cache
regeneration is automatic; EPUB layout caches and reading history are unaffected.

## `/.crosspoint/ttf-rendering.json`

This user-owned JSON file stores only custom TTF families whose raster settings
differ from CrossInk's defaults. Each entry is keyed by the installed family name
and contains numeric hinting, raster, interpreter, weight, and slant choices plus
the stem-darkening toggle. Missing families use automatic hinting, grayscale
output, the default interpreter, and no outline adjustments. The file currently
keeps at most 24 modified family profiles to bound RAM use while settings are open.

## `/.crosspoint/sleep_<hash>.bmp`

Custom sleep images are converted to native 1-bit or 2-bit BMPs using the selected
Fit/Crop mode. The rebuildable cache key includes the source path, a streamed
content fingerprint, runtime screen dimensions, sizing mode, tone profile and
conversion version. The source is read once on each use to detect replacements
even when FAT timestamps and file sizes are unchanged on devices without a clock. Conversion writes a temporary `.bmp.tmp` file and renames it
only after a successful close. Removing these files forces conversion on next use.
No EPUB cache reset is needed.

## `/.crosspoint/sleep-image-index/<directory-hash>-{bmp,all}.idx`

### Version 2

`ImageFolderIndex` (`src/activities/boot_sleep/ImageFolderIndex.{h,cpp}`) keeps
a compact, rebuildable index per indexed folder. It backs both the sleep-image
folder and the boot-screen folder (`/bootscreen` or `/.bootscreen`); the
directory name predates the boot-screen use and was kept as-is so existing
sleep caches aren't orphaned by an unrelated rename. The index uses only one
fixed-size filename record at a time in RAM. `bmp` contains BMP files and `all`
contains BMP and PNG files (sleep's Page Overlay mode only; the boot screen is
BMP-only and always uses a `bmp` index). The `validated` header flag means BMP
headers were checked while rebuilding after a failed render.

Version 2 appends an ordered folder fingerprint to the packed header; version 1
indexes rebuild automatically. On each sleep-image selection, the firmware walks
the folder's direct children and fingerprints eligible filenames, file sizes and
modification times. Additions, deletions, renames, replacements and changes to
directory order refresh the index on the next selection, including direct SD
copies. This costs a metadata walk per sleep, without decoding every image.
Boot-screen selection retains its existing cached/random selection policy.

The index is disposable. File-transfer, file-browser and preferred-folder changes
invalidate indexes; USB Drive invalidates them before detaching the filesystem
for raw host access (normal filesystem access resumes after reboot).
Invalidation preserves the separate deck checkpoints for unchanged collections.
If index/selection I/O or allocation fails, sleep retains its older scan/random fallback;
the full-deck guarantee requires a writable cache and renderable images.

```c++
struct ImageFolderIndexHeader {
    char magic[4];       // "CSIX"
    u8 version;          // 2
    u8 flags;            // bit 0: BMP+PNG, bit 1: BMP headers validated
    u16 pathLength;
    u16 recordCount;
    u16 recordSize;      // sizeof(ImageFolderIndexRecord)
    u32 recordsOffset;   // sizeof(header) + pathLength
    u64 fingerprint;     // ordered eligible filename/size/modification-time hash
    char directory[pathLength];
};

struct ImageFolderIndexRecord {
    u16 nameLength;
    u8 flags;             // bit 0: PNG (otherwise BMP)
    u8 reserved;
    char name[256];      // zero-padded UTF-8 filename, max 255 bytes
};
```

### Sleep shuffled deck (`<index-path>.deck`), version 1

Sleep images are drawn uniformly from the remaining images, which is equivalent
to shuffling a deck and dealing every card once. A packed checkpoint stores one
bit per index record (least significant bit first; 1 = attempted/skipped) plus this header:

```c++
struct SleepImageDeckHeader {
    char magic[4];       // "CSDK"
    u8 version;          // 1
    u64 fingerprint;     // index fingerprint
    u16 count;           // number of indexed candidates
    u16 lastIndex;       // last displayed image, or 65535 before any display
    u8 hasDisplayed;     // a successful display in the current round (0 or 1)
    u64 checksum;        // FNV-1a over preceding header bytes and bitmap
    u8 drawn[(count + 7) / 8];
};
```

Numeric fields are little-endian, without padding. The checkpoint survives deep
sleep and restart. Once all cards are drawn the bitmap clears; with more than one
eligible image, the first successful display excludes the previous round's last
displayed image, even if earlier attempts in the new round failed. Changes to the
collection start a fresh deck; normal BMP and Page Overlay collections have
independent checkpoints. Hidden files and subfolders are excluded, as before.
Sleep retries retain the same index positions and deck: BMP validation and the
BMP-only retry after a PNG failure filter the remaining cards, without resetting
the round. Validation skips all known-malformed BMPs for the round; temporary
BMP-only filtering leaves untried PNGs available. An exhausted retry subset does
not bypass the deck through a random
scan. The existing root/default screen remains available when no retry can draw.

The bitmap needs `ceil(count / 8)` bytes of temporary heap (125 bytes for 1,000
images, capped at 8,192 bytes for 65,535 images), freed before rendering. Retry
filtering temporarily uses a second bitmap of the same size. After each render
attempt, the drawn bit is saved; only a successful render updates the last
displayed index. This consumes failed images without falsely counting them as
displayed for boundary protection. Each attempt writes a synced temporary
checkpoint and publishes it through the shared atomic
file helper, retaining `.bak` until publication succeeds. A remaining backup is
recovered before reading; a malformed or checksum-invalid checkpoint starts a
fresh deck. Deleting `/.crosspoint/sleep-image-index/` resets indexes and decks.

## `/.crosspoint/library.idx`

### Version 9

Version 9 keeps the release version 7 and development version 8 layout and
rebuilds the Library index to exclude
root resource folders (`fonts`, `dictionaries`, `plugins`, `sleep`, and
`sleep-overlay`) case-insensitively. Nested folders with those names remain
indexable. Versions 7 and 8 remain readable for reconciliation to preserve
arrival order and reuse metadata; no source files are removed. Version 8 is
reserved for the earlier development scan policy so those indexes also rebuild.

### Version 7 (2.0.0)

The release normalizes development versions 7–8 to one step after v1.6.1's
version 6. The binary layout is unchanged. Library rebuilds exclude `XTCache`
and `System Volume Information` directories regardless of FAT name casing,
and reparse EPUB3 series refinements by collection ID. Version 6 remains
readable for reconciliation, preserving first-seen history. The metadata
cache also advances from version 1 to 2 so stale series cannot be restored.
Development version 8 has the same layout and is also accepted for
reconciliation only, preserving its first-seen history while rebuilding to
release version 7. Rebuilding never deletes source books or system directories.

### Version 6

Each book's name blob now ends with a `uint32_t` series position after the
length-prefixed genre. The value is a sortable encoding of a finite signed
IEEE-754 single-precision number; `0xFFFFFFFF` means missing or invalid. Series
sorting compares folded series name, then this position, then title order. Missing
positions follow numbered books within a series. Calibre `series_index` and
EPUB 3 `group-position` supply the value. Version 5 and earlier indexes rebuild
on the next Library scan; EPUB metadata is reread when enabled to obtain the new
field, while `firstSeen` history survives reconciliation.

### Version 5

Date Added now uses the filesystem creation timestamp. A title-ordered array of
`uint32_t` packed FAT creation date/times follows the five `uint16_t` sort
permutations and precedes the aligned name section. A zero value means the
creation timestamp is unavailable; `firstSeen` orders books with equal or
missing timestamps, and zero sorts before dated values in ascending order. The
128-byte book record still stores modification time
separately for EPUB metadata freshness. Version 4 indexes rebuild on the next
Library scan, retaining metadata and `firstSeen` values from the old index.
Header flag bit 2 marks an arrival order that fell back to `firstSeen` because
sorting by creation time ran out of memory; the next scan retries it. Version 4
uses only bits 0 and 1, so its flags remain valid during reconciliation.

### Version 4

Two more `uint16_t` permutations follow arrival order: series order and genre
order. Both use folded EPUB metadata, place missing values last in ascending
order, and use title order to break ties. The header, records, and name blobs
remain compatible with version 3. During the one-time rebuild, version 3
metadata and `firstSeen` arrival history are reused for unchanged books.

### Version 3

The Library index adds two length-prefixed fields after source author in each
book's name blob: series and genre. The fixed-size header and record layout stay
the same. A version 2 index is read once during rebuilding so existing
`firstSeen` values survive; the new index is then written as version 3.
Series and genre are read only from EPUB metadata. The library treats the first
`dc:subject` value as genre, and reads Calibre or EPUB 3 series metadata.

### Version 2

Version 2 added EPUB title and author metadata, the file modification time,
and source-author spelling to the original Library index. Its header and
128-byte records are compatible with version 3 reconciliation; its name blobs
do not contain series or genre.

### Version 1

`LibraryIndexFile` (`lib/LibraryIndex/LibraryIndexFile.{h,cpp}`) reads the
`CLX1` on-disk index for the Library screen: one sorted, searchable
snapshot of up to 32,767 books on the card, built by `LibraryBuilder` so paging,
sorting, and searching the shelf cost a handful of seeks instead of a
directory walk per screen. The format itself (`lib/LibraryIndex/LibraryFormat.h`)
is free of `HalStorage` and Arduino so its layout and validation rules are
host-testable (`test/library_format`, `test/library_index_file`).
Builds keep RAM flat on every device: each sort holds a fixed buffer and spills
sorted runs to the card when a library outgrows it, and the previous index is
matched through a sorted file rather than an in-RAM table. While building, the
transient files `library.stage`, `library.stage.f`, `library.prior`,
`library.rename`, `library.order`, `library.authors`, `library.canon`, and
`library.runs` live in `/.crosspoint`; every build removes them when it ends. If
the scan finds another book beyond the limit, the rebuild fails and keeps the
previous index instead of publishing a partial shelf.

Every section starts on a 512-byte boundary. Records are a fixed 128 bytes
each, so record `k` always lives at `recordStart + 128*k` with no offset table
to load first, and 32 records exactly fill a 4096-byte scan buffer. Five
`uint16_t` permutation arrays (surname, first name, arrival, series, then genre
order) and one `uint32_t` creation-time array let those sorts page without
re-sorting on every open;
Title order needs no permutation because the record section is already
title-sorted.

The index is disposable: a bad magic, an unknown format/fold version, a size
mismatch (a build interrupted by power loss cannot pass, since `selfSize` is
checked against the real file size), or an inconsistent section layout all
cause a full rebuild rather than a crash or silently wrong output. A fold
version bump alone (the text-normalisation rules changed) can be handled by
reconciliation instead: `openForReconciliation()` accepts stale sort/search
keys so each book's `firstSeen` arrival order survives across the rebuild
even though its fold and permutations are regenerated.

CrossInk's format version is `6`; older indexes rebuild automatically. Versions
2 through 5 can be read for reconciliation so arrival history survives. The fold
version is `3`.

```c++
struct ClixHeader {            // 64 bytes, padded to the first 512-byte sector
    char magic[4];              // "CLX1"
    u8 formatVersion;           // 6
    u8 foldVersion;             // 3
    u8 flags;                   // bit0: ranks degraded, bit1: dedup degraded, bit2: arrival degraded
    u8 metadataEnabled;         // 0 or 1
    u16 bookCount;
    u16 folderCount;
    u16 nextFirstSeen;
    u16 padding1;
    u32 folderStart;
    u32 folderLen;
    u32 recordStart;
    u32 permStart;
    u32 nameStart;
    u32 nameLen;
    u32 selfSize;                // expected total file size; truncation guard
    u8 reserved[20];
};

struct ClixRecord {             // exactly 128 bytes; record k @ recordStart + 128*k
    u32 nameOff;                 // offset into the name blob, from nameStart
    u32 fileSize;                // captured while the dirent was open
    u16 firstSeen;
    u16 folderId;                // index into the folder table
    u8 nameLen;
    u8 foldLen;
    u8 authorKeyLen;
    u8 metadataStatus;           // 0 not attempted, 1 extracted, 2 failed
    char fold[96];               // folded sort/search key
    char authorKey[12];          // order-insensitive author identity
    u32 modificationTime;        // packed FAT date/time, or 0 if unavailable
};

struct ClixFolderHeader {        // one per indexed folder, back to back
    u8 pathLen;                  // 1..255; path bytes follow, no trailing '/'
};
```

The name blob for each record (found via `nameOff` into the `names` section)
holds, back to back: an 8-byte FNV-1a path hash of the book's complete path
(the identity used by rebuild reconciliation and by "is this book already in
the index" lookups), the filename, then five length-prefixed fields —
display author, title, the pre-spelling-harmonisation source author, series,
and genre. Version 6 appends the four-byte series position.

## `/.crosspoint/library.meta` and `/.crosspoint/library.metd`

### Version 2

Version 2 keeps the binary layout unchanged and rejects version 1 extraction
results so library scans rebuild series data using ID-based EPUB3 resolution.

Collection resolution accepts up to eight exact IDs in a shared 2048-byte arena;
oversized IDs and candidates exceeding the budget are ignored rather than joined
to the wrong title or position. Text fields retain the 512-byte UTF-8-safe limit,
Calibre series metadata takes precedence, and parser indexes remain strings.
The reader's `book.bin` version is unchanged: it stores no series fields, and
`Epub::loadMetadata` already bypasses it when series metadata is requested.

### Version 1

`LibraryMetadataCache` (`lib/LibraryIndex/LibraryMetadataCache.{h,cpp}`) keeps
EPUB metadata from the moment each book is parsed, independent of whether the
Library build that parsed it finishes. A later build looks a book up only when
the previous `library.idx` cannot supply reusable metadata, so a cancelled or
failed scan resumes without re-parsing what it already read. Failed parses are
not stored. A book is identified by its complete-path FNV-1a hash (the same
`clixPathHash` the index uses), file size, and packed FAT modification time;
books with no modification time are never cached.

`library.meta` holds a 32-byte header padded to 512 bytes, then 65,536 16-byte
slots of an open-addressing hash table (linear probing, at most 64 probes). An
all-zero slot is empty. A slot whose check does not match is skipped. There is
one slot per path; storing a changed book replaces its slot's payload offset.

`library.metd` is append-only. Each record is a 32-byte header followed by
title, author, series, and genre bytes (each at most 255 bytes, cut at a UTF-8
boundary). Payloads are written before the slot that points at them, and every
read verifies the record checksum, so a torn write costs a re-parse rather than
wrong metadata. The cache is discarded and recreated when the header does not
validate, more than 75% of slots are used, or the payload passes 64 MiB. Bump
the cache version whenever the set of extracted metadata fields changes.

```c++
struct CacheHeader {             // 32 bytes at offset 0
    char magic[4];               // "CLM1"
    u8 version;                  // 1
    u8 padding[3];
    u32 slotCount;               // 65536
    u32 usedSlots;               // slots ever claimed; written on close
    u8 reserved[16];
};

struct CacheSlot {               // slot i @ 512 + 16*i
    u64 pathHash;
    u32 payloadOffset;           // into library.metd
    u32 check;                   // FNV-1a of pathHash and payloadOffset, low bit set
};

struct PayloadHeader {           // 32 bytes, then the four strings back to back
    u32 magic;                   // "CLMP"
    u64 pathHash;
    u32 fileSize;
    u32 modificationTime;
    u32 seriesPosition;          // same encoding as library.idx version 6
    u8 titleLen;
    u8 authorLen;
    u8 seriesLen;
    u8 genreLen;
    u32 checksum;                // FNV-1a of this header (checksum zeroed) and the strings
};
```

## `book.bin`

### Version 10

`book.bin` stores EPUB metadata plus lookup tables for spine and TOC entries.
The current firmware writes this version from `BookMetadataCache`.
Version 10 rebuilds metadata with namespace-aware OPF parsing so optimizer-generated
XML prefixes do not leave an empty chapter list. The binary layout is unchanged.
Version 9 stores book and TOC title strings NFC-composed so decomposed
diacritics render correctly with device fonts. It also rebuilds metadata after
the EPUB guide start-reference handling changed.

ImHex pattern:

```c++
import std.mem;
import std.string;
import std.core;

#define EXPECTED_VERSION 10
#define MAX_STRING_LENGTH 65535

struct String {
    u32 length [[hidden, comment("String byte length")]];
    if (length > MAX_STRING_LENGTH) {
        std::warning(std::format("Unusually large string length: {} bytes", length));
    }
    char data[length] [[comment("UTF-8 string data")]];
} [[sealed, format("format_string"), comment("Length-prefixed UTF-8 string")]];

fn format_string(String s) {
    return s.data;
};

struct Metadata {
    String title [[comment("Book title")]];
    String author [[comment("Book author")]];
    String language [[comment("Book language code")]];
    String coverItemHref [[comment("Path to cover image")]];
    String textReferenceHref [[comment("Path to guided first text reference")]];
};

struct SpineEntry {
    String href [[comment("Resource path")]];
    u32 cumulativeSize [[comment("Cumulative uncompressed spine size through this entry")]];
    s16 tocIndex [[comment("Index into TOC, or inherited/previous TOC index when no direct entry exists")]];
};

struct TocEntry {
    String title [[comment("Chapter/section title")]];
    String href [[comment("Resource path")]];
    String anchor [[comment("Fragment identifier")]];
    u8 level [[comment("Nesting level")]];
    s16 spineIndex [[comment("Index into spine (-1 if none)")]];
};

struct BookBin {
    u8 version;
    if (version != EXPECTED_VERSION) {
        std::error(std::format("Unsupported version: {} (expected {})", version, EXPECTED_VERSION));
    }

    u32 lutOffset [[comment("Offset to lookup tables")]];
    u16 spineCount;
    u16 tocCount;

    Metadata metadata;

    u32 currentOffset = $;
    if (currentOffset != lutOffset) {
        std::warning(std::format("LUT offset mismatch: expected 0x{:X}, got 0x{:X}", lutOffset, currentOffset));
    }

    u32 spineLut[spineCount] [[comment("Spine entry offsets")]];
    u32 tocLut[tocCount] [[comment("TOC entry offsets")]];

    SpineEntry spines[spineCount];
    TocEntry toc[tocCount];
};

BookBin book @ 0x00;

u32 fileSize = std::mem::size();
u32 parsedSize = $;
if (parsedSize != fileSize) {
    std::warning(std::format("Unparsed data detected: {} bytes remaining at offset 0x{:X}", fileSize - parsedSize, parsedSize));
}
```

## `reader_settings.bin`

### Version 17

Each EPUB cache directory may contain `reader_settings.bin`. Missing files mean
the book uses global Reader settings and the default auto-page-turn interval.

Version 1 stored only:

- `u8 version`
- `u16 autoPageTurnSeconds`

Version 2 stores flags before the full reader-settings snapshot. Version 3 adds
the EPUB word-spacing level to that snapshot. Version 4 adds the EPUB indexing
method (`0` = incremental, `1` = full section). Version 5 appends a per-book
dictionary SD-font family name. Version 6 stores reader font sizes as physical
point sizes, version 7 appends the dictionary font's selected point size, and
version 8 splits the screen margin into vertical and horizontal values. Version
9 removes the obsolete per-book Dark Mode byte: Dark Mode is now a global
display setting. Version 10 appends a field mask so a book overrides only the
reader settings that differ from its current global defaults. Version 2-9
records with the custom-settings flag keep their full snapshot as an override
when migrated; they cannot distinguish past manual edits from automatic ones.
Version 11 appends the image-grayscale toggle after the mask and moves the SD-font
mask bit from 18 to 19. Older records retain their existing overrides and inherit
the global image-grayscale setting. This drawing-only setting does not invalidate
EPUB layout or image caches.
Version 17 appends `u8 wordHoldAction` when the book overrides the global
Long-press Text setting. Books that use the global setting are still saved as
version 16. Versions 1–16 inherit the global action. This setting does not
affect EPUB layout caches.

Version 16 appends `u8 ruledLines` (0 Off, 1 Light, 2 Medium, 3 Dark), with override bit 24. Older books inherit the global setting. Changing the shade redraws the page using its existing layout.

Version 15 appends `u8 twoToneTextAA` (0 off, 1 on), with override bit 23. Older records inherit the global EEGO text AA quality. Changing it preserves the EPUB layout cache.

Version 14 appends `u8 textDarkness` (0 Normal, 1 Dark, 2 Darker), with override bit 22. Older records inherit global text darkness. This affects glyph shading only; existing EPUB layout caches remain valid.

Version 13 appends `u8 publisherFonts` (0 Off, 1 Ignore Body Font, 2 All Text), with override bit 21. Versions 1–12 retain their previous fields and inherit the global publisher-font mode.

Version 12 appends `u8 characterSpacing` (0–10 encodes -5–+5, default 5), with override bit 20. Existing field bits, including the SD font at bit 19, stay unchanged. Older records inherit global character spacing. Each displayed step adjusts inter-character gaps by half a pixel; spaces keep their word-spacing behavior.

The file can preserve an auto-page-turn interval without forcing custom
font/layout settings for the book. It also stores a per-book EPUB render mode override,
which can be changed from book action menus before opening the book so a
problematic EPUB can be moved to Balanced or Light rendering without entering
the reader first. Safe Mode also uses this file to save Light rendering with
embedded styles, Focus Reading, and Guide Dots disabled after that final
fallback successfully opens a difficult book.

```c++
struct ReaderSettingsBin {
    u8 version; // 16 or 17
    u8 flags;   // bit 0 = at least one custom reader field, bit 1 = custom auto-page-turn interval, bit 2 = render mode override, bit 3 = dictionary font override, bit 4 = Safe Mode override
    u16 autoPageTurnSeconds;
    u8 renderMode; // 0 = CrossInk Default, 1 = Balanced, 2 = Light

    u8 fontFamily;
    u8 readerFontPointSize; // physical point size; versions 2-5 stored a size slot
    u8 lineHeightPercent;
    u8 wordSpacing; // 0 = natural; 1-4 add 10px per level; 5-8 encode -1..-4 (20% tighter per level)
    u8 orientation;
    u8 screenMarginVertical;
    u8 screenMarginHorizontal;
    u8 publisherPageNumbers;
    u8 paragraphAlignment;
    u8 embeddedStyle;
    u8 hyphenationEnabled;
    u8 textAntiAliasing;
    u8 imageRendering; // 0 = display, 1 = placeholder, 2 = hide
    u8 extraParagraphSpacing;
    u8 forceParagraphIndents;
    u8 focusReadingEnabled;
    u8 guideReadingEnabled;
    u8 snapshotRenderMode;
    u8 indexingMethod; // 0 = incremental, 1 = full section
    char sdFontFamilyName[64];
    char dictionarySdFontFamilyName[64]; // meaningful only when flag bit 3 is set
    u8 dictionaryFontPointSize; // 0 = follow reader size
    u32 readerSettingsOverrideMask; // bits 0-17 = snapshot fields excluding snapshotRenderMode; bit 18 = imageGrayscale; bit 19 = sdFontFamilyName
    u8 imageGrayscale; // 0 = BW only, 1 = grayscale (default)
    u8 characterSpacing; // 0..10 encodes -5..+5; override bit 20
    u8 publisherFonts; // 0..2; override bit 21
    u8 textDarkness; // 0 Normal, 1 Dark, 2 Darker; override bit 22
    u8 twoToneTextAA; // 0 off, 1 on; override bit 23
    u8 ruledLines; // 0 Off, 1 Light, 2 Medium, 3 Dark; override bit 24
    u8 wordHoldAction; // version 17 only: 0 Look Up, 1 Clip, 2 Ask
};
```

The Images UI combines `imageRendering` and `imageGrayscale` without changing
these stored fields or override bits. **Display** uses `(0, 1)` and
**Display (B&W)** uses `(0, 0)`. The global settings JSON retains the same pair;
web settings expose the combined choices in display order.

## Sync files

`sync_pending.bin`, `sync_state.bin` and each book's `sync.bin` share one
crash-safe pattern (`src/sync/SyncFiles.cpp`). A change writes `<name>.tmp`,
closes it, renames the current file to `<name>.bak`, then renames the temp file
into place. When there is no current file (first write, or recovering from the
backup) the temp file is renamed straight into place and `.bak` is kept. Every
file ends with a little-endian `uint32` CRC32 (`uzlib_crc32`) of all bytes
before it. A reader checks the CRC first. If the main file is missing but a
CRC-valid `.tmp` exists (power lost between the two renames), that newest copy
is renamed into place and used; otherwise it falls back to `.bak`. If nothing
valid remains the file starts fresh (see below). Integers are little-endian.

### `/.crosspoint/sync_pending.bin` (version 1)

Books whose local state changed since their last successful upload.

| Field | Type | Notes |
| --- | --- | --- |
| version | `uint8` | `1` |
| entries | repeated | until the CRC |
| entry.mask | `uint8` | `1` progress, `2` reading stats, `4` clippings |
| entry.path | `uint16` length + bytes | absolute book path, at most 1024 bytes |
| crc | `uint32` | |

Entries are only added while a sync account exists, and stats/clippings bits
only while their What to Sync toggle is on. An entry is removed when its mask is
empty. The file is never deleted; an empty list is just the version byte. If it
and its backup are both unreadable after a catch-up has completed, the catch-ups
in `sync_state.bin` are reset so they run again.

### `/.crosspoint/sync_state.bin` (version 2)

| Field | Type | Notes |
| --- | --- | --- |
| version | `uint8` | `1` |
| baseUrl | `uint16` length + bytes | account this state belongs to |
| username | `uint16` length + bytes | |
| flags | `uint8` | bit 0 stats caught up, bit 1 clippings caught up |
| statsCatchupId | `uint32` | non-zero while a stats catch-up is unfinished |
| clippingsCatchupId | `uint32` | same for clippings |
| nextStampId | `uint32` | next catch-up/walk id; random start, never reused |
| scopes | repeated | version 2: prepared sync scopes, until the CRC |
| scope.path | `uint16` length + bytes | folder, or `/` for the whole card; at most 255 bytes |
| scope.flags | `uint8` | bit 0 prepared, bit 1 stats caught up, bit 2 clippings caught up |
| scope.cursor | `uint32` | change feed cursor for this scope |
| scope.lastSynced | `uint32` | stamp id of the last sync; the oldest is dropped beyond 32 scopes |
| scope.walkId | `uint32` | non-zero while the scope's first walk is unfinished |
| scope.statsCatchupId | `uint32` | unfinished stats catch-up for this scope |
| scope.clippingsCatchupId | `uint32` | unfinished clippings catch-up for this scope |
| crc | `uint32` | |

Version 1 files (no scopes) are read and rewritten as version 2. A different
base URL or username reads as a fresh state (catch-ups and first walks run
again). Scopes are streamed one at a time, so RAM use does not grow with the
list.

### `/.crosspoint/sync_ids.bin` (version 1)

Document id -> book path for books with saved progress, stats or clippings on
this reader, read by the progress pull. XTC books and finished books are never
recorded. Unlike the other sync files it is appended to, so each record carries
its own CRC and there is no trailing file CRC; rewrites (rename, removal,
compaction) still use the `.tmp` swap. A confirmed Document Matching change
deletes it, together with `sync_parked.bin` and every scope's cursor, first walk
and catch-ups in `sync_state.bin`.

| Field | Type | Notes |
| --- | --- | --- |
| version | `uint8` | `1` |
| method | `uint8` | `DocumentMatchMethod`; another method reads as an empty map |
| generation | `uint32` | changes whenever the file is created anew, compacted, or rebuilt after a corrupt entry |
| headerCrc | `uint32` | CRC32 of the 6 bytes above |
| entry.id | 16 bytes | raw KOReader document MD5 |
| entry.path | `uint8` length + bytes | absolute book path, at most 255 bytes |
| entry.crc | `uint32` | CRC32 of the entry's id, length and path |

A torn append only loses that entry: the next record finds the partial tail and
rewrites the file before appending. If the main file is missing after a crash
between the two renames, a `.tmp` with a valid header is promoted, else the
`.bak`. Copies of a file in binary mode share an id, so an id can map to several
paths.

### `/.crosspoint/sync_parked.bin` (slot version 1)

Remote positions from the change feed that the pull could not apply: books not
on this reader (or not in `sync_ids.bin`), books never opened here, failed
applies, and Ask on conflicts' Skip book. At most 32 fixed 384-byte slots; a
change sharing a hash with a parked one replaces it in place, else the first
empty slot is used, else the oldest (by remote timestamp) is overwritten. A slot
whose CRC does not match (torn write, or zeroed by a removal) is empty. There is
no file header or file CRC. Removing the last valid entry deletes the file, so
opening a book with nothing kept stops at the missing file.

| Offset | Field | Type | Notes |
| --- | --- | --- | --- |
| 0 | version | `uint8` | `1`; `0` = empty slot |
| 1 | hashCount | `uint8` | 1-4 |
| 2 | flags | `uint8` | bit 0: rich position present |
| 3 | reserved | `uint8` | |
| 4 | hashes | 4 x 16 bytes | raw document MD5s: canonical first, then aliases |
| 68 | percentage | `float` | |
| 72 | timestamp | `int64` | remote write time |
| 80 | pctQ | `uint32` | rich position |
| 84 | spine, page, pages, paragraph | 4 x `uint16` | rich position; paragraph 0 = none |
| 92 | device | 32 bytes | remote device name, NUL-padded |
| 124 | xpath length | `uint16` | at most 252; longer positions are not parked |
| 126 | xpath | 252 bytes | |
| 380 | crc | `uint32` | CRC32 of bytes 0-379 |

### `<book cache>/sync.bin` (version 2)

In the book's `epub_<hash>/` or `xtc_<hash>/` folder; only written when that
folder already exists.

| Field | Type | Notes |
| --- | --- | --- |
| version | `uint8` | `1` |
| hasId | `uint8` | `1` when `id` is valid |
| method | `uint8` | `DocumentMatchMethod` the id was computed with |
| id | 16 bytes | raw KOReader document MD5 |
| fileSize | `uint32` | book size when `id` was recorded; binary matching samples the current file at lookup |
| statsStamp | `uint32` | stats catch-up id that last sent this book |
| clippingsStamp | `uint32` | clippings catch-up id that last sent this book |
| walkStamp | `uint32` | version 2: first-walk id that finished this book |
| idsGeneration | `uint32` | version 2: `sync_ids.bin` generation the book was recorded in; 0 = not recorded |
| crc | `uint32` | |

Version 1 records are read with both new fields 0.

Cache clears preserve `sync.bin` and its `.bak`/`.tmp` recovery files. File
replacements clear the cached document id and map generation in both the main
record and backup, retaining the catch-up and first-walk stamps. Saved data is
queued for sync again; the next document lookup recalculates the id even when
the replacement has the same file size. No binary format version changes.

## `/.crosspoint/clippings/<bookType>_<crc32(path)>.bin`

### Versions 1-7

Clipping files store the per-book EPUB clipping list used by the reader. A
saved clipping is also what CrossInk renders as an in-reader highlight; there is
no separate highlight file. The file lives in `/.crosspoint/clippings/` instead
of the EPUB render-cache directory so clearing/rebuilding layout cache does not
delete user clippings.

The current implementation only writes EPUB clipping files, so `bookType` is
`epub`. The numeric suffix is `uzlib_crc32()` of the book's SD-card path, for
example:

```text
/.crosspoint/clippings/epub_1234567890.bin
```

Binary layout:

- `[0]` version (`1`, `2`, `3`, `4`, `5`, `6`, or current version `7`)
- `[1-2]` clipping count (`uint16_t` LE, maximum `256`)
- book title (`String`)
- book author (`String`)
- book path (`String`)
- version 5: pending deletion count (`uint16_t` LE, maximum `256`), then that
  many server clipping IDs (`String`, 1–64 printable ASCII bytes each)
- version 6 uses the same deletion list with a 16-byte scope prefix on each ID
- repeated clipping records:
  - `spineIndex` (`uint16_t` LE)
  - `startPage` (`uint16_t` LE)
  - `endPage` (`uint16_t` LE)
  - `pageCount` (`uint16_t` LE, at least `1`)
  - `startWordIndex` (`uint16_t` LE)
  - `endWordIndex` (`uint16_t` LE)
  - `wordCount` (`uint16_t` LE)
  - `paragraphIndex` (`uint16_t` LE, `UINT16_MAX` when unavailable)
  - `timestamp` (`uint32_t` LE, Unix UTC seconds; `0` when no valid clock is
    available; older records may contain boot-relative seconds)
  - versions 3–7: reader layout signature (`uint32_t` LE; font, spacing,
    viewport, and other section-layout inputs)
  - versions 4–7: table selection (`uint16_t` LE; `UINT16_MAX` for non-table text)
  - version 7: `sourceStart`, `sourceEnd` (`uint32_t` LE each), a half-open
    source character range; both `UINT32_MAX` when not yet known. The pair
    `UINT32_MAX, 0` blocks whole-word migration for an ambiguous subword range
  - version 5: server clipping ID (`String`, maximum 64 bytes; empty for a
    local selection that has never been prepared for upload), then a local
    upload marker (`uint8_t`, `0` or `1`; imported records retain `0`)
  - versions 6–7 use the same ID and flag fields. Bit 0 marks a local upload and bit 1 indicates a 16-byte scope prefix on the stored ID.
  - `chapterTitle` (`char[48]`, null-terminated/truncated)
  - version 1: selected text (`String`; legacy files were written with a
    `512`-byte in-app limit)
  - versions 2–7: selected-text length (`uint16_t` LE) followed by that many
    UTF-8 bytes (the current in-app limit is `4096` bytes, defined by
    `CLIPPING_TEXT_MAX`)

The clipping selector has a separate navigation bound: it exposes at most
`240` visible words from at most three pages. This is a bounded in-memory
selection window for low-memory devices, not a character-count limit. The
selected text is still stored separately and is limited to `4096` UTF-8 bytes.

Version 7 adds stable source ranges: zero-based Unicode codepoint positions in
that spine item's decoded body text. Head/style/script/title and ruby fallback
`rp` text do not count; CSS-hidden body text and ruby annotations do count.
Synthetic list markers and layout-inserted hyphens do not consume source
positions. NFC composition, removed soft hyphens/BOMs, and hidden inline runs
retain their original source character counts. Compact low-memory table tokens
with hidden inline gaps keep unknown coordinates rather than guessing them.
Rendered words retain these ranges through wrapping, bidi reordering, reading
aids, and both complete and partial page caches. Highlight rendering checks
source-range overlap, so matching phrases elsewhere cannot acquire a marker.
Clipping jumps verify source ranges in a bounded neighborhood of the estimated
page. The older visible-text progress coordinate remains separate and unchanged.

Versions 1–6 remain readable and rewrite as version 7 without discarding text,
IDs, or deletion scopes. An old clipping can gain source endpoints when its
saved page/word coordinates and layout signature are still verifiable, and
streamed comparisons confirm that the saved quote contains the complete outer
words. Simple dictionary subword selections use their exact character bounds;
interior bounds in a composed/stripped token without an exact map remain
unresolved instead of expanding onto neighboring text. Endpoints
are collected in memory and saved at the existing store save/unload boundary.
Ambiguous old layouts do not trigger text-based highlight guessing; restoring
the original layout and visiting the selected pages enables this migration.
Legacy clipping jumps can still use nearby quote searches.

The two new fields cost eight bytes per clipping record (up to 2 KiB for 256
records). Word source ranges share each rendered line's existing arena, at eight
bytes per word, and selection metadata carries the same two integers.

Version 6 binds each selection to its server, account and document when first
prepared for upload or imported. A new local selection gets a random 128-bit
ID before its first upload. The reader keeps the ID on SD alongside the text.
Two selections of identical text have independent IDs. A deletion travels only
to its original destination and stays queued across account switches and book
moves until that destination accepts it. A book can hold up to 256 pending deletions.

Versions 1–5 remain readable. For previously uploaded local selections,
migration preserves the recorded ID or the legacy timestamp/text hash. If
multiple old selections share that ID, the first keeps it and the others get
new IDs. An unscoped v5 import can be bound by a matching live ID and passage.
V5 deletion records contain no destination, so upgrading skips these entries.
A remote highlight deleted offline before the upgrade may reappear on replay.

Version 7 exchanges stable ranges through the existing optional `start_offset`
and `end_offset` API fields, preserving source positions across devices without
trusting another device's page layout. Missing offsets remain unknown.

Two-way sync exchanges these per-book records, including tombstones, through
`/api/v1/clippings/:document?cursor=…&limit=1&format=reader`. The v2 revision
cursor pages even changes made in the same second. Each applied page checkpoints a cursor in a CRC-protected
`/.crosspoint/clipping-sync/epub_<crc32(path)>.bin` sidecar (version `uint8_t=2`, 16 ASCII hex bytes of scope
fingerprint, `uint64_t` revision, trailing CRC32). Its scope hashes the server
URL, username and document ID; changed accounts/servers/documents or lost sidecars
restart at zero. Failed writes replay safely by ID; Back is checked between
requests. A full book defers additions and replays once after later deletions,
without skipping an unhandled addition. Sidecars are optional download caches;
losing one only repeats the merge. Bulk Sync Books,
Sync Folder and Sync Clippings check local EPUBs even if they have no clippings
yet. Downloads are applied one record at a time after TLS is released, retain
local selections, respect the 256 live-selection limit and resolve highlights
against saved text when device layouts differ. Imported selections are not
uploaded again, preserving server-only notes, colors and source offsets.

Creating a clipping also appends a Kindle-style export entry to
`/My Clippings.txt` on the SD-card root. That text export can keep up to `2000`
bytes of the selected text and is append-only. Removing a clipping from the
reader deletes or rewrites only the binary clipping file; it does not remove
previous entries from `/My Clippings.txt`. Downloading or deleting synced
clippings never reads, appends to, rewrites or imports that text export.

When CrossInk moves an EPUB through its built-in move-to-Read flow, it rewrites
the clipping file under the new path-derived name and removes the old one. If a
book is renamed or moved outside CrossInk, the path hash changes, so the old
clipping file may no longer be associated with the book until the file is moved
back or the clipping store is migrated.

## EPUB `progress.bin` and alternating save slots

EPUB progress uses `progress.bin` and `progress.bin.bak` as alternating slots.
The newest valid sequence wins. A save overwrites only the other slot, without
truncating an existing same-size file or rotating directory entries. A short
write or CRC failure leaves the preceding complete slot readable. Unchanged
progress is not written; existing progress-save debounce remains in effect.

Each new record is 20 bytes, little-endian:

| Offset | Bytes | Value |
| --- | --- | --- |
| 0 | 2 | Spine index |
| 2 | 2 | Page index |
| 4 | 2 | Page count |
| 6 | 4 | Visible-text offset, zero if absent |
| 10 | 1 | Marker `0xC5` |
| 11 | 1 | Flags: bit 0 means visible-text offset is present |
| 12 | 4 | Sequence, compared modulo 2^32 |
| 16 | 4 | IEEE CRC-32 of bytes 0–15 |

Legacy 4-, 6-, and 10-byte records remain readable. Migration writes the other
slot first so an interrupted first save cannot destroy the only legacy copy.
Versioned records take precedence over legacy records. Downgrading firmware
can expose a position one save behind; after a downgrade, legacy writes do not
override a surviving versioned slot on re-upgrade. Export or back up both slots
before switching firmware. This change does not invalidate EPUB layout caches.
TXT and XTC progress formats are unchanged.

### EPUB `progress-path.bin`

This optional file in an EPUB cache lets progress sync find the book without
walking the SD card. It uses the SyncFiles format with a trailing CRC. The
payload is a one-byte version (1) and a length-prefixed absolute EPUB path
(`uint16` length followed by at most 1024 bytes). Progress is still validated
from the existing save slots. Sync checks that the stored path hashes to the
cache directory and that the EPUB exists.

CrossInk records the path on progress writes and updates it on in-app moves
and renames. When a usable older cache lacks a valid path, sync can rediscover
it by walking the card and repair the association for later runs. Orphan lookups are
remembered in retained memory until the card is reconciled, files change
through the reader, or the reader cold-boots after external card edits.

## Reading-stat device ownership

Reading stats now use device-qualified paths. The qualifier is the same hardware
identity used by stats uploads: `crossink-` followed by the twelve lowercase hex
MAC digits. Only the current reader's paths are read, updated, reset, or uploaded:

- `/.crosspoint/global_stats_<reader>.bin` (and `.bak`/`.tmp`).
- Per-book `stats_v7_<reader>.bin`, older versioned variants, and
  `stats_<reader>.bin` inside the book cache directory.
- `/.crosspoint/daily_reading_<reader>/` for daily counters.
- `/.crosspoint/reading_sessions_<reader>/` for the session outbox.

Ownership is carried by the path, including when just one device-qualified file is copied.
Copied files remain stored for their original reader; the receiving reader starts
its own local counters. This prevents stale copied totals from replacing or
adding to the original reader's totals on the server. Foreign pending sessions
are retained rather than uploaded under the receiving reader's identity.

For pre-ownership firmware, `stats_origin.bin` records the legacy owner at the
`.crosspoint` root, and in a book cache when its legacy stats are encountered.
Its SyncFiles payload is version 1 (`uint8_t`) followed by the zero-padded
32-byte reader ID and the standard trailing CRC32. The root claim protects legacy
books not opened yet; the per-book claim also survives a cache-folder-only copy.
Claims are committed before moving legacy files. The owner migrates primary,
backup, and temporary files by rename, or the whole daily/outbox directory.
An incomplete initial claim can retry before any legacy file has moved; read
errors and corrupt published claims remain protected. A failed or conflicting
migration blocks further stats writes until restart so
an empty failed load cannot overwrite recovered history. Cache cleanup preserves
all device-qualified stats and origin records; if the bounded preservation list
is full, cleanup fails before removing files.

Upgrade and open a book on the original reader before copying its card to another
reader. Old files copied before ownership was recorded cannot be attributed
reliably; their first upgraded reader claims them. This migration does not repair
existing duplicated server totals. Keep both slots and origin files in backups.
No EPUB layout-cache reset is required. Reset-aware uploads described below
require an updated Sync server.

## Reading-stat save slots

Local `global_stats.bin` (version 4) and per-book `stats_v7.bin` use the same alternating
primary/`.bak` policy. Their payloads are 175 and 91 bytes,
respectively; each slot appends a 4-byte sequence and a 4-byte IEEE CRC-32 of
the payload plus sequence. Thus stored records are 183 and 99 bytes. Readers
validate the entire record before choosing its sequence. The first migration
preserves the legacy primary. Previous per-book versions and recoverable
legacy `.tmp` files are still accepted by the migration loader.

Nearby sharing and stats backups export the payload without the slot trailer.
Updated readers can read older global payloads, including version 3; older readers
cannot read the new version 4 payload. Both local slots must be included
in raw SD backups. Reset deletes
older per-book fallback files before deleting the newest slot. Global reset
writes an empty newest snapshot through the same interruption-safe save path.

### Counter identities

Global version 4 appends a 16-byte opaque counter identity at offsets 159–174
to the version 3 layout. Per-book version 7 appends the same field at offsets
75–90 to version 6. Older supported payloads use sixteen zero bytes, the reserved
legacy identity. Upgrading a populated snapshot keeps that identity; a missing
snapshot or explicit local reset creates a fresh random identity. The ID and
counters are committed in the same checksum-protected slot. Keep the ID when
copying/restoring a snapshot; do not assign a fresh ID to existing totals.

Daily counters have their own identity because global/book resets do not reset
daily history. `daily_reading_<reader>/counter_id.bin` has SyncFiles payload
`u8 version=1`, 16 identity bytes and CRC32 (21 bytes total). It is immutable and
published before daily records. Existing nonempty directories without an ID
adopt the zero legacy identity. Unreadable, corrupt or newer markers block daily
recording/upload rather than inventing another identity for the same history.
Monthly counter payloads remain version 2 and their sequence field is unrelated
to the counter identity. Include this marker in daily-directory backups.

Uploads retain the hardware `device_id` and send `counter_id` as 32 lowercase
hex digits on each snapshot and each daily item. New firmware writes through
`/api/v1/stats/counters/global` and `/api/v1/stats/counters/books`, requiring
`counter_ids: 1` in acknowledgments. There is no fallback to legacy write URLs:
an old server cannot silently overwrite history after dropping an unknown ID.
The server combines lifetimes within each hardware reader, protects counters
against stale retries, and preserves separate daily lifetimes across card resets.
It does not download these combined totals into local upload counters.

Each book/global stats instance grows by 16 bytes. Daily identity caching uses
16 bytes plus a readiness flag; the two-slot scratch buffers grow by 32 bytes
in total. Upload buffers remain fixed at 1536 bytes, with a 33-byte stack buffer
for hex serialization and no new device heap allocation for identities.
The optional nearby-sharing activity also grows by 144 bytes (eight queued
snapshots and its local export); its existing activity allocation gate is unchanged.

## `stats_v7.bin`

Version 7 is version 6 plus the 16-byte counter ID at offsets 75–90. Its total
payload size is 91 bytes. Reads retain version 6 checksum slots and all supported
older migration sources. Saves write version 7; reset publishes an empty version
7 snapshot with a new ID after removing fallback sources. EPUB caches are unchanged.

## `stats_v6.bin`

### Version 6

Version 6 extends the 73-byte version 5 layout below to 75 bytes:

- `[0]` version (`6`)
- `[1-72]` unchanged version 5 fields
- `[73-74]` `paceFractionMillis` (`uint16_t` LE, `0..999`)

Reading pace is `avgSecondsPerForwardPage * 1000 + paceFractionMillis`
milliseconds per forward page, capped at `65535000` ms. The fraction is zero
at that cap. Fractional precision is preserved across updates and reopen.
The whole-second field and sync payload retain their existing units.

When absent, reads try `stats_v5.bin`, `stats_v4.bin`, then legacy `stats.bin`.
Older payloads start with a zero fractional part. Saves write version 6 inside the checksum envelope described above;
older versioned snapshots remain migration sources. Reset removes
all supported versioned snapshots and recovery files to avoid restoring old
history. This stats-only change does not invalidate EPUB layout caches.

## `stats_v5.bin`

### Version 5

`stats_v5.bin` stores per-book reading statistics for stats schema version 5.
Versioned filenames let firmware branches with different stats schemas keep
their own per-book stats files without overwriting each other. Version 5 extends
version 4 with a cached live reader book time-left estimate so Home and Reading
Stats can show the same estimate the reader last computed.

When `stats_v5.bin` is missing, CrossInk can read the previous versioned stats
filename (`stats_v4.bin` for version 5, `stats_v5.bin` after a future version 6
bump) before falling back to legacy `stats.bin` files with compatible stats
payloads. Future changes are always saved to the current versioned filename.

Binary layout:

- `[0]` version (`5`)
- `[1-2]` `sessionCount` (`uint16_t` LE)
- `[3-6]` `totalReadingSeconds` (`uint32_t` LE)
- `[7-10]` `totalPagesTurned` (`uint32_t` LE)
- `[11]` `isCompleted` (`uint8_t`)
- `[12-13]` `avgSecondsPerForwardPage` (`uint16_t` LE)
- `[14-15]` `paceSampleCount` (`uint16_t` LE)
- `[16]` flags (`bit0=startDateManual`, `bit1=finishedDateManual`)
- `[17-20]` `startDate` (`year uint16_t` LE, `month uint8_t`, `day uint8_t`)
- `[21-24]` `finishedDate` (`year uint16_t` LE, `month uint8_t`, `day uint8_t`)
- `[25-40]` `timeOfDaySeconds[4]` (`uint32_t` LE each)
- `[41-68]` `dayOfWeekSeconds[7]` (`uint32_t` LE each)
- `[69-72]` `estimatedTimeLeftSeconds` (`uint32_t` LE, `0` means unavailable)

## EPUB decoded-image revision 2 (2.0.0)

Generated covers and thumbnails end in `_v2.bmp` (adaptive thumbnails use
`_fit_v2.bmp`); inline pixel caches end in `_v2.pxc`. This changes the cache
identity after the progressive JPEG decoder correction, so distorted pixels
from older firmware are not reused. Old thumbnail paths have no fallback.
Recent-book artwork references normalize to the current thumbnail pattern
on load, including legacy binary stores. Carousel's existing artwork key
includes those paths and thumbnail availability, invalidating old snapshots.
Images regenerate as needed; this does not change book paths, bookmarks,
clippings, progress or statistics. The PXC byte layout itself is unchanged.

## SD bitmap content-size identity

SD `.cpfont` families with optional EPUB sizes include content-layout revision `1`
in their combined reader font identity. Secondary-size ligatures remain resident
through cache cleanup, so measurement and drawing use the same glyph substitutions.
The new identity rebuilds existing full and partial layouts for these families;
body-only and built-in font identities stay unchanged. No binary payload changes.

On X3 and X4, larger EPUB text uses the loaded bitmap. A larger SD font no
longer participates in the reader font identity, so cached layouts that used
one rebuild automatically.

## Inline EPUB image pixel cache (`.pxc`)

Inline images use separate target-sized Gray (`_gray_v4.pxc`) and monochrome
(`_mono_v1.pxc`) cache identities. Both use the existing 2-bit packed rows;
monochrome stores only black (0) and white (3), including in Night Mode. Older
pixel-cache names are ignored and can be regenerated without invalidating
chapter layout or reading progress. Optimizer sidecars are only usable for Gray
and at their exact dimensions; mismatches fall back to the source EPUB image.

## `section.bin`

### Version 118 (current release)

Complete sections use version 118 and partial sections use `0xE7`. Block-styled spans can affect pagination. In the optional per-word font-size byte, bits 0–5 store the point size, bit 6 marks a black background on the preceding space, and bit 7 hides the glyphs while retaining their layout width.

The stored word-layout identity also rebuilds older non-Light layouts on
bitmap-only devices and older publisher-styled, non-Light layouts on
scalable-font devices. The header and page payloads keep the same format.

### Version 115

Ruled prose centers the regular ascender-to-baseline band between rules. The binary layout matches version 114. Complete sections use version 115 and suspended sections use `0xE4`.

### Version 114

Ruled prose sits one pixel lower. Capital-only rows center their visible ink. A row can grow one pixel to retain clearance. The binary layout matches version 113. Complete sections use version 114 and suspended sections use `0xE3`.

### Version 113

Ruled prose uses a common font baseline. The binary layout matches version 112. Complete sections use version 113 and suspended sections use `0xE2`.

### Version 112

Each text block stores a signed 16-bit text offset after its row height so selections and rules share the centered layout. A boolean after Guide Dots records whether the page layout reserves space for ruled lines.
Changing between Off and a shade rebuilds the section. All three shades share one layout.
Complete sections use version 112 and suspended sections use `0xE1`.

### Version 111

Smaller publisher body-font declarations no longer shrink prose below the
reader-selected size. Complete section caches use `111`; suspended partial
caches use `0xE0`. Both previous layouts rebuild automatically, without deleting
reading progress or requiring a manual cache reset. CSS rule-cache data is unchanged.

### Version 110

Image-backed `<hr>` elements retain a visible fallback line when publisher CSS
hides their borders. Complete section caches use byte `110`; suspended partial
caches use `0xDF`. Earlier layouts rebuild automatically. CSS rule cache revision
`22` adds one background-image-presence byte after `initialLetter` and defined
bit 30, making the style payload 97 bytes. Image URLs and pixels are not cached;
the existing centered rule is used instead of decoding CSS background images.

### Version 109

Complete caches use `109` and suspended partial caches use `0xDE`. Both rebuild
automatically to restore drop caps marked only by an oversized opening span,
including initials inside nested bold or font-family spans. The binary payload
and saved reading progress are unchanged.

### Version 108

Complete caches use `108` and suspended partial caches use `0xDD`. Both rebuild
automatically because runtime TrueType/OpenType advances no longer round up
before the final pixel snap, which can change line breaks and word positions.
The scalable-font adapter revision advances to `10` so built-in and SD outline
font identities also reflect the changed metrics. Kerning, bitmap fonts and
`.cpfont` metrics are unchanged. The binary payload, book metadata and saved
reading progress are preserved.

### Version 107

Complete caches use `107` and suspended partial caches use `0xDC`. Both rebuild
to apply publisher spacing and subtitle alignment in chapter heading groups.
The binary payload is unchanged.

### Version 106

The post-RC development cache revisions are retained when merging the release
branch, so the first 2.0.0 RC's `84` / `0xC5` caches cannot bypass the newer
layout fixes below. CSS rules use the release-normalized revision `21`.

Complete caches use `106`; suspended partial caches use `0xDB`. Each TextBlock
header adds `u8 sourceRangesPresent` after `wordSizesPresent`, before
`characterSpacing`. When present, the existing arena starts with one pair of
`u32 sourceStart, sourceEnd` per word, before its 16-bit arrays. Equal endpoints
represent synthetic text; both `UINT32_MAX` represent unavailable coordinates.
Old complete and partial caches rebuild automatically to supply stable clipping
anchors; saved clippings live separately and are retained.

### Version 105

Complete caches use `105`; suspended partial caches use `0xDA`. CSS rules now
remain active below 48 KiB free heap. Both cache types rebuild automatically
so layouts previously cached without styles are corrected. The binary payload
is unchanged and reading progress is preserved.

### Version 104

Complete caches use `104`; suspended partial caches use `0xD9`. Chapter-wrapper
closing spacing now stays above the first body paragraph instead of leaking
below it. Both cache types rebuild automatically; the binary payload is
unchanged and reading progress is preserved.

### Version 84 (2.0.0)

The release normalizes development versions 84–103 to `84` for complete
caches and `0xC5` for suspended partial caches, exactly one step after
v1.6.1's `83` / `0xC4`. CSS rules similarly advance from `20` to `21`.
Both section types and CSS rules rebuild automatically; book metadata,
saved reading positions, bookmarks and reading history are preserved.

The new layout includes external hyphenation identity, character spacing,
bitmap heading sizes, publisher decorations and fonts, fieldsets, GIF images,
ornament alignment, corrected paragraph boundaries and SD-font advances.
Hyphen/dash wrapping and words below drop caps also use the corrected layout.
Unicode spaces retain font-relative blank advances in normal and scaled text,
so cached word positions and line wraps match rendering.

After the render-mode byte, the section header adds `u8 publisherFonts`,
`u32 publisherFontSignature` (face manifest identity), `u32 publisherFontFaces`
(requested face bitmask), `u32 publisherFaceSignature` (loaded face fingerprints
and fallback results), and `u32 publisherLoadedFaces` (admitted faces).
Reopening prioritizes previously loaded faces and rejects layouts whose face
availability or fingerprints changed. Signed `characterSpacing` (-5..5)
follows `wordSpacing` in the layout identity and text blocks.

TextBlock adds `wordSizesPresent` and `initialLetterBytes` bytes before
`textBytes`. Its arena optionally stores one point-size byte per word after
the whitespace bitset, before UTF-8 text; zero uses the block font. The initial
letter prefix (0–12 bytes) remains in the first logical word for lookups and
clippings, while ordinary text rendering skips it. After the packed arena,
a boolean byte enables one `u32` CSS family hash per word before the ruby count.
A zero family keeps the reader font.

Page tags `5` and `6` represent drop caps and border boxes. Drop caps contain
x/y (`int16` each), source point size (`u8`), Q8 scale (`u16`), style (`u8`),
family hash (`u32`), UTF-8 length (`u8`, 1–12), then text. Border boxes contain
x/y (`int16`), width/height (`u16`), four width/style pairs in top/right/bottom/left
order, and a shaded byte. Styles are none/solid/double/dotted/dashed (0–4);
border widths are capped at 8 pixels.

After the visible-text offset table, sections store normalized reference-text
page offsets (`u32[pageCount]`) and total normalized text length (`u32`, zero
while partial). The partial parse-watermark trailer follows. These coordinates
support stable-page reading pace without depending on provisional page counts.

CSS revision `21` uses a 96-byte style payload, including border masks and
width/style pairs, preserved whitespace, shading, float/initial-letter flags,
and a four-byte family hash. Defined bits 24–29 mark these added properties.
After descendant rules, an eight-bit face count (maximum 32) precedes faces
with a `u32` family hash, style flags (bold/italic), `u8` path length, and UTF-8
path relative to the EPUB root. A final `u32` points to the face count.
Validation checks this tail, including empty manifests; rules and font metadata
share atomic replacement.

### Version 83

Nested paragraphs and other blocks retain inherited CSS bold and italic styles,
including explicit child overrides. The payload is unchanged from version 82,
but glyph styles and wrapping can differ. Complete files use byte `83`;
suspended partials use `0xC4`. Older full and partial caches rebuild automatically
so previously cached regular text does not hide the corrected styling. The CSS
rule cache format is unchanged.

### Version 82

Scalable-font EPUB headings and whole text blocks carry a resolved point size
and line height. Each serialized `TextBlock` appends `u8 fontSize` (0 = reader
font, otherwise 8-44 pt) and `u16 lineHeight` after `directionDefined` in its
`BlockStyle` payload. The inherited Q8 font scale is layout-only and is not
serialized. Complete section files use byte `82`; suspended partials use `0xC3`.
Older full and partial caches rebuild automatically.

CSS cache revision `20` adds a five-byte font-size length (float value plus unit)
after `imageWidth` and uses defined-property bit 23. The fixed style payload is
76 bytes. Older CSS caches rebuild automatically.

On scalable fonts, headings default to 2, 1.5, 1.17, 1, 0.83, and 0.67 times the
inherited size, rounded to whole points and bounded to 8-44 pt. Enabled book
styles can override block sizes using em, rem, %, px, pt, and size keywords.
CSS 16px/12pt maps to the user's selected body size; em/% use the parent and
rem uses the HTML root. Inline span size changes and table-cell sizing remain
uniform in this phase. Light mode and bitmap fonts retain their existing sizes.

### Version 81

Version 81 carries `text-indent` from the HTML and body root styles into
descendant paragraph blocks. Existing full section caches (byte `80`) and
suspended partial caches (`0xC1`) rebuild so inherited paragraph indentation is
reflected in saved page positions. Complete files use byte `81`; suspended
partials use marker `0xC2`. The CSS rule cache format is unchanged.

### Version 80

Version 80 places small inline images within text lines while keeping larger
images as centered blocks. Page-image records add a one-byte inline flag after
their coordinates; older full and suspended partial section caches rebuild so
existing books receive the new layout. The CSS rule cache moves to version `19`
so `display: inline` rules retain their meaning.

The v1.6.1 release candidate used version `80` and partial marker `0xC1`: development
versions `78` and `79` used the older image payload, and earlier release
preparation used partial marker `0x80`. Reusing those identifiers could accept
incompatible saved pages. Version `81` and marker `0xC2` added the root-style
indentation change; the final v1.6.1 release uses version `83` and marker `0xC4`
for the further layout changes described above. All of those older caches rebuild
automatically.

### Version 79

Version 79 keeps the version 78 serialized layout. Korean words now wrap at
spaces by default; with hyphenation enabled, they can also split at a legal
CJK boundary at a line end without a visible hyphen. Justification stretches
word spaces only. Full caches (byte `79`) and suspended partial caches
(`0xF4`) both rebuild because earlier page positions are no longer valid.

### Version 78

Version 78 changed layout for inline CSS padding. Full and suspended partial
section caches rebuild together.

### Version 77

Version 77 keeps the serialized layout unchanged. It was bumped because ordered
lists now number their items, `list-style-type: none` suppresses markers, and
`<ul>`/`<ol>` margins and padding contribute to child insets. Complete files use
byte `77`; suspended partials use the previously unused sentinel `0xF3`.
The related CSS rule cache uses version `18`; version `17` already occurs in
local branch history.

### Version 75

Version 75 keeps the serialized layout unchanged but excludes EPUB elements with
the HTML `hidden` attribute. Complete files use byte `75`; suspended partials use
`0xF4`. Both older full and partial layouts rebuild automatically.
Versions 67–74 and partial sentinel 0xF5 already occur in other local branch
history; using fresh identifiers avoids accepting those experimental caches.

### Version 66

Version 66 keeps the version 63 serialized layout unchanged. It was bumped
because internal EPUB links now preserve CSS superscript and subscript styles,
changing their cached word-style flags and page layout. Complete files use
version byte `66`, and suspended partials use sentinel byte `0xF6`.

The stable v1.5.1 release retains these identifiers from RC6. Do not normalize
published RC versions to the previous stable version plus one: v1.5.0 used
`60` / `0xF9`, and RC4 already shipped `61` / `0xF8` with older layout output.
Reusing those identifiers could accept stale RC caches as current. Version 9
per-book reader settings and their version 7/8 migrations remain
readable. Version 10 adds a field-override mask so a book can inherit unrelated
global reader settings.

### Version 62

Version 62 stores one compact source-whitespace bit per word in serialized text
blocks. Touch reader previews use it to reflow words with the selected font
without inferring spaces from device-specific pixel advances. Full and
suspended section caches rebuild together; complete files use version byte
`62`, and suspended partials use sentinel byte `0xF8`.

### Version 61

Version 61 was an earlier v1.5.1 release-candidate cache update. It stores `protectedImageUnits`
(`uint32_t` LE) after `pageCount`, so image-heavy sections estimate their
remaining non-image pages accurately. It also updates table fragments and
geometry, oversized-word wrapping, inline-image margins, and ruby continuation
layout. Full and suspended section caches rebuild together; complete files use
version byte `61`, and suspended partials use sentinel byte `0xF8`.

Chapter layouts live in `layout/<bucket>/<spine>[suffix].bin`. Extracted chapter
HTML lives in `content/<bucket>/<spine>.html`. The bucket number is the spine
index divided by 32, rounded down. Layout invalidation preserves the HTML.
Older flat `sections/` and `html/` caches rebuild on demand and are removed
when the book cache is cleared. The section header is
also the cache-busting key: if any layout-affecting setting differs from the
current reader settings, the section is discarded and rebuilt.

Version 59 adds a compact page-start visible-text-offset lookup table. The
offset is a Unicode codepoint coordinate in the spine XHTML, so reader progress
and KOReader sync can return to the same content after a font, orientation, or
indexing-method change instead of relying on a page percentage. Suspended
incremental caches store the same table for their readable prefix; a target
beyond that prefix must continue indexing before it can be resolved.

Version 57 is binary-identical to version 56. The version was bumped because
word-gap suppression now applies only to tokens glued together in the source.
Older caches could collapse explicit spaces between Hangul words, so full and
suspended partial section caches rebuild together. Version 58 recalculates
Focus Reading split-run offsets with the renderer's combined advance and
kerning rounding, so old cached page positions rebuild.

Version 56 changes `<br>` layout: a line break after text no longer reapplies
the containing block's top or bottom spacing, while an empty `<br>` block keeps
the existing scene-break gap. Full and suspended partial section caches rebuild
together. Version 55 assigns compact IDs to internal EPUB links. The ID is
stored in the existing per-word flags byte and in each page's footnote entry so
touch devices can map tapped text to the existing fragment-navigation path
without retaining another per-word data structure. Version 54 adds compact
ruby-text annotations to serialized text blocks. Only words that begin a ruby
group store annotation text; continuation words use a dedicated style bit. This
keeps books without ruby markup unchanged apart from the cache version while
avoiding an empty string allocation for every word.
Version 53 stores each image's EPUB-internal source path so section indexing can
read only its header and defer full extraction until the page is shown. Version
52 keeps Guide Dots centered when extra word spacing is enabled. Version 51
preserves continuation state for oversized CJK word fragments. Version 50
paginates chapter-heading image runs within the reader viewport so they do not
overflow into the reserved status-bar area. Version 49 stores Focus Reading
split-run offsets in visual order so RTL word prefixes render on the right.
Version 48 changed Arabic contextual shaping and text measurement, so cached
word positions from version 47 no longer match what `drawText` renders.

Version 48 makes the EPUB word-spacing level widen the natural inter-word gap
(each level adds 10 pixels), which changes laid-out word positions, so
older sections must rebuild. Version 46 added the EPUB word-spacing level to the
cache-busting header. It retains the flat `TextBlock` arena and chapter-opener
anchor behavior introduced in version 45. It includes:

- cache-busting fields for font, line compression, extra paragraph spacing,
  forced paragraph indents, paragraph alignment, viewport size, hyphenation,
  embedded CSS, image rendering mode, Focus Reading, Guide Dots, word spacing,
  and EPUB render mode
- page offset LUT
- anchor-to-page map for fragment and footnote navigation
- paragraph and list-item LUTs used by KOReader sync page refinement
- visible-text-offset LUT used to resolve page positions across reflow and sync
- optional per-word Focus Reading split metadata
- optional per-word Guide Dot x-offset metadata
- optional per-word text flags for CSS backgrounds, layout-inserted hyphens,
  and internal-link IDs
- reading-aid layout that stores Focus Reading and Guide Dots as per-word metadata instead of temporary layout words
- publisher CSS page-break handling and adjusted justification spacing baked into page layout
- table fragments
- per-page footnote entries
- per-page publisher page markers
- serialized word style bits for underline, strikethrough, superscript, and
  subscript
- flat TextBlock word storage: per-word arrays plus one shared NUL-terminated
  text blob, replacing length-prefixed word strings and parallel vectors. The
  on-disk order mirrors the in-RAM arena so the firmware reads a whole block
  payload with a single allocation and a single SD read

ImHex pattern:

```c++
import std.mem;
import std.string;
import std.core;

#define EXPECTED_VERSION 86
#define MAX_STRING_LENGTH 65535
#define FOOTNOTE_NUMBER_LEN 32
#define FOOTNOTE_HREF_LEN 96

struct String {
    u32 length [[hidden, comment("String byte length")]];
    if (length > MAX_STRING_LENGTH) {
        std::warning(std::format("Unusually large string length: {} bytes", length));
    }
    char data[length] [[comment("UTF-8 string data")]];
} [[sealed, format("format_string"), comment("Length-prefixed UTF-8 string")]];

fn format_string(String s) {
    return s.data;
};

enum PageElementTag : u8 {
    TAG_PageLine = 1,
    TAG_PageImage = 2,
    TAG_PageTableFragment = 3,
    TAG_PageHorizontalRule = 4
};

enum WordStyle : u8 {
    REGULAR = 0,
    BOLD = 1,
    ITALIC = 2,
    BOLD_ITALIC = 3,
    UNDERLINE = 4,
    STRIKETHROUGH = 8,
    SUP = 16,
    SUB = 32
};

enum TextAlign : u8 {
    JUSTIFIED = 0,
    LEFT_ALIGN = 1,
    CENTER_ALIGN = 2,
    RIGHT_ALIGN = 3,
    NONE = 4
};

struct BlockStyle {
    TextAlign alignment;
    bool textAlignDefined;
    s16 marginTop;
    s16 marginBottom;
    s16 marginLeft;
    s16 marginRight;
    s16 paddingTop;
    s16 paddingBottom;
    s16 paddingLeft;
    s16 paddingRight;
    s16 textIndent;
    bool textIndentDefined;
    bool isRtl;
    bool directionDefined;
    u8 fontSize;
    u16 lineHeight;
};

struct TextBlock {
    u16 wordCount;
    u8 hasFocus;
    u8 hasGuideDots;
    u8 hasWordFlags;
    u16 textBytes [[comment("Total size of text[], including one NUL per word")]];

    if (wordCount > 0) {
        u16 textOff[wordCount] [[comment("Byte offset of word i's text within text[]")]];
        s16 wordXPos[wordCount];
        if (hasFocus != 0) {
            u16 wordFocusSuffixX[wordCount] [[comment("Suffix x offset from word start")]];
        }
        if (hasGuideDots != 0) {
            u16 wordGuideDotXOffset[wordCount] [[comment("Guide dot x offset from word start; 0 means no dot")]];
        }
        WordStyle wordStyle[wordCount];
        if (hasFocus != 0) {
            u8 wordFocusBoundary[wordCount] [[comment("UTF-8 byte boundary between bold prefix and suffix")]];
        }
        if (hasWordFlags != 0) {
            u8 wordFlags[wordCount] [[comment("bit 0 = black background, bit 1 = layout-inserted trailing hyphen")]];
        }
        char text[textBytes] [[comment("All words back to back, each NUL-terminated")]];
    }

    BlockStyle blockStyle;
};

struct ImageBlock {
    String imagePath;
    String sourcePath;
    s16 width;
    s16 height;
};

struct PageLine {
    s16 xPos;
    s16 yPos;
    TextBlock block;
};

struct PageImage {
    s16 xPos;
    s16 yPos;
    ImageBlock image;
};

struct PageHorizontalRule {
    s16 xPos;
    s16 yPos;
    u16 width;
    u8 thickness;
};

struct TableFragmentCell {
    bool isHeader;
    u8 lineCount;
    TextBlock lines[lineCount];
};

struct TableFragmentRow {
    u16 height;
    bool headerSeparator;
    u8 cellCount;
    TableFragmentCell cells[cellCount];
};

struct PageTableFragment {
    s16 xPos;
    s16 yPos;
    u16 width;
    u8 columnCount;
    u8 cellPadding;
    u16 lineHeight;
    u8 rowCount;
    TableFragmentRow rows[rowCount];
};

struct PageElement {
    PageElementTag pageElementType;
    if (pageElementType == TAG_PageLine) {
        PageLine pageLine [[inline]];
    } else if (pageElementType == TAG_PageImage) {
        PageImage pageImage [[inline]];
    } else if (pageElementType == TAG_PageTableFragment) {
        PageTableFragment tableFragment [[inline]];
    } else if (pageElementType == TAG_PageHorizontalRule) {
        PageHorizontalRule horizontalRule [[inline]];
    } else {
        std::error(std::format("Unknown page element type: {}", pageElementType));
    }
};

struct FootnoteEntry {
    char number[FOOTNOTE_NUMBER_LEN];
    char href[FOOTNOTE_HREF_LEN];
    u8 linkId;
};

struct PublisherPageMarker {
    s16 yPos;
    char label[16];
};

struct Page {
    u16 elementCount;
    PageElement elements[elementCount] [[inline]];

    u16 footnoteCount;
    FootnoteEntry footnotes[footnoteCount];

    u8 publisherPageMarkerCount;
    PublisherPageMarker publisherPageMarkers[publisherPageMarkerCount];
};

struct AnchorEntry {
    String anchor;
    u16 page;
};

struct AnchorMap {
    u16 count;
    AnchorEntry entries[count];
};

struct ParagraphLut {
    u16 count;
    u16 paragraphIndex[count];
};

struct SectionBin {
    u32 magic; // 0x535843FF (bytes: FF, "CXS")
    u8 version;
    if (version != EXPECTED_VERSION) {
        std::error(std::format("Unsupported version: {} (expected {})", version, EXPECTED_VERSION));
    }

    s32 fontId;
    float lineCompression;
    bool extraParagraphSpacing;
    bool forceParagraphIndents;
    u8 paragraphAlignment;
    u16 viewportWidth;
    u16 viewportHeight;
    bool hyphenationEnabled;
    u32 hyphenationPatternIdentity;
    bool embeddedStyle;
    u8 imageRendering;
    bool focusReadingEnabled;
    bool guideReadingEnabled;
    u8 wordSpacing;
    u8 renderMode; // 0 = CrossInk Default, 1 = Balanced, 2 = Light

    u16 pageCount;
    u32 protectedImageUnits;
    u32 pageLutOffset;
    u32 anchorMapOffset;
    u32 paragraphLutOffset;
    u32 listItemLutOffset;
    u32 visibleTextLutOffset;

    Page pages[pageCount];

    u32 currentOffset = $;
    if (currentOffset != pageLutOffset) {
        std::warning(std::format("Page LUT offset mismatch: expected 0x{:X}, got 0x{:X}", pageLutOffset, currentOffset));
    }

    u32 pageLut[pageCount] [[comment("Page data offsets")]];

    if (anchorMapOffset != 0) {
        AnchorMap anchorMap @ anchorMapOffset;
    }

    if (paragraphLutOffset != 0) {
        ParagraphLut paragraphLut @ paragraphLutOffset;
    }

    if (listItemLutOffset != 0 && paragraphLutOffset != 0) {
        u16 listItemIndex[paragraphLut.count] @ listItemLutOffset;
    }
};

SectionBin section @ 0x00;

u32 fileSize = std::mem::size();
u32 parsedSize = $;
if (parsedSize != fileSize) {
    std::warning(std::format("Unparsed data detected: {} bytes remaining at offset 0x{:X}", fileSize - parsedSize, parsedSize));
}
```

## Optimizer image transport (PXC2 and COIX)

Optimizer images are optional EPUB sidecars. Original JPEG/PNG assets remain the
compatibility fallback. `META-INF/crossink/optimizer-v1.json`,
`META-INF/crossink/optimizer-images-v1.idx`, and all
`META-INF/crossink/pxc/*.pxc2` entries must use ZIP STORE. PXC2 has its own block
compression; the firmware rejects ZIP-deflated PXC2 before starting an inflater.
The manifest keeps `format: "crossink-optimizer"` and `version: 1`. Each image has
`href`, `pxc`, `width`, `height`, `pxcFormat: "pxc2"`, `pxcBytes` (complete transport
size), and `pixelCrc32`. Missing `pxcFormat` means legacy raw PXC1.

All integers below are unsigned little endian. Fields are serialized explicitly,
not by writing native C++ structures. CRCs use standard IEEE CRC32 (zlib).

### PXC2

The 32-byte header is:

| Offset | Bytes | Field                                                              |
| ------ | ----- | ------------------------------------------------------------------ |
| 0      | 4     | `PXC2`                                                             |
| 4      | 1     | Version 2                                                          |
| 5      | 1     | Pixel format 1: four 2-bit pixels per byte, most significant first |
| 6      | 2     | Header bytes: 32                                                   |
| 8      | 2     | Width                                                              |
| 10     | 2     | Height                                                             |
| 12     | 2     | Row bytes: `(width + 3) / 4`                                       |
| 14     | 2     | Block bytes: 2048                                                  |
| 16     | 2     | Block count: ceiling of raw bytes / 2048                           |
| 18     | 2     | Flags: zero                                                        |
| 20     | 4     | Raw pixel bytes                                                    |
| 24     | 4     | Raw pixel CRC32                                                    |
| 28     | 4     | Complete PXC2 file bytes                                           |

Dimensions are 1–1024, raw data is at most 128 KiB, and there are at most 64
blocks. Each block starts with a 12-byte header: codec (`u8`, 0 RAW, 1 raw DEFLATE,
2 PackBits), zero flags (`u8`), raw length (`u16`), encoded length (`u16`), sequence
(`u16`, starting at zero), decoded-block CRC32 (`u32`). Lengths are 1–2048. All
non-final blocks have 2048 raw bytes. Compressed blocks must be smaller than raw;
otherwise producers use RAW. Every block is independent. PackBits controls 0–127
copy the next control+1 bytes; 129–255 repeat the next byte 257-control times;
128 is rejected. Raw DEFLATE must terminate exactly, with no extra input/output.
Python uses zlib level 8 and `wbits=-15`; the browser uses PackBits/RAW.

The reader reuses a fallibly allocated session workspace (5928 bytes on the
64-bit host; firmware size is compile-time limited below 6500), verifies all
lengths/CRCs and resizes rows into `img_*.pxc.optimizer.tmp`. It checks size and
syncs/closes before publishing. On filesystems that cannot rename over an existing
file, `.optimizer.previous` retains the previous cache until publication succeeds;
failed rollback leaves that backup available for recovery on the next attempt. PXC2 never needs a full raw source temporary file.
The local raw PXC layout remains two `u16` dimensions plus packed rows. No section
cache version change is required. Hardware heap and visual results remain device
acceptance checks, not implied by host workspace accounting.

### COIX version 1

The local index is `/.crosspoint/epub_<hash>/optimizer-images.idx`. Its header is:

| Offset | Bytes | Field                            |
| ------ | ----- | -------------------------------- |
| 0      | 4     | `COIX`                           |
| 4      | 2     | Version 1                        |
| 6      | 2     | Header bytes: 32                 |
| 8      | 2     | Record bytes: 208                |
| 10     | 2     | Record count: 0–256              |
| 12     | 4     | Flags/reserved: zero             |
| 16     | 4     | Manifest central-directory CRC32 |
| 20     | 4     | Manifest uncompressed bytes      |
| 24     | 4     | CRC32 of all records             |
| 28     | 4     | CRC32 of header bytes 0–27       |

Each 208-byte record contains NUL-terminated `href[129]` (offset 0),
`pxcHref[65]` (129), width `u16` (194), height `u16` (196), format `u8` (198,
1 legacy or 2 PXC2), zero flags `u8` (199), complete sidecar bytes `u32` (200),
and pixel CRC32 `u32` (204). Paths are relative, bounded UTF-8; traversal,
backslashes, control characters, colons and percent escapes are rejected.
Sidecars must be beneath `META-INF/crossink/pxc/`. Duplicate image hrefs are invalid;
producers keep one optional sidecar per href and omit unsupported/over-limit
entries. Firmware can resize that sidecar for other layouts.

Reader setup validates a packaged index and copies it through a temporary local
file, or builds it from a legacy manifest while the framebuffer is loaned. Generic
`Epub::load()` does not build indexes. A lookup scans records on SD and retains
only one last hit. Manifest identity changes invalidate the local index. Per-page
preflight reuses local pixels first, then materializes just that page's sidecars,
then extracts original assets as fallback. Legacy ZIP inflation also runs under
the framebuffer loan. Sleep-page generation uses the same preflight. Temporary
index files are cleaned during setup and per-image temporaries during preflight.

Hardware acceptance: clear only the test book's cache, open legacy/PXC2 variants
with SD font and AA, visit/revisit image pages and sleep, compare portrait and
landscape output, and record internal free/largest heap blocks and low-water
marks. Repeat corrupt sidecars, full/read-only SD, interrupted writes and book
replacement at the same path on X3/X4, Sticky (SPI SD) and X4 Pro (SDMMC).

### CSS rules cache revision 18

Revision 18 adds the serialized `list-style-type` property used to number
ordered lists and suppress list markers. It also includes the PSRAM streamed
stylesheet path introduced in revision 16, which admits sources up to 512 KiB
on PSRAM readers while C3 retains its 128 KiB limit. Existing rule-count and
internal-memory guards still apply. Rebuilding an invalid CSS cache also
invalidates section caches through the existing EPUB-load path, so books that
previously cached zero rules can restore hidden content and layout rules.

## S3 scalable reader fonts

Static TTF support uses font-content and backend identities to invalidate
affected EPUB layouts. Section-cache serialization is unchanged. Existing
`.cpfont` files remain supported; see [scalable fonts](scalable-fonts.md) for
limits and lifecycle.

## `/.crosspoint/font-catalog.bin`

### Versions 1–3

Disposable font metadata cache, shared by reader, settings and web font controls.
The 24-byte little-endian header contains magic `0x46434931`, version, a 64-bit
inventory fingerprint, family count (maximum 128), and scalable-font build mode.
It is followed by 152-byte family summaries: a NUL-terminated 128-byte name,
32-bit detail offset/byte count/FNV-1a hash, 16-bit file count, minimum/maximum
point sizes, a scalable flag, three reserved zero bytes, and a 32-bit FNV-1a
checksum of the preceding summary bytes. Detail blocks follow the summaries.
Each detail is three bytes (point size, style, path length) followed by the
UTF-8 path bytes. Paths are at most 255 bytes; families contain at most 256
files. The whole cache is capped at 2 MiB.

Names/range labels load without retaining file paths. Only a requested family
hydrates its detail vector. Missing, incompatible or malformed summaries rebuild
the catalog by scanning names first and writing one family's paths at a time;
invalid detail blocks invalidate the cache for the next request.
Temporary memory failures preserve the font selection and cache for retry.
Writers finish and sync `font-catalog.tmp` before replacing the cache. An
interrupted replacement is safe because no user data is stored here.

On first font metadata access after boot or explicit invalidation, an inventory
walk checks names, directory kinds and file lengths in both font roots and their
immediate subdirectories. It reads no font contents on an index hit, and is not
repeated when catalog RAM is released and reloaded during the same session. This
detects externally added/removed files and changed lengths after restarting;
same-length content-only edits outside the firmware are not detectable by that
check. Firmware upload/delete/move/download paths invalidate explicitly,
including failed dedicated font uploads; USB Drive invalidates before handing
the card to the host. Manage Fonts performs a full rescan; alternatively remove
this cache to force reinspection after external same-length font changes.

EPUB layout cache versions and identities are unchanged by this catalog.

Version 2 (2.0.0) normalizes development versions 2–3 into one release bump.
It rescans static `.ttf` and `.otf` files, including OpenType CFF faces rejected
by earlier firmware, without a manual font refresh. The binary layout is unchanged.

### Daily reading counters (v2)

Device-local counters live in `/.crosspoint/daily_reading/YYYY-MM.a.bin` and
`YYYY-MM.b.bin`. Each month uses at most two 264-byte snapshots, regardless of
how many days were read (dates support 2000–2099). All integers are little-endian:

| Offset | Size | Meaning |
| --- | --- | --- |
| 0 | 4 | Version 2, ASCII `D`, ASCII `R`, reserved zero |
| 4 | 4 | Month's first day index since 2000-01-01 |
| 8 | 4 | Generation, incremented for each snapshot (wrap-safe comparison) |
| 12 | 248 | 31 pairs of uint32 cumulative seconds and acknowledged seconds |
| 260 | 4 | FNV-1a checksum of bytes 0–259, initial hash 2166136261 |

Records after the month's last day must be zero. Acknowledged seconds must not
exceed cumulative seconds. Saves overwrite the older/invalid slot, sync and close
it, then reopen and validate it. Reads choose the newest valid generation. A torn
write falls back to the other slot. New months first establish an empty generation-0
`b` snapshot before creating `a`; a lone torn `b` is an unfinished initialization
and can be retried. Unknown newer formats and two corrupt copies
are preserved and rejected. Unchanged counters do not cause writes. A complete
write whose sync/close reports failure may be recovered on retry.

Tester v1 files (`NNNNN.bin`, `.bin.bak`, `.bin.tmp`) are converted when their month is first
accessed for reading or sync, using fixed memory. A damaged legacy month blocks
that month only; unrelated months can continue recording. Each v1 file is 13 bytes: version
1; uint32 cumulative seconds at offset 1; uint32 acknowledged seconds at offset 5;
uint32 FNV-1a checksum at offset 9, seeded with `2166136261 XOR day_index` over bytes
0–8. Conversion takes the maximum totals and acknowledgments across valid legacy
copies and existing monthly records. Both monthly slots are written and verified
before deleting any originals. Corrupt legacy siblings are deleted before valid
ones, so interrupted cleanup leaves a recoverable source. Failed conversion is
retried; unknown formats or wholly corrupt legacy days remain untouched. SD read
errors stop the operation rather than selecting older data or deleting sources. Once
converted, normal operation only reads/writes monthly snapshots. Do not downgrade
to firmware that only understands v1 after conversion.

Directory scans close before conversion or uploads. Months are visited in date
order by rescanning filenames, avoiding an unbounded file list and directory
cursor invalidation during migration. Checkpoint work uses one 256-byte month
buffer plus small serialized chunks, with no new heap allocation or retained
history buffer. The sync payload and server API are unchanged.

After successful daily stats sync, the reader removes fully acknowledged months
older than the previous calendar month. Current, previous, and future months stay,
as does any month with unuploaded seconds. Cleanup requires a valid local date,
flushes accepted in-memory time first, and validates every existing snapshot;
corrupt, unknown, or unreadable data is retained. The newest acknowledgments must
cover every total in either snapshot. Older snapshots are deleted first so an
interrupted cleanup retains the newest acknowledged copy for retry. Cleanup errors
are logged and retried on a later successful sync without marking the completed
upload as failed. This only removes local daily-time files: uploaded server history,
book progress, and separate global/book statistics are unchanged. Deleted local
history is not downloaded again, so it cannot be re-uploaded to a different server
or account later. Unsynced offline history has no age-based cutoff.

Only accepted page intervals in the existing EPUB/XTC stats paths contribute.
Idle intervals over the configured threshold are rejected in full; menus,
dictionary, input lock, overlays, and reader exit use the existing timer boundaries.
The existing ten-second session minimum applies. Durations remain whole seconds,
with the existing timer's per-interval millisecond remainder discarded. Each
accepted interval captures a fresh wall clock and the configured fixed UTC offset
at its start/end; midnight splits actual intervals, rather than placing accumulated
active time at session start. Missing/invalid time, changed offsets, or wall time
changes exceeding two seconds leave that interval undated. RTC readings are
uncached and reject oscillator-stop/I2C failures. RTC-less devices use valid system
UTC after NTP; this does not add background NTP or correct deep-sleep clock drift.
No historical duration is inferred from global totals, buckets, or history bits.

RAM is bounded: two day counters plus at most nine seconds of pending short-session
intervals per reader. Saves are debounced to 300 accepted seconds (five minutes),
with periodic checkpoints waiting for one second of quiet reader input/rendering.
Explicit global-stat saves, reader exits and sync still flush immediately. A sudden power loss can
lose uncheckpointed accepted seconds (normally under 300, but longer while paging), plus the current page
interval that has not yet been accepted. Normal sleep commits through reader exit.
Daily counters survive book/global-total resets and book moves/merges; they are
monotonic device history for sync, independent of those resettable totals. Deleting
this directory manually destroys that history; it cannot be reconstructed.

Stats sync extends `PUT /api/v1/stats/global` with an optional `daily` array:
`[{"date":"2026-10-01","seconds":61}]`. Dates are local calendar dates, not UTC
timestamps. Firmware streams one changed day per request in the existing 1536-byte
buffer; it marks that counter uploaded only after `accepted_daily: 1`. Old servers
can still accept aggregate stats, but cannot silently discard daily history and
acknowledge it. Failed requests remain eligible for retry, including recovered
`.tmp`/`.bak` records. Nearby-device snapshots are never uploaded as local history.
The global `history_b64` bitmap carries read-day flags only: it must not replace
existing page estimates or measured daily time on the server. A missing `daily`
field means no daily measurements in that request, not zero time for its flagged
dates. Old aggregate totals cannot recover unknown historical daily durations.

## Internal language cache (v1)

The last 128 KiB of the existing `spiffs` data partition contains two 64 KiB
slots. No application partition or partition-table entry changes. All integer
fields are explicitly serialized little-endian; no packed C++ structs are cast
onto flash bytes.

A slot begins with a 256-byte header: a 16-byte `CILANG` v1 ownership marker,
commit word at offset 16, 64-bit generation at 20, total used bytes at 28,
16-bit record count at 32, RTL flag at 34, and CRC32 at 36. Fixed NUL-terminated
UTF-8/ASCII metadata fields are code[32] at 40, name[96] at 72, and keyboard[32]
at 168. Reserved header bytes are zero. CRC32 covers bytes 20 through the end
of used data with the checksum field treated as zero. The commit word is
written last. The marker identifies language-cache contents; permission to use
the region comes from its firmware data-partition role. Applying a language may
replace previous filesystem contents in the target slot. Other partition bytes
and the pinned language slot remain unchanged. Interrupted initial provisioning
can be retried without needing an intact prior ownership marker.

Records follow sequentially: 64-bit FNV-1a key identity, 64-bit FNV-1a English
reference signature, 16-bit string length including NUL, then the UTF-8 string.
Only translated entries known at installation are stored. Firmware matches
stable identities/signatures at startup and builds a uint16_t offset per current
StrId; 0xffff means English fallback. Numeric StrId order is not an on-flash ABI.
Checksums, lengths, UTF-8, metadata, and current-key duplicates are validated
before a mapping is exposed. The mapping remains pinned until restart.

Settings keep the preferred code in the existing `language` JSON key and the
selected generation in `languageCacheGeneration`. A zero generation permits a
legacy preference to find the newest matching valid slot. Normal saves use a
synced `.tmp` and recoverable `.bak`; a remaining backup denotes an unfinished
publication and is restored before settings are loaded or saved.

### SD-backed cache on PSRAM devices

On PSRAM devices with a missing or undersized `spiffs` partition, including the
stock Picco layout, CrossInk uses `/.crosspoint/asset-cache.bin`. The image is
`0x360000` bytes. The two UI language slots occupy its last 128 KiB. Two
equal-sized hyphenation banks occupy the preceding bytes.

Until the SD image exists, startup reads existing slots and banks from compatible
flash and treats unused space as erased. The first pack change copies these
regions into a temporary SD image, fills the extra space with `0xff`, then
syncs, closes and renames the image. An interrupted copy can be retried from
flash. Flash I/O errors and truncated SD images fail validation.

Startup validation and mapping share a scoped read-only SD handle per consumer.
Consecutive chunks read at the current file position without seeking; bank/slot
changes seek only when necessary. The handle closes on every return path before
normal reader or USB activity, and writes are rejected while a read session is
active. No additional PSRAM buffer is needed for this read optimization.

Each selected mapping is copied to a fallible PSRAM allocation and kept immutable
until reboot, without retaining an SD file handle. Language slots are 64 KiB;
the active hyphenation mapping uses only the bank's used bytes, bounded by
`0x1a0000`. There is no internal-RAM allocation fallback. Missing/corrupt data or
allocation failure leaves the built-in language/patterns available.

## SD hyphenation packs and flash banks

SD path: `/.crossink/hyphenation/hyph-<code>.cphyph`. The upstream CPHY v1
header is 24 bytes, with all multibyte integers little-endian:

- 0: magic `CPHY` (4 bytes)
- 4: version `1` (u8)
- 5: primary language code (2 lowercase ASCII bytes)
- 7, 8: minimum prefix/suffix characters (u8 each; currently 2/2)
- 9: flags (u8; currently zero)
- 10: reserved (u16; zero)
- 12: root offset into payload (u32)
- 16: payload size (u32)
- 20: payload CRC32 (u32, IEEE/zlib)

The payload is the existing Hypher trie with its original four-byte root prefix
removed, unchanged from the firmware table. The root offset excludes that prefix.
The header language must match the filename chosen by the manager.

CrossInk bank format is independent of upstream's internal flash bank format.
Two 64 KiB-aligned banks occupy the partition before the UI-language slots.
For the current 0x360000-byte partition they begin at 0 and 0x1a0000 and each
hold 0x1a0000 bytes. Only the inactive bank is erased/written; language slots at
0x340000 and 0x350000 are never touched.

Each bank starts with a 256-byte header. Bytes 0-7 are `CIHP`, version byte 1,
and three zero bytes. Little-endian u32 fields at offsets 8, 12, 16 and 20 hold
generation, entry count, used size and header CRC32. Offset 24 is the commit
marker `0x50485950`, written last. Offset 28 is reserved zero. The header CRC
covers bytes 0-23 (checksum field treated as zero) and 28-255; it excludes the
commit marker. Unused header bytes are zero.

Up to ten 20-byte entries begin at offset 32: language code (2 bytes), prefix
and suffix (one byte each), bank-relative payload offset, payload size, root
offset and payload CRC32 (four u32 values). Payloads start at offset 4096 and
are packed in entry order with four-byte alignment. Duplicate/unsupported
languages, invalid bounds, uncommitted banks and bad header/payload checksums
are rejected. Boot selects the highest fully valid generation. Generations do
not wrap; exhausting u32 rejects a further update. A successful update requires
a restart before another operation or activation of its new mapping.

Local-only packs use an optional 256-byte header at bank offset 256. It shares
the entry format, generation, and CRC rules of the first header, but uses
`CIHX` version 1 and has zero at offset 24. Its entries begin immediately after
the ordinary payloads, and both headers together describe at most ten packs.
The legacy `CIHP` header describes only the ordinary prefix. Installing either
kind writes and verifies all payloads before programming the original `CIHP`
commit marker. If the optional header or its data fails validation, only the
legacy prefix is exposed. Older firmware can still read the prefix; rewriting
the bank with older firmware drops the extension without deleting its SD sources.

## OPDS server filenames

Each server in `/.crosspoint/opds.json` stores `filenameFormat` (`author_title` or
`title_author`) and `useServerFilename` (boolean, default `false`). When enabled,
a safe server filename takes precedence; otherwise the selected format is used.
Legacy `filenameFormat: "server_filename"` loads as `author_title` with the toggle
on. Missing fields in web API updates preserve existing values. No EPUB cache or
binary settings version change is required.

## OPDS server download folders

`/.crosspoint/opds.json` stores an optional `downloadFolder` string on each entry in `servers`. Missing or empty means inherit the global `opdsDownloadFolder` setting; `/` explicitly selects SD root. Other values are normalized absolute SD folder paths (at most 63 UTF-8 bytes). Existing files need no migration. No EPUB cache or settings binary format change is required.

### KOReader server configuration v3

`/.crosspoint/koreader.json` adds `serverType` (0: CrossPoint, 1: KOSync, 2: Other) and up to two `headers` entries with `name` and device-obfuscated `value_obf`. Version 2 configurations retain their URL and opt-ins; the hosted default maps to CrossPoint and custom URLs to KOSync. The pre-v2 legacy-server migration remains separate. No EPUB cache layout changes.

### EPUB explicit-dash wrapping

Section cache version 96 (partial version `0xD1`) adds breakable, space-free token boundaries after visible hyphens and dashes. Both complete and suspended caches from earlier versions rebuild automatically.

Section cache version 97 (partial version `0xD2`) prevents justification from stretching boundaries inside hyphenated words. Complete and suspended layouts from earlier versions rebuild automatically; the binary payload is unchanged.


## Reading session outbox

New measured sessions supplement the existing book/global counters and daily
history; no existing stats file or EPUB cache format changes. Each tracking
session keeps a random 128-bit ID and cumulative active seconds, checkpointed
after another 300 accepted reading seconds (five minutes) and on normal reader
exit or tracking disable. Periodic writes wait until reader input/rendering have been quiet for
one second; explicit saves bypass that delay. Matching previews of the existing book/global counters are saved without
consuming the live session, including temporary overlays and restart handoffs. A checkpoint excludes idle page intervals using the existing timer.
Intervals with an unavailable/corrected clock remain in the existing counters
but do not produce fabricated dated sessions. The outbox is independent of book
cache cleanup and follows the configured KOReader document identity at capture.

`/.crosspoint/reading_sessions/<32-lowercase-hex-id>.bin` uses SyncFiles atomic
writes, CRC validation, and `.tmp`/`.bak` recovery. Fields are written separately
in the firmware's little-endian integer representation, without struct padding:

| Field | Bytes |
|---|---:|
| Format version (1) | 1 |
| Session ID, ASCII hex without terminator | 32 |
| Document ID, ASCII hex without terminator | 32 |
| UTC start timestamp, seconds | 8 |
| UTC end timestamp, seconds | 8 |
| Cumulative active reading seconds | 4 |
| Signed UTC offset, minutes | 2 |
| CRC32 over preceding bytes | 4 |

Session IDs remain unchanged as checkpoints grow and across upload retries.
Uploads use the existing stats credentials and privacy switches, with at most
20 records per network pass. A specific `accepted_session_ids` acknowledgment is
required before deleting the local file and its recovery copies. An older server
without `/api/v1/stats/sessions` leaves the outbox intact and does not invalidate
support for the older stats endpoints. Corrupt/unreadable records and failed
uploads are retained. Reading fragments under ten seconds are not exported,
matching the current BookOrbit minimum; existing counters keep their own rules.

This adds future session detail only. Old totals, daily time, and streak history
are retained without guessing historical sessions. Clock/offset changes and gaps between accepted active intervals start a
new session identity, so a paused reader does not spread reading time across
unread hours or dates. Future-dated records are retained after clock correction
while other valid sessions continue to upload. Device display continues to use the existing counters;
imported aggregate stats never enter this local measured-session outbox.

Automatic BookOrbit export requires a resolved book match. EPUB progress normally
supplies the matching metadata. XTC's stats-only protocol currently supplies no
title/author, so its sessions require an existing or manually established match
to the corresponding EPUB in BookOrbit.

## Protected EPUB `<book>.key`

Version 2 stores `FIBK` (4 bytes), version `2` (1 byte), content-key length
(1 byte: 16 or 32), expiry (8-byte little-endian UTC epoch seconds; zero means
no expiry), random IV (12 bytes), wrapped content key (16 or 32 bytes), and
AES-GCM tag (16 bytes). The complete 14-byte header is authenticated as additional
data. The wrapping key is SHA-256 of `book-key:` followed by the 32-byte internal
NVS device secret. The file is 58 or 74 bytes; unexpected lengths are rejected.
Version 1 remains readable and has a 13-byte header without the key-length byte,
with a fixed 16-byte content key.

Writes use `.tmp` staging and `.old` recovery. The device secret is not stored on
the SD card. Existing EPUB cache formats are unchanged; those caches may contain
decoded content and are usable by the reader only after its book-open access check.

## Optional battery diagnostic log (CSV v3)

`/battery_log.csv` is enabled only with `CROSSINK_BATTERY_DIAG_LOG=1` and appends
one row on wake and sleep. Picco also appends a `charge_complete` row when a
USB poll first observes charger completion during a boot. It checks once a minute
while awake and every 30 seconds on the USB sleep screen. A confirmed return to
charging or a disconnect allows a later completion to be logged again. On the
sleep screen, this row’s `display_soc` is the last percentage the overlay
successfully painted. While awake it comes from the status bar in the last
completed foreground render. The field is empty when that source has no
numeric battery readout.
The v3 header is:

```text
timestamp,uptime_ms,soc,mv,charging,event,version,git_sha,git_dirty,device,wake_route,display_soc,usb,charge_done,charger_status,estimate_state,settle_ms,sample_age_ms,resumed
```

`soc` is a fresh backend estimate; `display_soc` is the most recent displayed
estimate and may be empty before the first UI sample. Picco `mv` is the median
of three immediate ADC conversions. `usb` and `charge_done` report charger
observations, and `charger_status` is its raw status register in decimal.
`estimate_state` is 0 unknown, 1 battery, 2 charging, 3 external idle, or 4 full.
The percentage is an estimate: 100% can appear while the charger is topping
off. Only `charge_done=1` / `estimate_state=4` indicates observed charger completion.
`settle_ms` is the remaining transition settling interval. `sample_age_ms` is
the age of the UI sample, including sleep on Picco; `resumed` marks successful
restoration of its estimator from RTC memory. Unsupported/failed readings are
empty, not zero. Logging does not advance or force-refresh the UI estimate.

Existing v1/v2 files are preserved as `/battery_log_v1.csv` or
`/battery_log_v2.csv`, adding a numbered suffix if needed. Unknown headers are
left untouched. Appending stops at the existing 128 KiB cap. RTC estimate state
is versioned and validated in retained RAM; it adds no SD/NVS file format.

### Temporary bulk-sync preparation

`/.crosspoint/sync-prepared/` holds disposable version-1 records for one explicit Sync Books/Folder run. It is cleared before preparation and when the activity finishes. A path-CRC filename is checked against the full stored book path. Each record uses the SyncFiles trailing CRC, starts with a version byte and path string16, then the saved spine/page/page-count (u16), visible offset (u32), offset-present byte, document/XPath strings16, percentage (float), device string16, and optional metadata. Metadata has a presence byte, filename/title/authors/ISBN/ASIN/series strings16, and optional series index (presence byte plus float). Reading validates the saved-position fields against current progress; these files never replace pending flags or acknowledge an upload.

Clipping uploads use `/.crosspoint/clipping-sync/upload.tmp` as a disposable JSON body. It is fully written and closed before TLS, read in bounded chunks, and removed on every exit. Existing persistent progress and clipping formats are unchanged.

## Sync diagnostic logs

`/.crossink/sync.log` on the SD card records foreground sync request outcomes. Each line contains Unix UTC seconds, uptime in milliseconds, the HTTP method, a redacted API route, the HTTP status (0 before a response; negative for transport errors), and a fixed outcome label. UTC may be unset before the reader synchronizes its clock; uptime still orders the events within that boot. Credentials, server addresses, request/response bodies, book names, document IDs, and reading content are excluded.

The current log rotates before exceeding 64 KiB to `/.crossink/sync.previous.log`, replacing the older backup. Both files can be copied from the card, or downloaded in the File Transfer web portal after enabling Show Hidden Files and opening `.crossink`. There is no cache format change or cache reset requirement. A missing/full/read-only SD card can prevent logging; this does not change the sync result.

## Device screen calibration (NVS)

Namespace `screen-cal`, key `bounds`, stored on the device rather than SD.
Version 2 is ten bytes: `S`, `C`, version (`2`), four portrait edge insets
(top/right/bottom/left, 0–32 pixels), top and bottom portrait corner clearances
(0–96 pixels each), then XOR of the preceding nine bytes. Corner clearances
set horizontal bounds for status bars and headers; they do not move the bars
vertically or shrink the reading viewport. They rotate with the physical corners.
Save writes all six values together; Reset and Cancel only affect the working
copy until Save. Eight-byte version 1 records retain their four edges and inherit
the device's default corner clearances; the next saved adjustment writes version 2.
Older firmware does not understand version 2 and falls back to its defaults.


## Reading-stat backup recovery

New files in `/.crossink-stats-backup/` use the global-stats payload followed by
the existing alternating-slot trailer: little-endian `u32` sequence and IEEE
CRC-32 of payload plus sequence. The current payload is 175 bytes (version 4),
so a checked snapshot is 183 bytes. `<name>.bin` and `<name>.bin.bak` retain
alternating snapshots. Keep both when copying a backup. Existing raw version
1–4 snapshots remain readable for explicit recovery. No EPUB cache change is
required.

If neither local global-stat slot can be read, automatic saves, exports, resets
and backups are blocked for that boot. Settings → Reading Stats → Backup Now
offers recovery from a readable backup and displays its filename for confirmation.
Recovery preserves the original counter ID. Existing local slots are renamed
to `.damaged.0` through `.damaged.15` without replacing earlier archives.

`global_stats_<reader>.bin.recovery` is a one-byte recovery marker (value 1).
Any presence, including an interrupted empty marker, blocks ordinary saves. It
is written before archiving originals and removed only after the replacement
has been saved and read back. An interrupted recovery remains protected on the
next boot. A confirmed restore advances the same live-reader refresh revision
as an explicit statistics reset, so an open reader imports the recovered totals.


### CSS rules cache revision 23

The rule payload and offsets are unchanged from revision 22. Header flag bit 0
still marks partial CSS. Bit 1 additionally marks a parse stopped at the fixed
1500-rule cap (always also partial), not a memory or I/O failure. Older revisions
rebuild once. A terminal cache is reused on book reopen only with a matching
`css_terminal.source` sidecar: six little-endian u32 fields, magic `0x43535401`,
CSS cache version, source size low/high words, FAT modification time, and current
CSS source-size policy limit. Missing, truncated, unreadable, or stale identity
forces retry. Source timestamps of zero are not trusted. As with the in-memory
ZIP directory cache, changing bytes while preserving size and timestamp requires
clearing the book cache. This does not add content hashing or validate unrelated
metadata caches.

The marker is removed before cache replacement and written only after a successful
terminal cache save and unchanged source stat. Removal failure disables terminal
publication; partial marker writes cannot authorize reuse. Existing layouts remain
unchanged during unchanged terminal reuse or a retry that is still transiently
partial. Source/version invalidation rebuilds CSS and refreshes layouts under the
existing invalid-cache policy. Progress files are unaffected.

### CSS rules cache revision 25

The defined-property mask uses bit 31 for CSS visibility. In the background byte, bit 0 indicates black and bit 1 indicates hidden text. Older rules rebuild on reopen.

### CSS rules cache revision 24

Mixed-case selectors now use the same comparison when merging and matching
rules. Revision 24 rebuilds the rules and chapter layouts on book reopen so
cached pages pick up the corrected styling. The binary format is unchanged.

## BookSync lifecycle journal (F07/F17, versions 1–2)

This is a worker-private SD format, separate from EPUB caches. The owner supplies
three sibling paths (`current`, `current.tmp`, `current.bak`) to `LifecycleJournal`.
No production activation or legacy import is enabled by F07. Identity/dedup/import
proof contracts remain subject to the F08/F17/F28/F29 gates; import originals must
not be retired using this primitive alone.

All integers are unsigned little endian, encoded byte by byte (no packed structs
or unaligned casts). A generation has a 24-byte header, zero or more records in
increasing ID order, and a four-byte IEEE CRC32 of every preceding byte:

| Header offset | Bytes | Meaning |
|---|---:|---|
| 0 | 4 | ASCII `BSLJ` |
| 4 | 4 | Version, currently 2 (reads 1 and 2) |
| 8 | 8 | Next monotonically increasing local entry ID; survives an empty queue |
| 16 | 4 | Entry count |
| 20 | 4 | Complete file size including CRC |

Each record begins with a 24-byte envelope: ID (8 bytes), five two-byte lengths
(adapter, account owner, document, payload, checkpoint), a one-byte acknowledgement
bitmask, then an attempt byte (v2) and four reserved zero bytes. In v1 all five bytes are zero. The variable bytes follow in that order.
The checkpoint occupies a reserved 1,024-byte region, padded with zeros after its
actual bytes. Identities are opaque byte strings, each 1–128 bytes; payloads are
opaque 0–4,096-byte strings. The adapter alone interprets payload/checkpoint bytes,
including unknown fields and uncertain remote outcomes. No payload is parsed or
rewritten by storage. Bits 0–4 mean match, stats, annotations, state, progress.
Enqueue may supply already-completed phases; later acknowledgements only add bits.

`checkpoint()` replaces checkpoint bytes without acknowledging a phase.
`acknowledge()` publishes its checkpoint and phase bit in the same transaction.
F17 writes envelope version 2 and reads versions 1 and 2, including mixed recovery
pairs. Version 1 readers fail closed on v2. Record offset 19 stores 0 (no attempt)
or phase + 1 (1–5). `attempt()` atomically records this byte before sending while
preserving payload, native capture checkpoint and acknowledgement bits. A phase
acknowledgement atomically clears it. Unknown attempt values/versions block recovery.
An uncertain remote result retains the attempt and never adds an acknowledgement.
The owner retries with the same scoped entry ID and phase and requires the adapter
to reconcile or deduplicate; an unsupported adapter leaves work pending. The first
unacknowledged phase is selected in match/stats/annotations/state/progress order;
out-of-order masks/attempts block delivery. No account or adapter transition rewrites
or removes queued work. The durable scope is independent of worker lifetime.

Only a live serial owner can mint the borrowed write token. Activation uses a
process-wide atomic lease, rejects even a second owner with a different journal,
and recovers storage before delivery. Reentrant/concurrent operations return Busy;
deactivation waits for callers to retry after the current phase returns. Worker
shutdown must precede owner destruction. All journal users still require external
storage serialization. Owner scope strings and 5,504-byte scratch are caller-owned;
no owner heap allocation or large task-stack buffer is introduced. This slice does
not bind unbound native captures to accounts or enable real delivery.

`test/simulator/sync_owner.py` injects 17 abrupt process exits per profile: activation,
three boundaries for each of five phases, and removal. Separate host faults cut
every storage operation around all five phases. Native capture bytes remain intact.
Maintainer hardware verification (future toy harness only): on each device, queue
offline, transition owners, reboot before/after attempt/send/ack, and verify one
remote toy commit per scoped phase and unchanged native EPUB position/stats. Record
internal heap/largest block and worker stack high-water; no cache reset is required. `finish()` requires all
five bits; the serial sync owner must additionally prove adapter reconciliation
before calling it. Completed imported records/provenance require a separate retained
import proof/archive before any future retirement flow; F07 does not import them.
Presentation retirement/account switching never removes journal work.

Append means a logical addition to the ordered journal. Each mutation streams a
new complete generation through F06 `FilePublish`, rather than appending in place.
This deliberately trades bounded SD write amplification for reuse of the proven
publication/power-cut boundary. No journal-sized RAM copy is made: transfer/CRC
buffers are at most 128 bytes; HAL file handles are the only underlying allocations.
There are no persistent payload allocations, tasks, global store or second writer.
The owner serializes all calls and excludes concurrent readers during mutations.
Readers provide their own bounded output buffer; returned views borrow that buffer.

Default limits are 64 pending entries and 262,144 bytes per generation. The owner
may lower them; larger/unsupported limits fail. Temporary/backup generations may
each consume another generation's worth of SD space. Enqueue reserves the entire
checkpoint region, so entry/byte capacity cannot prevent checkpoints,
acknowledgements or removal of fully acknowledged work. A full/read-only physical
card can still fail publication; it never becomes a fabricated acknowledgement.
`Capacity` rejects the operation without changing accepted entries or the output ID.
Saved-book reading remains available; callers through Library must block operations
that cannot record durably (SCREENS Q2). F07 adds no screen and does not change reader
capture/persistence. The approved future presentation is `mockups.html#queue-full`.

Recovery is read-only: ignore staging, validate complete length/order/bounds/CRC,
and select a complete current or (when current is absent) backup. A malformed or
unsupported existing current blocks mutation even with a readable older backup;
unsupported backup also blocks an older writer. This preserves uncertain work and
future schemas rather than silently reverting to an older queue. Corrupt bytes are
retained for recovery tooling. A failed publication or source read closes handles
and disables mutation until `recover()` reconciles the local outcome. An uncertain
enqueue must be reconciled by the owner, not blindly retried as a new event.

Verification: `LifecycleJournalTest` injects cuts/failures across publication,
partial staging writes, truncation/checksum/version errors, capacity, opaque
checkpoints, scoped FIFO and all-phase removal. `test/simulator/lifecycle_journal.py`
restarts the real native HAL nine times per device profile with synthetic SD data.
Maintainer hardware acceptance should repeat offline enqueue/checkpoint/reboot,
read-only/full SD and power cuts around publication on X4 Pro, X4 Classic and C3;
expect every accepted unacknowledged capture to remain, uncertain outcomes to stay
unacknowledged, and local EPUB reading/anchors to behave unchanged. No EPUB cache
reset is needed. Device heap/largest block, stack high-water and SD latency still
require maintainer measurements; native metrics cannot qualify those constraints.

### BookSync local device index, version 1

`/.booksync/device.index` is a 48-byte little-endian manifest, published with
`FilePublish` (`.tmp` staging, `.bak` fallback). It contains `BSI1`, a one-byte
data-slot selector and three zero bytes, generation/u32, account epoch/u32,
opaque owner/u64, capture revision/u64, record count/u32 (maximum 10,000),
record width/u32 (1224), reserved/u32 zero, and FNV-1a/u32 over bytes 0–43.
Unknown/malformed versions are retained and never treated as a successful empty
index. The two same-directory slots are `device.a` and `device.b`.

Every data slot begins with a 40-byte `BSD1` header: magic, the manifest's exact
24-byte provenance tuple, record width/u32, reserved/u32 zero and FNV-1a/u32 over
bytes 0–35. This binds bytes to their generation even when an interrupted scan
reuses a backup's slot at the same length. Expected data length is
`40 + count * 1224`; an old manifest can never select uncommitted replacement data.

Each following fixed-width record contains the F08 book/edition/revision bytes at 0/16/32,
a 96-byte zero-terminated display title at 64, native observed page/pages/seconds
u32 at 160/164/168, reading-known/title-truncated/stats-known bytes at 172/173/174, zero padding through 187 and a
summary FNV-1a/u32 at 188. A 1025-byte zero-terminated absolute source path begins
at 192, followed by zero padding through 1219 and a path FNV-1a/u32 at 1220.
Checksums detect corruption; they are not source identities or authorization.

Readers seek directly to 192-byte summaries; resolving an open validates the
whole bounded record. No path-derived canonical IDs or source digests are issued.
Unbound local files stay unbound. Native capture overlay is display evidence tied
to an exact local path, never permission to replay a locator against an edition.

A scan streams at most 16 directory entries per worker tick into the inactive
slot, syncs/closes it, then atomically publishes the manifest. Readers keep the
current generation during scanning. Recovery validates the manifest and exact
data length without a full directory/catalog scan; individual reads validate
record integrity before exposing values. Missing/truncated current data falls
back to the complete backup. An interrupted inactive slot is never selected.
Only the two data slots and the two complete manifests are retained.

## BookSync catalog projection, version 2

The durable owner is F08's **stable opaque server-instance/account token pair**,
not F15's process-local auth owner or F12's presentation epoch. Both tokens are
required, exact/case-sensitive, nonempty, at most 128 bytes and contain no NUL.
The store copies them once; credentials, origins and backend identities are not
inferred or derived here. Live refresh admission separately checks the captured
stable scope and current process owner/epoch. A reboot can reuse a process ticket
number without adopting a peer's cache; the same account can recover its cache
under a new process ticket.

Files use `/.booksync/catalog-<bucket hex/u64>.index`, with `.tmp`/`.bak`
publication siblings, `.a`/`.b` index data and `.rows-a`/`.rows-b` catalog streams.
The 16-digit bucket is FNV-1a/64 over the two separately zero-padded 129-byte
scope fields (zero maps to one). This is only a filesystem locator. Recovery
checks the exact embedded tokens before exposing any index or admitting a writer;
even a collision cannot adopt or overwrite another scope. Invalid bytes are
retained. No hash is canonical identity or authorization evidence.

Catalog indexes use `BSI2`/`BSD2` (version 2). Their layout matches F13, additionally
allowing an empty local path for server-only rows. The retained on-device index
remains `BSI1`/`BSD1` version 1 and requires an absolute path. Each reader validates
its expected version. In catalog v2, provenance owner is the checked storage
bucket and its epoch is the stable cache domain `1`; neither is a live auth ticket.
F12's full-width process epoch is independent and is never truncated into storage.

The index manifest is the sole commit pointer for both streams: generation modulo
two selects the catalog slot (zero selects a, one selects b). The catalog stream
is synced and closed before publishing the index manifest. The shared parent
directory barrier precedes the manifest rename, so a committed manifest cannot
select an unsynced catalog stream. Interrupted replacement retains the selected
prior generation. No lifecycle journal, local capture or queued intent is rewritten.

Catalog streams have a 288-byte `BCP2` header: magic/u32, bucket/u64, generation/u32,
record width/u32, server and account lengths/u16 each, two 129-byte zero-padded
scope fields, reserved/u16 zero, then FNV-1a/u32 over bytes 0–283. Lengths and exact
scope fields must agree with the caller's captured stable scope. The complete
stream length is `288 + index count * record width`. Version 1's process-local
scope header is not adopted. Unknown or damaged formats fail closed, leave no
readable rejected index, and retain the source bytes.

Each 9,643-byte fixed record explicitly encodes the neutral `CatalogRow` fields in declaration
order, except file flags use source-audio, playable-audio, bytes/u64, size-known.
Character arrays retain their declared widths and must contain a zero terminator;
all eight author and format slots and all four file slots are encoded, followed by
the three used counts. Fraction uses its IEEE-754 binary64 bits in little-endian
order; reading state is one byte. Four boolean display flags and one reserved zero
byte precede a trailing FNV-1a/u32 of all preceding record bytes. No compiler
padding is serialized. Checksums detect corruption, never prove identity. Opaque
aliases and acquisition hints stay account scoped and untrusted; the independent
optional binder supplies F08 identity/local-path evidence. Without a local
binding, identity remains unknown and the local path stays empty. A failed claimed
binding fails the whole generation rather than silently omitting books.

`CatalogJobsTest` cuts every storage boundary under buffered and eager persistence,
checks full/read-only cards, identity scope, stale keys, coalesced and stale run
leases, reading refusal, and retired/overdue Home delivery. The three simulator
profiles additionally terminate the process without destructors after refresh
begin and during streaming, then reboot against the same synthetic SD and verify
the prior committed catalog. Native memory is not hardware acceptance.

Maintainer verification, when the account/Home surfaces are integrated: on X4 Pro,
X4 Classic and C3, refresh from Home, cancel or leave Home, and reopen the saved
catalog. Interrupt refresh during SD writes and reboot; expect the previous whole
generation or the newly committed whole generation, never a partial catalog.
Switch accounts during refresh and confirm no prior-account rows or late redraws;
enter reading and confirm transport drains without changing reader behavior.
Check internal heap/largest block and worker stack high-water on each device.
No EPUB cache reset is required. This slice adds no screen or live adapter wiring.
The dormant service anchor and retained constructor/destructor keep generation,
lease and record codecs inside all real-image reserve measurements, without
constructing a job or initiating transport at boot.

## BookSync match checkpoint (F18a)

The lifecycle journal envelope remains version 2. Its opaque checkpoint gains
an adapter-private `BSM1` format, published atomically with the Match phase ack.
It does not change EPUB caches or native reader files. All integers below are
unsigned little-endian; the complete checkpoint is at most 1024 bytes.

| Offset | Bytes | Value |
| --- | ---: | --- |
| 0 | 4 | `BSM1` magic/version |
| 4 | 16 | F08 canonical book UUID |
| 20 | 16 | F08 edition UUID |
| 36 | 32 | Exact captured file SHA-256 revision |
| 68 | 8 | Private remote book identifier, positive signed-64-bit range |
| 76 | 8 | Private remote file identifier, positive signed-64-bit range |
| 84 | 1 | Position compatibility, 0 or 1 |
| 85 | 32 | ASCII protocol partial-MD5 digest, never an F08 UUID/revision |
| 117 | 2 | Length of preserved native checkpoint |
| 119 | variable | Original native checkpoint bytes, unchanged |

Adapter/account scope is inherited from the containing journal entry. No global
identity merge or cross-edition locator conversion follows from this record.
Unknown/truncated records fail decoding. Inputs leaving insufficient checkpoint
capacity are retained without sending a request. Uncertain attempts keep the
original checkpoint until reconciliation confirms the same scoped association.

### BookSync private pending state checkpoint (`BSS1`)

F18d nests the original `BSM1` checkpoint unchanged inside the existing lifecycle
journal checkpoint field; journal envelope version and native caches do not change.
All lengths are unsigned little-endian 16-bit values, read bytewise.

| Offset | Bytes | Meaning |
| --- | ---: | --- |
| 0 | 4 | `BSS1` tag |
| 4 | 1 | Known status/rating/review bits 0–2; review-present bit 3; other bits rejected |
| 5 | 1 | Rating 1–5, or zero for clear/absent according to known bit |
| 6 | 2 | Original matched checkpoint length |
| 8 | 2 | Status byte length (at most 32; nonempty if known) |
| 10 | 2 | Normalized status date byte length (at most 10) |
| 12 | 2 | Review byte length (at most 10000, subject to total checkpoint capacity) |
| 14 | variable | Original matched checkpoint, then UTF-8 status, date, review bytes |

The lengths must exactly consume the checkpoint, at most 1024 bytes total.
Text cannot contain NUL. Known rating with zero means cleared; unknown rating
means no local change. Known review without its present bit means cleared;
a present empty review remains distinct. Invalid or unsupported records stay
pending. The surrounding journal checksum protects all bytes and associates the
reply with its immutable scoped entry. Only F17 publishes it. Native writeback
is idempotent and durable before phase acknowledgement restores the original
matched checkpoint; pending responses are never resent as new writes on restart.

## BookSync private credential import snapshot (BSI1)

F26b writes owned snapshots only below `/.booksync/`; the legacy source and its
backups are read-only. Activation belongs to F29. Do not include these private
files in diagnostic exports or artifacts. The payload preserves legacy CPV1
obfuscation, not encryption.

All integers are little-endian. The 16-byte header contains ASCII `BSI1` (4 bytes),
family (u8: 0 library sync, 1 native sync, 2 acquisition, 3 Wi-Fi), three zero
reserved bytes, original JSON length (u32, 1–8192), and IEEE CRC32 of the original
JSON (u32). Exactly that many unmodified JSON bytes follow; trailing bytes are
invalid. The magic's `1` is the format version. Readers reject unknown versions,
family mismatches, nonzero reserved bytes and checksum/length/parse failures.

The entire original payload is the exact-byte import fingerprint/proof. Repeated
staging compares all source bytes, including unknown fields and whitespace;
changed or unreadable owned copies are retained as conflicts. FilePublish's
`.tmp` and `.bak` siblings are owned publication candidates; a complete current or
backup is selected read-only. Incomplete staging is never selected. No import
operation deletes or renames a legacy original/backup.
## BookSync page history and stats checkpoints (F09/F18b)

`/.booksync/pages/NNNNNN.bin` uses version magic `BSP1`, u32 segment number,
u32 row count (1–64) and a reserved-zero u32. It is published through F06 with
`.tmp` and `.bak` siblings. All integers are little endian, with no C++ ABI layout.
Each 64-byte row stores F09 open ID u64 (0), UTC page start u64 (8), observation
ordinal u32 (16), accepted seconds u32 (20), native spine/page/page-count/source
offset u32 (24/28/32/36), whole-book fraction/scale u32 (40/44), flags u8 (48),
11 reserved zeros (49–59), and IEEE CRC32 of bytes 0–59 (60). Flag 1 means an
explicit coverage gap; flag 2 means source offset present. Unknown flags/formats
are unresolved. A reserved row after the 50,000-event cap is a permanent,
open-ended gap; nothing silently replaces an unsynced event. F09 open IDs resolve
source identity through its retained original capture, never a title/path guess.

Adapter-private `BST1` checkpoints have a 36-byte header: magic; next/begin/end
source rows u32 at 4/8/12; captured open ID u64 at 16; immutable capture cutoff
u64 at 24; nested F18a byte count u32 at 32. The complete unmodified `BSM1`
checkpoint follows at 36. A partial batch leaves the F07 Stats attempt set;
only final Stats acknowledgment advances the phase. Unknown versions remain
pending. Native/EPUB cache formats and partition maps do not change.


## BookSync retained upgrade activation (BSA1 / BSR1 / BSL1)

F29 activates only credential/Wi-Fi snapshots and in-place Tailnet identity.
All files below `/.booksync/import/` are private and excluded from diagnostics
and external file/plugin access. Integers are little-endian. No reader/cache
layout changes and no legacy source deletion follow from activation.

The immutable 64-byte `activation` record contains: `BSA1` at 0; upgrade-notice
eligibility (0/1) at 4; activated-family bitmask at 5; unresolved-family bitmask
at 6; F26c IdentityStatus at 7; the private 32-byte identity fingerprint at 8;
four u32 snapshot proofs at 40 (CRC32 of exact JSON bytes XOR family shifted 28);
acquisition scope count (0–8) at 56; three zero reserved bytes at 57; and FNV-1a/u32
over bytes 0–59 at 60. Family order is library sync, native sync, acquisition,
Wi-Fi, matching BSI1. Checksums detect corruption; they are not authentication
or canonical book/account identities. Complete snapshots must validate and match
before boot admits their local restoration.

Permanent `removed-0`/`removed-1` markers retire the independent sync scopes;
`removed-2` through `removed-9` retire acquisition indexes 0–7. `notice-done`
marks upgrade-notice dismissal. Each is eight bytes: `BSR1` then FNV-1a/u32 over
those four magic bytes. They are immutable, scoped by their filename, and never
reused as a new login. Any existing current/staging/backup marker conservatively
denies import restoration or notice presentation, even if unreadable. Only a
fully published marker plus a durable Retired BSL1 current record acknowledge
successful removal/dismissal.

FilePublish uses `.tmp`/`.bak` siblings and volume/directory barriers. Incomplete
activation staging is never authority. Unknown/corrupt complete activation/proofs
remain in place and block automatic cutover. Once activated, ordinary boots never
read legacy sources. The separately mutable owned `/.booksync/wifi.json` retains
the native JSON shape; its credential loader reads only the current file with an
8 KiB bound and never recovers forgotten credentials from old backups or imports.

Each activated connector also has a current-only `state-<scope>` lifetime record.
`state-10` is reserved for the upgrade notice. A BSL1 record is twelve bytes:
magic `BSL1` at 0, scope/u8 at 4, state/u8 at 5 (0 Retired, 1 Live), zero reserved
bytes at 6–7, and FNV-1a/u32 over bytes 0–7 at 8. Scope must match the requested
filename. Missing, unknown, torn or unreadable current state never falls back to
an older Live backup. Initial Live records commit before BSA1 and cannot replace
existing current/backup authority. Removal/dismissal acknowledges only after both
the permanent marker and the Retired current state are durable. Marker loss
therefore cannot revive closed state. Recovery tools must preserve these files;
a new explicit login is separate from reopening an imported slot.

A complete validated BSR1 removal/dismissal receipt can resume a missing/torn
current BSL1 record only by publishing Retired. It never authorizes Live, and
an uncommitted staging receipt is never selected as data. Read-only/full-card
failure keeps that scope unavailable and preserves every original/backup.

## BookSync download/copy job envelope (BSDL v3)

F23 uses F06 publication for one active account-scoped selection per worker. The
caller reserves a private journal path plus `.tmp`/`.bak`; recovery selects a
complete current or backup without writing. F24 writes a 943-byte, little-endian
record with no C++ padding: magic `BSDL`, version byte 3 and three zero bytes (8),
run ID (u64), canceled flag (u8), canonical book UUID (16), edition UUID (16),
source SHA-256 (32; initially zero if not yet acquired), five NUL-terminated
64-byte fields (server token, account
token, opaque book alias, file alias, variant), opaque selected version (64),
opaque adapter verification proof (65), frozen absolute SD path (240),
expected length (u64), known-length flag (u8), strong revision validator (128),
old source SHA-256 (32; zero for a first acquisition),
and FNV-1a-32 of the preceding 939 bytes (u32). Version 2 (911 bytes, without
the old SHA-256) remains readable and is rewritten as v3 only on a normal save. Flags accept only 0/1. Unknown,
torn, mismatched-scope and malformed records are retained and block work.
Credentials, acquisition URLs and expiring locators are never persisted here.

The book's exact `.tmp` sibling holds unpublished bytes. The worker reuses its
open HAL handle and flushes every 256 KiB and at pause/completion. Restart may
lose the last unflushed chunk group; the actual retained length is used only
with the saved strong validator and exact offset response. A declined range
restarts safely; malformed/changed range evidence is rejected. The private
adapter validates its frozen proof; the worker computes the canonical full-file
SHA-256, persists that verified revision, then performs atomic rename and durable
identity linking. Known SHA-256 revisions must match exactly. Opaque proof/version
values are interpreted only inside the adapter, never as canonical identity.
Version 1 is unresolved and retained, not silently upgraded. A link failure or
cut after rename reuses verified
complete bytes on explicit Resume. The final book and reader sidecars are never
removed by Cancel. Unrelated destination collisions fail; F24 owns replacement.
A durable canceled flag precedes staging removal. Restart never starts transport,
links a file or creates an automatic-open intent.


F24 copy replacement uses the same single pending job, frozen path and account
scope. Only unique same-book/same-edition evidence with a known old SHA-256 and
new SHA-256 or adapter proof can enter replacement. Current, missing, ambiguous
or unverifiable copies are left alone. The replacement-only book-lifetime port must prove the target is closed, even
under Home/panels; missing proof defers work and late entry pauses it. The old
bytes must still hash to the journaled revision before transfer; externally modified copies fail closed.
The new staging file is verified against the new proof before either rename.
Publication may validate the old revision only to retain/recover it, never to
report the new download complete. The old EPUB stays at the exact `.bak` sibling through verified publication and
identity linking. After successful linking it is verified and durably retired
before the worker can advance to another book. Failed cleanup stays pending;
retry never downloads again and no unowned backup is removed.

Copy recovery restores a validated backup to a missing original filename under
the main-loop serialized SD writer/open gate before Library exposes that path.
It checks reading/job exclusion without activating network admission, transport
or display parking; recovery works offline.
A failed restore blocks that path; there is no open intent or transport on boot.
The owner must serialize reader opens and recovery, and call CopyJobs recovery
before exposing queued paths. A cut after publication or failed link retries the
idempotent identity link without re-downloading. Failed publication restores the
old native filename where possible; full/read-only failures retain the backup
for recovery. Cancel leaves complete EPUBs and sidecars intact.

CrossInk keys native EPUB state by the book path (FNV-1a-64 cache directory), not
its content revision. Replacement keeps that exact path and canonical book/edition
UUIDs, and never deletes, moves or rewrites native progress, links, bookmarks,
clippings, stats, reader settings or unknown sidecar files. The final link port
updates only the account-scoped file revision. No reader cache binary changes or
cache reset are required for the metadata-only same-edition fixtures. Live
refresh/wake/sleep scheduling and its setting presentation join through Library
in later slices; this service introduces no second timer, task or writer.

### BookSync private pending progress checkpoint (`BSP1`)

F18e nests the preceding matched checkpoint (including a completed `BST1` wrapper
when present) without changing its bytes. This is an adapter-private tag in the
existing versioned/checksummed lifecycle journal, not a native reader format.
Unknown versions, flags, malformed fields and truncated data remain pending.

| Offset | Bytes | Value |
| --- | --- | --- |
| 0 | 4 | `BSP1` tag/version |
| 4 | 1 | Flags: bit 0 present, bit 1 percentage present, bit 2 reset, bit 3 web |
| 5 | 1 | Reserved zero |
| 6 | 2 | Nested matched checkpoint byte count, little endian |
| 8 | 2 | Raw protocol position byte count, little endian |
| 10 | 2 | Label byte count, little endian |
| 12 | 8 | Percentage IEEE-754 binary64 bits, little endian; zero when absent |
| 20 | 8 | Timestamp, unsigned little endian; zero when absent |
| 28 | variable | Matched checkpoint, raw position, then label |

Percentage must be finite and in [0,1]. Reset requires a present zero percentage.
Absent progress has no position, timestamp, percentage, label or reset/web flags.
Timestamps fit a signed 64-bit Unix value. Protocol position is at most 4096
bytes; label at most 100. The entire checkpoint must fit the existing 1024-byte
journal limit. Unpersistable replies stay uncertain; no truncation is allowed.
Publication is idempotent and durable before the progress phase acknowledgement,
which restores the unchanged nested match/stats checkpoint.

## Update boot receipt (BSU1)

F32 stores one redacted `/.booksync/update.receipt` (76 bytes) with atomic
`.tmp`/`.bak` siblings. Bytes 0–3 are `BSU1`; byte 4 is phase (0 Idle,
1 Writing, 2 AwaitBoot, 3 Complete, 4 Interrupted, 5 Returned); byte 5 is
returning (0/1); bytes 6–7 are zero; bytes 8–39 and 40–71 are SHA-256 digests
of the source and target application respectively. Bytes 72–75 contain
little-endian FNV-1a of bytes 0–71. The current file alone is authority;
missing, unknown, damaged or unreadable state never falls back to an old success.
An intent commits before writing/selecting the boot image. Writing/AwaitBoot
receipts reconcile only against a complete, verified boot image with the exact
board and partition map: target proves completion/return; source proves an
interrupted attempt; another image leaves the outcome unknown. A failed write
result is never assumed to mean boot selection failed. No receipt proves that
an older version can understand current durable state; return requires a separate,
current compatibility proof bound to the verified previous image digest.

## BookSync position policy (`BPS1`/`BPS2`, F19/F46b2a)

F19 introduced private BPS1. F46b2a writes BPS2 and reads both versions; BPS2
adds browser-origin provenance in value flag bit 4. Native reader cache and
lifecycle journal layouts are unchanged.
The externally serialized sync worker owns one F06 current/staging/backup triplet
per exact server/account + book/edition/source revision. Do not use a path hash
as authority. An existing file with another binding is a conflict, never replaced.

The 16-byte header contains `BPS1` or `BPS2`, little-endian uint32 total length, uint32
FNV-1a body checksum (basis 2166136261, multiplier 16777619), and four reserved zero
bytes. Maximum complete record: 16,384 bytes. The body contains server and account
strings (uint16 length then bytes, each 1–128 bytes), canonical book and edition
UUID bytes (16 each), source SHA-256 (32), uint64 token, declined timestamp,
released-reread timestamp and last sent override timestamp. One flags byte stores
reset-declined, wake-pending, answerable, allow-push, compared and released-reread
in bits 0–5; other bits
are rejected.

Three values follow: remote, last sync marker, queued explicit override. Each has
one flags byte (present, percentage-present, reset, redated in bits 0–3 and
browser origin in BPS2 bit 4), IEEE-754
binary64 percentage bits, uint64 timestamp, uint16 locator kind and version, then
length-prefixed raw locator (0–4096 bytes, binary, never rewritten) and label
(0–100 bytes, NUL-free). All numbers are little-endian. Absent values have zero
metadata and empty raw/label fields; an absent percentage differs from zero.
The release flag distinguishes a reread against a zero/unknown remote timestamp
from no release. Only a native reader may interpret known locator kinds for an exact source.

The counter advances when remote values change, including metadata, and after a
confirmed send. Zero is not answerable; exhaustion refuses updates. An answer
must match the current nonzero token and an answerable decision, and saves its
marker/decline before it can authorize native movement. Same-remote observation
is idempotent. Unknown versions, bad checksums and damaged primary files remain
retained; valid backup selection is read-only if the primary is damaged.

## BookSync finish intent payload

F20 adds the versioned `BSFI` v1 payload inside the unchanged LifecycleJournal v2
envelope. See [finish journal](booksync-f20-finish.md#format-and-resource-use) for
field offsets, phase bits, cancellation marker and conservative recovery rules.

## BookSync bound native observations (F46b1)

Existing `BSO1` opens and 116-byte `BSC1` native checkpoints remain readable and
unbound. They are never assigned to the current account using a reused path.
A `BSO2` open stores immutable source/account evidence prepared before opening:

| Offset | Bytes | Value |
| --- | --- | --- |
| 0 | 4 | `BSO2` |
| 4 | 2 | Native format, nonzero, little endian |
| 6 | 2 | Path length, 1–1024 |
| 8 | 2 | Opaque server scope length, 1–128 |
| 10 | 2 | Opaque account scope length, 1–128 |
| 12 | 2 | Adapter proof length, 1–1152 |
| 14 | 2 | Reserved, zero |
| 16 | 16 | Independently issued canonical book UUID |
| 32 | 16 | Independently issued edition UUID |
| 48 | 32 | Verified complete source SHA-256 |
| 80 | variable | Path, server scope, account scope, opaque proof, in that order |

Text fields exclude NUL; proof bytes may include it. There is no terminator or
trailing extension. The enclosing lifecycle journal supplies integrity and atomic
publication. Unknown versions, incomplete fields and zero identities cannot bind.
The outer native journal routing remains `native` / `local-unbound`, so local
history is preserved independently of delivery. A delivery projection must retain
the complete payload and its captured scope; changing routing grants no identity.

A bound `BSC2` checkpoint is 140 bytes. Bytes 4–115 retain the `BSC1` layout.
Little-endian fields at 116/120 hold the frozen half-open page-history range
(begin/end, 4 bytes each), at 124 the observation Unix time (8 bytes), and at 132
the original native open ID (8 bytes). The native ID survives a different delivery
journal's numbering. A closed bound capture cannot be changed or reopened. Unknown
time does not become upload evidence. Match/stats providers require a closed
bound sample and validate the exact source, account and captured page interval.

The private `BOE1` adapter proof contains magic (4), partial protocol digest
(32 ASCII hex), title/author lengths (2 each, little endian), then complete title
and author text (up to 512 bytes each). This digest is protocol evidence only;
it never supplies a canonical UUID or exact source revision.

## BookSync source identity authority (`BSID`, version 1)

One immutable 334-byte record belongs to a source candidate in a private lookup
index. The lookup path/digest is not an identifier seed. Header bytes are `BSID`,
version 1 (2 bytes little endian), then two reserved zero bytes. Offsets 8/24
hold independently entropy-issued version-4 UUIDs for book/edition; offset 40 is
the verified full SHA-256 (32 bytes). Offsets 72/201 hold server/account scope in
129-byte zero-padded NUL-terminated fields. Offset 330 contains the little-endian
32-bit FNV-1a checksum of bytes 0–329 (basis 2166136261, multiplier 16777619).

Only validated current authority may be used. Existing current or backup bytes,
including unknown/corrupt records, block reissuance; fallback cannot roll an
identity backward. Initial publication uses create-only FilePublish. A staging
file is never authority. Callers must validate source revision on their worker
and provide independent entropy, never a path/backend/account-derived UUID.

## BookSync frozen progress capture (`BPG1`, F46b2a)

A new private create-only record freezes an explicit progress intent before any
lifecycle attempt. It is distinct from mutable F19 policy. Current-only validation
and exact entry/document/native-open/source/scope checks prevent recapture or
backup rollback. Maximum record/workspace: 8192 bytes. All numbers are little endian.

| Offset | Bytes | Value |
| --- | --- | --- |
| 0 | 4 | `BPG1` |
| 4 | 4 | Complete byte length |
| 8 | 4 | FNV-1a of bytes 12 through end |
| 12 | 2 | Bits 0–6: deliver, value-present, percentage-present, reset, redated, original override, browser origin; other bits rejected |
| 14 | 2 | Preserved locator kind |
| 16 | 2 | Locator version |
| 18 | 10 | Five uint16 lengths: server scope, account scope, BSO2 payload, raw locator, label |
| 28 | 8 | Delivery journal entry ID, nonzero |
| 36 | 8 | Original native open ID, nonzero |
| 44 | 8 | Capture time; zero remains unknown |
| 52 | 8 | IEEE-754 binary64 fraction, 0–1 |
| 60 | 64 | Independent book UUID, edition UUID and full source SHA-256 |
| 124 | 2 | Journal document token byte length, 1–128 |
| 126 | variable | Server, account, BSO2 payload, raw locator, label, document token |

Scopes are 1–128 NUL-free bytes. The complete bound-open payload is at most 2512
bytes and its scope/source must match the outer record. Raw locator is at most
4096 binary bytes; label is at most 100 NUL-free bytes. An absent value has zero
metadata/flags and empty raw/label. An absent fraction is zero. Reset requires
known zero fraction. Deliver requires present value, known fraction, nonzero time
and nonempty raw; original-override requires deliver. A later provider separately
refuses unsupported or lossy outgoing mappings. Unknown native bytes remain stored.

## BookSync native state and frozen state (`BNS1`, F46b2a)

This new private account/source store does not migrate native legacy queues.
Mutable current state and immutable pre-attempt captures share the versioned codec
but use distinct caller-owned paths. Maximum complete record/workspace: 24,576 bytes.
Current state requires zero entry/open and empty payload/document; captures require
all of them and a matching BSO2 binding. Freeze is create-only/current-only.
Current publication uses F06 and refuses another binding or native token rollback.

| Offset | Bytes | Value |
| --- | --- | --- |
| 0 | 4 | `BNS1` |
| 4 | 4 | Complete byte length |
| 8 | 4 | FNV-1a of bytes 12 through end |
| 12 | 2 | Bit 0 manual-status pending, bit 1 immutable capture; others rejected |
| 14 | 2 | Reserved zero |
| 16 | 8 | Nonzero native user-status token |
| 24 | 8 | Delivery entry ID, or zero for current state |
| 32 | 8 | Original native open ID, or zero for current state |
| 40 | 64 | Book UUID, edition UUID, full source SHA-256 |
| 104 | 20 | Ten uint16 lengths in the order below, excluding final document |
| 124 | 1 | Native flags: status-known, rating-known, review-known, review-present in bits 0–3 |
| 125 | 1 | Native rating, 0–5 |
| 126 | 1 | Remote-known history flags, same bits |
| 127 | 1 | Historical rating, 0–5 |
| 128 | 2 | Document token byte length |
| 130 | variable | Strings listed below |

Strings follow in this order: server scope, account scope, BSO2 payload, native
status, native status date, native review, native review modification, historical
status, historical status date, historical review, document token. Scopes are
1–128 bytes; payload is at most 2512; statuses at most 32; native date/modification
at most 64; historical date at most 10; each review at most 10,000; document at
most 128. Text is NUL-free; the BSO2 payload retains opaque proof bytes. Capture
document is nonempty and compared in full; a path hash never supplies authority.

Known status requires a nonempty value. A present review requires known-review;
a non-present review has empty bytes. Present empty and absent remain distinct.
Unknown flags and their bounded raw status/rating values survive independently
from native values. Only explicit local intent advances the native user token;
background publication preserves it and pending manual intent.

Both new codecs and BPS1/BPS2 have an owned read-only inspector at
`src/booksync/server/bookorbit/recovery.py`. It bounds reads, validates complete
integrity/structure and emits only format/size metadata. Original records are
never rewritten or repaired. The existing F18 checkpoint capacity is unchanged;
unpersistable phase replies remain pending without truncation or acknowledgement.

## BookSync private annotation record (`BAR1`)

`BAR1` is bounded record framing for immutable native captures, staged remote
rows and local receipts. Its containing store must separately prove the full
account/source/entry tuple. A row UUID, origin flag, checksum or local receipt
does not prove a remote commit or grant ownership of an unbound native row.

All integers are little-endian. The 80-byte header is followed by twelve raw
byte fields in the order listed below; the total record is at most 32 KiB.

| Offset | Bytes | Value |
|---:|---:|---|
| 0 | 4 | `BAR1` |
| 4 | 4 | Complete record byte length |
| 8 | 4 | FNV-1a 32-bit checksum of bytes 12 through EOF |
| 12 | 8 | Server row ID; zero remains unresolved |
| 20 | 8 | Server version |
| 28 | 4 | Page value |
| 32 | 2 | Raw field-presence bitmap, including unknown bits |
| 34 | 1 | Operation: add 0, edit 1, delete 2 |
| 35 | 1 | Bit 0: verification pending; other bits reserved |
| 36 | 16 | Opaque native row UUID; zero remains unbound |
| 52 | 24 | Twelve `uint16_t` raw field lengths |
| 76 | 1 | Origin: unknown 0, native 1, remote 2 |
| 77 | 1 | Bit 0: locally applied; bit 1: verified (requires bit 0) |
| 78 | 2 | Reserved, zero |

Body fields and maximum byte lengths are datetime 19, updated 19, start 4000,
end 4000, format 32, drawer 32, color 32, text 10000, note 5000, chapter 500,
title 500 and key 32. Raw bytes, including unknown locator bytes, are retained
without conversion. Empty values remain empty; presence flags are independent.
Delivery and native projection validate supported semantics separately.

Encoding rejects overlapping input/output storage. Decoding rejects truncation,
trailing bytes, invalid lengths/flags, contradictory receipts and unknown format
versions without changing its destination. Both borrow caller-owned reusable
storage rather than allocating raw payloads on task frames. The owned read-only
inspector at `src/booksync/server/bookorbit/recovery.py` validates this framing
and reports size metadata without printing raw fields or changing files.

## Frozen annotation captures and complete replies

Private `BAF1` captures and `BAP1` reply spools are immutable, create-only files.
They are source/account scoped by the complete entry tuple, including independently
issued book/edition IDs, full source SHA-256, delivery entry, native open, exact
bound `BSO2` payload and document. Framing never supplies source authority: the
owner must separately admit the current closed source and account under the sole
worker's reader/writer exclusion.

The 136-byte little-endian header contains magic (0), total bytes (4), FNV-1a
checksum over byte 12 onward (8), flags (12, two bytes), annotation kind (14),
reserved zero (15), entry (16), native open (24), exchange round (32), outgoing
cursor (40), next cursor (44), row count (48), key count (52), book UUID (56),
edition UUID (72), revision (88), four string lengths (120, two bytes each), and
native user mutation version (128). Flag bits 0–5 retain capture policy and bit 6
is next-done. Kind 0 is highlights; kind 1 is bookmarks.

The body is the server token, account token, bound payload and document, followed
by complete `BAR1` records and then 51-byte keys (32 lowercase hexadecimal bytes
and a 19-byte datetime). Captures permit 1,024 rows/keys; replies permit 600 rows
and no keys. Cursor movement is at most 16, and exchange round is independent of
cursor so empty outgoing batches can still receive successive replies. One
caller-owned 32 KiB record workspace is reused. Every record and the whole file
are validated before publication; no staging file is replay authority. A damaged
current file does not select a previous backup. The read-only recovery inspector
streams these files without printing content, identities or scope.

Spool publication is local evidence only. It does not prove a remote commit,
native application or acknowledgement. Per-row durable projection receipts and
post-ack cursor retirement belong to the workspace layered above this format.

Workspace routing uses `<root>/<entry-hex>-<h|b>/<role>-<round-hex>-<row-hex>`
with exactly `.tmp`/`.bak` publication sidecars. `capture` uses BAF1 with policy
bits enabled, legacy-enabled, native, closed, present and known (bits 0–5).
`reply` uses BAP1 with the complete remote changes. `intent` and `result` use
single-row BAP1 files with identical full bindings and state: the intent stores
an independently issued or unambiguously resolved native UUID before native
publication; the result retains the same identity/version/operation/UUID and applied bit,
with canonical acknowledgement fields from the completed native merge. The
original complete raw row stays unchanged in reply and intent.
No result is verified merely by projection. Unknown/unavailable native outcomes
have no result, and failed deletions have no result so they can retry without authorizing acknowledgement.

A zero-row/key BAF1 `round` marker has zero policy flags and stores the frozen
native generation, old cursor and acknowledged next cursor/done. It is published
only after positive remote acknowledgement (or an empty successful reply).
Unfinished work is retained at the 1,024-round bound. Existing captures, replies,
intents and results remain unchanged. File framing/round markers never prove a
remote commit to another entry, account or source. Native projection/mapping must
independently validate source, user generation, UUID and closed-reader ownership.

### Retained native TLS anchor (read-only)

BookSync reads the existing native server-certificate decision without rewriting,
repairing or migrating it. The bounded record is at most 8,192 bytes: a retained
v1 marker, canonical host, 64 lowercase hexadecimal characters for the SHA-256 of
the certificate DER, then one PEM certificate. The private adapter owns the
compatibility marker and path. The DER fingerprint and complete PEM framing must
agree before an anchor is selected.

The saved host excludes the port and is compared with the request's lowercase
host after removing one trailing dot. Public ISRG roots remain available. A
missing, malformed or other-host record contributes no additional anchor; an I/O
or allocation failure defers the request. No path enables unverified TLS. Each
request takes a fresh closed-file snapshot, so removal, replacement and host
switches cannot reuse a previous anchor. TLS still verifies the chain and request
hostname. Trust-offer presentation is outside this reader.
## BSB1 native battery observations (version 1)

The native battery history is a separate, device-scoped journal; it does not
change reader progress, statistics or EPUB caches. Each segment has a 16-byte
header (`BSB1`, little-endian segment number and row count, zero reserved bytes),
then up to 64 records. Each 20-byte record contains the 16-byte observation and
its CRC32. At 32,768 observations capture stops with a permanent gap; old
observations are not evicted. Unknown power or clock evidence produces gaps,
never a discharge estimate. Recovery is read-only, validates complete records,
and admits one segment per work tick. Original and backup files are never
repaired by a reader. Details and field meanings are in
[the battery source contract](booksync/F40w-battery-source.md).
## BSA1 saved account achievement summary

Adapter-private `/.booksync/awards-<bucket>` with F06 `.tmp` and `.bak` sidecars.
The 64-bit bucket is only a locator. The entire null-padded origin (513 bytes)
and account identity (101 bytes) must match before adopting or replacing a record.
The fixed 1,380-byte version-1 record is serialized explicitly, independent of C++
structure padding: `BSA1` (4); origin (513); account (101); earned, total and saved
UTC timestamp (three little-endian uint64); progress and threshold (two IEEE-754
binary64 bit patterns encoded little-endian); latest name (321), next name (321),
optional unit (33) and original award timestamp (41), all null-terminated and
zero-padded; availability (uint8); progress-known (0/1 uint8); FNV-1a-32 checksum
of all preceding bytes (little-endian uint32). Saved UTC zero means unknown.
Unknown format, wrong scope, invalid values, extent or checksum cannot publish a
summary. Reads never repair files. No native reader or EPUB cache format changes.
## Gathering dust acquisition metadata (initial version 1)

The /.booksync/dust.journal file and .tmp/.bak sidecars use the existing BSLJ
container and F06 publication, separately from native reader history.
Root owns the sole writer; Home readers never mutate their recovered copy.
Adapter and owner are the neutral native / local-unbound tuple.

- The native-dust-session entry has a 20-byte BDE1 payload: magic followed by
  a complete independently issued 16-byte random nonce. The container issues
  its session ID.
- The native-dust-file entry has BDF1, then little-endian session ID (8), full
  nonce (16), book UUID (16), edition UUID (16), source SHA-256 (32), verified
  byte size (8), server/account/path lengths (2 each), then their exact bytes.
  Lengths are 1–63, 1–63 and 1–239, without implicit terminators. The header is
  106 bytes. Future magics and malformed tuples stay unsupported.
  An empty claim checkpoint is an unopened positive acquisition; exactly BDO1
  records its observed opening.
- The session checkpoint is 26-byte BDP1: revision (8), complete flag (1),
  known-day flag (1), signed local epoch day (8, two's-complement little-endian)
  and pick (4). Flags are zero/one, unknown day has zero day, and pick is at most
  63. Each mutation writes an incomplete new revision before claim/pick changes,
  and confirms it only after every change persists.

No partial or older revision establishes never-opened status. The consumed RTC
proof must match the complete session, nonce and revision; cold or interrupted
boots have no continuation authority. Source verification and full path/edition
comparisons remain mandatory. FAT modification dates are read-only file-age
metadata and never establish an acquisition claim. Native reader progress,
annotations, statistics and EPUB-cache formats do not change.

### Private live phase workspaces and finish receipt

The admitted serial worker owns disposable request/response spools, each bounded
to 4 MiB. Request writers close before upload; the request reader opens after
native trust selection and closes before response-reader publication. A complete
annotation response is converted to existing BAR1 records using one reusable
32 KiB arena. These temporary files grant no native or remote commit authority.
The existing durable annotation workspace stages the entire decoded reply before
application or acknowledgement; up to 600 receipts are acknowledged in repeatable
200-row requests, and the pending reply retires only after every request succeeds.
Only a request carrying the complete frozen key snapshot asserts wire
`keysComplete`; empty later wire arrays cannot authorize deletions.

F20's opaque journal checkpoint may contain BFH1: four marker bytes, version 1,
one phase byte (1–4), a little-endian 16-bit matched-checkpoint length, a
little-endian 64-bit originating journal entry ID, then the unchanged verified
match checkpoint. The complete checkpoint remains within the journal's existing
limit. This receipt is written only after a complete successful operation or
idempotent local application. An uncertain remote attempt without its own receipt
stays queued; equal current server values do not prove the earlier commit. Undo
may borrow the original receipt's resolved identity but cannot reuse its entry ID
as proof that compensation ran. Unknown versions, malformed lengths or mismatched
account/source evidence remain pending. Existing native formats are unchanged.

A proven, fresh remote rejection may atomically retire only the journal's current
attempt marker. The existing capture, checkpoint and acknowledgement bits stay
unchanged. This reuses the existing zero-attempt representation and does not
change the journal format. An earlier uncertain attempt cannot be retired by a
later rejection; it still requires reconciliation.


## BookSync live worker records (F46c2)

All integers below are little endian. FNV-1a uses basis 2166136261 and multiplier
16777619. F06 publishes each mutable record with `.tmp` and `.bak`; staging files
never authorize a reader. Unknown or corrupt current records are retained and
block replacement. These are private SD records, never UI or wire models.

| Tag | Layout and integrity |
| --- | --- |
| `BSC3` | 76 bytes: tag, version 1 (u32), routing-only SHA-256 at 8, independent server/account UUIDs at 40/56, FNV of bytes 0–71 at 72. UUIDs become opaque `s-`/`a-` tokens; credentials are absent. Secret rotation preserves authority. |
| `BSV1` | 16 bytes: tag, version 1 (u32), neutral service choice (u16) at 8, two reserved zero bytes, FNV of bytes 0–11 at 12. Missing means local service. |
| `BCK1` | 24-byte header plus exact server/account scope: tag, version 1 (u32), actual successful check UTC (u64) at 8, scope lengths (u16 each) at 16/18, checksum at 20 over header bytes 0–19 followed by both scope fields. Each scope is 1–128 bytes; unknown time is never saved. |
| `BPC1` | 12-byte header followed by complete `BSO2` or `BSO3`: tag, payload length (u32), payload FNV (u32). Maximum 2524 bytes. Reader lookup must match full captured scope/path, never a filename alone. |
| `BPD1` | A 161-byte checkpoint inside an F07 `native-promotion` record retaining the original complete payload and scope: tag, child journal ID (u64) at 4, original native open ID (u64) at 12, done flag at 20, exact closed 140-byte `BSC2` at 21. Publish before running the child; publish done before retiring it. This prevents duplicate promotion after a cut. |
| `BNA1` | 24-byte header: tag, version 1 (u32), generation count (u32) at 8, highest native ID (u64) at 12, reserved zero u32 at 20. Follow with strictly increasing u64 generation IDs and a final FNV of all preceding bytes. At most 100000 generations, streamed with bounded scratch. |

`BSO3` has the exact `BSO2` layout but represents closed source inspection with
an empty page range. It creates no reading time, session, opening history or
outgoing position. Its prepared binding permits a subsequent genuine native
reader visit to issue `BSO2` evidence under that immutable scope.

Before freeing producer capacity, copy its complete verified F07 bytes to
`reader-visit-<20-digit-highest-ID>.journal`, publish that generation in `BNA1`,
and verify the exact copy again before retirement. Archives retain the original
native/local-unbound envelopes and checkpoints without manufacturing remote
acknowledgements. History readers stream archive generations and the current
producer, deduplicating monotonically by original native ID.

The read-only `src/booksync/server/bookorbit/recovery.py` inspector recognizes
these formats (including extracted `BPD1` checkpoints) and emits structural
summaries without private fields. Copy complete current/backup files before
inspection; do not edit or delete uncertain state to force a replay.

Inventory uses a separate `inventory-v1` ProjectionStore cache domain while
preserving the exact opaque account scope in every header. The main projection
joins complete metadata to the ascending inventory by numeric alias with bounded
binary search. Both use the existing checksummed catalog/index formats; the
main saved generation is retained if the feeds disagree.


Catalog projection headers now write `BCP3`, retaining the fixed row size and
checksum layout. The reading byte extends 0 Unknown / 1 Unstarted / 2 InProgress /
3 Finished with 4 WantToRead / 5 Rereading / 6 OnHold / 7 Abandoned. `BCP2` remains
readable with its original 0–3 bound, but cannot advertise exact status filtering
because its prior normalization combined several states. Only a complete new
metadata publication enables those filters. Missing status remains Unknown.
Device filters require a verified local binding and an existing file, never a
server destination or matching title. Unsupported secondary memberships, length
and rating metadata remain explicitly unsupported by the stored source.


Native bookmark version 6 keeps its existing uint32 timestamp field and byte
layout. A newly created bookmark in an independently bound reader session may
observe trusted UTC through the optional native creation-time observer. Unknown
time remains zero; saved and legacy timestamps are never redated. This metadata
is captured at the native add intent, independently of later worker delivery.


Closed source inspection uses one existing F07 journal at
`inspection-<scoped-source-routing-digest>.journal`, capped at one record / 16 KiB.
A complete empty match lookup retains that record without ACK or prepared binding;
only a completed inspection publishes `BPC1`. Native delivery stays in its original
scoped queue. Source-local frozen state/progress use `.inspection-state-<id>` and
`.inspection-progress-<id>` for inspection, separate from native `.state-<id>` and
`.progress-<id>`. Annotation spools similarly use `-inspection` / `-native` workspace
roots, while the native replica/claim namespace remains shared per exact source.
Queue-local IDs therefore cannot collide in immutable capture files. These paths
reuse the existing F07/BNS1/BPG1/BAF1/BAP1 formats without a binary layout change.


F46d's single `/.booksync/copy.journal` is the existing BSDL v3 descriptor. Boot
recovery reads its retained scope independently of credentials. A verified
same-file replacement adds a local `verified-copy` F07 receipt containing BSO3
and BSM1, retains the original canonical book/edition UUIDs in a new-revision
BSID authority, and replaces the BPC1 prepared binding. This receipt is local
copy-link evidence, not a lifecycle phase acknowledgement. New position
compatibility remains false until a fresh remote match. No binary layouts or
native cache versions change. Completed descriptor retirement follows durable
identity linking and verified backup retirement.

### BookSync catalog projection v4

The `BCP4` header keeps the 288-byte v3 scoped header and row layout. A 36-byte
trailer follows the last row: seven little-endian uint32 totals (books, authors,
series, collections, libraries, saved lists, reading), a uint32 known flag (0/1),
and an FNV-1a checksum of the preceding 32 bytes. Totals come from the normalized
server catalog summary after metadata enumeration and are accepted only when
its book count agrees. The existing index manifest publishes rows and trailer
as one generation. Readers retain v2/v3 support; their totals are unknown until
the next successful sync. No EPUB cache format changes.

## BookSync settings generation (version 1)

`/.booksync/settings-generation` is a 16-byte little-endian envelope: magic
`0x31534742` (u32), version `1` (u32), nonzero generation (u32), and
`magic XOR version XOR generation` (u32). FilePublish uses `.tmp` and `.bak`
siblings, validates the whole envelope, and never selects staging. Missing selector
means generation zero and legacy `home-layout.json`/`reminders` paths. A nonzero
generation selects `/.booksync/settings-XXXXXXXX-home-layout.json` and
`/.booksync/settings-XXXXXXXX-reminders`, with lowercase eight-digit hex generation
and normal `.tmp`/`.bak` siblings. It governs only Home/widgets/options and reminders.
Reset chooses fresh missing paths and atomically publishes their shared selector;
missing-file defaults apply to both. Prior generations are retained, never pruned
by reset. No native preferences, reading/cache data, identity, upgrade/import or
pending journal format is changed. Unknown/damaged selectors are retained.

### F40w Home preset and Library scope extensions (schema 1)

Home JSON remains schema 1. Optional page `preset` values `home`, `library`,
`stats` supply translated titles when `name` is absent. Unknown metadata remains
opaque to edits. A new X4 installation with neither current nor backup layout gets
the three approved pages; valid saved layouts are projected unchanged. Corrupt
saved files are retained and use the old safe fallback, without first-run presets.
An explicit Reset selects the device's current defaults. X3 keeps its text layout.

A version-1 `booklist` placement may use
`"settings":{"src":"scope","scopeId":"0123456789abcdef","style":1}`.
The nonzero scope identity is exactly 16 lowercase hexadecimal digits, never a
book/list ordinal, query, server endpoint or credential. The Library plugin owns
membership, ordering and count. It must namespace stable identities to their
service/account and reject unresolved identities, never retarget them to another
account's scope. It returns the same identity and a bounded UTF-8
caption with its frozen provenance. Preview and full-page requests carry this
identity; unregistered scopes are unsupported rather than another built-in list.
Edits preserve it. X3 retains the JSON but does not request rich scope widgets.

Optional Word definition (160 bytes including NUL) and origin (64 including NUL)
are transient Library projection fields for the same word/revision. They do not
change the lookup pool's binary format. Empty fields mean unknown and retain the
truthful lookup-source fallback. Invalid or unterminated UTF-8 is unavailable.
These scope/context fields are excluded from the constrained X3 build. No EPUB,
lookup or other binary cache version changes.
### F20 arbitrary-book extension (BSFI payload version 2)

The F07 LifecycleJournal v2 envelope is unchanged. BSFI payload version 1
continues to require an exact preceding native position event. Version 2 uses
the same 37-byte layout with position zero: the Library producer proved that
there is no native position to deliver. It starts with Match acknowledged and
an opaque, scoped Book binding. It never invents an edition or revision. The
new WantToRead status is appended as enum value 7; existing values do not move.

The plugin's BSBF v1 binding is 128 bytes: marker/version/flags (8), backend
book/file ordinals (16), independently issued canonical source IDs/revision
(64), native stats-slot token (8), and retained companion digest (32). A
remote-only binding has no file, edition, revision or native-position flag.
Bindings are checked against exact scope and immutable alias authority.

BSFP v1 records an actual closed native position before the BSFI event. Its
192-byte header contains BSFP (4), BSBF (128), observed UTC (8), native mapped
fraction (IEEE double, 8), locator byte length (2), two raw native slot lengths
(2) and raw slot bytes (40); exact mapped locator bytes follow. BSFD plus the
128-byte binding is issued only after confirmed position transport, then
checkpointed before acknowledgement. Unknown transport outcomes cannot be
replayed from equal current values. BFH1 may wrap these opaque bindings as
well as legacy BSM1 matches; the native provider validates their full contents.

Book UUID authority uses a one-entry F07 journal under a scoped alias lookup
path, with BSBI plus 16 independent entropy bytes. The complete scope and alias
are embedded and checked. Routing hashes never become Book UUIDs. Status-first
and acquisition-first operations share this authority. Native completion uses
the existing BookReadingStats v7 writer and slot sequence; no native progress,
annotation, cache or BookReadingStats binary layout is changed.

Native status application retains a scoped F07 receipt (`BSNA`, 85 bytes): full source identity (64 bytes), F20 event id (8), native stats version (8), and completion flag (1), after the four-byte marker. A replacement receipt is durable before older receipts are reclaimed. This detects subsequent native saves without changing the native statistics format.

### Local removal receipt (BSRM)

The scoped F07 removal journal retains one payload-only transaction per original path. Its 1,197-byte payload has marker `BSRM` (4), original NUL-terminated path (1,025), held payload path (128), full SHA-256 (32), and little-endian nonce (8). Scope and original path produce only the journal routing digest, never book identity. The held filename is independently checked against the receipt nonce and routing digest. Only the payload moves; native sidecars are untouched. Both parent directories use the existing F06 durability barrier, whose path bound limits removal previews to paths shorter than 192 bytes.

A durable receipt precedes rename. Recovery checks the complete receipt, source bytes and both destinations: an original copy with no held payload is an unstarted move/completed Undo; an absent original and exact held payload is a recoverable removal; conflicting bytes or two existing copies fail closed. Recovered foreground tokens are fresh. Undo restores to an empty original path; release deletes only the exact held payload. Receipt cleanup follows the durable filesystem result, so interrupted cleanup is reconciled without a second mutation.

The F20 position-delivery checkpoint `BSFD` is 174 bytes: marker (4), the `BSBF` binding (128), both exact native position slots (40), and their byte lengths (2). This evidence survives retirement of the delivered position row, so subsequent native position changes—including identical coordinates with a newer native sequence—reject stale Undo/status application. An admitted status whose native apply failed retries the same F20 id and frozen proof; it never appends a replacement behind the unapplied event. The worker can recover an unapplied choice only while the native version and position fence remain current.

The Series Queue one-byte error field also accepts code 10 for a local memory
failure (8/9 retain authentication/connection codes). Record widths, field order,
CRC and existing codes are unchanged; older readers reject unknown error values
rather than interpreting them as a transport failure.


### Kindle host private journals (version 1)

The host composition reuses F07 LifecycleJournal framing, checksums and publish
barriers. Existing firmware/native cache layouts and versions are unchanged.
New private host records use explicit payload markers: KSB1 binds an independently
verified native document/path to full source identity; KCP1 retains a completed
copy's source/revision/native-document/path; KDL1 identifies the single selected
download whose bounded checkpoint freezes job ID, state, byte counts, cancellation
and eight source/file/destination strings. Routing digests scope these records
per account and book/document; they are not source UUIDs. Each document/book
registry retains up to 64 historical revisions. A new selection replaces the
account's current download handle.

Progress intents preserve the complete bounded native observation (maximum 4096
bytes; 64 pending) inside F07. KPA1 is a 36-byte acknowledgement checkpoint: marker
plus SHA-256 of the immutable capture payload. It is committed after confirmed
remote PUT and before local position update/ACK, allowing recovery to finish
locally without repeating a known successful write. No checkpoint is produced
for uncertain transport outcomes. Authoritative F20 PositionStore records retain
their existing format. The private position Lua file is an atomic derived cache,
not an independent source of consent authority.
### Resumable catalog publication (BCP5 / BSI3 / BCS1)

Catalog row streams use BCP5 and catalog indexes use BSI3/BSD3. Field widths and
row checksums are retained; the committed index count bounds the logical end.
These versions permit an uncommitted physical tail after a resumed checkpoint.
Older BCP2–4 / BSI2 streams still require their original exact length.

A BCS1 checkpoint is a fixed 1,408-byte checksummed record alongside each scoped
projection. It stores the exact scope, generation, durable row count, next page,
numeric alias, total, completion bit and bounded opaque cursor. Both data streams
are synced before the checkpoint's atomic publication. Resume verifies the prefix
and overwrites only the unpublished slot from that boundary. The complete index
remains the only public generation pointer. Completed checkpoints are retired only
after both inventory and metadata publication complete.

BRC2 is a separate 32-byte physical recovery record. It records one spent/pending
warm restart, worker/decode guards and stage/active quarantine. Its bypass is read
before index or checkpoint decoding. A separate physical block marker keeps a torn
repair fail-closed. Start over retires quarantined pointers before clearing bypass;
valid same-owner stages remain resumable. Native books and reading journals are
never deleted by this recovery protocol.

BRC2 also records the exact projection namespace before decode. A different account cannot clear an active-generation quarantine by repairing its own unrelated catalog.

### Compact catalog generations (BCP6 / BSI4 / BSD4 / BCS2)

BCP6 catalog metadata retains the exact scope header and totals, and selects one
of two append-only payload packs. BSI4/BSD4 generation maps contain 32-byte checked
references: pack offset (high bit selects the pack), numeric alias, catalog and
index checksums, encoded length, and reference checksum. Payloads encode bounded
length-prefixed strings and only populated author/format/file entries, with
independent index and catalog checksums. Unchanged rows reuse an existing checked
payload after byte comparison; a new generation writes only its small reference
map plus changed payloads. The old manifest remains authoritative until commit.
BCS2 additionally persists the durable pack end and selected pack for page resume.
Durable pack ends are padded to a 512-byte sector boundary before checkpoint or
commit, so subsequent appends do not rewrite a sector containing published data.
A pack above 32 MiB is compacted into the other pack while the published pack is
kept intact. At most one bounded generation is appended past that threshold.
BCP2–5 and BSI2–3 remain readable; an interrupted BCS1 generation completes with
its original fixed-width writer before its next refresh migrates to BCP6.

### Delta catalog watermark (BCP7 / BSI5 / BSD5 / BCS2)

BCP7 retains the BCP6 scope and pack-selection header. Its catalog trailer adds
an eight-byte little-endian server UTC millisecond watermark before the known
flags and checksum (44 bytes total). Rows, derived memberships, tombstones by
omission, counts and watermark share the BSI5 commit pointer. BCP2–6 remain
readable; an absent watermark requires a complete baseline before a delta.
BCS2 checkpoints use bytes 1344–1351 for the full enumeration's start watermark;
old zero-filled checkpoints remain valid and cannot invent a delta boundary.
A resumed old-generation trailer retains its original format.

Delta reference rewrites keep the existing pack append-only even above 32 MiB;
manual Full refresh retains the existing pack compaction path. No old payload
is reclaimed or overwritten while named by the published generation. Interruption
before pointer publication leaves the previous watermark and record set selected.

BSI5/BSD5 retain the compact headers with reference width 96. Each reference
contains offset/u64 (0), alias/u64 (8), catalog FNV/u32 (16), index FNV/u32 (20),
encoded payload length/u32 (24), inventory SHA-256 (28), metadata SHA-256 (60),
and FNV/u32 of bytes 0–91 (92). The digests cover the canonical row encoding
with separate versioned domains: inventory contains the manifest fields; metadata
contains list-row fields with file hints omitted. Digests are comparison summaries,
never identity or publication authority. Payload checksums remain checked when
a payload is read. BSI4/BSD4 remain readable and resumable; one complete baseline
creates fingerprints before the first fast delta. Worker-only fallible 512-byte
transfer buffers coalesce reference I/O and retire on generation transitions.

BRC2 flag bit 7 (`Full`) preserves explicit Full refresh intent across warm restart. Completion and cancellation clear it; quick requests never set it. All existing recovery bits retain their meanings.


### Disposable primary browse directories (BSG2 / BSM1)

`/.booksync/browse-<projection-namespace>-A` and `-S` are derived primary-author
and primary-series directories. They do not change BCP/BSI publication layouts.
Their 80-byte little-endian BSG2 header contains magic (0), generation u32 (4),
account epoch u32 (8), owner u64 (12), capture u64 (20), source books u32 (28),
group count u32 (32), QueryGroup u8 (36), zero reserved bytes (37–43), metadata
signature[32] (44), and FNV-1a u32 over bytes 0–75 (76). BSG1 is rebuilt.

Each 176-byte record contains terminated label[96] (0), series key[64] (96),
preview source ordinal u32 (160), book count u32 (164), flags u8 (168: missing=1,
merge-run-end=2), zero reserved bytes (169–171), and FNV-1a u32 over bytes 0–171
(172). Ordinals and counts are checked against the current source catalog.
Labels retain the existing case-folded byte ordering, distinct case variants and
series identities, with byte-preserving Unicode labels.

A nonzero metadata signature proves unchanged ordered aliases and metadata across
a no-op generation; the reader hydrates current-provenance book keys. Otherwise
all provenance fields must match exactly. The signature chains SHA-256 over the
16 ASCII bytes `BSGI metadata v1`, previous digest[32] (initially zeros), alias
u64 little endian, and each checked reference's metadata SHA-256[32], in ordinal
order. An unknown legacy fingerprint disables this reuse proof. Inventory-only
changes do not change group membership; visible rows still use current metadata.

`browse-<namespace>.signature` is an optional 68-byte BSM1 sidecar: magic (0),
generation u32 (4), epoch u32 (8), owner u64 (12), capture u64 (20), source count
u32 (28), signature[32] (32), FNV-1a u32 over bytes 0–63 (64). It must match the
selected index exactly. Ordinary writers compute it while appending references;
older or resumed generations can reconstruct it from checked references. It is
derived comparison evidence, never a catalog publication or authorization pointer.

S3 recovery can bulk-read checked references and stream immutable pack metadata
through a 32 KiB PSRAM window, sorting compact 100/164-byte seeds in transient
PSRAM. The 12,000-book admission limit and a free/largest-block check retain
headroom; larger/low-memory cases use bounded sorted runs and external merge
scratch files with suffixes run-a–run-f (distinct from A/S on FAT). A complete `.tmp` file is synced
and closed before replacement. Interrupted replacement can discard only derived
data; source catalog publication is independent and recovery repairs the cache.
Scratch files are cleaned after preparation. Matching headers/signatures allow
constant-size recovery checks and page reads proportional to visible records.
Constrained X3 native On-card browsing uses its existing device index and does
not prepare the remote author/series directories.


### Disposable saved-query directory (BQD1)

PSRAM readers may store `/.booksync/query-<namespace>.dir` to avoid decoding every
saved metadata record after each Home entry. This is a disposable query accelerator,
not catalog authority. A missing, stale, malformed or truncated directory rebuilds
from the checked projection. No transfer inventory or account credentials appear
in it. A `.tmp` sibling is replaced only after the completed cache is synced.

The little-endian 80-byte header contains magic `BQD1`, version 2 (u32 at 4),
book count (u32 at 8), row width 56 (u32 at 12), used string bytes (u32 at 16),
namespace (u64 at 20), source-binding fingerprint (u64 at 28),
body fingerprint (u64 at 36), reserved zeros, and header fingerprint (u64 at 72).
Fingerprints use FNV-1a 64 for accidental corruption and cache identity, not
security. Source binding covers namespace, generation, account epoch, native capture,
book count and the projection's checked canonical metadata signature. Sources
without that signature retain the full ordered-reference proof. Every hydrated
visible row still passes the original reference and payload checksum checks.
Version 1 used full ordered references for every source; it rebuilds normally.

The body holds count 56-byte rows followed by a NUL-terminated string pool.
Each row contains five u32 offsets (title, primary series, primary series key,
added, last opened), eight u32 author offsets, then four bytes: author count,
reading-state enum, title-truncated boolean and local-path candidate boolean.
Offsets, string bounds, enums and boolean encodings are validated in bounded
slices before publication. Native status/file existence is still checked live.
The directory never grants unsupported scope, search or series capabilities.

Preparation closes every file handle between UI turns. Reference proof, metadata
construction, restore, validation and optional persistence all run in bounded
slices. Readiness is published after the optional cache writer closes, so a Home
replacement cannot discard the only prepared copy. A cold scan also counts
verified local paths from its already checked index records; a warm restore keeps
live device checks. Legacy sources without compact fingerprinted references retain
the existing query implementation. Failed allocation also retains that path.
