"""Compile the actual bounded cursor against the pinned, renamed miniz."""
import gzip
import os
import struct
import subprocess
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
HERE = Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix="booksync-gzip-") as temporary:
    folder = Path(temporary)
    subprocess.run([os.environ.get("CC", "cc"), "-O2", "-I" + str(ROOT / "lib/miniz/src"),
                    "-c", str(ROOT / "lib/miniz/src/miniz_impl.c"), "-o", str(folder / "miniz.o")], check=True)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-I" + str(ROOT / "lib/miniz/src"), "-I" + str(ROOT / "lib/hal"), str(HERE / "cursor.cpp"),
                    str(ROOT / "lib/miniz/src/GzipStream.cpp"), str(folder / "miniz.o"),
                    "-o", str(folder / "cursor")], check=True)
    size = int(subprocess.check_output([str(folder / "cursor"), "--size"]))
    plain = (bytes(range(256)) * 257 + b'[{"id":1,"title":"synthetic"}]') * 2
    payload = gzip.compress(plain, mtime=0)
    header = b"\x1f\x8b\x08\x1e" + bytes(6) + b"\x03\x00abc" + b"name\0comment\0"
    options = header + struct.pack("<H", zlib.crc32(header) & 65535) + payload[10:]
    cases = [(payload, True), (options, True)]
    cases += [(payload[:n], False) for n in range(len(payload))]
    cases += [(payload + b"x", False), (payload + payload, False)]
    for offset in (0, 2, 3, len(payload) - 8, len(payload) - 4):
        corrupt = bytearray(payload)
        corrupt[offset] ^= 0x80
        cases.append((corrupt, False))
    corrupt = bytearray(options)
    corrupt[len(header)] ^= 1
    cases.append((corrupt, False))
    (folder / "plain").write_bytes(plain)
    for number, (data, valid) in enumerate(cases):
        (folder / "gzip").write_bytes(data)
        subprocess.run([str(folder / "cursor"), str(folder / "gzip"), str(folder / "plain"),
                        "1" if valid else "0"], check=True, stdout=subprocess.DEVNULL)
    print("PASS gzip workspace bytes", size, "cases", len(cases), "with fragmented input/output, limits, cancellation and alias rejection")
