#!/usr/bin/env python3
"""Make legible contact sheets for human review; never assign visual verdicts."""
import argparse
import hashlib
import json
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageOps


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gallery", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--rows-per-sheet", type=int, default=4, choices=range(1, 7))
    args = parser.parse_args()
    manifest = json.loads((args.gallery / "manifest.json").read_text())
    args.out.mkdir(parents=True, exist_ok=True)
    receipts = []
    font = ImageFont.load_default(size=16)
    for offset in range(0, len(manifest["rows"]), args.rows_per_sheet):
        rows = manifest["rows"][offset:offset + args.rows_per_sheet]
        sheet = Image.new("RGB", (2100, 470 * len(rows)), "#eeeeea")
        draw = ImageDraw.Draw(sheet)
        for i, row in enumerate(rows):
            top = i * 470
            draw.text((10, top + 4), row["id"], font=font, fill="black")
            primary = "pro" if "mockup-pro" in row["images"] else next(k[7:] for k in row["images"] if k.startswith("mockup-"))
            columns = [("Mockup", "mockup-" + primary), ("Before", "before-pro"),
                       ("X4 Pro", "after-pro"), ("X3 mockup", "mockup-x3"), ("X3", "after-x3"),
                       ("Classic mockup", "mockup-classic"), ("Classic", "after-classic")]
            for j, (label, key) in enumerate(columns):
                left = j * 300 + 8
                draw.text((left, top + 28), label, font=font, fill="black")
                record = row["images"].get(key)
                if record:
                    with Image.open(args.gallery / record["path"]) as im:
                        image = ImageOps.contain(im.convert("RGB"), (284, 412))
                    sheet.paste(image, (left, top + 52))
                else:
                    draw.text((left, top + 60), "Unavailable / not mapped", font=font, fill="red")
        name = f"sheet-{offset // args.rows_per_sheet + 1:03d}.png"
        target = args.out / name
        sheet.save(target)
        receipts.append({"sheet": name, "sha256": hashlib.sha256(target.read_bytes()).hexdigest(),
                         "rows": [{"id": r["id"], "images": r["image_hashes"]} for r in rows]})
    (args.out / "sheets.json").write_text(json.dumps(receipts, indent=2) + "\n")
    print(f"{len(receipts)} human-review sheets: {args.out}")


if __name__ == "__main__":
    main()
