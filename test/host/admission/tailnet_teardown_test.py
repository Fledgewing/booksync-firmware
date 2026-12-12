"""Exercise production reconcile on full S3 and lite C3, including failed stop."""

from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[3]
source = (
    Path(sys.argv[1]) if len(sys.argv) > 1 else root / "tailnet/shim/Tailnet.cpp"
).read_text()
start = source.index("void reconcile() {")
end = source.index("\nvoid workerTask(", start)
body = source[start:end]
for lite in (0, 1):
    code = (
        f"#define CONFIG_ML_LITE {lite}\n"
        + r"""
#include <atomic>
#include <cassert>
#include <cstdint>
bool permit=true, enabled=true, s_wifi_up=true, s_running=false, canStop=true;
std::atomic<bool> s_permit{true}, s_low_memory{false}, s_unparked{false};
int context, starts=0,stops=0,destroyed=0,unparked=0;
void* s_ml=nullptr;
bool tailnet_service_permitted(){return permit;}
bool tailnet_service_tunnel_wanted(){return permit;}
bool loadEnabled(){return enabled;}
void startMl(){++starts;s_running=true;s_ml=&context;}
void stopMl(){++stops;if(canStop)s_running=false;}
void microlink_destroy(void* p){assert(p && !s_running);++destroyed;}
uint32_t serverIp(){return 0;}
void microlink_cached_start_peer(void*,uint32_t,bool){}
void unpark(){++unparked;}
void (*tailnet_display_unpark)()=unpark;
"""
        + body
        + r"""
int main(){
 reconcile();assert(starts==1 && s_running && s_ml && !destroyed);
 s_wifi_up=false;canStop=false;reconcile();
 assert(stops==1 && s_running && s_ml && !destroyed); // Never free under live tasks.
 canStop=true;reconcile();
 assert(stops==2 && !s_running && !s_ml && destroyed==1); // Lazy worker may exit.
 s_wifi_up=true;reconcile();assert(starts==2 && s_running);
 permit=false;reconcile();assert(!s_running && !s_ml && destroyed==2);
 reconcile();assert(destroyed==2); // Repeated drains are idempotent.
}
"""
    )
    with tempfile.TemporaryDirectory(prefix="emu012-tailnet-stop-") as directory:
        p = Path(directory)
        (p / "test.cpp").write_text(code)
        subprocess.run(
            ["c++", "-std=c++20", str(p / "test.cpp"), "-o", str(p / "test")],
            check=True,
        )
        subprocess.run([str(p / "test")], check=True)
print(
    "Production full/lite teardown releases stopped contexts and retains live ones: PASS"
)
