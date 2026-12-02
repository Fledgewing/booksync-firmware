#!/usr/bin/env python3
"""Build and run the complete Library/Series host suite, without case filters."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
TARGETS = {
    "catalog": ["BookSyncCatalogTest"],
    "catalog_jobs": ["CatalogJobsTest"],
    "catalog_surface": ["BookSyncCatalogSurfaceTest"],
    "device_index": ["BookSyncIndexTest"],
    "queries": ["QueriesTest"],
    "series_ui": ["SeriesUiTest", "SeriesFlowTest"],
    "series_plan": ["SeriesPlanTest"],
    "series_queue": ["SeriesQueueStoreTest", "SeriesQueueTest"],
    "download_jobs": ["DownloadJobsTest"],
    "cover_jobs": ["CoverJobsTest"],
    "live_adapter": ["BookSyncLiveAdapterTest", "BookSyncHttpTest"],
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--configure-arg", action="append", default=[])
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    build = args.build_dir.resolve()
    subprocess.run(["cmake", "-S", str(ROOT / "test"), "-B", str(build),
                    *args.configure_arg], check=True)
    subprocess.run(["cmake", "--build", str(build), "--target",
                    *(name for names in TARGETS.values() for name in names),
                    "-j", str(args.jobs)], check=True)
    reports = build / "library-series-results"
    reports.mkdir(exist_ok=True)
    failures = []
    cases = 0
    # An inherited GTest filter must never turn this into a focused run.
    env = dict(os.environ)
    for key in ("GTEST_FILTER", "GTEST_TOTAL_SHARDS", "GTEST_SHARD_INDEX",
                "GTEST_ALSO_RUN_DISABLED_TESTS", "GTEST_FAIL_FAST", "GTEST_REPEAT"):
        env.pop(key, None)
    for folder, names in TARGETS.items():
        for name in names:
            report = reports / (name + ".xml")
            report.unlink(missing_ok=True)
            result = subprocess.run([str(build / "host" / folder / name),
                                     "--gtest_output=xml:" + str(report)], env=env)
            if result.returncode:
                failures.append(name)
            if report.exists():
                root = ET.parse(report).getroot()
                cases += int(root.attrib["tests"])
                if int(root.attrib.get("disabled", 0)) or any(
                        case.attrib.get("result") == "skipped"
                        for case in root.iter("testcase")):
                    failures.append(name + " disabled/skipped cases")
            else:
                failures.append(name + " missing XML")
    compiler = next(line.split("=", 1)[1] for line in
                    (build / "CMakeCache.txt").read_text().splitlines()
                    if line.startswith("CMAKE_CXX_COMPILER:FILEPATH="))
    commands = [[sys.executable, str(ROOT / "test/host" / suite / "stack_contract.py"), compiler]
                for suite in ("queries", "series_plan", "series_queue", "series_ui")]
    commands += [[sys.executable, str(ROOT / "test/scripts" / script)] for script in (
        "test_booksync_font_subset.py", "test_i18n.py", "test_catalog_series_elements.py",
        "test_shared_builtin_font_tables.py", "test_compact_builtin_glyphs.py")]
    commands.append([sys.executable, str(ROOT / "test/simulator/catalog_geometry.py"), "--self-test"])
    commands += [[sys.executable, str(ROOT / "tools/test" / script)] for script in (
        "test-ui-boundary.py", "test-server-boundary.py", "test-library-contract.py")]
    for command in commands:
        if subprocess.run(command, cwd=ROOT).returncode:
            failures.append(command[1])
    summary = {"executables": sum(map(len, TARGETS.values())), "gtest_cases": cases,
               "additional_commands": len(commands), "failures": failures}
    (reports / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")
    print(json.dumps(summary), flush=True)
    return bool(failures)


if __name__ == "__main__":
    raise SystemExit(main())
