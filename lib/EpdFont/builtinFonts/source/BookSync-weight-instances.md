# BookSync UI weight instances

These OFL instances are used only by BookSync UI assets. Retained reader fonts
are unchanged. Inter-SemiBold is weight 600, optical size 18, matching the
existing Inter 4.001 static sources. Bitter-UIRegular is weight 400; the retained
Bitter-Regular.ttf is actually a Medium (500) instance and remains untouched.

Sources downloaded 2026-12-01:

- https://raw.githubusercontent.com/google/fonts/main/ofl/inter/Inter%5Bopsz%2Cwght%5D.ttf
- https://raw.githubusercontent.com/google/fonts/main/ofl/bitter/Bitter%5Bwght%5D.ttf

Instantiate using fontTools.varLib.instancer.instantiateVariableFont with
`inplace=True, updateFontNames=True`: Inter `{wght: 600, opsz: 18}`, Bitter
`{wght: 400}`. Save as the named static TTFs beside the retained faces.
The generated headers use the existing copy-derived subset and 1-bit converter.
Licenses: builtinFonts/licenses/Inter-OFL.txt and
EpdFont/scalableFonts/licenses/Bitter-OFL.txt.

SHA-256 checksums bind the exact upstream inputs and vendored instances:

- `InterVariable.ttf`: `29160a80ff49ddcab2c97711247e08b1fab27a484a329ce8b813d820dc559031`
- `BitterVariable.ttf`: `ef2b9a711fb02f1e5823b34da1b7450e0fc76793b7d733a8b41006e24916d4a7`
- `Inter-SemiBold.ttf`: `31563ee52f65cd053995ab1798d0bf8eecbad4fddcfbb01bc9103173277dd59a`
- `Bitter-UIRegular.ttf`: `752ce64a75bf5d7317934d102aef8b8a46a7c2d938ab22a5678fe4463b844245`

#117 group-cover captions additionally use Inter Medium 500, optical size 18,
instantiated with the same method and pinned InterVariable.ttf checksum above.
They use 12px on Pro/Classic and compact 15px on X3. Count-entry digits use
the retained true Inter Regular 400 source, numeric-only at 16pt / 150 DPI
with threshold 8; the retained Bold numeric asset still serves statistics.

- `Inter-Medium.ttf`: `cd538f4c0beb5f7f83d5d3971e1d7dcfaa30e5384503f18573d0dd0d2dca5621`
