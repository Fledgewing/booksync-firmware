# BookSync compact Home viewport regression evidence

The approved shared `CompactGrid` implementation landed with #62. This PR adds coverage without replacing its production geometry, header handling or reader behavior.

Thirteen independent host cases assert the approved 224×108, 456×108 and 456×224 footprints, the eight-pixel gutters, one footer reservation, native top-bezel/status clearance, wider bezels, landscape, invalid geometry and every one-to-twelve row/column grid. Custom seven-row placements preserve the shared integer-step geometry.

The native Library fixture renders main and custom grids independently on X4 Pro and Classic, and the retained X3 surface. The Python checker asserts literal border pixels and native viewport dimensions. Run `test/simulator/compact_viewport.py PROFILE` after building the matching simulator profile.

No production layout, allocation, framebuffer, writer or capability is added. Later authorized hardware verification: open Home on Pro/Classic and inspect the first and final card rows, status clearance and bezel-safe bounds; retain X3 text Home. No cache reset is needed. No devices or serial ports are accessed.
