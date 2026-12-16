"""Canceled restart preparation must enter the ordinary joined settlement path."""
from pathlib import Path
import subprocess
import tempfile
import argparse

root = Path(__file__).resolve().parents[3]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument("--baseline")
args = p.parse_args()
path = "src/booksync/system/LibrarySync.cpp"
source = (subprocess.check_output(["git", "show", args.baseline + ":" + path], cwd=root).decode()
          if args.baseline else (root / path).read_text())
a = source.index("SyncCompletion poll(void*) {")
b = source.index("  if (!pollNetworkWorker())", a)
prefix = source[a:b]
code = r'''
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#define SIMULATOR
#define LOG_INF(...) ((void)0)
enum class SyncCompletion {Pending,Memory,Unavailable};
enum class SyncWorkResult {Memory,Unavailable};
enum class SyncStatus {Running,Failed};
enum class RefreshStep {Paused};
struct View {RefreshStep phase;int done,total,eta,percent;bool running;};
struct Progress {View read(){return {};}void publish(View){} } progress;
struct Preparation {enum class Action{Wait};void painted(){} Action tick(int){return Action::Wait;} } preparationState;
using RefreshPreparation = Preparation;
namespace storage {struct RefreshControl {enum {Pending=1};static void cancel(){}static int flags(){return Pending;} };}
bool preparing=true,visibleRefresh=true,active=true,attemptPrepared=true,restartPlanned=true;
std::atomic<bool> presented{true},canceled{true};
SyncStatus status=SyncStatus::Running;
SyncWorkResult result=SyncWorkResult::Unavailable;
int renderer=0,mappedInputManager=0,settled=0,shows=0;
bool showAvailable=true;
int millis(){return 0;}
bool showLibraryRefresh(int,int){++shows;return showAvailable;}
PREFIX
  ++settled;active=false;attemptPrepared=false;return SyncCompletion::Unavailable;
}
int main(){
 poll(nullptr);assert(settled==1&&!preparing&&!active&&!attemptPrepared);
 preparing=active=attemptPrepared=true;visibleRefresh=false;showAvailable=false;shows=0;
 poll(nullptr);assert(settled==2&&!preparing&&!active&&!attemptPrepared&&shows==0);
}
'''.replace("PREFIX", prefix)
with tempfile.TemporaryDirectory(prefix="preparation-cancel-") as directory:
    work = Path(directory)
    (work / "test.cpp").write_text(code)
    subprocess.run(["c++", "-std=c++20", str(work / "test.cpp"), "-o", str(work / "test")], check=True)
    result = subprocess.run([str(work / "test")], cwd=work)
    raise SystemExit(result.returncode if not args.baseline or result.returncode else 1)
