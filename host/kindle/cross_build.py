#!/usr/bin/env python3
"""Offline static cross build with already-local toolchains and Docker image."""

import argparse, hashlib, json, os, pathlib, shlex, subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("target", choices=["kindlehf", "kindlepw2"])
parser.add_argument("--toolchains", type=pathlib.Path, required=True)
parser.add_argument("--out", type=pathlib.Path, required=True)
parser.add_argument("--image", default="ubuntu:24.04")
parser.add_argument(
    "--product",
    required=True,
    help="exact shared product identity including test suffix",
)
args = parser.parse_args()
root = pathlib.Path(__file__).resolve().parents[2]
args.out = args.out.expanduser().resolve()
args.toolchains = args.toolchains.expanduser().resolve()
prefix = (
    "arm-kindlehf-linux-gnueabihf"
    if args.target == "kindlehf"
    else "arm-kindlepw2-linux-gnueabi"
)
bin = args.toolchains / args.target / "x-tools" / prefix / "bin"
cc, cpp = str(bin / (prefix + "-gcc")), str(bin / (prefix + "-g++"))
wolf = root / ".pio/libdeps/default/Arduino-wolfSSL/src"
assert '"5.7.2"' in (wolf / "wolfssl/version.h").read_text()
cs = sorted((wolf / "wolfcrypt/src").glob("*.c"))
cs = [p for p in cs if p.name not in ["evp.c", "misc.c"]]
cs += [
    wolf / "src" / p
    for p in ["ssl.c", "tls.c", "tls13.c", "internal.c", "keys.c", "wolfio.c"]
]
cxx = [
    root / p
    for p in [
        "host/kindle/platform/HalStorage.cpp",
        "host/kindle/ipc/Protocol.cpp",
        "host/kindle/ipc/SocketServer.cpp",
        "src/booksync/storage/FilePublish.cpp",
        "src/booksync/storage/LifecycleJournal.cpp",
        "src/booksync/storage/Index.cpp",
        "src/booksync/storage/Identity.cpp",
        "src/booksync/services/Clock.cpp",
        "src/booksync/services/SyncOwner.cpp",
        "src/booksync/services/Finish.cpp",
        "host/kindle/library/Value.cpp",
        "host/kindle/library/Tailnet.cpp",
        "host/kindle/library/Progress.cpp",
        "host/kindle/library/Bridge.cpp",
        "src/booksync/storage/ProjectionStore.cpp",
        "src/booksync/storage/SourcePaths.cpp",
        "src/booksync/storage/SourceFile.cpp",
        "src/booksync/storage/PositionStore.cpp",
        "src/booksync/storage/LocalReading.cpp",
        "src/booksync/services/Queries.cpp",
        "src/booksync/services/QueryDirectory.cpp",
        "src/booksync/storage/BrowseIndex.cpp",
        "src/booksync/services/PositionPolicy.cpp",
        "src/booksync/services/ProgressView.cpp",
        "host/kindle/runtime/Vault.cpp",
        "host/kindle/runtime/Http.cpp",
        "host/kindle/runtime/Library.cpp",
        "host/kindle/server/bookorbit/Adapter.cpp",
        "src/booksync/server/bookorbit/Catalog.cpp",
        "src/booksync/services/Account.cpp",
        "host/kindle/runtime/Main.cpp",
        "host/kindle/runtime/Supervisor.cpp",
        "src/booksync/system/Version.cpp",
    ]
]
includes = [
    root / "host/kindle/crypto",
    wolf,
    root / "host/kindle/platform",
    root / "host/kindle/ipc",
    root / "src",
    root / "host/kindle/runtime",
    root / "host/kindle/library",
    root / "lib/Memory",
]
common = [
    "-Os",
    "-ffunction-sections",
    "-fdata-sections",
    "-DWOLFSSL_USER_SETTINGS",
    "-DBOOKSYNC_POSIX=1",
    "-D_FILE_OFFSET_BITS=64",
    f'-DBOOKSYNC_VERSION="{args.product}"',
]
common += ["-I" + str(p) for p in includes]
home = pathlib.Path.home().resolve()
for path in (root, args.out, args.toolchains):
    if not path.is_relative_to(home):
        raise SystemExit("All build paths must stay under home")
args.out.mkdir(parents=True, exist_ok=True)
commands = ["set -eu"]
crypto_headers = hashlib.sha256(
    (root / "host/kindle/crypto/user_settings.h").read_bytes()
).hexdigest()
cpp_headers = hashlib.sha256()
for directory in ["host/kindle", "src/booksync", "lib/Memory"]:
    for header in sorted((root / directory).rglob("*.h")):
        cpp_headers.update(header.read_bytes())

objects = []
for i, path in enumerate(cs + cxx):
    obj = args.out / f"{i}.o"
    objects.append(str(obj))
    command = [cc if path.suffix == ".c" else cpp, *common]
    if path.suffix != ".c":
        command += ["-std=c++20", "-fno-exceptions", "-Wall", "-Wextra", "-Werror"]
    command += ["-c", str(path), "-o", str(obj)]
    stamp = args.out / f"{i}.sha256"
    digest = hashlib.sha256(
        path.read_bytes()
        + str(command).encode()
        + crypto_headers.encode()
        + (cpp_headers.digest() if path.suffix != ".c" else b"")
    ).hexdigest()
    if obj.exists() and stamp.exists() and stamp.read_text() == digest:
        continue
    # Retry only emulator/compiler signal failures; ordinary diagnostics fail immediately.
    log = shlex.quote(str(args.out / f"{i}.log"))
    run = shlex.join(command) + " >> " + log + " 2>&1"
    commands += [
        "status=1",
        "for attempt in 1 2 3; do",
        "  if " + run + "; then status=0; break; else status=$?; fi",
        '  case "$status" in 4|139) ;; *) exit "$status";; esac',
        "done",
        'test "$status" = 0',
        "printf %s " + shlex.quote(digest) + " > " + shlex.quote(str(stamp)),
    ]
output = args.out / "booksyncd"
commands.append(
    shlex.join(
        [
            cpp,
            "-static",
            "-pthread",
            "-Wl,--gc-sections",
            "-o",
            str(output),
            *objects,
            "-lm",
            "-lrt",
        ]
    )
    + " > "
    + shlex.quote(str(args.out / "link.log"))
    + " 2>&1"
)
commands.append(shlex.join([str(bin / (prefix + "-strip")), str(output)]))
commands.append(
    shlex.join([str(bin / (prefix + "-readelf")), "-h", "-l", str(output)])
    + " > "
    + shlex.quote(str(args.out / "elf.txt"))
)
commands.append(
    shlex.join([cpp, "--version"]) + " > " + shlex.quote(str(args.out / "compiler.txt"))
)
script = args.out / "build.sh"
script.write_text("\n".join(commands) + "\n")
command = [
    "docker",
    "run",
    "--rm",
    "--pull=never",
    "--network=none",
    "--platform",
    "linux/amd64",
    "-v",
    f"{root}:{root}:ro",
    "-v",
    f"{args.toolchains}:{args.toolchains}:ro",
    "-v",
    f"{args.out}:{args.out}:rw",
    args.image,
    "/bin/sh",
    str(script),
]
result = subprocess.run(command, env=dict(os.environ, DOCKER_CONTEXT="colima"))
if result.returncode:
    raise SystemExit("Cross build failed: inspect numbered object logs or link.log")
headers = (args.out / "elf.txt").read_text()
assert "INTERP" not in headers
report = {
    "target": args.target,
    "stripped_bytes": output.stat().st_size,
    "product": args.product,
    "static": True,
    "compiler": (args.out / "compiler.txt").read_text().splitlines()[0],
}
(args.out / "build.json").write_text(json.dumps(report, indent=2) + "\n")
print(json.dumps(report))
