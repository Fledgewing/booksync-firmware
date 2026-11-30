#!/usr/bin/env python3
"""Real Account -> sync transport -> scoped projection -> Library -> UI proof.

Uses an already running, owned tools/e2e server. No SceneLibrary, wire-response
replacement, device access, or application credentials are used.
"""

from pathlib import Path
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import urllib.request

root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ("x4-pro-simulator", "x4-classic-simulator", "simulator-X3")
if "BOOKSYNC_REVIEW_USER" not in os.environ:
    result = subprocess.run(
        [
            sys.executable,
            str(root / "test/simulator/live_catalog_server.py"),
            str(root),
            profile,
        ]
    )
    raise SystemExit(result.returncode)
state = Path(os.environ["BOOKSYNC_E2E_STATE"])
catalog = Path(os.environ.get("BOOKSYNC_REVIEW_CATALOG", str(state)))
manifest = json.loads((catalog / "manifest.json").read_text())
ports = json.loads((state / "ports.json").read_text())
origin = "http://127.0.0.1:" + str(ports["app"])
user = os.environ.get("BOOKSYNC_REVIEW_USER")
key = os.environ.get("BOOKSYNC_REVIEW_KEY")
if not user:
    user = manifest["kosync"]["username"]
    key = hashlib.md5(manifest["kosync"]["password"].encode()).hexdigest()
clean = os.environ.get("BOOKSYNC_REVIEW_CLEAN") == "1"
request = urllib.request.Request(
    origin + "/api/v1/koreader/plugin/catalog/dashboard",
    headers={"x-auth-user": user, "x-auth-key": key},
)
with urllib.request.urlopen(request, timeout=60) as reply:
    summary = json.load(reply)
expected = dict(
    BOOKS=summary["totalBooks"],
    AUTHORS=summary["browseCounts"]["authors"],
    SERIES=summary["browseCounts"]["series"],
    COLLECTIONS=summary["browseCounts"]["collections"],
    LINKED=len(manifest["books"]) if clean else 1,
)
out = root / "reports" / profile / "live-catalog"
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix="booksync-live-catalog-") as directory:
    sd = Path(directory) / "sd"
    sd.mkdir()
    shutil.copyfile(
        catalog / "library" / manifest["books"][1]["file"], sd / "Synthetic.epub"
    )
    if clean and not os.environ.get("BOOKSYNC_REALISTIC_COVERS"):
        import struct

        for i, book in enumerate(manifest["books"]):
            name = "/Synthetic.epub" if i == 1 else "/" + book["file"]
            if i != 1:
                shutil.copyfile(catalog / "library" / book["file"], sd / name[1:])
            # Native cover cache, produced as a small valid one-bit BMP fixture.
            h = 14695981039346656037
            for byte in name.encode():
                h = ((h ^ byte) * 1099511628211) & ((1 << 64) - 1)
            cache = sd / ".crosspoint" / ("epub_" + str(h))
            cache.mkdir(parents=True, exist_ok=True)
            # Preserve the owned EPUB's actual gray cover, rather than making
            # every cached image a synthetic stipple pattern. The owned kit's
            # PNG contract is 8-bit grayscale with filter zero.
            import zipfile, zlib

            with zipfile.ZipFile(catalog / "library" / book["file"]) as epub:
                if "OEBPS/cover.png" not in epub.namelist():
                    continue
                png = epub.read("OEBPS/cover.png")
            width, height, depth, color = struct.unpack(">IIBB", png[16:26])
            assert depth == 8 and color == 0
            offset = 8
            compressed = b""
            while offset < len(png):
                length = struct.unpack(">I", png[offset : offset + 4])[0]
                if png[offset + 4 : offset + 8] == b"IDAT":
                    compressed += png[offset + 8 : offset + 8 + length]
                offset += length + 12
            gray = zlib.decompress(compressed)
            assert len(gray) == (width + 1) * height and all(
                gray[y * (width + 1)] == 0 for y in range(height)
            )
            data = bytearray(3072)
            for y in range(192):
                for x in range(128):
                    if (
                        gray[
                            (191 - y) * height // 192 * (width + 1)
                            + 1
                            + x * width // 128
                        ]
                        >= 128
                    ):
                        data[y * 16 + x // 8] |= 0x80 >> (x % 8)
            pixels = bytes(data)
            header = struct.pack(
                "<2sIHHI", b"BM", 62 + len(pixels), 0, 0, 62
            ) + struct.pack(
                "<IiiHHIIiiII", 40, 128, 192, 1, 1, 0, len(pixels), 0, 0, 2, 0
            )
            (cache / "thumb_128x192_v2.bmp").write_bytes(
                header + b"\0\0\0\0" + b"\xff\xff\xff\0" + pixels
            )

    (sd / "LocalOnly.txt").write_text("Unlinked local book.\n")
    (sd / ".crosspoint" / "retained").mkdir(parents=True)
    (sd / ".crosspoint" / "retained" / "opaque.bin").write_bytes(
        b"Unrelated retained native bytes"
    )
    env = dict(
        os.environ,
        SDL_VIDEODRIVER="dummy",
        SDL_AUDIODRIVER="dummy",
        CROSSPOINT_SIM_SD="sd",
        CROSSINK_SIMULATOR_SMOKE_TEST="1",
        BOOKSYNC_LIBRARY_SYNC_SCENARIO="totals",
        BOOKSYNC_LIVE_ORIGIN=origin,
        BOOKSYNC_LIVE_USER=user,
        BOOKSYNC_LIVE_KEY=key,
        BOOKSYNC_LIVE_CATALOG_CAPTURES=str(out),
        BOOKSYNC_KIT_GEOMETRY=str(out / "kit-geometry.txt"),
    )
    if os.environ.get("BOOKSYNC_REALISTIC_COVERS"):
        env["BOOKSYNC_NATIVE_COVER_PATHS"] = "\n".join(
            "/Synthetic.epub" if i == 1 else "/" + book["file"]
            for i, book in enumerate(manifest["books"])
        )
    env.update({"BOOKSYNC_EXPECT_" + k: str(v) for k, v in expected.items()})
    run = subprocess.run(
        [str(root / ".pio/build" / profile / "program")],
        cwd=directory,
        env=env,
        capture_output=True,
        text=True,
        timeout=300,
    )
    log = run.stdout + run.stderr
    for value in (
        manifest.get("kosync", {}).get("password", "[absent]"),
        key,
        origin,
        str(Path.home()),
    ):
        log = log.replace(value, "[redacted]")
    (out / "live-catalog.log").write_text(log)
    if run.returncode or "BookSync live catalog PASS" not in log:
        raise SystemExit(
            f"Live provider failed ({run.returncode}); see {out}/live-catalog.log"
        )
    assert log.count("Live catalog Back PASS:") == 5
    labels = [
        x["label"]
        for x in json.loads((out / "library.geometry.json").read_text())["texts"]
    ]
    for n in (expected["BOOKS"], expected["AUTHORS"], expected["SERIES"]):
        assert str(n) in labels, (n, labels)
    assert not any("—" in s or "Catalog not saved" in s for s in labels), labels
    if clean:
        import re

        assert not any(
            "Synthetic copy" in s or re.search(r"\b[0-9a-f]{16,}\b", s) for s in labels
        ), labels
    author_trace = (out / "authors.kit.txt").read_text().splitlines()
    assert f"pagination 1 {(expected['AUTHORS'] + 2) // 3} 1" in author_trace, (
        author_trace
    )
    # F36c uses the shared kit: its geometry contains measured ink, while this
    # diagnostic records the exact translated strings sent to the renderer.
    series = (out / "series-group-context.kit.txt").read_text().splitlines()
    assert any(s.startswith("partial-count ") and "+ books" in s for s in series), (
        series
    )
    assert "partial-state Some books not saved yet" in series
    assert not any("—" in s for s in series if s.startswith("partial-count "))
    (out / "result.json").write_text(
        json.dumps(
            {
                "provider": "production offlineLibrary",
                "sync": "real owned server transport and CatalogJobs",
                "profile": profile,
                "totals": expected,
                "back_routes": 5,
                "shelves": "real saved catalog sample and added-date ordering",
                "device_access": False,
            },
            indent=2,
        )
        + "\n"
    )
    print(
        f"Live catalog {profile}: counts {expected}, partial labels and five Back routes PASS"
    )
