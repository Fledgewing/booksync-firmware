"""Own only the disposable state directory created for this invocation.

Diagnostics belong in captures/emu012, never in this directory. No state or
raw image is archived on exit, including when retaining state for debugging.
"""
from contextlib import contextmanager
from pathlib import Path
import shutil


def add_keep_state(parser):
    parser.add_argument(
        "--keep-state", action="store_true",
        help="keep this run's disposable state copy for debugging (default: delete)",
    )


@contextmanager
def run_state(base, name, *, keep=False):
    """Create a new direct child; refuse existing paths and unsafe deletion."""
    if not name or Path(name).name != name or name in (".", ".."):
        raise ValueError("run state requires a single directory name")
    parent = (Path(base) / "emu-runs").resolve()
    parent.mkdir(parents=True, exist_ok=True, mode=0o700)
    state = parent / name
    # No exist_ok: an input, fixture or another invocation can never be owned.
    state.mkdir(mode=0o700)
    created = state.stat()
    try:
        yield state
    finally:
        if not keep:
            current = state.lstat()
            if (state.is_symlink() or state.resolve().parent != parent
                    or (current.st_dev, current.st_ino) != (created.st_dev, created.st_ino)):
                raise ValueError("refusing to remove state not created by this run")
            shutil.rmtree(state)
