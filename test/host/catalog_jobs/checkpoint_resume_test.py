"""Measure production 10k saved-prefix recovery; --baseline is a negative control."""
from pathlib import Path
import argparse
import os
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[3]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--baseline", help="git revision to measure without qualifying")
args = parser.parse_args()
code = r'''
#include <cassert>
#include <cstdio>
#include <cstring>
#include "booksync/storage/ProjectionStore.h"
#include "booksync/storage/RefreshControl.h"
using namespace booksync;
using namespace booksync::storage;
int main() {
  card = {};
  card.recordEvents = false;
  RefreshControl::guardBoot = false;
  static CatalogRow row;
  IndexRecord record;
  CatalogCheckpoint cp;
  constexpr ScopeView scope{"fixture-server", "fixture-account"};
  {
    ProjectionStore writer(1, 1, scope);
    assert(writer.begin());
    for (unsigned n = 1; n <= 10020; ++n) {
      row = {};
      snprintf(row.alias.data(), row.alias.size(), "%u", n);
      snprintf(row.title.data(), row.title.size(), "Fixture book %u", n);
      record.title = row.title;
      assert(writer.append(row, record));
    }
    cp.rows = cp.total = cp.lastId = 10020;
    assert(writer.checkpoint(cp));
  }
  const auto reads = card.readCalls, bytes = card.bytesRead, writes = card.bytesWritten;
  {
    ProjectionStore reader(2, 2, scope);
    assert(reader.beginResume(cp, row));
    assert(cp.rows == 10020 && card.bytesWritten == writes);
  }
  assert(!card.handles);
  printf("rows=10020 reads=%llu bytes=%llu writes=0\n",
         (unsigned long long)(card.readCalls - reads), (unsigned long long)(card.bytesRead - bytes));
  return card.readCalls - reads < 40000 ? 0 : 1;
}
'''
with tempfile.TemporaryDirectory(prefix="checkpoint-resume-") as directory:
    work = Path(directory)
    override = work / "src/booksync/storage"
    override.mkdir(parents=True)
    for name in ("ProjectionStore.cpp", "ProjectionStore.h"):
        relative = "src/booksync/storage/" + name
        data = (subprocess.check_output(["git", "show", args.baseline + ":" + relative], cwd=ROOT)
                if args.baseline else (ROOT / relative).read_bytes())
        (override / name).write_bytes(data)
    (work / "main.cpp").write_text(code)
    sources = ["Index.cpp", "Identity.cpp", "FilePublish.cpp"]
    command = [os.environ.get("CXX", "c++"), "-std=c++20", "-O2", "-Wno-deprecated-declarations",
               "-ffunction-sections", "-fdata-sections",
               "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections",
               "-I" + str(work / "src"), "-I" + str(ROOT / "test/host/file_publish/stubs"),
               "-I" + str(ROOT / "src"), "-I" + str(ROOT / "src/booksync/storage"),
               "-I" + str(ROOT / "lib/Memory"), str(work / "main.cpp"), str(override / "ProjectionStore.cpp"),
               *[str(ROOT / "src/booksync/storage" / name) for name in sources],
               "-o", str(work / "test")]
    if sys.platform != "darwin":
        command += ["-lcrypto"]
    subprocess.run(command, check=True)
    result = subprocess.run([str(work / "test")])
    sys.exit(result.returncode if not args.baseline or result.returncode else 1)
