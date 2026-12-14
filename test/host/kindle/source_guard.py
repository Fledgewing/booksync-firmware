"""No backend/private server dependency may enter the POSIX or IPC layers."""

from pathlib import Path
import re
import subprocess

root = Path(__file__).resolve().parents[3]
files = sorted((root / "host/kindle/platform").glob("*")) + sorted(
    (root / "host/kindle/ipc").glob("*")
)
for path in files:
    if path.suffix not in (".cpp", ".h"):
        continue
    text = path.read_text()
    # Deny backend names, server includes, HTTP routes and client stacks.
    assert not re.search(
        r"bookorbit|grimmory|backend|booksync/server|https?://|/api/|HTTPClient|WiFiClient|x-auth-",
        text,
        re.I,
    ), path
    assert not re.search(r"#\s*include.*(?:Arduino|freertos|esp_|nvs)", text, re.I), (
        path
    )
# Kindle publication changes must remain behind the POSIX build define.
source = (root / "src/booksync/storage/FilePublish.cpp").read_text()
assert (
    "#ifdef BOOKSYNC_POSIX\n  return Storage.syncParent(current);\n#elif defined(SIMULATOR)"
    in source
)
print(f"guarded {len(files)} platform/IPC files")

# Compare against the merged immutable device baseline, including its fixes.
# Prove the shared-source POSIX change emits identical firmware tokens. Neither
# SIMULATOR nor BOOKSYNC_POSIX is defined in physical-device FilePublish builds.
base = subprocess.check_output(
    [
        "git",
        "show",
        "7ce8b9f5abc0b3917c37d42431bc49f3cbd6168f:src/booksync/storage/FilePublish.cpp",
    ],
    cwd=root,
    text=True,
)
args = [
    "clang++",
    "-std=c++20",
    "-E",
    "-P",
    "-x",
    "c++",
    "-",
    "-I" + str(root / "src/booksync/storage"),
    "-I" + str(root / "host/kindle/platform"),
]


def preprocess(text):
    return subprocess.run(
        args, input=text, capture_output=True, text=True, check=True
    ).stdout


assert preprocess(base) == preprocess(source), "firmware publication tokens changed"
print("firmware publication preprocessing equals audited 0.12 base")

# The POSIX Library/IPC composition must never acquire vendor protocol knowledge.
for path in sorted((root / "host/kindle/runtime").glob("*")):
    if path.suffix in (".cpp", ".h"):
        assert not re.search(
            r"bookorbit|koreader|x-auth-|wc_Md5|/api/v1", path.read_text(), re.I
        ), path
memory = (root / "lib/Memory/Memory.h").read_text()
original_memory = subprocess.check_output(
    ["git", "show", "7ce8b9f5abc0b3917c37d42431bc49f3cbd6168f:lib/Memory/Memory.h"], cwd=root, text=True
)
# Compare the actual embedded branch, not merely absence of object-file deltas.
mem_args = [
    "clang++",
    "-std=c++20",
    "-E",
    "-P",
    "-x",
    "c++",
    "-",
    "-I" + str(root / "lib/Memory"),
]


def memory_tokens(text):
    return subprocess.run(
        mem_args, input=text, capture_output=True, text=True, check=True
    ).stdout


assert memory_tokens(original_memory) == memory_tokens(memory), (
    "non-POSIX memory tokens changed"
)
print("neutral Library guard and non-POSIX memory preprocessing passed")

# Native locators/checksums are reader evidence, not a server wire contract.
for path in sorted((root / "host/kindle/library").glob("*")):
    if path.suffix in (".cpp", ".h"):
        assert not re.search(r"bookorbit|booksync/server|x-auth-|/api/v1|App.?Attest", path.read_text(), re.I), path
print("Library projections and native evidence stay outside the server adapter")
