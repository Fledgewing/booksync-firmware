"""Focused mapping/review contracts; no simulator or browser required."""
import unittest
from pathlib import Path
import json
import tempfile
from gallery import inside, reviewed_rows, validate, write_gallery


class GalleryMappingTest(unittest.TestCase):
    def setUp(self):
        self.row = {"id": "settings/reset", "evidence": "docs/settings.md:12",
                    "mockups": {"pro": {"file": "docs/mockups.html", "selector": "#reset .pro"}},
                    "after": {"pro": {"path": "after/pro/reset.pgm"}}}

    def test_duplicate_and_escaping_mapping_rejected(self):
        validate({"rows": [self.row]})
        with self.assertRaises(ValueError):
            validate({"rows": [self.row, self.row]})
        with self.assertRaises(ValueError):
            inside(Path("/root"), "../other/image.png")

    def test_parallel_groups_cannot_reuse_a_report_directory(self):
        runners = [{"name": name, "script": "test/capture.py", "collect": "reports/{profile}/same"}
                   for name in ("first", "second")]
        with self.assertRaises(ValueError):
            validate({"rows": [self.row], "after_runners": runners})

    def test_home_mapping_preserves_actual_capability_and_fixture_limits(self):
        spec = json.loads((Path(__file__).parent / "specs/pr125.json").read_text())
        validate(spec)
        rows = {row["id"]: row for row in spec["rows"]}
        self.assertEqual(len(rows), 202)
        ref = rows["f40w/overview-home/main"]["after"]["x3"]
        self.assertTrue(ref["path"].endswith("booklist-widget/on-device-known.pgm"))
        self.assertIn("capability", ref["note"])
        self.assertNotIn("classic", rows["f35a/remove-shelf"]["after"])
        self.assertIn("sibling", rows["f40w/pages-read/oversize"]["after"]["pro"]["note"])

    def test_doc_status_cannot_supply_visual_verdict(self):
        row = dict(self.row, status="matches", image_hashes={"after-pro": "abc"})
        result = reviewed_rows([row], {}, {row["id"]: []})
        self.assertEqual(result[0]["review"]["status"], "blocked")
        self.assertEqual(result[0]["review"]["method"], "unreviewed")

    def test_review_binds_row_and_exact_images(self):
        row = dict(self.row, image_hashes={"after-pro": "abc"})
        review = {"status": "differs", "method": "visual", "basis": "Reset title is clipped.",
                  "images": row["image_hashes"]}
        result = reviewed_rows([row], {row["id"]: review}, {row["id"]: []})
        self.assertEqual(result[0]["review"], review)
        with self.assertRaises(ValueError):
            reviewed_rows([dict(row, image_hashes={"after-pro": "changed"})], {row["id"]: review}, {row["id"]: []})
        with self.assertRaises(ValueError):
            reviewed_rows([row], {"wrong-row": review}, {row["id"]: []})

    def test_missing_capture_overrides_match(self):
        row = dict(self.row, image_hashes={})
        review = {"status": "matches", "method": "visual", "basis": "Reviewed", "images": {}}
        result = reviewed_rows([row], {row["id"]: review}, {row["id"]: ["before pro"]})
        self.assertEqual(result[0]["review"]["status"], "blocked")
        self.assertIn("before pro", result[0]["review"]["basis"])
        self.assertIn("Reviewed", result[0]["review"]["basis"])
        self.assertEqual(result[0]["review"]["method"], "visual")
        self.assertEqual(result[0]["review"]["images"], {})

    def test_manifest_keeps_one_row_per_state_and_profile_mapping(self):
        row = dict(self.row, before={"pro": {"path": "base.pgm"}}, images={},
                   review={"status": "differs", "basis": "Missing reset action", "method": "visual"})
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory)
            write_gallery(out, {"title": "Fixture"}, [row], {"head": "head", "base": "base"})
            manifest = json.loads((out / "manifest.json").read_text())
            self.assertEqual([r["id"] for r in manifest["rows"]], ["settings/reset"])
            self.assertEqual(manifest["rows"][0]["after"]["pro"]["path"], "after/pro/reset.pgm")
            self.assertEqual(manifest["counts"], {"matches": 0, "differs": 1, "blocked": 0})
            self.assertIn("Capture unavailable", (out / "index.html").read_text())


if __name__ == "__main__":
    unittest.main()
