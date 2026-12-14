"""Authenticated inbound UDP must not bypass Tailscale's direct-path proof."""

import runpy
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[3]
source = root / "tailnet/third_party/microlink/components/microlink/components/wireguard_lwip/src/wireguardif.c"
api = runpy.run_path(str(root / "tailnet/recovery_sources.py"))
method = runpy.run_path(str(root / "tailnet/path_sources.py"))["method"]
prefix = r"""
#include <cassert>
using u16_t=unsigned short;
#define WG_DEBUG(...) ((void)0)
struct ip_addr_t {unsigned addr=0;};
bool ip_addr_isany(const ip_addr_t* ip){return !ip->addr;}
bool ip_addr_cmp(const ip_addr_t* a,const ip_addr_t* b){return a->addr==b->addr;}
bool wg_endpoint_usable(const ip_addr_t* ip){return ip->addr!=99;}
struct wireguard_peer {ip_addr_t ip,connect_ip;u16_t port=0,connect_port=0;unsigned counter=42;};
"""
checks = r"""
int main(){
 wireguard_peer p;ip_addr_t inbound{77};
 // A direct authenticated handshake can arrive on a one-way NAT path.
 // Until discovery proves the return trip, keep our working relay route.
 update_peer_addr(&p,&inbound,9);assert(!p.ip.addr && !p.port);
 // DISCO records the validated endpoint before selecting/roaming it.
 p.connect_ip=inbound;p.connect_port=9;
 update_peer_addr(&p,&inbound,9);assert(p.ip.addr==77 && p.port==9);
 // An unproved address or port cannot replace that working route.
 ip_addr_t other{88};update_peer_addr(&p,&other,9);assert(p.ip.addr==77);
 update_peer_addr(&p,&inbound,10);assert(p.port==9);
 // A later discovery round trip still permits legitimate endpoint movement.
 p.connect_ip=other;p.connect_port=10;update_peer_addr(&p,&other,10);
 assert(p.ip.addr==88 && p.port==10 && p.counter==42);
 ip_addr_t relay{};update_peer_addr(&p,&relay,0);assert(p.ip.addr==88);
 ip_addr_t unusable{99};p.connect_ip=unusable;p.connect_port=11;
 update_peer_addr(&p,&unusable,11);assert(p.ip.addr==88);
 // Clearing failed direct trust also prevents a stray packet undoing fallback.
 p.ip={};p.port=0;p.connect_ip={};p.connect_port=0;
 update_peer_addr(&p,&other,10);assert(!p.ip.addr && !p.port);
}
"""
with tempfile.TemporaryDirectory(prefix="emu012-endpoint-trust-") as temporary:
    folder = Path(temporary)
    updated = api["prepare"](source, folder / "wireguardif.c").read_text()
    for label, text in (("before", source.read_text()), ("after", updated)):
        cpp, executable = folder / (label + ".cpp"), folder / label
        cpp.write_text(prefix + method(text, "static void update_peer_addr(") + checks)
        subprocess.run(["c++", "-std=c++20", str(cpp), "-o", str(executable)], check=True)
        result = subprocess.run([str(executable)], capture_output=True, check=False)
        assert (result.returncode == 0) == (label == "after")
print("Endpoint trust: before fails; unproved UDP, validated direct roaming, relay and fallback PASS")
