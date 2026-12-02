#!/usr/bin/env python3
"""Round-3 visual invariants from production geometry and framebuffer pixels."""

from pathlib import Path
import json
import os
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ("x4-pro-simulator", "x4-classic-simulator", "simulator-X3")
reports = root / "reports" / profile


def image(path):
    magic, dimensions, depth, pixels = path.read_bytes().split(b"\n", 3)
    assert magic == b"P5" and depth == b"255"
    width, height = map(int, dimensions.split())
    assert len(pixels) == width * height
    return width, height, pixels


def header(path):
    texts = json.loads(path.read_text())["texts"]
    back, title = texts[:2]
    assert back["label"].endswith("Back"), back
    assert back["baseline"] and back["baseline"] == title["baseline"], (back, title)
    assert back["ink"][2] >= 35, back  # Prevent the former tiny caption treatment.


for name in ("library", "authors", "list-page"):
    header(reports / "catalog-surface" / (name + ".geometry.json"))

checked = 0
if profile != "simulator-X3":
    for directory, name in [
        ("catalog-surface", "authors"),
        ("catalog-surface", "list-page"),
        ("live-catalog", "all-books"),
    ]:
        data = reports / directory
        width, height, pixels = image(data / (name + ".pgm"))
        texts = json.loads((data / (name + ".geometry.json")).read_text())["texts"]
        numbers = [
            t for t in texts if t["label"].isdigit() and 35 <= t["slot"][2] <= 45
        ]
        assert numbers, (directory, name)
        for text in numbers:
            x, y, box_width, _ = text["slot"]
            # The number is centered in the miniature. Upper/lower interior
            # bands must be white: the former dot fill fails this test.
            cover_x, cover_y = x - 1, y - 20
            for top, bottom in ((3, 10), (52, 61)):
                assert all(
                    pixels[(cover_y + dy) * width + cover_x + dx] == 255
                    for dy in range(top, bottom)
                    for dx in range(3, box_width - 1)
                ), (name, text)
            checked += 1

if profile != "simulator-X3":
    out = reports / "catalog-placeholders"
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="booksync-placeholder-") as directory:
        env = dict(
            os.environ,
            SDL_VIDEODRIVER="dummy",
            SDL_AUDIODRIVER="dummy",
            CROSSPOINT_SIM_SD=str(Path(directory) / "sd"),
            BOOKSYNC_CATALOG_PLACEHOLDERS="1",
            BOOKSYNC_CATALOG_CAPTURES=str(out),
            BOOKSYNC_KIT_GEOMETRY=str(out / "kit.txt"),
        )
        run = subprocess.run(
            [str(root / ".pio/build" / profile / "program")],
            cwd=directory,
            env=env,
            capture_output=True,
            text=True,
            timeout=90,
        )
        (out / "result.log").write_text(run.stdout + run.stderr)
        assert (
            run.returncode == 0
            and "titled placeholders and Untitled fallback PASS"
            in run.stdout + run.stderr
        )
    labels = [
        t["label"]
        for t in json.loads((out / "library.geometry.json").read_text())["texts"]
    ]
    assert labels.count("Untitled") == 8, (
        labels
    )  # Two covers and their captions, on both shelves.
    assert not any("0123456789abcdef" in label for label in labels)
    width, height, pixels = image(out / "library.pgm")
    # Reference viewport coordinates are runtime-scaled by catalogRect; these
    # profiles retain the 480-wide design frame, centered inside wider bezels.
    offset = (width - 480) // 2
    black = lambda x, y: pixels[y * width + offset + x] == 0
    assert (
        sum(black(x, y) for y in range(160, 180) for x in range(245, 335)) > 1700
    )  # solid
    assert (
        sum(black(x, y) for y in range(160, 180) for x in range(138, 227)) > 50
    )  # hatch
    assert (
        sum(black(x, y) for y in range(160, 180) for x in range(31, 121)) == 0
    )  # plain
    assert all(black(352, y) for y in range(165, 180))  # inset border
    header(out / "library.geometry.json")
print(
    f"Round-3 {profile}: common header baselines, {checked} clean numbered miniatures, titled placeholder styles PASS"
)
