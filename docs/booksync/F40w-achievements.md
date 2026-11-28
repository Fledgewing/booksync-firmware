# BookSync Achievements Home widget (F40w-3)

The approved 2×1 card uses one cached Library publication and one renderer on X4 Pro and X4 Classic. It shows saved account earned/total counts, the latest saved award and its local date when the clock is known, and the next award with measured progress when available. Native reading history never invents account awards. X3 excludes the widget.

Known, empty, not-saved, off, unsupported, oversize, unavailable, stale, undersized, zero, missing-details, long-names, clock-unknown and progress-unknown states have independent native scenes. The read-only card has no list destination or book-opening action. Only a visible error exposes Retry; undersized tiles have no invisible action.

The worker borrows normalized account facts from the admitted saved-summary service. It allocates one bounded worker for the Home lifetime, reads storage outside paint, and retires account ownership before publishing another account. The renderer uses cached text and drawing scratch, ellipsizes complete UTF-8 glyphs, and preserves explicit unknown dates and units.

Validation: 27 projection, worker, host and layout cases; one concrete X4 Library case; one independent combined-window byte-budget case; and 34 retained Clock/Moon cases. Profile captures and physical build sizes are recorded in the PR and scratchpad/fx/fw-F40w-3/index.html. The PR remains open for coordinator visual review.

Later hardware acceptance: on X4 Pro and Classic, add Achievements, check saved/zero/long-label/error states, revoke the clock and change the selected account. Confirm unknown dates disappear, stale account data never crosses ownership, and touch only retries inside the visible Retry target. Confirm X3 never offers or requests this widget. This slice does not access hardware or serial ports.
