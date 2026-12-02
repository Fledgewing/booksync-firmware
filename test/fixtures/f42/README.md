Synthetic cover artwork from `Fledgewing/Orbify`, branch
`origin/docs/f42-sleep-approval`, `docs/design/booksync-firmware/F42-sleep-mockups.html`.
Source commit: `80b4dcda7482f0b0fc7bec9e6c6ed743bb3d58d0` (also recorded in the
acceptance gallery's `source.json`).

`art-current.png`, `art-bar.png` and `art-two-line.png` contain only the `.cover`
artwork (including its synthetic book typography). They contain no extra plates,
battery, notice, navigation or focus UI. The gallery changes the artwork's aspect
ratio for its two band heights, hence the three assets. Native UI draws all extras
and the missing-cover notice independently. The runner converts these assets to
cached 1-bit BMPs in a disposable SD root. No private book art is included.

The scene runner dithers the artwork, then thresholds only the two small embedded
caption regions onto solid backing. This keeps white glyphs and their counters
crisp on the 1-bit display. No native UI or production cover decoder is replaced.
