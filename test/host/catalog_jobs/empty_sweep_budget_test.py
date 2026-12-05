"""Compile the production sweep probe; empty cards must not reserve large payloads."""

from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
source = (root / "src/booksync/server/bookorbit/LiveSweep.cpp").read_text()
start = source.index("bool LiveSync::sweep() {")
end = source.index("  // Two reusable", start)
code = r"""
#include <cassert>
#include <vector>
#include "booksync/server/bookorbit/CopyWorkspace.h"
#include "booksync/services/DeviceIndex.h"
using namespace booksync; using booksync::server::CopyWorkspace;
std::vector<ScanStep> steps; unsigned cursor=0, closes=0; bool allowed=true;
struct SdIndexSource {
 bool start() { return true; }
 void close() { ++closes; }
 static ScanStep next(void*, storage::IndexRecord&) { return steps.at(cursor++); }
 IndexSource source() { return {next, this}; }
};
struct LiveSync {
 unsigned largePayloads = 0;
 static bool workerPermitted(void*) { return allowed; }
 bool sweep();
};
"""
code += source[start:end] + "  ++largePayloads; return true;\n}\n"
code += r"""
int main() {
 for (auto sequence : {std::vector<ScanStep>{ScanStep::End},
                       std::vector<ScanStep>{ScanStep::Skip,ScanStep::End},
                       std::vector<ScanStep>{ScanStep::Record},
                       std::vector<ScanStep>{ScanStep::Error}}) {
   steps=sequence; cursor=closes=0; LiveSync work;
   assert(work.sweep() == (sequence.back() != ScanStep::Error));
   assert(work.largePayloads == unsigned(sequence.back() == ScanStep::Record));
   assert(closes == 1);
 }
 allowed=false; cursor=closes=0; LiveSync canceled;
 assert(!canceled.sweep() && !canceled.largePayloads && closes == 1);
}
"""
with tempfile.TemporaryDirectory(prefix="emu012-empty-sweep-") as directory:
    p = Path(directory)
    (p / "test.cpp").write_text(code)
    subprocess.run(
        [
            "c++",
            "-std=c++20",
            "-I" + str(root / "src"),
            "-I" + str(root / "lib/Memory"),
            "-I" + str(root / "test/host/catalog_jobs/posix"),
            str(p / "test.cpp"),
            "-o",
            str(p / "test"),
        ],
        check=True,
    )
    subprocess.run([str(p / "test")], check=True)
print(
    "Production empty sweep avoids payload allocation, closes scan, preserves errors/cancel: PASS"
)
