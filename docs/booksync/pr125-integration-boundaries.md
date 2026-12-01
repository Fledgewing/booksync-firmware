# #125 combined-integration follow-up

Reproduction baseline: #125 012ede7cff2c6d4f6a59f2327305365629528963,
stacked on #130 e77f6b39, without other 0.12 feature PRs. All four findings
reproduce on this branch alone. The combo additionally has independently owned
inputs and Recovery dependencies; it is not needed to reproduce #125's failures.

1. `python3 tools/test/test-ui-boundary.py`: missing widget/helper/artwork and
   stacked typography inventory, generic private-name collisions, an arithmetic
   expression mistaken for a pointer, and unapproved standard/native includes.
   Register exact production inputs/include edges with owning rationales. Keep
   `boundary.py` and its rejection fixtures unchanged. Remove cstdio/algorithm
   dependencies from the isolated UI (bounded caption copy and direct integer
   clamping); use descriptive paint-local names, remove an ambiguous functional
   int cast, and keep worker JPEG/dither names distinct from UI concepts. Invoke
   stateless UI geometry through its class value. Public cover storage assertion
   uses an equivalent division bound, with no pointer-looking multiplication.
   Bounded UTF-8 validation now accepts a string_view value and retains required
   termination, full scalar-range and malformed-sequence rejection.
2. `python3 tools/test/test-server-boundary.py`: public/UI/services used the
   adapter-specific SmartScope vocabulary. Rename the BookSync concept to
   NamedList, including capability macro and translation key names; enum order,
   serialized values, translated text, routing and identity are unchanged.
   Simulator runner filenames, environment variables and capture paths are
   retained for existing gallery tooling; they are test harness names, not
   production UI/service concepts. No server guard exemption.
3. `python3 tools/test/test-library-contract.py`: WidgetCopy's I18nKeys dependency
   breaks isolated UI compilation. Move translation, renderer text fitting and
   shared native focus adapters to system/. Continue receives concrete frame
   values from native composition, derived from the same BookSyncStyle policy.
   The isolated compiler include paths, public-header checks, forbidden-symbol
   checks and rejection cases are unchanged. Only the later offline *service*
   compile gains explicit app capabilities and the real bitmap helper include.
4. `cmake --build build/host --target BookSyncIndexTest -j 4`: Library.cpp needs
   native capabilities and cover dependencies. Add explicit host capabilities
   and real BitmapHelpers include. Bind cache-root resolution at native boot
   with process lifetime for both Home and standalone Catalog through NativeCoverRoot; native composition still calls the original
   FsHelpers extension check and Epub cache resolver/migration. The service no
   longer includes the EPUB engine or FsHelpers. This moves the native seam;
   it does not replace the resolver with a fake implementation. The existing
   root string was already allocated on this cold worker path; the port adds
   one function pointer, no new heap allocation or bitmap copy.

Only Library.cpp uses SIMULATOR allocation/capability policy in these host
executables. FilePublish.cpp retains the host fake-HAL volume barrier and its
existing fault contract, not the simulator POSIX directory barrier. The new
BookSyncNativeCoverTest compiles the same service source closure for an S3-sized
bitmap and drives real bounded BMP decode, 2-bit output and legacy 1-bit read.
Its fixture root binding is independent of native EPUB implementation. The
missing-binding case does no storage work. Existing X3 Index assertions remain.

## Cross-PR integration handoff

#117 should retain its native EPUB cache resolver and migration semantics while
adopting the NativeCoverRoot composition seam when resolving Library.cpp. Do not
re-add direct Epub/FsHelpers includes to the service or add native headers to the
isolated UI compile. The callback receives an EPUB path and returns its cache
root, or an empty string for an unsupported path. Preserve #117's other catalog
bindings and its 80x120/2400-byte fixture; those are not changed here.

#117's added `src/booksync/ui/Catalog.cpp` local `published` (combined head
6e7ac854 lines323-325) collides with private workers' published() methods. That
code is absent on #125 alone. Exact #117 fix: rename that local to
`rootCountValue` and update its `.availability` and `.value` uses. Keep the
private-symbol guard unchanged. This combination-only residue is handed to
#117 rather than introduced or exempted in #125.

When #122 is included, its contribution to BookSyncIndexTest must add
`${REPO_ROOT}/src/booksync/services/Recovery.cpp` and
`${REPO_ROOT}/src/booksync/storage/RecoveryStore.cpp` to the target. These files
do not exist on #125 alone, so they cannot be added unconditionally here. Retain
the source-specific SIMULATOR setting rather than the combo's target-wide one.
No other PR branch was edited. No combined-build pass is claimed.

## Validation and parity

Run the three commands above plus the Index build and touched host targets.
New tests cover malformed/unterminated UTF-8 and the injected cache-root/real
cover decoder. Existing named-list identity, UI paint, shared copy/focus and
cover downscale tests are retained. No guard, rejection case, symbol check,
strict-frame rule or isolated include closure is relaxed or skipped.

Drawing coordinates, visible strings, font choices, SVGs, sample data, and
shared style values are unchanged. The last gallery remains at 012ede7c:
202 match / 0 differ / 0 blocked; it is historical visual evidence, not a new
capture of this refactor. Gallery files are preserved byte-for-byte. Future
hardware verification (not performed): open Home, Continue reading and a named
list on Pro/Classic; verify identical focus/labels/covers and Library All/Back.
Repeat X3 button navigation. No device access or cache reset is needed here.
