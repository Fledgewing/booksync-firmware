# Shared typography boundary handoff to #130

Reproduced on clean #130 `b735ff767de190522463a8bc78a19ca955803a45`
and on #124 stacked on it. No guard or contract has been relaxed.

Commands (from either repository worktree):

```sh
python3 tools/test/test-ui-boundary.py
python3 tools/test/test-library-contract.py
```

The first command reports 53 shared errors on #130 alone: 48 unclassified
font/style/renderer/build inputs, four changed retained include lists, and
`src/booksync/ui/widgets/Continue.cpp:3` importing the private
`components/BookSyncStyle.h`. The isolated UI compile/link contract also cannot
resolve that private include. The server boundary passes.

Exact shared code change needed in #130:

1. Move the constants, enums, `FocusOutline`, `focus()` and `rowFocusWidth()`
   from `src/components/BookSyncStyle.h` unchanged into a new
   `src/booksync/interface/Style.h`. Keep the `BookSyncStyle` namespace so the
   expressions and all pixels remain identical. This header contains only
   concrete integer geometry, no private handles, I/O or dependencies.
2. Make `src/components/BookSyncStyle.h` a compatibility wrapper containing its
   SPDX line, `#pragma once`, and `#include "booksync/interface/Style.h"`.
   Change Continue.cpp's include to `"booksync/interface/Style.h"`.
   Existing native consumers keep their include paths. The UI's isolated
   public-header tree can now compile the same geometry.
3. Classify the new public header as `interface` and the compatibility wrapper
   as retained runtime in `module-layers.json`, with exact includes and the
   geometry-only rationale. Classify the other 47 inputs reported by the
   scanner under their existing owning library/build roles, with exact include
   edges and font-source/license/generator rationales. These are production
   inputs, not exemptions. Refresh the reviewed include lists for
   `lib/EpdFont/builtinFonts/all_faces.h`, `lib/GfxRenderer/GfxRenderer.cpp`,
   `src/components/BookSyncPresentation.cpp` and
   `src/components/TouchActionButtons.h`, explaining the shared roles, metric
   decoder and stroke geometry each now consumes. Do not change boundary.py or
   any rejection fixture.
4. Run both commands above, the server boundary and all 22 boundary rejection
   cases. Prove the geometry move leaves the registered captures identical.

#124 separately fixes its own missing ConnectionsRegionNames classification
and the exact SimulatorSmokeTest include list for normal-menu navigation.
After those corrections its UI scanner output is exactly the same 53 lines
as clean #130. The full host command continues independent tests after a
failed guard, records every failed command, and exits nonzero; the shared
failure is not silently skipped or treated as passing.

Reproduction logs:
`~/booksync-review/logs/fix124-packing-base-ui-boundary.log`,
`fix124-packing-ui-boundary.log` and `fix124-packing-host-complete.log`.
No #130 branch was edited.
