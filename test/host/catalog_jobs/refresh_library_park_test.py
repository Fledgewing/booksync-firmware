"""PSRAM Full refresh parks Home's local library before the worker starts.

S3 admission skips NetworkPhase park(), so without this the browse directory
and remote projection stay resident while MicroLink takes its control extent
(emulator full-refresh-repeat, X4 Pro: largest block 16372 < 16 KiB floor).
"""
from pathlib import Path
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[3]
source = Path(sys.argv[1]).read_text() if len(sys.argv) > 1 else (root/'src/booksync/system/LibrarySync.cpp').read_text()
missing = [m for m in ('parkLibraryForRefresh();', 'restoreLibraryAfterRefresh();') if m not in source]
assert not missing, f'LibrarySync does not park Home for a PSRAM Full refresh: missing {missing}'
h = source.index('#if FREEINK_FB_PSRAM\nconstexpr bool parkLibraryForFullRefresh')
h_end = source.index('\n}\n', source.index('void restoreLibraryAfterRefresh()', h)) + 3
a = source.index('bool start(void*, const SyncContext& state) {')
b = source.index('\nvoid cancel(void*)', a)
p = source.index('SyncCompletion poll(void*) {')
q = source.index('\nSyncRuntime runtime', p)
poll = source[p:q]
finish = poll.index('if (!networkAdmission().finish()) return SyncCompletion::Pending;')
restore = poll.index('restoreLibraryAfterRefresh();')
publish = poll.index('publishSyncCatalog(')
assert finish < restore < publish, 'poll must restore Home after the network finishes and before publish'
code = r'''
#include <array>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstddef>
#define LOG_ERR(...) ((void)0)
enum class AdmissionResult { Admitted, Memory, Busy, Reading };
enum class Resource { Tls, Catalog };
enum class SyncStatus { Idle, Running };
enum class SyncWorkResult { Unavailable, Memory };
constexpr int TAILNET_JOB_CATALOG=1;
struct SyncContext { int owner=7; };
struct Request { int owner; const char* device; bool(*permit)(); bool(*entropy)(uint8_t*,size_t,void*); void* context; uint64_t(*clock)(); bool(*connect)(); void* progress; uint32_t(*millis)(); bool startOver; } request{};
struct Publication { unsigned value=0; } publication;
struct Token { bool held=false; explicit operator bool()const{return held;} void reset(){held=false;} } tls,catalog;
struct Adapter { bool recoverSyncCopies(int){return true;} } adapterStorage;
Adapter* adapter=&adapterStorage;
struct Admission {
  AdmissionResult answer=AdmissionResult::Admitted;
  AdmissionResult begin(int){return answer;}
  Token acquire(Resource){return {true};}
  bool finish(){return true;}
} admission;
Admission& networkAdmission(){return admission;}
struct StatsIdentity { static bool readerId(char* p,size_t n){if(n)p[0]=0;return n;} };
struct HalSyncNetwork { static bool entropy(uint8_t*,size_t,void*){return true;} };
std::array<char,32> device{};
bool permit(){return true;} bool connect(){return true;} uint64_t wallClock(){return 0;}
bool active=false,acquiring=false;
std::atomic<bool> canceled{false};
SyncStatus status=SyncStatus::Idle;
SyncWorkResult result=SyncWorkResult::Unavailable;
void run(void*){}
unsigned factResets=0;
void resetAttemptFacts(){++factResets;}  // Each accepted attempt starts with clean failure facts.
bool resident=true; unsigned parks=0,restores=0,launched=0,launchedResident=0;
void parkLocalLibrary(){if(resident){resident=false;++parks;}}
void restoreLocalLibrary(){resident=true;++restores;}
bool startNetworkWorker(void(*)(void*),void*){++launched;launchedResident+=resident;return true;}
struct RefreshView {int percent=0;};
enum class RefreshStep {Inventory,Preparing};
struct TestProgress {void reset(){}void seed(uint8_t){}RefreshView read(){return {};} struct View{RefreshStep phase;int done,total,eta,percent;bool running;};void publish(View){} } progress;
bool attemptPrepared=true;
namespace storage{struct RefreshControl{enum{Full=128};static uint32_t flags(){return 0;}inline static uint32_t highWater=0;static bool beginProgress(){return true;}};}
bool visibleRefresh=false,launchFrame=false,memoryPrepared=false,startOver=false;
std::atomic<bool> presented{false};
struct ActivityManager{void requestUpdate(){}} activityManager;
uint32_t refreshMillis(){return 0;}
HELPERS
BODY
void reset(){active=false;acquiring=false;resident=true;parks=restores=launched=launchedResident=0;}
int main(){
  SyncContext state;
  reset(); startOver=true;
  assert(start(nullptr,state) && launched==1);
#if FREEINK_FB_PSRAM
  assert(parks==1 && launchedResident==0);  // Home released before MicroLink allocates.
  restoreLibraryAfterRefresh(); assert(resident && restores==1);
  restoreLibraryAfterRefresh(); assert(restores==1);  // Settles once.
#else
  assert(parks==0 && launchedResident==1);  // C3 parks through NetworkPhase park().
  restoreLibraryAfterRefresh(); assert(restores==0);
#endif
  reset(); startOver=false;  // Quick refresh keeps Home.
  assert(start(nullptr,state) && parks==0 && launchedResident==1);
  reset(); startOver=true; acquiring=true;  // Downloads keep Home.
  assert(start(nullptr,state) && parks==0);
  reset(); startOver=true; admission.answer=AdmissionResult::Busy;  // Not admitted: nothing parked.
  assert(!start(nullptr,state) && parks==0);
}
'''.replace('HELPERS', source[h:h_end]).replace('BODY', source[a:b])
with tempfile.TemporaryDirectory(prefix='refresh-park-') as d:
    d = Path(d)
    (d/'test.cpp').write_text(code)
    for psram in ('1', '0'):
        exe = d/f'test{psram}'
        subprocess.run(['c++', '-std=c++17', f'-DFREEINK_FB_PSRAM={psram}', str(d/'test.cpp'), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
print('PSRAM Full refresh parks Home before the worker and restores it after finish PASS')
