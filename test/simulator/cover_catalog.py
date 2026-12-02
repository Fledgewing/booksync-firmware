#!/usr/bin/env python3
"""Real JPEG/PNG -> native EPUB cover cache -> live Library screenshots.

Requires the same owned E2E kit/server as live_catalog.py. No Pillow dependency,
response replacement, fake bitmap cache, credentials on disk or device access.
"""

from pathlib import Path
import json
import os
import subprocess
import sys
import tempfile
import zipfile

root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ("x4-pro-simulator", "x4-classic-simulator")
with tempfile.TemporaryDirectory(prefix="booksync-real-covers-") as tmp:
    catalog = Path(tmp)
    (catalog / "library").mkdir()
    books = []
    for i in range(6):
        kind = i % 3
        photo = kind == 0
        title = ["Earth Portrait", "Wild Horizons", "The Quiet Hour"][kind] + (
            " II" if i >= 3 else ""
        )
        image = (
            root
            / "test/simulator/fixtures/library-covers"
            / ["earth.jpg", "horizons.png", "quiet.png"][kind]
        )
        ext = image.suffix[1:]
        filename = f"review-{i}.epub"
        books.append({"file": filename, "title": title})
        with zipfile.ZipFile(catalog / "library" / filename, "w") as epub:
            epub.writestr("mimetype", "application/epub+zip")
            epub.writestr(
                "META-INF/container.xml",
                '<?xml version="1.0"?><container xmlns="urn:oasis:names:tc:opendocument:xmlns:container" version="1.0"><rootfiles><rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/></rootfiles></container>',
            )
            epub.writestr(
                "OEBPS/content.opf",
                f'''<?xml version="1.0"?><package xmlns="http://www.idpf.org/2007/opf" unique-identifier="uid" version="3.0"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:identifier id="uid">urn:booksync:cover-review:{i}</dc:identifier><dc:title>{title}</dc:title><dc:creator>Cover Review</dc:creator><dc:language>en</dc:language><meta name="cover" content="cover"/><meta name="calibre:series" content="Cover Review"/><meta name="calibre:series_index" content="{i + 1}"/></metadata><manifest><item id="cover" href="cover.{ext}" media-type="image/{"jpeg" if photo else "png"}" properties="cover-image"/><item id="chapter" href="chapter.xhtml" media-type="application/xhtml+xml"/><item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/></manifest><spine><itemref idref="chapter"/></spine></package>''',
            )
            epub.writestr(
                "OEBPS/chapter.xhtml",
                '<html xmlns="http://www.w3.org/1999/xhtml"><head><title>Review</title></head><body><h1>Cover review</h1><p>A photographic and illustrated cover decoding check.</p></body></html>',
            )
            epub.writestr(
                "OEBPS/nav.xhtml",
                '<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops"><head><title>Contents</title></head><body><nav epub:type="toc"><ol><li><a href="chapter.xhtml">Review</a></li></ol></nav></body></html>',
            )
            epub.writestr("OEBPS/cover." + ext, image.read_bytes())
    (catalog / "manifest.json").write_text(json.dumps({"books": books}))
    env = dict(
        os.environ,
        BOOKSYNC_REVIEW_CATALOG=str(catalog),
        BOOKSYNC_REALISTIC_COVERS="1",
        BOOKSYNC_ALL_COVERS_PRESENT="1",
    )
    subprocess.run(
        [sys.executable, str(root / "test/simulator/live_catalog.py"), profile],
        env=env,
        check=True,
    )
    out = root / "reports" / profile / "live-catalog"
    (out / "cover-sources.json").write_text(
        json.dumps(
            {
                "native_generation": "Epub::generateCoverBmp(false, Even)",
                "source_images": ["earth.jpg", "horizons.png", "quiet.png"],
                "formats": ["JPEG", "RGB PNG"],
                "books": books,
            },
            indent=2,
        )
        + "\n"
    )
