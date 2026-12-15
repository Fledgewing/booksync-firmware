"""Compile production peer admission against persistent and one-shot control."""

from pathlib import Path
import subprocess, tempfile

root = Path(__file__).resolve().parents[3]
s = (root / "tailnet/shim/Tailnet.cpp").read_text()
start = s.index('extern "C" bool tailnet_ensure_peer(')
end = s.index('\nextern "C" void tailnet_get_diag', start)
method = s[start:end]
code = (
    r"""
#include <cassert>
#include <cstdint>
#include <atomic>
struct ConnectionWait{};
int context; int* s_ml=&context;
std::atomic<uint32_t> s_last_target{0}, s_pin{0}, s_session_started{0};
std::atomic<bool> s_tunnel_ready{false},s_http_prepared{false};
uint32_t tick=0,handshakeAt=0; bool oneShot=false,permit=true;
bool tailnet_service_wait_permitted(){return permit;}
bool microlink_control_oneshot(){return oneShot;}
bool microlink_control_busy(int*){return !oneShot || tick<150;}
void tailnet_start_on_demand(const char*){}
bool tailnet_wait_connected_for(const char*,uint32_t){return permit;}
uint32_t sessionLeft(){unsigned elapsed=tick-s_session_started.load(); return elapsed<30000 ? 30000-elapsed:0;}
unsigned xTaskGetTickCount(){return tick;}
#define pdTICKS_TO_MS(ms) (ms)
#define pdMS_TO_TICKS(ms) (ms)
void vTaskDelay(uint32_t ms){tick+=ms;}
bool peerKnown(uint32_t){return true;}
void rememberServer(uint32_t){}
bool bringUpTunnelOrRefresh(uint32_t,uint32_t left){handshakeAt=tick;return left>0 && permit;}
bool markTried(uint32_t){return true;}
void storePin(uint32_t){}
bool refreshControl(uint32_t,const char*){return true;}
int tailnet_status(){return 1;}
constexpr int TAILNET_CONNECTED=1,REQ_REPIN=2;
void post(int){}
bool tailnet_wait_connected(uint32_t){return true;}
"""
    + method
    + r"""
int main(){
 assert(tailnet_ensure_peer(1,30000)); assert(handshakeAt==0 && tick==0);
 oneShot=true; tick=handshakeAt=0;
 assert(tailnet_ensure_peer(1,30000)); assert(handshakeAt==150);
 // An established connection can need a fresh WireGuard handshake long
 // after initial startup (for example after key expiry or relay reconnect).
 oneShot=false; tick=45000; s_tunnel_ready=true;
 assert(tailnet_ensure_peer(1,30000) && handshakeAt==45000);
 s_tunnel_ready=false; s_session_started=0; tick=90000;
 assert(!tailnet_ensure_peer(1,30000)); // Initial failure still cannot renew its window.
 permit=false; tick=handshakeAt=0;
 assert(!tailnet_ensure_peer(1,30000)); assert(!tick && !handshakeAt);
 // Preflight establishes the peer before HTTP allocation; the first actual
 // TCP connect must not renew that initial setup window.
 permit=true;oneShot=false;tick=0;s_tunnel_ready=false;s_http_prepared=false;s_session_started=0;
 assert(tailnet_prepare_http_peer(1,30000));
 s_tunnel_ready=true;tick=200;
 assert(tailnet_ensure_peer(1,30000) && s_session_started==0 && !s_http_prepared);
 tick=250;
 assert(tailnet_ensure_peer(1,30000) && s_session_started==250); // Later reconnect policy unchanged.
 tick=90000;
 assert(tailnet_prepare_http_peer(1,30000) && s_session_started==90000);
 tick=90050;
 assert(tailnet_ensure_peer(1,30000) && s_session_started==90000);
}
"""
)
with tempfile.TemporaryDirectory(prefix="emu012-control-wait-") as directory:
    p = Path(directory)
    (p / "test.cpp").write_text(code)
    subprocess.run(
        ["c++", "-std=c++20", str(p / "test.cpp"), "-o", str(p / "test")], check=True
    )
    subprocess.run([str(p / "test")], check=True)
print(
    "Production peer admission: persistent control does not consume deadline, one-shot drains, cancel refuses: PASS"
)

# Also exercise the production cached-peer retry budget, not a copied formula.
original = (root / "tailnet/shim/Tailnet.cpp").read_text()
start = original.index("static bool tunnelReady(")
end = original.index('extern "C" bool tailnet_ensure_peer(', start)
retry = original[start:end]
code = (
    r"""
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <vector>
#define TLOGI(...) ((void)0)
int context; int* s_ml=&context;
bool permitted=true,cached=true,oneshot=true,up=false;
unsigned tick=0,refreshes=0; std::vector<unsigned> waits;
std::atomic<uint32_t> s_tunnel_refreshed{0};
std::atomic<bool> s_tunnel_ready{false};
bool tailnet_service_wait_permitted(){return permitted;}
bool tunnelLive(uint32_t){return up;}  // up and proven by the peer
bool microlink_control_oneshot(){return oneshot;}
bool microlink_control_cached(int*){return cached;}
unsigned sessionLeft(){return tick<30000 ? 30000-tick:0;}
bool bringUpTunnel(uint32_t,unsigned ms){waits.push_back(ms);tick+=waits.size()==1?ms:200;return waits.size()>1;}
bool refreshControl(unsigned ms,const char*){assert(ms>=19500);++refreshes;tick+=500;return true;}
"""
    + retry
    + r"""
int main(){
 assert(bringUpTunnelOrRefresh(1,30000));
 assert(s_tunnel_ready.load());
 assert(waits.size()==2 && waits[0]==10000 && waits[1]==19500 && refreshes==1 && tick==10700);
 waits.clear();tick=refreshes=0;s_tunnel_refreshed=0;oneshot=false;cached=false;
 assert(!bringUpTunnelOrRefresh(1,30000) && waits.size()==1 && waits[0]==30000 && !refreshes);
 waits.clear();tick=0;up=true;
 assert(bringUpTunnelOrRefresh(1,30000) && waits.empty());
}
"""
)
with tempfile.TemporaryDirectory(prefix="emu012-cached-peer-") as directory:
    p = Path(directory)
    (p / "test.cpp").write_text(code)
    subprocess.run(
        ["c++", "-std=c++20", str(p / "test.cpp"), "-o", str(p / "test")], check=True
    )
    subprocess.run([str(p / "test")], check=True)
print(
    "Production cached tunnel reserves time for map refresh and retry within the same deadline: PASS"
)
