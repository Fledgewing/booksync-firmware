# F40w Next stop

The approved 2×1 card shows the current book’s chapter, next chapter and end estimate. The F39 projection uses the native chapter capture; it never substitutes a series continuation. Unknown pace stays unknown, including when chapter labels are saved. A known zero estimate stays zero. No new reader navigation, timing writer or cache format is introduced.

Library publishes one cached fixed-size value per visible page. The F34 host and pure geometry renderer do no storage or network work during paint. The payload is at most 256 bytes. A 248-byte drawing workspace lives in the existing fallible Home activity allocation rather than on the render stack. The card is read-only; only a visible, fitted error Retry target can request another batch. There is no All destination. X3 does not install the type.

Empty, not saved, off, unsupported, stale, oversize and unavailable states are explicit. Oversized or malformed native labels fail closed. Main geometry is 2×1 only; a saved smaller custom grid cannot create an invisible command target. Captions wrap within their own columns.

The Add chooser derives its count from the concrete widget enum and scrolls a bounded window while preserving 50-pixel targets. Button focus and touch swipes use the same visible rows. The window is tested with all 30 gallery types, capacity changes and an empty catalog; X3 retains its original three types.

Validation: 25 independent component cases cover projection, all states, host publication/Retry, main size, custom grids, combined byte budgets and the Add window. Run `BookSyncNextStopTest`, the device-index budget case, full `tools/ci/host.py`, and `test/simulator/next_stop.py` for x4-pro-simulator, x4-classic-simulator and simulator-X3 after building each profile. The simulator has ten X4 scenes and an X3 exclusion scene. Physical x4-pro, x4-classic and default builds must pass partition, frame, map and 128-KiB reserve checks.

Hardware follow-up: on Pro and Classic, leave a native EPUB chapter and open Home. Check the current and next TOC labels, unknown pace, known zero, end estimate and stale age. Test TXT/XTC unsupported, a book without contents and a small custom grid. Open Home widgets → Add and reach the last type with touch and buttons. Confirm X3 offers no Next stop. No EPUB cache reset is required. Device heap, largest free block and task high-water require later hardware evidence; linked RAM and native RSS do not measure them.

Approved typography uses a real 15-pixel bold sans heading, 9-pixel column labels and 14-pixel bold sans route captions. A new independent test keeps compact error explanations clear of the 50-pixel Retry target.
