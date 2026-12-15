"""A terminal clock failure must not enter saved catalog checkpoint decoding."""
from pathlib import Path
import argparse
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument("--baseline")
args = p.parse_args()
path = "src/booksync/server/bookorbit/LiveSync.cpp"
source = (subprocess.check_output(["git", "show", args.baseline + ":" + path], cwd=root).decode()
          if args.baseline else (root / path).read_text())
a = source.index("  frame->useBaseline();")
b = source.index("  frame->writing =", a)
code = r'''
#include <cassert>
#include <cstdint>
struct Frame {uint64_t watermark=0;void useBaseline(){} } frameStorage;
struct LiveSync {
  bool terminal=false, clockPresent=true;
  bool catalogClock(uint64_t& out){out=0;return clockPresent&&!terminal;}
  static bool workerPermitted(void* raw){return !static_cast<LiveSync*>(raw)->terminal;}
  bool enterCheckpoint(){auto* frame=&frameStorage;
BODY
    return true;
  }
};
int main(){
 LiveSync job;
 job.terminal=true;assert(!job.enterCheckpoint());
 job.terminal=false;assert(job.enterCheckpoint());
 // Missing optional server time is different from stopped HTTP admission.
 job.clockPresent=false;assert(job.enterCheckpoint());
}
'''.replace("BODY", source[a:b])
with tempfile.TemporaryDirectory(prefix="phase0-failure-") as directory:
    work = Path(directory)
    (work / "test.cpp").write_text(code)
    subprocess.run(["c++", "-std=c++20", str(work / "test.cpp"), "-o", str(work / "test")], check=True)
    result = subprocess.run([str(work / "test")], cwd=work)
    raise SystemExit(result.returncode if not args.baseline or result.returncode else 1)
