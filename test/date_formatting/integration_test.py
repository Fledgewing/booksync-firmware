"""Check translated date formatting with real caches across fresh boots."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

program, root, keys_header = sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3])
fixture_keys = set(re.findall(r"\bSTR_[A-Za-z0-9_]+\b", keys_header.read_text()))
with tempfile.TemporaryDirectory(prefix="crossink-dates-") as tmp:
    base = Path(tmp)
    sources = base / "sd/.crossink/languages"
    sources.mkdir(parents=True)
    env = dict(os.environ, CROSSINK_TEST_SD=str(base / "sd"),
               CROSSINK_LANGUAGE_FLASH=str(base / "flash.bin"))
    subprocess.run([program, "EN"], env=env, check=True)
    for source in sorted((root / "lib/I18n/translations").glob("*.yaml")):
        if source.name == "english.yaml":
            continue
        # Match the generated fixture schema, preserving each original value.
        # Unrelated keys would exhaust the installer's unknown-key guard.
        lines = source.read_text().splitlines(keepends=True)
        (sources / source.name).write_text("".join(
            line for line in lines
            if line.split(":", 1)[0].startswith("_") or line.split(":", 1)[0] in fixture_keys))
        code = next(line.split('"')[1] for line in source.read_text().splitlines()
                    if line.startswith("_language_code:"))
        subprocess.run([program, "install", "/.crossink/languages/" + source.name], env=env, check=True)
        (sources / source.name).unlink()
        subprocess.run([program, code], env=env, check=True)
