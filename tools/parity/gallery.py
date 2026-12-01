#!/usr/bin/env python3
"""Reproducible mockup/base/head galleries using existing native capture runners."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import html
import json
from pathlib import Path
import shutil
import subprocess
import sys

PROFILES = {"pro": "x4-pro-simulator", "x3": "simulator-X3", "classic": "x4-classic-simulator"}
LABELS = {"pro": "X4 Pro", "x3": "X3", "classic": "Classic"}
STATUSES = {"matches", "differs", "blocked"}


def git(root, *args):
    return subprocess.check_output(["git", "-C", str(root), *args])


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def capture_hashes(directory):
    return {p.relative_to(directory).as_posix(): digest(p)
            for p in sorted(directory.rglob("*"))
            if p.is_file() and p.suffix.lower() in (".pgm", ".png")}


def capture_stamps(directory):
    return {p.relative_to(directory).as_posix(): (p.stat().st_mtime_ns, p.stat().st_ctime_ns, p.stat().st_size)
            for p in directory.rglob("*")
            if p.is_file() and p.suffix.lower() in (".pgm", ".png")}


def bound_captures_match(directory, expected):
    actual = capture_hashes(directory)
    return bool(expected) and all(actual.get(name) == value for name, value in expected.items())


def inside(root, relative):
    path = (root / relative).resolve()
    if not path.is_relative_to(root.resolve()):
        raise ValueError(f"Path escapes root: {relative}")
    return path


def validate(spec):
    for phase in ("before", "after"):
        names, collects = set(), set()
        for runner in spec.get(phase + "_runners", []):
            name = runner["name"]
            if not name or name in names or any(c not in "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_" for c in name):
                raise ValueError(f"Invalid/duplicate runner name: {name}")
            names.add(name)
            inside(Path("/mapping-root"), runner["script"])
            if not runner.get("profiles", PROFILES) or set(runner.get("profiles", PROFILES)) - set(PROFILES):
                raise ValueError(f"Invalid runner profiles: {name}")
            if "collect" in runner:
                if runner["collect"] in collects:
                    raise ValueError("Runner groups must not share a collect directory")
                collects.add(runner["collect"])
    ids, specimens = set(), {}
    for row in spec["rows"]:
        state = row["id"]
        if state in ids or not state or any(c not in "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_/" for c in state):
            raise ValueError(f"Invalid/duplicate row ID: {state}")
        ids.add(state)
        if not row.get("evidence") or not row.get("mockups"):
            raise ValueError(f"Missing source evidence/mockup: {state}")
        for ref in row["mockups"].values():
            specimen = (str(inside(Path("/mapping-root"), ref["file"])), ref["selector"].strip())
            owner = specimens.setdefault(specimen, state)
            if owner != state:
                raise ValueError(f"Duplicate mockup specimen assigned to distinct rows: {owner}, {state}")
        for key in row.get("after", {}):
            if key not in PROFILES:
                raise ValueError(f"Unknown profile: {key}")
        if not row.get("after"):
            raise ValueError(f"Missing capture mapping: {state}")
        for ref in [*row["mockups"].values(), *row["after"].values(), *row.get("before", {}).values()]:
            for field in ("file", "path"):
                if field in ref:
                    inside(Path("/mapping-root"), ref[field])
    if not ids:
        raise ValueError("No rows selected")


def reviewed_rows(rows, reviews, available):
    """Never inherit a verdict from docs, or silently bless a missing capture."""
    known = {r["id"] for r in rows}
    if set(reviews) - known:
        raise ValueError("Reviews contain unknown row IDs")
    result = []
    for row in rows:
        review = reviews.get(row["id"])
        missing = available[row["id"]]
        if review:
            if review.get("status") not in STATUSES or review.get("method") != "visual" or not review.get("basis", "").strip():
                raise ValueError(f"A visual review needs status, method=visual and basis: {row['id']}")
            verdict = dict(review)
            expected = review.get("images")
            if expected is None or expected != row["image_hashes"]:
                raise ValueError(f"Visual review does not bind the current image hashes: {row['id']}")
        else:
            verdict = {"status": "blocked", "basis": "Awaiting human visual comparison of these exact images.", "method": "unreviewed"}
        if missing:
            # Keep the human observation of partial/failed-scenario evidence,
            # while preventing it from approving an incomplete capture run.
            basis = "capture unavailable: " + "; ".join(missing)
            if review:
                basis += ". Human visual observation: " + review["basis"]
            verdict = dict(verdict, status="blocked", basis=basis,
                           method="visual" if review else "missing-evidence")
        result.append(dict(row, review=verdict))
    return result


def run_runners(root, spec, phase, out, reuse, jobs=1):
    if jobs > 1:
        # Each runner has a distinct report/output directory. Keep its profiles
        # serial, while independent fixture groups can run concurrently.
        with ThreadPoolExecutor(max_workers=jobs) as pool:
            futures = [pool.submit(run_runners, root, {phase + "_runners": [runner]}, phase, out, reuse)
                       for runner in spec.get(phase + "_runners", [])]
            return [receipt for future in futures for receipt in future.result()]
    receipts = []
    for runner in spec.get(phase + "_runners", []):
        keys = runner.get("profiles", list(PROFILES))
        for key in keys:
            profile = PROFILES[key]
            target = out / phase / profile / runner["name"]
            target.mkdir(parents=True, exist_ok=True)
            script = inside(root, runner["script"])
            program = root / ".pio/build" / profile / "program"
            receipt_file = target / "runner.json"
            values = {"out": str(target), "profile": profile, "root": str(root)}
            command = [sys.executable, str(script)] + [s.format(**values) for s in runner.get("args", ["{profile}", "{out}"])]
            identity = {"head": git(root, "rev-parse", "HEAD").decode().strip(),
                        "script_sha256": digest(script) if script.exists() else None,
                        "program_sha256": digest(program) if program.exists() else None}
            if reuse and receipt_file.exists():
                old = json.loads(receipt_file.read_text())
                if (all(old.get(k) == v for k, v in identity.items()) and old.get("exit_code") == 0
                        and old.get("command") == command
                        and bound_captures_match(target, old.get("capture_sha256", {}))):
                    receipts.append(old)
                    continue
            print(phase, key, runner["name"], flush=True)
            capture_output = inside(root, runner["collect"].format(**values)) if "collect" in runner else target
            prior_stamps = capture_stamps(capture_output)
            if not script.exists() or not program.exists():
                code, error = None, "Capture runner or native program is absent."
            else:
                try:
                    with (target / "runner.log").open("w") as log:
                        code = subprocess.run(command, cwd=root, stdout=log, stderr=subprocess.STDOUT,
                                              timeout=runner.get("timeout", 1200)).returncode
                    error = None if code == 0 else "Runner failed; inspect runner.log."
                except subprocess.TimeoutExpired:
                    code, error = None, "Capture runner timed out; inspect runner.log."
                if "collect" in runner:
                    source = inside(root, runner["collect"].format(**values))
                    if source.exists():
                        shutil.copytree(source, target, dirs_exist_ok=True)
            fresh = {name for name, stamp in capture_stamps(capture_output).items()
                     if prior_stamps.get(name) != stamp}
            # A fixed report directory can retain an older head's extra frames.
            # Only files written by this invocation may acquire its head SHA.
            hashes = {name: value for name, value in capture_hashes(target).items() if name in fresh}
            receipt = dict(identity, command=command, exit_code=code, error=error,
                           capture_sha256=hashes)
            receipt_file.write_text(json.dumps(receipt, indent=2) + "\n")
            receipts.append(receipt)
    return receipts


def export_sources(repo, commit, spec, out):
    sources = {}
    for row in spec["rows"]:
        for ref in row["mockups"].values():
            file = ref["file"]
            inside(out / "source", file)
            if file not in sources:
                data = git(repo, "show", f"{commit}:{file}")
                target = out / "source" / file
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(data)
                sources[file] = hashlib.sha256(data).hexdigest()
    return sources


def render_mockups(spec, out, executable=None):
    from playwright.sync_api import sync_playwright
    with sync_playwright() as p:
        options = {"headless": True}
        if executable:
            options["executable_path"] = str(executable)
        browser = p.chromium.launch(**options)
        page = browser.new_page(viewport={"width": 1800, "height": 1200}, device_scale_factor=1)
        # Source HTML is static. Keep remote resources out of review generation.
        page.route("http://**", lambda route: route.abort())
        page.route("https://**", lambda route: route.abort())
        current = None
        for row in spec["rows"]:
            for key, ref in row["mockups"].items():
                if current != ref["file"]:
                    page.goto((out / "source" / ref["file"]).as_uri())
                    page.add_style_tag(content="html{scroll-behavior:auto!important}nav{position:static!important}.frame{zoom:1!important}.devices{grid-template-columns:repeat(3,516px)!important}main{max-width:none!important}")
                    page.evaluate("document.fonts.ready")
                    current = ref["file"]
                target = out / "mockups" / (row["id"].replace("/", "--") + "-" + key + ".png")
                target.parent.mkdir(parents=True, exist_ok=True)
                locator = page.locator(ref["selector"])
                if locator.count() != 1:
                    raise ValueError(f"Mockup selector must resolve once: {row['id']} {key} {ref}")
                # Different selector spellings can still alias the same DOM node.
                owner = locator.evaluate("""(element, owner) => {
                    window.paritySpecimenOwners ??= new WeakMap();
                    const previous = window.paritySpecimenOwners.get(element);
                    window.paritySpecimenOwners.set(element, owner);
                    return previous ?? owner;
                }""", row["id"])
                if owner != row["id"]:
                    raise ValueError(f"Mockup DOM specimen aliases distinct rows: {owner}, {row['id']}")
                if "article_id" in ref and locator.evaluate("e => e.closest('article')?.id") != ref["article_id"]:
                    raise ValueError(f"Wrong mockup article: {row['id']} {key}")
                locator.screenshot(path=str(target), animations="disabled")
        browser.close()


def materialize(ref, out, destination):
    from PIL import Image
    source = inside(out, ref["path"])
    if not source.is_file():
        return None
    target = out / "images" / destination
    target.parent.mkdir(parents=True, exist_ok=True)
    with Image.open(source) as im:
        # Lossless format conversion only; never resize/retouch a framebuffer.
        im.save(target)
        size = list(im.size)
    return {"path": target.relative_to(out).as_posix(), "source": ref["path"],
            "sha256": digest(target), "dimensions": size, "note": ref.get("note", "")}


def assemble(spec, out, reviews, expected_heads):
    out = out.resolve()
    rows, missing = [], {}
    for raw in spec["rows"]:
        row = dict(raw, images={}, image_hashes={}, capture_heads={})
        state = row["id"]
        missing[state] = []
        slug = state.replace("/", "--")
        for key in row["mockups"]:
            path = out / "mockups" / f"{slug}-{key}.png"
            if path.exists():
                row["images"]["mockup-" + key] = {"path": path.relative_to(out).as_posix(), "sha256": digest(path)}
            else:
                missing[state].append("mockup " + key)
        for phase in ("before", "after"):
            for key, ref in row.get(phase, {}).items():
                runner_dir = out.joinpath(*Path(ref["path"]).parts[:3])
                receipt_path = runner_dir / "runner.json"
                receipt = json.loads(receipt_path.read_text()) if receipt_path.exists() else {}
                source = inside(out, ref["path"])
                if source.exists():
                    if receipt.get("head") != expected_heads[phase]:
                        raise ValueError(f"Stale capture head: {state} {phase}-{key}: "
                                         f"{receipt.get('head')} != {expected_heads[phase]}")
                    source_hash = digest(source)
                    relative = source.relative_to(runner_dir).as_posix()
                    if receipt.get("capture_sha256", {}).get(relative) != source_hash:
                        raise ValueError(f"Unbound or changed capture: {state} {phase}-{key}; regenerate its runner")
                record = materialize(ref, out, f"{slug}-{phase}-{key}.png")
                if receipt.get("exit_code") != 0:
                    missing[state].append(phase + " " + key + " capture scenario did not pass")
                if record:
                    record.update(source_head=receipt["head"], source_sha256=source_hash,
                                  runner_receipt=receipt_path.relative_to(out).as_posix())
                    row["images"][phase + "-" + key] = record
                    row["capture_heads"][phase + "-" + key] = receipt["head"]
                else:
                    missing[state].append(phase + " " + key)
        if not row.get("before"):
            missing[state].append("before mapping absent")
        row["image_hashes"] = {key: value["sha256"] for key, value in row["images"].items()}
        rows.append(row)
    return reviewed_rows(rows, reviews, missing)


CSS = """body{font:16px system-ui;margin:24px;background:#e9e8e4;color:#161616}a{color:inherit}code{font-size:12px}section{border-top:1px solid #999;margin-top:32px;padding-top:10px}.strip{display:flex;gap:14px;align-items:start;overflow-x:auto}figure{margin:0;flex:0 0 240px}img{width:240px;height:auto;background:white}figcaption{padding:8px 0;font-weight:600}p{max-width:1300px}nav{display:flex;flex-wrap:wrap;gap:10px}.note{font-size:13px}.differs{color:#854700}.blocked{color:#a02020}.matches{color:#285d2d}table{border-collapse:collapse}td,th{border:1px solid #999;padding:8px}"""


def write_gallery(out, spec, rows, provenance):
    esc = html.escape
    counts = {key: sum(r["review"]["status"] == key for r in rows) for key in sorted(STATUSES)}
    manifest = {"schema": 1, "title": spec["title"], "head": provenance["head"],
                "base": provenance["base"], "counts": counts, "rows": rows}
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    (out / "provenance.json").write_text(json.dumps(provenance, indent=2) + "\n")
    parts = [f'<!doctype html><html lang="en"><meta charset="utf-8"><title>{esc(spec["title"])}</title><style>{CSS}</style>',
             f'<h1>{esc(spec["title"])}</h1><p>Head <code>{provenance["head"]}</code> · base <code>{provenance["base"]}</code></p>',
             '<p>Mockup | before (actual base framebuffer) | X4 Pro | X3 | Classic where available. Native pixels are never resized in the files. Browser/native font rasterization and synthetic fixture values are judged separately from layout, copy and controls. Capability alternatives and absent old routes are labeled.</p>',
             '<p>' + esc(json.dumps(counts)) + ' · <a href="manifest.json">Manifest and per-row review basis</a> · <a href="provenance.json">Provenance</a></p>',
             f'<details><summary>Jump to a state ({len(rows)})</summary><nav>' + ''.join(f'<a href="#{esc(r["id"])}">{esc(r["id"])}</a>' for r in rows) + '</nav></details>']
    for row in rows:
        review = row["review"]
        parts.append(f'<section id="{esc(row["id"])}"><h2>{esc(row["id"])} · <span class="{review["status"]}">{review["status"]}</span></h2><p>{esc(review["basis"])}</p><div class="strip">')
        primary = "pro" if "pro" in row["mockups"] else next(iter(row["mockups"]))
        columns = [("Mockup · " + LABELS.get(primary, primary), "mockup-" + primary)]
        columns += [("Before · " + LABELS.get(k, k), "before-" + k) for k in row.get("before", {})]
        columns += [(LABELS[k], "after-" + k) for k in PROFILES if k in row["after"]]
        for label, key in columns:
            record = row["images"].get(key)
            parts.append(f'<figure><figcaption>{esc(label)}</figcaption>')
            if record:
                path = esc(record["path"])
                parts.append(f'<a href="{path}"><img loading="lazy" src="{path}" alt="{esc(label)}"></a><p class="note">{esc(record.get("note", ""))}</p>')
                if "source_head" in record:
                    parts.append(f'<p class="note">Capture head <code style="overflow-wrap:anywhere">{esc(record["source_head"])}</code></p>')
            else:
                parts.append('<p>Capture unavailable. See runner receipt/log.</p>')
            parts.append('</figure>')
        parts.append('</div><details><summary>Other profile mockups and mapping evidence</summary><div class="strip">')
        for key in row["mockups"]:
            if key != primary and "mockup-" + key in row["images"]:
                path = esc(row["images"]["mockup-" + key]["path"])
                parts.append(f'<figure><figcaption>{esc(LABELS.get(key, key))} mockup</figcaption><a href="{path}"><img loading="lazy" src="{path}"></a></figure>')
        parts.append('</div><p>' + esc(row["evidence"]) + '</p></details></section>')
    (out / "index.html").write_text('\n'.join(parts) + '</html>')
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    target = parser.add_mutually_exclusive_group(required=True)
    target.add_argument("--worktree", type=Path)
    target.add_argument("--head", help="Exact commit/ref to check out, requires --repo and --checkout")
    parser.add_argument("--repo", type=Path)
    parser.add_argument("--checkout", type=Path)
    parser.add_argument("--base-worktree", required=True, type=Path)
    parser.add_argument("--orbify-repo", required=True, type=Path)
    parser.add_argument("--orbify-commit", required=True)
    parser.add_argument("--rows", required=True, type=Path, help="Explicit row/source/runner mapping JSON")
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--reviews", type=Path, help="Human visual verdicts bound to manifest image hashes")
    parser.add_argument("--chromium", type=Path)
    parser.add_argument("--build", action="store_true", help="Build only mapped native simulator profiles")
    parser.add_argument("--reuse", action="store_true", help="Reuse successful runner receipts only when head/script/program hashes match")
    parser.add_argument("--jobs", type=int, default=1, choices=range(1, 17), help="Concurrent independent fixture groups (profiles within a group stay serial)")
    parser.add_argument("--render-only", action="store_true", help="Reassemble existing captures/reviews without running capture scripts")
    args = parser.parse_args()
    spec = json.loads(args.rows.read_text())
    validate(spec)
    if args.head:
        if not args.repo or not args.checkout:
            parser.error("--head requires --repo and --checkout")
        commit = git(args.repo, "rev-parse", args.head + "^{commit}").decode().strip()
        if not args.checkout.exists():
            subprocess.run(["git", "-C", str(args.repo), "worktree", "add", "--detach", str(args.checkout), commit], check=True)
        if git(args.checkout, "rev-parse", "HEAD").decode().strip() != commit:
            parser.error("Existing checkout does not match --head")
        args.worktree = args.checkout
    root, base, out = args.worktree.resolve(), args.base_worktree.resolve(), args.out.resolve()
    # Generated evidence must not enter either firmware checkout.
    if out.is_relative_to(root) or out.is_relative_to(base):
        parser.error("--out must be outside the source/base worktrees")
    for tree in (root, base):
        if git(tree, "diff", "HEAD", "--").strip():
            parser.error(f"Tracked changes in {tree}; exact-head evidence requires a clean source tree")
    out.mkdir(parents=True, exist_ok=True)
    if args.build:
        for tree, phase in [(root, "after"), (base, "before")]:
            profiles = sorted({PROFILES[k] for runner in spec.get(phase + "_runners", []) for k in runner.get("profiles", PROFILES)})
            if profiles:
                command = ["pio", "run"] + [x for p in profiles for x in ("-e", p)]
                with (out / (phase + "-build.log")).open("w") as log:
                    subprocess.run(command, cwd=tree, stdout=log, stderr=subprocess.STDOUT, check=True)
    if not args.render_only:
        receipts = {phase: run_runners(tree, spec, phase, out, args.reuse, args.jobs) for tree, phase in [(root, "after"), (base, "before")]}
        (out / "receipts.json").write_text(json.dumps(receipts, indent=2) + "\n")
    commit = git(args.orbify_repo, "rev-parse", args.orbify_commit + "^{commit}").decode().strip()
    sources = export_sources(args.orbify_repo, commit, spec, out)
    if not args.render_only:
        render_mockups(spec, out, args.chromium)
    provenance = {"schema": 1, "head": git(root, "rev-parse", "HEAD").decode().strip(), "base": git(base, "rev-parse", "HEAD").decode().strip(),
                  "worktree": str(root), "base_worktree": str(base), "orbify_repo": str(args.orbify_repo.resolve()),
                  "orbify_commit": commit, "source_sha256": sources, "row_mapping_sha256": digest(args.rows),
                  "tool_sha256": digest(Path(__file__)), "python": sys.version, "command": sys.argv,
                  "reviews_sha256": digest(args.reviews) if args.reviews else None,
                  "notes": ["Native simulator evidence; no hardware acceptance.", "No status is inherited from branch documentation."]}
    reviews = json.loads(args.reviews.read_text()) if args.reviews else {}
    rows = assemble(spec, out, reviews, {"after": provenance["head"], "before": provenance["base"]})
    provenance["capture_heads"] = {row["id"]: row["capture_heads"] for row in rows}
    manifest = write_gallery(out, spec, rows, provenance)
    print(json.dumps({"index": str(out / "index.html"), "counts": manifest["counts"]}))


if __name__ == "__main__":
    main()
