# Realistic Library cover review sources

`earth.jpg` (600×900) combines NASA's Blue Marble Earth image with original test
typography and a continuous grayscale ramp. Image credit: NASA Goddard / Reto
Stöckli and Robert Simmon, [Blue marble](https://science.nasa.gov/resource/blue-marble/).
Downloaded source: https://assets.science.nasa.gov/content/dam/science/esd/climate/2023/12/Blue-marble_700x525.jpg

`horizons.png` (600×800 RGB) is original test artwork: layered mountains, a round
sun, continuous sky/grayscale gradients, and book typography. These two different
aspect ratios exercise contain sizing as well as grayscale reproduction. They
are encoded source images, not hand-authored BMP caches or expected screenshots.

`test/simulator/cover_catalog.py` embeds these in EPUBs, uploads to an isolated
owned test library and generates native BMPs through `Epub::generateCoverBmp(false)`.
The PNG uses actual RGB/PNG decoding; the JPEG uses the pinned real JPEGDEC.
