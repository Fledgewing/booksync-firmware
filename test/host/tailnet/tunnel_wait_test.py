"""Execute the production WireGuard wait with a virtual clock and no network."""
from pathlib import Path
import subprocess,tempfile,sys
root=Path(__file__).resolve().parents[3]
source=Path(sys.argv[1]).read_text() if len(sys.argv)>1 else (root/'tailnet/shim/Tailnet.cpp').read_text()
a=source.index('constexpr uint32_t PeerProofMs')
b=source.index('\n}',source.index('static bool bringUpTunnel(uint32_t ip, uint32_t timeout_ms) {'))+2
code=r'''
#include <cassert>
#include <cstdint>
#include <algorithm>
#include "TailnetSessionWindow.h"
uint32_t now=0, handshakeAt=18000, cancelAt=UINT32_MAX; unsigned requests=0;
bool permitted=true; void* s_ml=reinterpret_cast<void*>(1);
uint32_t xTaskGetTickCount() { return now; }
#define pdTICKS_TO_MS(x) (x)
#define pdMS_TO_TICKS(x) (x)
#define TLOGW(...) ((void)0)
#define IP_ARGS(x) 0,0,0,0
void vTaskDelay(uint32_t ms) { now+=ms; if(now>=cancelAt) permitted=false; }
bool tailnet_service_wait_permitted() { return permitted; }
bool tailnet_ml_tunnel_up(void*,uint32_t) { return now>=handshakeAt; }
void tailnet_ml_request_handshake(void*,uint32_t) { ++requests; }
uint32_t tailnet_ml_peer_quiet_ms(void*,uint32_t) { return 0; }
void tailnet_ml_reprove_session(void*,uint32_t) { assert(false); }
uint32_t sessionLeft() { return tailnet::remaining(0,now); }
'''+source[a:b]+r'''
int main() {
 assert(bringUpTunnel(1,30000)); assert(now==18000); // formerly cut off at 15 seconds
 assert(requests>=7);
 now=0; requests=0; handshakeAt=31000;
 assert(!bringUpTunnel(1,30000)); assert(now==30000);
 now=12000; requests=0; handshakeAt=37000;
 assert(!bringUpTunnel(1,30000)); assert(now==30000); // no new window after control/DNS
 now=0; requests=0; cancelAt=1000; permitted=true;
 assert(!bringUpTunnel(1,30000)); assert(now<=1000);
 now=0; requests=0; cancelAt=UINT32_MAX; permitted=true;
 assert(!bringUpTunnel(1,0)); assert(now==0 && requests==0);
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'test.cpp').write_text(code)
 subprocess.run(['c++','-std=c++17','-I'+str(root/'tailnet/shim'),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
print('Production tunnel wait: late handshake, one deadline, cancellation and zero-wait rejection PASS')
