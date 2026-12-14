# Refresh input

Home Sync and Quick controls, and Library dashboard Refresh, use the same intent on X4 Pro, X4 Classic and X3: short touch or Confirm requests quick refresh; a one-second hold explicitly requests Full refresh. The Home hold is consumed before the editor, and its release cannot launch another action. Library holds on books retain their existing Details behavior.

The owned 0.12 adapter advertises the neutral `quickRefresh` capability and runs the approved [fast delta](booksync/delta-refresh.md). A usable baseline takes the delta path. First sync or damaged recovery state offers **Back / Full refresh**, with Back selected. Older committed cache maps receive one complete baseline to create comparison fingerprints. A delayed approval is consumed once and must match the same account ticket. Full refresh and Start over retain their explicit full intent across warm restart. The existing Sync menu and upgrade setup remain exhaustive actions.

| Platform | Behavior | Reason |
|---|---|---|
| Android | Unchanged | This firmware port does not change the companion's quick/full worker. |
| X4 Pro | Short runs delta; hold requests Full | One-second hold; first sync and repair offer explicit Full. |
| X4 Classic | Short runs delta; hold requests Full | Same adapter; button controls use the shared intent. |
| X3 | Short runs delta; hold requests Full | Same bounded delta worker; no PSRAM is required. |

Regression: `python3 test/host/layout/refresh_intent_test.py`, plus SyncWidget and CatalogSurface host tests. The same source contract fails on the parent because every short activation submits exhaustive Sync. The popup test compiles the production offer class and checks all three reasons, default Back, both choices, and one-use approval. The `refresh_input_routes_test.py` regression also compiles the production Home and Library input handlers: touch/Confirm at 100/600/999/1000/1200ms, both Home layouts, Sync/Quick Controls, repeat holds, release suppression and unrelated widgets. Native tests exercise the shipped UI controllers' short/full routing.

Emulator checks use disposable states via `tools/emu012`. Hardware verification, performed only by the maintainer, is Home Sync and Library Refresh: short activation runs delta when a baseline is ready; first sync and repair offer Full; Back leaves the saved catalog intact; holding Confirm or touch for one second starts Full directly. No cache reset is needed.
