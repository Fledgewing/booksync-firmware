# F40w parity deviations approved by the user

The source is Orbify `c8c514c5feb7a77d5e68748cb1677024d670465d`,
`docs/design/booksync-firmware/f40w-widgets.html`, linked from `mockups.html`.

On 2026-11-30 the user explicitly requested:

> dust Next icon: a chevron, not a refresh arrow.

The pinned HTML actually contains `Next ↻` in the Dust ready specimen. The
previous audit incorrectly described that refresh arrow as a mismatch. The
chevron is retained because the user's later explicit instruction overrides
that source detail. This approval covers `f40w/dust/main` and
`f40w/dust/stale`, on Pro and Classic.

The strict gallery must count these two rows as **differs**, with the category
**approved deviation**, rather than as mockup matches or pure #130 offsets.
No other parity deviation is approved by this record.
