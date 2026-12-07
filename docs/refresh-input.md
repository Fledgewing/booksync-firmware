# Refresh input

Home Sync and Quick controls, and Library dashboard Refresh, use the same intent on X4 Pro, X4 Classic and X3: short touch or Confirm requests quick refresh; a one-second hold explicitly requests Full refresh. The Home hold is consumed before the editor, and its release cannot launch another action. Library holds on books retain their existing Details behavior.

The owned 0.12 adapter currently implements the exhaustive sync pipeline only. It has no bounded changed-books worker. Its neutral `quickRefresh` capability remains false. A short request therefore explains first sync, recovery, or unavailable quick refresh and offers **Back / Full refresh**. Back is initially selected. No recovery marker, reservation, worker, connection or exhaustive request is created until the reader chooses Full refresh. A delayed approval is consumed once and must still match the same account ticket. The Settings menu is explicitly labeled Full refresh; upgrade setup remains an exhaustive action.

| Platform | Behavior | Reason |
|---|---|---|
| Android | Unchanged | This firmware port does not change the companion's quick/full worker. |
| X4 Pro | Short offers Full; hold requests Full | The owned adapter has no quick worker yet; touch and Confirm share one second. |
| X4 Classic | Short offers Full; hold requests Full | Same adapter; button controls use the shared intent. |
| X3 | Short offers Full; hold requests Full | Same adapter and bounded popup owner; no PSRAM is required. |

Regression: `python3 test/host/layout/refresh_intent_test.py`, plus SyncWidget and CatalogSurface host tests. The same source contract fails on the parent because every short activation submits exhaustive Sync. The popup test compiles the production offer class and checks all three reasons, default Back, both choices, and one-use approval. The `refresh_input_routes_test.py` regression also compiles the production Home and Library input handlers: touch/Confirm at 100/600/999/1000/1200ms, both Home layouts, Sync/Quick Controls, repeat holds, release suppression and unrelated widgets. Native tests exercise the shipped UI controllers' short/full routing.

Emulator checks use disposable states via `tools/emu012`. Hardware verification, performed only by the maintainer, is Home Sync and Library Refresh: short activation shows an explanatory offer without starting work; Back leaves the saved catalog intact; Full refresh explicitly starts progress; holding Confirm or touch for one second starts Full directly. No cache reset is needed.

Integration validation also retains the compact widget action/count faces, fits short caption cells, and measures the full Back label in Series/Library headers. Paginated BookSync screens reserve their controls and complete hints on every input profile, with 44px touch targets. These fixes do not alter the Android client. The simulator still rejects clipped/overlapping glyph geometry, and checks card/icon alignment relative to the current native header.

The native-frame visual audit translates the immutable older mockup coordinates for the taller header and changed touch viewport. It keeps the four-pixel position/center limit, five-pixel shadow checks and calibrated density floors; five-pixel negative controls still fail. Signed emulator scenarios use the integration branch's shared runner identity lease before booting a copied node, with a fallback for older runners. Lock waiting never replays a guest scenario.
