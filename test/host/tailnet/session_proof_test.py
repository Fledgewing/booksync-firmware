"""A session that is up by our clock but unproven gets a new handshake before the SYN.

Runs the production tunnel wait (Tailnet.cpp) against a virtual clock and a peer
that silently dropped our keypair, then the patched WireGuard proof helpers
(recovery_sources.py) on the pinned peer state. Optional argv[1]: another
Tailnet.cpp (used to show the wait fails on the base revision).
"""
import runpy
import subprocess
import sys
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[3]
source = Path(sys.argv[1]).read_text() if len(sys.argv) > 1 else (root / "tailnet/shim/Tailnet.cpp").read_text()
method = runpy.run_path(str(root / "tailnet/path_sources.py"))["method"]
# Everything between rememberServer() and the end of bringUpTunnel(): the wait
# and whatever readiness test it uses.
remember = source.index("static void rememberServer(uint32_t ip) {")
a = source.index("\n}\n", remember) + 3
b = source.index("\n}\n", source.index("static bool bringUpTunnel(uint32_t ip, uint32_t timeout_ms) {")) + 3
shim = r'''
#include <cassert>
#include <cstdint>
#include "TailnetSessionWindow.h"
// The peer: our keypair is valid by our clock (tunnel up) but the peer last
// proved it at `proofAt`. A reprove makes it answer `rtt` ms later.
uint32_t now = 0, proofAt = 0, rtt = 300, answerAt = UINT32_MAX, cancelAt = UINT32_MAX;
unsigned reproves = 0, requests = 0;
bool permitted = true, answers = true;
void* s_ml = reinterpret_cast<void*>(1);
uint32_t xTaskGetTickCount() { return now; }
#define pdTICKS_TO_MS(x) (x)
#define pdMS_TO_TICKS(x) (x)
#define TLOGW(...) ((void)0)
#define IP_ARGS(x) 0, 0, 0, 0
void vTaskDelay(uint32_t ms) {
  now += ms;
  if (now >= answerAt) { proofAt = answerAt; answerAt = UINT32_MAX; }
  if (now >= cancelAt) permitted = false;
}
bool tailnet_service_wait_permitted() { return permitted; }
bool tailnet_ml_tunnel_up(void*, uint32_t) { return true; }
uint32_t tailnet_ml_peer_quiet_ms(void*, uint32_t) { return now - proofAt; }
void tailnet_ml_reprove_session(void*, uint32_t) {
  ++reproves;
  if (answers && answerAt == UINT32_MAX) answerAt = now + rtt;
}
void tailnet_ml_request_handshake(void*, uint32_t) { ++requests; }  // wg_mgr: no-op while up
uint32_t sessionLeft() { return tailnet::remaining(0, now); }
''' + source[a:b] + r'''
int main() {
  // The emulator failure: last proof 18 s before the next request. The SYN
  // must wait for the peer to answer a new handshake, not go out at once.
  now = 18000; proofAt = 0;
  assert(bringUpTunnel(1, 30000));
  assert(reproves == 1 && requests == 0);
  assert(now - proofAt <= 1000 && now >= 18300);
  // A session the peer proved recently is used at once, no handshake.
  now = 25000; proofAt = 20000; reproves = 0;
  assert(bringUpTunnel(1, 30000) && now == 25000 && reproves == 0);
  // A peer that never answers: bounded by the existing session window,
  // reasking at the existing 2.5 s cadence.
  now = 0; proofAt = 0; now = 12000; answers = false; reproves = 0;
  assert(!bringUpTunnel(1, 30000) && now == 30000 && reproves >= 7);
  // Cancellation still ends the wait at once.
  now = 12000; proofAt = 0; cancelAt = 13000; reproves = 0;
  assert(!bringUpTunnel(1, 30000) && now <= 13000);
}
'''
wg = r'''
#include <cassert>
#include <cstdint>
uint32_t clock_now = 0;
uint32_t wireguard_sys_now() { return clock_now; }
struct pair { bool valid = false; uint32_t keypair_millis = 0, last_tx = 0; };
struct wireguard_peer { uint32_t last_rx = 0; bool send_handshake = false; pair curr_keypair, prev_keypair, next_keypair; };
'''
checks = r'''
int main() {
  wireguard_peer p;
  assert(tailnet_peer_quiet(&p, 5000) == UINT32_MAX);  // no session, no proof
  p.prev_keypair = {true, 4000};
  assert(tailnet_peer_quiet(&p, 5000) == UINT32_MAX);  // the peer may have dropped prev
  p.curr_keypair = {true, 1000};
  assert(tailnet_peer_quiet(&p, 5000) == 4000);        // a handshake proves it
  p.last_rx = 3000;
  assert(tailnet_peer_quiet(&p, 5000) == 2000);        // so does authenticated data
  p.next_keypair = {true, 4500};
  assert(tailnet_peer_quiet(&p, 5000) == 500);         // an initiation from the peer
  p.next_keypair.valid = false; p.curr_keypair.valid = false;
  assert(tailnet_peer_quiet(&p, 5000) == 2000);
  p = {}; p.last_rx = 0xfffff000u;
  assert(tailnet_peer_quiet(&p, 0x1000u) == 0x2000u);  // tick wrap
  // Reprove asks for a handshake and arms the unanswered timer once, so a
  // silent direct path still reverts to the relay after 15 s.
  p = {}; p.curr_keypair = {true, 1000}; clock_now = 7000;
  tailnet_peer_reprove(&p);
  assert(p.send_handshake && p.curr_keypair.last_tx == 7000);
  clock_now = 9000; tailnet_peer_reprove(&p);
  assert(p.curr_keypair.last_tx == 7000);
  p = {}; clock_now = 0; tailnet_peer_reprove(&p);
  assert(p.curr_keypair.last_tx == 1);
}
'''
with tempfile.TemporaryDirectory(prefix="session-proof-") as temporary:
    folder = Path(temporary)
    vendor = root / "tailnet/third_party/microlink/components/microlink/components/wireguard_lwip/src"
    patched = runpy.run_path(str(root / "tailnet/recovery_sources.py"))["prepare"](
        vendor / "wireguardif.c", folder / "wireguardif.c").read_text()
    wg += method(patched, "static uint32_t tailnet_peer_quiet(") + method(patched, "static void tailnet_peer_reprove(")
    for name, code, includes in (("shim", shim, ["-I" + str(root / "tailnet/shim")]), ("wg", wg + checks, [])):
        (folder / (name + ".cpp")).write_text(code)
        subprocess.run(["c++", "-std=c++17", *includes, str(folder / (name + ".cpp")), "-o", str(folder / name)], check=True)
        subprocess.run([str(folder / name)], check=True)
print("Unproven WireGuard session: new handshake before the SYN, proof sources, bounded wait and cancellation PASS")
