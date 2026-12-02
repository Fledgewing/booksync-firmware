#!/usr/bin/env python3
"""F42 native scene previews and missing-cover error path; no device/network use.

The synthetic artwork PNGs are cover assets extracted from the approved gallery,
not screenshots of native UI. Optional/recommended scenes remain explicitly
blocked for production until the missing persisted preference/source ports exist.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
PROFILES = ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
SCENES = ('current', 'recommended', 'missing', 'fallback', 'bar', 'two-line', 'top', 'bottom', 'left', 'right')


# Fixed artwork coordinates, not native UI geometry. These two small captions
# are embedded in the approved synthetic cover assets (bar shifts them 1px).
# A solid black backing keeps 1-bit dither noise out of the letter counters.
ART_CAPTIONS = ((155, 248, 322, 277), (120, 621, 357, 647))


def cached_art(source):
    gray = source.convert('L')
    cover = gray.convert('1')
    for box in ART_CAPTIONS:
        cover.paste(gray.crop(box).convert('1', dither=Image.Dither.NONE), box)
    return cover


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('profile', choices=PROFILES)
    parser.add_argument('--out', type=Path)
    args = parser.parse_args()
    out = (args.out or ROOT / 'reports' / args.profile / 'sleep-scenes').resolve()
    out.mkdir(parents=True, exist_ok=True)
    program = ROOT / '.pio/build' / args.profile / 'program'
    with tempfile.TemporaryDirectory(prefix='f42-scenes-') as directory:
        sd = Path(directory) / 'fs_'
        sd.mkdir()
        for scene in SCENES:
            if scene in ('missing', 'fallback'):
                continue
            asset = scene if scene in ('bar', 'two-line') else 'current'
            # A native 1-bit cover image exercises the cached-BMP path, including
            # decoders absent from generic simulator mock renderers.
            with Image.open(ROOT / 'test/fixtures/f42' / f'art-{asset}.png') as source:
                cached_art(source).save(sd / f'art-{scene}.bmp')
                if scene == 'current':
                    # Keep the independent native cache-entry regression fixture
                    # byte-identical; only approved scene previews change.
                    source.convert('1').save(sd / 'entry-current.bmp')
        environment = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                           CROSSPOINT_SIM_SD=str(sd), BOOKSYNC_SLEEP_CAPTURES=str(out), BOOKSYNC_SLEEP_TRACE="1")
        run = subprocess.run([str(program)], cwd=directory, env=environment,
                             text=True, capture_output=True, timeout=90)
        (out / 'scenario.log').write_text(run.stdout + run.stderr)
        if run.returncode or 'BookSync sleep scenes PASS' not in run.stdout + run.stderr:
            raise SystemExit(f'F42 scene preview failed; see {out / "scenario.log"}')
        # The actual missing-current Cover entry must never create cache data.
        generated = list((sd / '.crosspoint').glob('epub_*/cover*.bmp'))
        assert not generated, generated
    names = ('x3',) if args.profile == 'simulator-X3' else (*SCENES, 'current-missing', 'current-entry', 'current-corrupt')
    for name in names:
        with Image.open(out / f'{name}.pgm') as image:
            assert image.size == ((528, 792) if args.profile == 'simulator-X3' else (480, 800)), image.size
            image.save(out / f'{name}.png')
    if args.profile != 'simulator-X3':
        painted = [line.split(' ', 7)[-1] for line in run.stdout.splitlines() if line.startswith('SLEEPINK ')]
        assert 'Please return this reader to the reading' in painted, 'long bar first-line wrap differs'
        assert 'room after use…' in painted, 'long bar second-line copy differs'
        # Measured ink bands from the unchanged approved missing-cover frame.
        # Font face is exempt; its actual title/body offsets still must be <=4px.
        with Image.open(out / 'missing.png') as missing:
            # Round-4 reported a full-width separator; both original and
            # combined captures actually run from x16 through x463 at y350.
            separator = [x for x in range(missing.width) if missing.getpixel((x, 350)) < 128]
            assert separator == list(range(16, missing.width - 16)), separator
            bands = []
            start = end = None
            for y in range(340, 450):
                ink = sum(missing.getpixel((x, y)) < 128 for x in range(16, 465))
                if ink > 2:
                    if start is None:
                        start = y
                    end = y
                elif start is not None:
                    bands.append((start, end))
                    start = end = None
            assert len(bands) == 3, bands
            for actual, approved in zip(bands, ((353, 353), (372, 392), (406, 422))):
                assert all(abs(a - b) <= 4 for a, b in zip(actual, approved)), (actual, approved)
        for fallback in ('current-missing', 'current-corrupt'):
            assert (out / 'fallback.pgm').read_bytes() == (out / f'{fallback}.pgm').read_bytes(), 'wrong native fallback'
    (out / 'receipt.json').write_text(json.dumps(dict(
        profile=args.profile, result='PASS', captures=list(names),
        program_sha256=hashlib.sha256(program.read_bytes()).hexdigest(),
        scope='native scene rendering; optional/recommended fixtures do not imply production reachability',
        production_blocked=['recommendation cache/provider', 'persisted optional extras preferences'],
        focus='none; no controls or Back target on sleep',
        x3='native retained; extras compile out'), indent=2) + '\n')
    print(f'F42 {args.profile}: {len(names)} native captures PASS')


if __name__ == '__main__':
    main()
