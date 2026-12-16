"""Run Home's production deferred-restoration path; old revisions must fail."""
from pathlib import Path
import argparse
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument("--baseline")
args = p.parse_args()
path = "src/booksync/system/Bootstrap.cpp"
source = (subprocess.check_output(["git", "show", args.baseline + ":" + path], cwd=root).decode()
          if args.baseline else (root / path).read_text())
a = source.index("  void restoreChildCaches() {")
b = source.index("\n  bool isHomeActivity()", a)
restore = source[a:b]
a = source.index("    // Keep the local index's SD work outside the admitted network worker phase.")
b = source.index("\n    {\n      RenderLock lock;", a)
tick = source[a:b]
code = r'''
#include <cassert>
struct RenderLock {
  enum class Mode {Try};
  RenderLock(){} explicit RenderLock(Mode){}
  bool ownsLock() {return true;}
};
struct Admission { bool busyValue=true; bool busy(){return busyValue;} } admission;
Admission& networkAdmission(){return admission;}
void publishBatteryHistoryDirectory(int){}
int batteryMeasurementDirectory(){return 0;}
void workLocalLibrary(){}
struct Home {
  bool childCachesParked=true, networkCachesParked=true, widgets=false;
  unsigned restores=0;
  void restoreNetworkCaches(){
    if (!networkCachesParked || childCachesParked) return;
    networkCachesParked=false;widgets=true;++restores;
  }
RESTORE
  void tick(){bool localWorked=false;TICK (void)localWorked;}
};
int main(){
  Home home;
  home.restoreChildCaches();
  assert(!home.childCachesParked && !home.widgets);
  home.tick();assert(!home.widgets); // Never allocate against a live worker.
  admission.busyValue=false;
  home.tick();
  assert(home.widgets && !home.networkCachesParked && home.restores==1);
  home.tick();assert(home.restores==1);
}
'''.replace("RESTORE", restore).replace("TICK", tick)
with tempfile.TemporaryDirectory(prefix="home-sync-restore-") as directory:
    work = Path(directory)
    (work / "test.cpp").write_text(code)
    subprocess.run(["c++", "-std=c++20", str(work / "test.cpp"), "-o", str(work / "test")], check=True)
    result = subprocess.run([str(work / "test")], cwd=work)
    raise SystemExit(result.returncode if not args.baseline or result.returncode else 1)
