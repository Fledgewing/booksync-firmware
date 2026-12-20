"""Host-only ownership and lifetime regressions; no emulator or private inputs."""
import argparse
import importlib.util
from pathlib import Path
import shutil

import pytest

TOOLS = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("state_under_test", TOOLS / "emu012_state.py")
state_api = importlib.util.module_from_spec(spec)
spec.loader.exec_module(state_api)


@pytest.mark.parametrize("outcome", ["pass", "fail", "exception", "interrupt"])
def test_run_lifetime_and_retained_results(tmp_path, outcome):
    inputs = [tmp_path / path for path in (
        "emu-runs/emu012-e2e-fixtures", "emu-runs/emu012-r6-speed-shape",
        "emu-runs/synthetic-input", "emu-runs/signed-input",
        "emu/x4pro", "emu/snapshots/x4pro/signed-in",
    )]
    for source in inputs:
        source.mkdir(parents=True)
        (source / "flash.bin").write_bytes(b"input flash")
        (source / "sd.img").write_bytes(b"input SD")
    captures = tmp_path / "captures/emu012/stamp"
    captures.mkdir(parents=True)
    state = tmp_path / "emu-runs/emu012-stamp"

    def run():
        with state_api.run_state(tmp_path, state.name) as owned:
            assert owned == state and owned.is_dir()
            shutil.copytree(inputs[2], owned / "x4pro")
            (captures / "firmware.log").write_text("sanitized log")
            (captures / "screen.png").write_bytes(b"screenshot")
            (captures / "result.json").write_text('{"ok": ' + str(outcome == "pass").lower() + '}')
            if outcome == "exception":
                raise RuntimeError("failed during setup/copy/run")
            if outcome == "interrupt":
                raise KeyboardInterrupt()
            return 0 if outcome == "pass" else 1

    if outcome in ("exception", "interrupt"):
        with pytest.raises(RuntimeError if outcome == "exception" else KeyboardInterrupt):
            run()
    else:
        assert run() == (0 if outcome == "pass" else 1)
    assert not state.exists()
    assert sorted(p.name for p in captures.iterdir()) == ["firmware.log", "result.json", "screen.png"]
    for source in inputs:
        assert (source / "flash.bin").read_bytes() == b"input flash"
        assert (source / "sd.img").read_bytes() == b"input SD"


@pytest.mark.parametrize("interrupt", [False, True])
def test_keep_state_cli(tmp_path, interrupt):
    parser = argparse.ArgumentParser()
    state_api.add_keep_state(parser)
    assert parser.parse_args([]).keep_state is False
    ns = parser.parse_args(["--keep-state"])
    state = tmp_path / "emu-runs/debug"
    try:
        with state_api.run_state(tmp_path, "debug", keep=ns.keep_state) as owned:
            (owned / "sd.img").write_bytes(b"debug SD")
            if interrupt:
                raise KeyboardInterrupt()
    except KeyboardInterrupt:
        pass
    assert (state / "sd.img").read_bytes() == b"debug SD"


@pytest.mark.parametrize("name", ["existing", "symlink", "../outside", ".", "..", "nested/run", ""])
def test_cannot_claim_inputs(tmp_path, name):
    parent = tmp_path / "emu-runs"
    parent.mkdir()
    existing = parent / "existing"
    existing.mkdir()
    (existing / "sd.img").write_bytes(b"input")
    (parent / "symlink").symlink_to(existing, target_is_directory=True)
    with pytest.raises((ValueError, FileExistsError)):
        with state_api.run_state(tmp_path, name):
            pytest.fail("must not enter with an unowned path")
    assert (existing / "sd.img").read_bytes() == b"input"


def test_replaced_directory_is_not_deleted(tmp_path):
    with pytest.raises(ValueError, match="not created"):
        with state_api.run_state(tmp_path, "replaced") as owned:
            owned.rename(owned.with_name("original"))
            owned.mkdir()
            (owned / "sd.img").write_bytes(b"someone else's input")
    assert (owned / "sd.img").read_bytes() == b"someone else's input"


def test_symlink_replacement_is_not_deleted(tmp_path):
    source = tmp_path / "input"
    source.mkdir()
    (source / "sd.img").write_bytes(b"input")
    with pytest.raises(ValueError, match="not created"):
        with state_api.run_state(tmp_path, "replaced") as owned:
            owned.rmdir()
            owned.symlink_to(source, target_is_directory=True)
    assert (source / "sd.img").read_bytes() == b"input"


@pytest.mark.parametrize("tool", ["emu012", "emu012_list_timing.py", "emu012_switch_timing.py", "emu012_routes_timing.py"])
@pytest.mark.parametrize("outcome", ["pass", "fail", "exception", "interrupt", "keep"])
def test_entrypoint_owns_state_and_separates_reports(tmp_path, monkeypatch, tool, outcome):
    """Execute the actual CLI main with tiny images and a stand-in emulator."""
    import ast
    import contextlib
    import hashlib
    import json
    import os
    import sys
    import time
    from types import SimpleNamespace

    source = tmp_path / "emu-runs/synthetic-input"
    source.mkdir(parents=True)
    (source / "sd.img").write_bytes(b"input SD")
    binaries = tmp_path / "build"
    binaries.mkdir()
    elf = b"test ELF"
    binary = binaries / "firmware.bin"
    binary.write_bytes(b"\0" * 176 + hashlib.sha256(elf).digest())
    for name, data in (("firmware.elf", elf), ("firmware.map", b"map"), ("partitions.bin", b"partitions")):
        (binaries / name).write_bytes(data)
    observed = []

    def clone(_source, _device, target, **_kwargs):
        target.mkdir(parents=True)
        (target / "sd.img").write_bytes(b"working SD")
        return 1234

    def drive(args, *_args):
        observed.append(args.state)
        assert args.state.is_relative_to(tmp_path / "emu-runs")
        assert args.reports.is_relative_to(tmp_path / "captures/emu012")
        args.reports.mkdir(parents=True, exist_ok=True)
        (args.reports / "result.json").write_text(json.dumps({"ok": outcome != "fail"}))
        if outcome == "exception":
            raise RuntimeError("emulator failure")
        if outcome == "interrupt":
            raise KeyboardInterrupt()
        return dict(ok=outcome != "fail", evidence={"listTiming": {"ok": True}},
                    firmwareSHA256="test", runnerSHA256="test", adapterSHA256="test",
                    reasons=[], internalMin=1, internalLargest=1, elapsedHostSeconds=1, adapterError=None)

    proxy = SimpleNamespace(shutdown=lambda: None, server_close=lambda: None)
    runner = SimpleNamespace(PIN="pin", LOCAL_PATCH_SHA256="patch", emulator_patch_hash=lambda _: "patch",
                             module=lambda *_: SimpleNamespace(Supervisor=lambda _: contextlib.nullcontext()))
    adapter = SimpleNamespace(BASE=tmp_path, run_state=state_api, clone_synthetic=clone, drive=drive, r=runner,
                              fixture_ports=lambda _: None, start_test_proxy=lambda *_: proxy,
                              arguments=lambda state, device, output, *_: SimpleNamespace(state=state, reports=output))
    namespace = dict(__file__=str(TOOLS / tool), __name__="cli_under_test", __doc__="test CLI", argparse=argparse, Path=Path,
                     os=os, time=time, json=json, hashlib=hashlib, shutil=shutil, sys=sys,
                     BASE=tmp_path, ROOT=TOOLS.parent, run_state=state_api, state_api=state_api, r=runner,
                     quiet=lambda _: "pin", fresh=lambda state, device: clone(None, device, state / device),
                     arguments=adapter.arguments, drive=drive, adapter=lambda: adapter,
                     t=SimpleNamespace(adapter=lambda: adapter, state_api=state_api), TIMING_SHA256="test", SCRIPT_SHA="test",
                     summarize=lambda _: {}, exercise=lambda *_: None, exercise_with=lambda *_: None,
                     ROUTES={"all": ()})
    tree = ast.parse((TOOLS / tool).read_text())
    main = next(node for node in tree.body if isinstance(node, ast.FunctionDef) and node.name == "main")
    exec(compile(ast.Module(body=[main], type_ignores=[]), str(TOOLS / tool), "exec"), namespace)
    argv = [tool] + (["probe"] if tool == "emu012" else []) + [str(binary)]
    if tool != "emu012":
        argv += ["--synthetic-state", str(source), "--fixture-state", str(source)]
    if outcome == "keep":
        argv.append("--keep-state")
    monkeypatch.setattr(sys, "argv", argv)
    if outcome in ("exception", "interrupt"):
        with pytest.raises(RuntimeError if outcome == "exception" else KeyboardInterrupt):
            namespace["main"]()
    else:
        assert namespace["main"]() == (1 if outcome == "fail" else 0)
    assert observed
    assert observed[0].exists() == (outcome == "keep")
    assert (source / "sd.img").read_bytes() == b"input SD"
    runs = [p for p in (tmp_path / "emu-runs").iterdir() if p != source]
    assert len(runs) == (1 if outcome == "keep" else 0)
    assert len(list((tmp_path / "captures/emu012").rglob("result.json"))) == 1
    assert not list((tmp_path / "captures").rglob("*.bin"))
    assert not list((tmp_path / "captures").rglob("*.img"))
