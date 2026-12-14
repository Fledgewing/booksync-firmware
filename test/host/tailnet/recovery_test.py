"""Compile pinned recovery decisions and real lock-contained timer mutations."""

import runpy
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[3]
vendor = root / "tailnet/third_party/microlink/components/microlink/components/wireguard_lwip/src"
api = runpy.run_path(str(root / "tailnet/recovery_sources.py"))
method = runpy.run_path(str(root / "tailnet/path_sources.py"))["method"]
original = (vendor / "wireguardif.c").read_text()
prefix = r"""
#include <cassert>
#include <cstdint>
constexpr unsigned REKEY_TIMEOUT=5, KEEPALIVE_TIMEOUT=10, REJECT_AFTER_TIME=180, MAX_TIMER_HANDSHAKES=18;
unsigned now=0, events=0;
uint32_t wireguard_sys_now(){return now;}
void tailnet_public_event(unsigned code){assert(code==15 || code==16);if(code==15)++events;}
struct ip_addr_t {unsigned addr=0;};
bool ip_addr_isany(const ip_addr_t* ip){return !ip->addr;}
void ip_addr_set_any(bool,ip_addr_t* ip){ip->addr=0;}
struct pair { bool valid=true,initiator=true; unsigned last_tx=0,keypair_millis=0; };
struct wireguard_peer {
 bool send_handshake=false,active=true; unsigned last_initiation_tx=0,handshake_attempts=0,keepalive_interval=25;
 pair curr_keypair,prev_keypair,next_keypair;
 ip_addr_t ip{77},connect_ip{77}; unsigned port=9,connect_port=9;
};
"""
checks = r"""
int main(){
 wireguard_peer p; now=1000; arm(&p, 100);
 assert(p.curr_keypair.last_tx==1000);
 now=14999;arm(&p,100);assert(p.curr_keypair.last_tx==1000);
 now=15999;assert(!should_send_initiation(&p));
 now=16000;assert(should_send_initiation(&p) && events==1 && p.send_handshake);
 assert(!p.curr_keypair.last_tx);
 assert(!p.ip.addr && !p.connect_ip.addr && !p.port && !p.connect_port);
 // Authenticated inbound data and keepalives cancel outstanding recovery.
 p={};now=20000;arm(&p,100);received(&p);
 now=40000;assert(!should_send_initiation(&p));
 // Empty transport packets do not arm a new-data timer.
 p={};arm(&p,0);now=60000;assert(!should_send_initiation(&p));
 // The existing five-second handshake spacing is preserved.
 p={};now=100000;arm(&p,100);now=116000;p.last_initiation_tx=115000;
 assert(!should_send_initiation(&p));now=120000;assert(should_send_initiation(&p));
 // Unsigned elapsed arithmetic remains correct through tick wrap.
 p={};now=0xfffff000;arm(&p,100);now+=15000;assert(should_send_initiation(&p));
 // Neither invalid-session give-up nor established-session rekey changes.
 p={};p.curr_keypair.valid=false;p.handshake_attempts=MAX_TIMER_HANDSHAKES;
 assert(!should_send_initiation(&p) && !p.active);
 p={};p.send_handshake=true;assert(should_send_initiation(&p));
}
"""
with tempfile.TemporaryDirectory(prefix="emu012-recovery-") as temporary:
    folder = Path(temporary)
    updated = api["prepare"](vendor / "wireguardif.c", folder / "wireguardif.c").read_text()
    # Extract the actual inserted statements, not a parallel timer implementation.
    arm = updated[updated.index("        if (unpadded_len &&") : updated.index("\t\twg_peer_dest_get(peer, &dest);")]
    cancel = updated[updated.index("                        peer->curr_keypair.last_tx = 0;") : updated.index("\n\n\t\t\t\t\t\t// Check to see if we should rekey")]
    common = prefix + method((vendor / "wireguard.c").read_text(), "bool wireguard_expired(")
    common += method(original, "static bool wireguardif_can_send_initiation(")
    common += "void arm(wireguard_peer* peer,unsigned unpadded_len){" + arm + "}\n"
    common += "void received(wireguard_peer* peer){" + cancel + "}\n"
    fallback_start = updated.index("            // Repair a silent direct path")
    fallback_end = updated.index("            tailnet_public_event(15);", fallback_start)
    without_fallback = updated[:fallback_start] + updated[fallback_end:]
    for label, source in (("before", original), ("without-fallback", without_fallback), ("after", updated)):
        cpp, executable = folder / (label + ".cpp"), folder / label
        cpp.write_text(common + method(source, "static bool should_send_initiation(") + checks)
        subprocess.run(["c++", "-std=c++20", str(cpp), "-o", str(executable)], check=True)
        result = subprocess.run([str(executable)], capture_output=True, check=False)
        assert (result.returncode == 0) == (label == "after")
print("Unanswered-data recovery: before fails; production timer, cancellation, spacing, wrap and give-up PASS")
