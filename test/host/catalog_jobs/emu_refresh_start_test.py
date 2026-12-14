#!/usr/bin/env python3
"""Exercise the actual adapter's startup transform without launching an emulator."""
import ast
from pathlib import Path
from types import SimpleNamespace

root = Path(__file__).resolve().parents[3]
tree = ast.parse((root / "tools/emu012").read_text())
function = next(node for node in tree.body if isinstance(node, ast.FunctionDef) and node.name == "startup_command")
scope = {}
exec(compile(ast.Module(body=[function], type_ignores=[]), "emu012-startup", "exec"), scope)
startup = scope["startup_command"]
steps = ["run", "image", "wait:5", "press:power", "ready", "press:home", "wait-quiet:2", "heap:boot"]
args = SimpleNamespace(device="x4pro", binary=Path("firmware.bin"), monitor_refresh=True)
monitored = startup(steps, args)
assert "press:home" not in monitored and "press:power" not in monitored and "ready" not in monitored
assert monitored[-2:] == ["wait:2", "heap:boot"]
assert not any(str(step).startswith("wait-quiet:") for step in monitored)
assert steps[3] == "press:power"
args.monitor_refresh = False
assert "press:home" in startup(steps, args) and "ready" in startup(steps, args)
args.device = "x3"
assert "ready" not in startup(["ready", "heap:boot"], args)
args.binary = Path("1025-bookorbit.1.bin")
assert startup(["ready", "heap:boot"], args) == ["ready", "heap:boot"]
args.monitor_refresh = True
assert startup(["ready", "press:home", "heap:boot"], args) == ["wait:5", "heap:boot"]
print("Monitored refresh startup preserves foreground ownership and terminal/heap checks PASS")
