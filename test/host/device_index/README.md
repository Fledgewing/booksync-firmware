# Device index host harness

`BookSyncIndexTest` compiles the real index/read-model workers and Library
composition against the existing in-memory, fault-injecting `FakeCard`. It
retains every existing assertion, including publication power cuts and cached
getter/no-paint-I/O checks. It does not use native EPUB parsing or Arduino
filesystem implementations.

The #117-only reproduction first failed at `AppCapabilities.h`. Supplying the
capability include/configuration then reproduced the combined build's missing
`BitmapHelpers.h` at `services/Library.cpp:3`, without any other PR merged.

The target owns these dependency seams:

- The real `include/AppCapabilities.h` checks explicit host touch/USB flags
  against a non-device `BoardConfig.h`. No X3 capability define hides native
  cover code. The existing index fixtures still use the default X3 layout.
- The real, header-only bitmap/tone helpers are visible via `lib/GfxRenderer`.
  No renderer implementation or device driver is linked.
- `stubs/Epub.h` implements only the native cache-path resolver signature,
  with deterministic, book-distinct fake-card paths and access recording. It
  cannot instantiate or parse an EPUB. It intentionally does not implement
  the production cache hash.
- `stubs/FsHelpers.h` implements only case-insensitive EPUB classification.
  It does not import Arduino String, directory sorting or filesystem code.
- Only `PersonalReading.cpp` selects the host SHA provider with `SIMULATOR`.
  A target-wide define would route `FilePublish` to POSIX directory sync and
  break the real fake-card durability/fault tests; keep its HAL barrier.

Build and run only this target (configure once with `cmake -S test -B <build>`):

```sh
cmake --build <build> --target BookSyncIndexTest -j4
<build>/host/device_index/BookSyncIndexTest
```

No guard, assertion, include-closure inventory or server boundary is relaxed.
The harness does not establish EPUB-parser or cached-cover visual correctness;
those retain their own focused tests and the unchanged parity gallery. This
change contains no production/UI source change, so no hardware exercise or
gallery recapture is required.

For #125 / combined integration: preserve its additional Library-composition
source registrations, specifically `services/Recovery.cpp` and
`storage/RecoveryStore.cpp`, while adopting this target-local include/flag
block and all three stubs. Remove the combined target-wide `SIMULATOR` define;
retain the scoped SHA-provider definition above. Do not pull native Epub or
FsHelpers sources in to satisfy the missing headers. Other composition-owned
registrations remain with their owning PRs; #117 does not add absent sources.
