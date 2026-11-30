# Realistic Library cover review sources

`earth.jpg` (600×900) combines NASA's Blue Marble image with original book
typography. Credit: NASA Goddard / Reto Stöckli and Robert Simmon,
[Blue marble](https://science.nasa.gov/resource/blue-marble/).
Downloaded source: https://assets.science.nasa.gov/content/dam/science/esd/climate/2023/12/Blue-marble_700x525.jpg

`horizons.png` (600×800 RGB) is original illustrated cover artwork: layered
mountains, a round sun, a continuous sky gradient and book typography.
`quiet.png` (600×840 RGB) is original type-only cover artwork. These are book
covers without calibration bars, checkerboards or stripe patterns.

`cover_catalog.py` embeds all three in six EPUBs, uploads an isolated owned
catalog and uses `Epub::generateCoverBmp(false, ..., ImageToneProfile::Even)` with real JPEG/PNG decoders.
The regular owned-server review also replaces seed cover patterns with these
images in temporary EPUB copies, preserving the original shared E2E library.
Captures read the actual SDL HAL grayscale compositor at 1x, including the
uploaded gray planes; they do not mistake the restored BW working buffer for
the displayed screen. The gallery shows source and native tile crops at 1x.
