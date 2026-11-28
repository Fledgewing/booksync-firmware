# BookSync A year ago Home widget (F40w-3)

The approved 1×1 card uses one cached Library personal projection and one renderer. X4 Pro and X4 Classic show the original historical title, captured minutes, days, percentage and dated stop only when known. Current-book progress never fills missing historical values. X3 excludes the new widget.

Known, empty, not-saved, off, unsupported, oversize, unavailable, stale, undersized, unknown-metric and known-zero states have independent tests and native scenes. The read-only card has no book-opening action or list destination. Only visible error states expose a 60×50 Retry target. The renderer uses the approved 15-pixel heading, 13-pixel book title, 18-pixel metrics, 10-pixel metadata and calendar icon at the compact Home density.

Validation before integration: 28 focused cases and 11 actual X4 Pro scenes pass. Physical builds, both other profiles and the required integrated firmware check are recorded in the PR. The comparison gallery is scratchpad/fx/fw-F40w-3/index.html; its manifest records capture revisions and missing evidence explicitly until complete.

Later hardware acceptance: on X4 Pro and Classic, add A year ago, establish and revoke the clock, check a historical EPUB whose page stop is unknown, and compare saved/zero/error states with the approved sheet. Confirm X3 never offers or requests this widget. No hardware or serial access is performed by this slice.
