"""Focused mapping/review contracts; no simulator or browser required."""
import unittest
from pathlib import Path
import json
import tempfile
from copy import deepcopy
from types import SimpleNamespace
from unittest.mock import patch
from gallery import assemble, digest, inside, reviewed_rows, run_runners, validate, write_gallery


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

    def test_pr117_distinct_rows_cannot_alias_mockup_specimen(self):
        spec = json.loads((Path(__file__).parent / "specs/pr117.json").read_text())
        validate(spec)
        library, browse = spec["rows"][:2]
        self.assertEqual([library["id"], browse["id"]], ["library", "library-browse"])
        for key in library["mockups"]:
            self.assertEqual(library["mockups"][key]["article_id"], "library")
            self.assertEqual(browse["mockups"][key]["article_id"], "library-browse")
            self.assertNotEqual(library["mockups"][key]["selector"], browse["mockups"][key]["selector"])
        browse["mockups"] = deepcopy(library["mockups"])
        with self.assertRaisesRegex(ValueError, "Duplicate mockup specimen"):
            validate(spec)

    def test_capture_heads_are_per_image_and_stale_evidence_is_rejected(self):
        row = deepcopy(self.row)
        row["before"] = {"pro": {"path": "before/pro/fixture/reset.pgm"}}
        row["after"]["pro"]["path"] = "after/pro/fixture/reset.pgm"
        heads = {"before": "b" * 40, "after": "a" * 40}
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory)
            (out / "mockups").mkdir()
            (out / "mockups/settings--reset-pro.png").write_bytes(b"mockup fixture")
            for phase in heads:
                source = out / row[phase]["pro"]["path"]
                source.parent.mkdir(parents=True)
                source.write_bytes(b"P5\n2 2\n255\n\x00\xff\x00\xff")
                receipt = {"head": heads[phase], "exit_code": 0,
                           "capture_sha256": {source.name: digest(source)}}
                (source.parent / "runner.json").write_text(json.dumps(receipt))
            result = assemble({"rows": [row]}, out, {}, heads)[0]
            self.assertEqual(result["capture_heads"], {"before-pro": heads["before"], "after-pro": heads["after"]})
            self.assertEqual(result["images"]["after-pro"]["source_head"], heads["after"])
            source = out / row["after"]["pro"]["path"]
            receipt_path = source.parent / "runner.json"
            receipt = json.loads(receipt_path.read_text())
            receipt_path.write_text(json.dumps(dict(receipt, head="c" * 40)))
            with self.assertRaisesRegex(ValueError, "Stale capture head"):
                assemble({"rows": [row]}, out, {}, heads)
            receipt_path.write_text(json.dumps(receipt))
            source.write_bytes(b"P5\n2 2\n255\n\xff\xff\xff\xff")
            with self.assertRaisesRegex(ValueError, "Unbound or changed capture"):
                assemble({"rows": [row]}, out, {}, heads)

    def test_runner_never_binds_leftover_frames_to_new_head(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            script = root / "capture.py"
            script.write_text("# fixture runner")
            program = root / ".pio/build/x4-pro-simulator/program"
            program.parent.mkdir(parents=True)
            program.write_bytes(b"native fixture")
            reports = root / "reports/pro/fixture"
            reports.mkdir(parents=True)
            (reports / "stale.pgm").write_bytes(b"old head's frame")
            spec = {"after_runners": [{"name": "fixture", "script": "capture.py", "profiles": ["pro"],
                                        "collect": "reports/pro/fixture"}]}
            out = root / "output"
            def capture(*args, **kwargs):
                (reports / "fresh.pgm").write_bytes(b"current head's frame")
                return SimpleNamespace(returncode=0)
            with patch("gallery.git", return_value=b"a" * 40), patch("gallery.subprocess.run", side_effect=capture) as run:
                receipt = run_runners(root, spec, "after", out, False)[0]
                self.assertEqual(set(receipt["capture_sha256"]), {"fresh.pgm"})
                run_runners(root, spec, "after", out, True)
                self.assertEqual(run.call_count, 1, "Unbound leftovers must not prevent safe reuse")
                (out / "after/x4-pro-simulator/fixture/fresh.pgm").write_bytes(b"stale replacement")
                run_runners(root, spec, "after", out, True)
                self.assertEqual(run.call_count, 2, "A changed bound frame must rerun its runner")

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
