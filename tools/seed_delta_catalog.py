#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Seed the existing isolated 10k kit using the 0.12 client transport fix.

No server code is changed. The external kit owns generation, API mutation and
Compose isolation. State must be new and owned; its failures are never retried.
"""
import argparse
from pathlib import Path
import runpy
import sys
from fixture_transport import install

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("--kit-root", type=Path, default=Path.home() / "booksync-review/wt/refresh-speed")
p.add_argument("--state", type=Path, required=True)
p.add_argument("--project", default="booksync-refresh-shape-delta-012")
a = p.parse_args()
try:
    kit_dir = a.kit_root.resolve() / "tools/e2e"
    if not (kit_dir / "seed_refresh_shape.py").is_file():
        raise ValueError("shared shape kit unavailable")
    sys.path.insert(0, str(kit_dir))
    import kit
    install(kit)
    sys.argv = [str(kit_dir / "seed_refresh_shape.py"), "--state", str(a.state.resolve()), "--project", a.project]
    runpy.run_path(sys.argv[0], run_name="__main__")
except Exception as error:
    print("Synthetic seed failed:", type(error).__name__, "status:", getattr(error, "status", None))
    sys.exit(1)
