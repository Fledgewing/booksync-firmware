#!/usr/bin/env python3
"""Index reviewed galleries plus explicit service-only PR entries."""
import argparse
import html
import json
from pathlib import Path
from gallery import CSS


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", required=True, type=Path)
    parser.add_argument("--heads", required=True, type=Path, help="gh PR metadata JSON array")
    parser.add_argument("--service-only", action="append", default=[], help="Service PR:UI PR, repeatable")
    args = parser.parse_args()
    services = dict(map(int, item.split(":")) for item in args.service_only)
    heads = {p["number"]: p for p in json.loads(args.heads.read_text())}
    result, exceptions, table = [], [], []
    for n, metadata in sorted(heads.items()):
        head = metadata["headRefOid"]
        if n in services:
            text = f"service-only, UI in #{services[n]}"
            entry = {"pr": n, "head": head, "note": text}
            cells = f'<td colspan="4">{text}</td>'
            label = f"PR #{n}"
        else:
            path = args.root / f"pr{n}" / "manifest.json"
            if not path.exists():
                raise ValueError(f"Missing UI gallery: {path}")
            manifest = json.loads(path.read_text())
            if manifest["head"] != head:
                raise ValueError(f"Head mismatch for PR {n}")
            entry = {"pr": n, "head": head, "rows": len(manifest["rows"]), "counts": manifest["counts"]}
            cells = f'<td>{entry["rows"]}</td>' + ''.join(f'<td>{entry["counts"][s]}</td>' for s in ("matches", "differs", "blocked"))
            label = f'<a href="pr{n}/index.html">PR #{n}</a>'
            for row in manifest["rows"]:
                if row["review"]["status"] != "matches":
                    exceptions.append({"pr": n, "id": row["id"], **row["review"]})
        result.append(entry)
        table.append(f'<tr><td>{label}</td><td><code>{head}</code></td>{cells}</tr>')
    page = ['<!doctype html><html lang="en"><meta charset="utf-8"><title>BookSync 0.12 parity review</title>',
            f'<style>{CSS}</style><h1>BookSync 0.12 parity review</h1>',
            '<p>Each UI gallery contains mockup | actual base capture | X4 Pro | X3 | Classic where available. Verdicts use the per-row visual basis and exact image hashes. Missing evidence remains blocked. Device acceptance is separate.</p>',
            '<table><tr><th>PR</th><th>Exact head</th><th>Rows</th><th>Matches</th><th>Differs</th><th>Blocked</th></tr>',
            *table, '</table><p><a href="summary.json">Summary JSON</a> · <a href="exceptions.json">Every differing/blocked row</a></p><h2>Differs / blocked</h2>']
    for row in exceptions:
        page.append(f'<p><a href="pr{row["pr"]}/index.html#{html.escape(row["id"])}">#{row["pr"]} {html.escape(row["id"])}</a> · {row["status"]}: {html.escape(row["basis"])}</p>')
    args.root.mkdir(parents=True, exist_ok=True)
    (args.root / "index.html").write_text('\n'.join(page) + '</html>')
    (args.root / "summary.json").write_text(json.dumps(result, indent=2) + "\n")
    (args.root / "exceptions.json").write_text(json.dumps(exceptions, indent=2) + "\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
