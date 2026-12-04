# PR 130 simulator UI integration

The standalone typography branch at `8b632f926` carried the native
WidgetCount font migration but missed consumer/oracle fixes already present in
the combined r13 (`b3301202b`) through PR 125. The failures also affect
`98bedfb49`; they must be fixed on the standalone branch.

- `483af2d5d0203ab14d08771d202364d1f591c116` is cherry-picked: Continue's
  old clearance assertion incorrectly required the Classic card focus at y=65
  to be white. The card begins at y=70 and its shared outline has a five-pixel
  outset (2px stroke plus 3px gap). Check the entire white clearance row y=64
  and require the long two-pixel focus stroke at y=65–66. The Resume focus, progress bar,
  percentage and label assertions remain intact. Moving/removing the approved
  focus would be a visual regression.
- The Lists-caption hunks of `9188c4229c09743ab7936c631b8bc7ca16df1058`
  and `a8aa12e914337ca562cea5afb2fa7f03a958a0ac` are ported without their
  unrelated widget changes. Remove the obsolete four-pixel scaled-font reserve
  from the native caption's right alignment. Generate the independent unclipped
  reference using the native WidgetCount face at 1:1 rather than SMALL_FONT_ID
  at 144/256. The original exact pixel-set equality, capture box, known/stale
  states and scene-count assertions are unchanged. A new exact right-edge
  assertion also rejects the obsolete four-pixel inset. This checks every glyph,
  rather than accepting the regular scaled font's different raster.

The shared-header divider change `c60625a5f` belongs to PR 122 and is not
needed here: Home paints its own header and clips its text to the header box.
No test tolerance, exemption, font asset, allocation or framebuffer is added.

Local commands (fresh builds, no devices):

```sh
pio run -e x4-pro-simulator -j 6
pio run -e x4-classic-simulator -j 6
python3 test/simulator/collection_cards.py x4-pro-simulator
python3 test/simulator/continue_widget.py x4-pro-simulator
python3 test/simulator/collection_cards.py x4-classic-simulator
python3 test/simulator/continue_widget.py x4-classic-simulator
```

Optional maintainer hardware verification: on X4 Pro and X4 Classic open Home
with a main-size Lists card and Continue card. Check the complete right-aligned
books caption in known/stale states. On Classic focus Continue and verify that
its outer ring remains visible with a white gap below the header, then focus
Resume and check its separate outline. No EPUB cache reset is required.

## Failure exposed after the collection group

The complete local runner then reached Series surfaces and rejected the Files
scene: “1.2 MB” and “1.6 MB” were outside their choice-value clips. The shared
`choicePill()` measured `font(Type::Caption)` but `text()` rendered
`roleFont(Type::Caption, f)`, which selects a different surface face. The
reinforced “1.2 MB” run measured 38 pixels against its 37-pixel clip. Use the
resolved role font for both measurement and drawing, keeping the one-pixel ink
reserve. No geometry guard changes are needed. The component probe now renders
ordinary and surface choices; restoring the old measurement makes its existing
containment assertion fail. The fixed probe and all 31 Series scenes pass.

Combined r13 avoids this old choice-painter path through PR 117's compact Series
rows (`b09a203e013e5b43c70ce8b7448a065984f6fb0a`). This shared typography fix
belongs in PR 130 and does not import the unrelated Series redesign.

The last Classic group also exposed the omitted Recommended title correction
from PR 125 `ca73927bcd90f037b33832eee4b09d99c9ce0980`. The old per-profile
bearing compensation placed the title at x=62 on Classic, while the retained
pixel assertion requires x=63 on both profiles. Port the constant title origin
from that commit; keep its existing vertical placement and all tests unchanged.

Port the matching exact host origin assertion from PR 125
`c3769e61e94e0a8c14fb829b67e0a370d9ad7944` as well. The former Classic x=62
expectation contradicts the unchanged native pixel assertion. Both now require
x=63, with no range or tolerance added.
