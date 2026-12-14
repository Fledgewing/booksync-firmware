"""Execute the shipping launch policy with a memory-refused F11 lease."""
from pathlib import Path
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[3]
source = Path(sys.argv[1]).read_text() if len(sys.argv) > 1 else (root/'src/booksync/system/LibrarySync.cpp').read_text()
a = source.index('bool start(void*, const SyncContext& state) {')
b = source.index('\nvoid cancel(void*)', a)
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
  AdmissionResult answer=AdmissionResult::Memory;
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
std::atomic<bool> canceled{true};
SyncStatus status=SyncStatus::Idle;
SyncWorkResult result=SyncWorkResult::Unavailable;
void run(void*){}
unsigned factResets=0;
void resetAttemptFacts(){++factResets;}  // Each accepted attempt starts with clean failure facts.
unsigned launched=0;
bool startNetworkWorker(void(*)(void*),void*){++launched;return true;}
void parkLibraryForRefresh(){}  // Covered by refresh_library_park_test.py.
struct RefreshView {int percent=0;};
enum class RefreshStep {Inventory,Preparing};
struct Progress {RefreshView read(){return {};} template<class T>void publish(T){} };
struct ProgressStub {RefreshView read(){return {};} void publish(std::initializer_list<int>){} };
struct TestProgress {void reset(){}void seed(uint8_t){}RefreshView read(){return {};} struct View{RefreshStep phase;int done,total,eta,percent;bool running;};void publish(View){} } progress;
bool attemptPrepared=false;
namespace storage{struct RefreshControl{enum{Full=128};static uint32_t flags(){return 0;}inline static uint32_t highWater=0;static bool beginProgress(){return true;}};}
bool visibleRefresh=false,launchFrame=false,memoryPrepared=false,startOver=false;
std::atomic<bool> presented{false};
struct ActivityManager{void requestUpdate(){}} activityManager;
uint32_t refreshMillis(){return 0;}
BODY
int main(){
  SyncContext state;
  assert(start(nullptr,state)); // Accepted terminal pause, not a retryable deferral.
  assert(result==SyncWorkResult::Memory && active && !canceled && !launched && factResets==1);
  assert(request.owner==state.owner && status==SyncStatus::Running);
  active=false; acquiring=true; // Acquisition keeps its existing owner contract.
  assert(!start(nullptr,state) && !launched);
  acquiring=false; admission.answer=AdmissionResult::Busy;
  assert(!start(nullptr,state) && !launched);
  admission.answer=AdmissionResult::Admitted;
  assert(start(nullptr,state) && launched==1 && factResets==2);
  active=false;tls.reset();catalog.reset();attemptPrepared=false;
  admission.answer=AdmissionResult::Memory;visibleRefresh=true;presented=true;launchFrame=true;
  assert(!start(nullptr,state)&&!presented&&!launchFrame); // A new visible refresh cannot reuse its old complete frame.
  presented=true;assert(!start(nullptr,state)&&!presented&&launchFrame);
  presented=true;assert(start(nullptr,state)&&result==SyncWorkResult::Memory&&launched==1);
}
'''.replace('BODY', source[a:b])
with tempfile.TemporaryDirectory(prefix='refresh-admission-') as d:
    p = Path(d)
    (p/'test.cpp').write_text(code)
    subprocess.run(['c++','-std=c++17',str(p/'test.cpp'),'-o',str(p/'test')],check=True)
    subprocess.run([str(p/'test')],check=True)
print('Production sync launch: memory pauses once, Busy defers, no premature worker PASS')
