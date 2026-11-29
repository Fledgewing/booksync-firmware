# F40w Highlight of the day

Approved gallery: `docs/design/booksync-firmware/f40w-widgets.html` and
`F40w-widgets.md` in the BookSync integration repository, approval 2026-11-28.

One pure F39 projection maps saved personal records into a bounded Library
value. One renderer owns 2×1 geometry. The F34 host requests and copies a single
personal batch per visible publication. Native saved passages retain their full
901-byte field; wrapping, UTF-8 truncation and ellipsis affect display only.
The explicit 90×50 Open book action submits the exact native index key through
Library. It does not make the whole card a reader target. There is no approved
All destination for this card. X3 does not install or offer it.

Ready, empty, not saved, off, unsupported, stale, unavailable and oversize remain
independent. Invalid size/provenance/required captions fail closed. Account
retirement clears account captions. Retry is isolated to the failed card and is
not actionable when the card is too small to draw its target. Native reader
behavior and original clipping files are unchanged. No paint path performs I/O.

The optional Home-lifetime cached personal batch is at most 4 KiB in the existing
fallible host allocation, released before reader entry. Native display scratch
is fixed and at most 224 bytes per helper. No new font or framebuffer is added.

Validation: 27 independent projection, renderer, host and layout cases; nine
actual X4 simulator scenes per profile and an X3 off scene, including native
Open book input and rejection of invisible Retry. Physical builds, full host
results and reserve receipts are recorded in the PR. Native screenshots verify
wrapped excerpt/ellipsis, full action caption and source attribution. Runtime
heap and task high-water still require maintainer hardware measurement.

Maintainer follow-up: on Pro and Classic add the 2×1 card, save native clippings,
return Home and activate only Open book; confirm the exact book/native place.
Check all unavailable states and undersized custom grids. X3 must not offer the
card. No EPUB cache reset is needed; agents do not touch devices or serial ports.

The approved excerpt uses the built-in serif face at 17 pixels and two lines; its 224-byte display buffer is owned by Home. Attribution and the inline Open book link use 10 pixels. The existing 90×50 target remains invisible.
