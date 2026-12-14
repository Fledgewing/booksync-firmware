"""Compile pinned path/roam methods and explicit handshake API before/after."""

import runpy
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[3]
base = root / "tailnet/third_party/microlink/components/microlink"
api = runpy.run_path(str(root / "tailnet/path_sources.py"))
original = (base / "src/ml_wg_mgr.c").read_text()
wire = (base / "components/wireguard_lwip/src/wireguardif.c").read_text()


def expiry(text):
    start = text.index("        if (p->has_direct_path && now > p->trust_until_ms) {")
    end = text.index("{", start) + 1
    depth = 1
    while depth:
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end]


prefix = r"""
#include <cassert>
#include <cstddef>
#include <cstdint>
using u8_t=unsigned char; using u16_t=unsigned short; using err_t=int; using esp_err_t=int;
constexpr int ERR_OK=0,ERR_ARG=-1,ESP_OK=0,ESP_ERR_INVALID_STATE=-2,ESP_ERR_NOT_FOUND=-3;
constexpr unsigned REKEY_ATTEMPT_TIME=90,WIREGUARD_MAX_PEERS=1;
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGD(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
struct ip_addr_t { unsigned addr; };
#define IPADDR4_INIT(n) {n}
#define IPADDR_TYPE_V4 0
#define IP_SET_TYPE_VAL(ip,type) ((void)0)
#define IP_IS_V4(ip) true
ip_addr_t* ip_2_ip4(ip_addr_t* ip){return ip;}
void ip4_addr_set_u32(ip_addr_t* ip,unsigned n){ip->addr=n;}
unsigned ip4_addr_get_u32(const ip_addr_t* ip){return ip->addr;}
unsigned htonl(unsigned n){return n;}
bool ip_addr_isany(const ip_addr_t* ip){return !ip->addr;}
bool wg_endpoint_usable(const ip_addr_t*){return true;}
struct wireguard_peer {
 bool valid=true,active=false,send_handshake=false;
 unsigned handshake_attempts=4,sending_counter=42,last_initiation_tx=123;
 ip_addr_t ip{77},connect_ip{77}; u16_t port=9,connect_port=9;
} peer;
struct wireguard_device { wireguard_peer peers[1]; } device;
struct netif { void* state=&device; } interface;
struct ml_peer_t {
 int wg_peer_index=0; unsigned best_ip=88; u16_t best_port=10;
 uint64_t last_hs_kick_ms=0,trust_until_ms=10; bool has_direct_path=true;
};
struct microlink_t { void* wg_netif=&interface; ml_peer_t peers[1]; } ml;
bool up=false; unsigned directHandshakes=0,relayHandshakes=0,probes=0,locks=0;
int wireguardif_lookup_peer(netif*,u8_t,wireguard_peer** out){*out=&peer;return ERR_OK;}
void wg_state_lock(){++locks;} void wg_state_unlock(){--locks;}
int wireguardif_peer_is_up(netif*,u8_t,ip_addr_t* ip,u16_t* port){
 if(!up)return -1; if(ip)*ip=peer.ip;if(port)*port=peer.port;return 0;
}
int wireguardif_update_endpoint(netif*,u8_t,const ip_addr_t* ip,u16_t port){peer.connect_ip=*ip;peer.connect_port=port;return 0;}
void wireguardif_connect(netif*,u8_t){++directHandshakes;}
void wireguardif_connect_derp(netif*,u8_t){++relayHandshakes;}
bool ml_at_socket_is_ready(){return false;}
void disco_ping_round(microlink_t*,int,bool){++probes;}
int find_peer_by_ip(microlink_t*,unsigned){return 0;}
"""
checks = r"""
int main(){
 // Discovery only stores an endpoint. It must not establish unrelated sessions.
 disco_apply_direct_path(&ml,&ml.peers[0],true,20);
 assert(!directHandshakes && !relayHandshakes && peer.connect_ip.addr==88);
 // An explicit request still establishes a session through both supported paths.
 assert(wg_mgr_trigger_handshake(&ml,1)==ESP_OK);
 assert(directHandshakes==1 && relayHandshakes==1);
 directHandshakes=relayHandshakes=0;up=true;peer.active=true;
 // A valid session changes route without losing keys/counters or restarting crypto.
 expire(&ml,&ml.peers[0],20);
 assert(!ml.peers[0].has_direct_path && !directHandshakes && !relayHandshakes);
 assert(!peer.ip.addr && !peer.connect_ip.addr && !peer.port && !peer.connect_port);
 assert(peer.active && !peer.send_handshake && peer.handshake_attempts==4);
 assert(peer.sending_counter==42 && peer.last_initiation_tx==123 && !locks && probes==1);
 disco_apply_direct_path(&ml,&ml.peers[0],true,30);
 assert(peer.ip.addr==88 && peer.connect_ip.addr==88 && !directHandshakes && !relayHandshakes);
 assert(peer.sending_counter==42);
}
"""
with tempfile.TemporaryDirectory(prefix="emu012-path-roam-") as temporary:
    folder = Path(temporary)
    updated = api["prepare"](
        base / "src/ml_wg_mgr.c", folder / "ml_wg_mgr.c"
    ).read_text()
    for label, source in (("before", original), ("after", updated)):
        code = prefix + api["method"](wire, "err_t wireguardif_set_endpoint(") + "\n"
        code += api["method"](source, "static void disco_apply_direct_path(") + "\n"
        code += (
            "void expire(microlink_t* ml,ml_peer_t* p,uint64_t now){bool peer_allowed=true;int i=0;\n"
            + expiry(source)
            + "}\n"
        )
        code += api["method"](
            source,
            "static esp_err_t wg_mgr_trigger_handshake(microlink_t *ml, uint32_t dest_vpn_ip) {",
        )
        code += checks
        cpp, exe = folder / (label + ".cpp"), folder / label
        cpp.write_text(code)
        subprocess.run(["c++", "-std=c++20", str(cpp), "-o", str(exe)], check=True)
        result = subprocess.run([str(exe)], capture_output=True, check=False)
        assert (result.returncode == 0) == (label == "after")
print(
    "Production discovery/route changes preserve sessions; explicit dual-path handshakes retained; old source rejected: PASS"
)
