"""Dead TCP PCBs and lwIP's on-demand TCP timer are gone before the lent framebuffer is reclaimed."""
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[3]
code=r'''
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#define ARDUINO_ARCH_ESP32 1
#define FREEINK_FB_PSRAM 0
// SDK seams HalSyncNetwork.h references; only the TCP release runs here.
struct Control {bool begin(){return true;}} Network;
constexpr int WL_CONNECTED=1,WIFI_OFF=0,WIFI_STA=1,AF_INET=2,SOCK_STREAM=1,IPPROTO_TCP=6;
struct Wifi {int status(){return 0;} bool mode(int){return true;} void begin(const char*,const char*){}} WiFi;
unsigned millis(){return 0;} void delay(unsigned){}
void esp_fill_random(void*,size_t){}
int lwip_socket(int,int,int){return 3;} int lwip_close(int){return 0;}
struct mbedtls_sha256_context {};
void mbedtls_sha256_init(mbedtls_sha256_context*){} void mbedtls_sha256_free(mbedtls_sha256_context*){}
int mbedtls_sha256_starts(mbedtls_sha256_context*,int){return 0;}
int mbedtls_sha256_update(mbedtls_sha256_context*,const uint8_t*,size_t){return 0;}
int mbedtls_sha256_finish(mbedtls_sha256_context*,uint8_t*){return 0;}
void sys_timeouts_init(){} void sys_timeouts_deinit(){}

// Toy first-fit heap of unit cells: small allocations take the lowest free cell.
constexpr int kCells=100, kFrame=20, kFrameEnd=80;
bool used[kCells]{};
int take(){for(int i=0;i<kCells;++i) if(!used[i]){used[i]=true;return i;} return -1;}
bool extentWhole(){for(int i=kFrame;i<kFrameEnd;++i) if(used[i]) return false;return true;}
bool locked=false;
#define LOCK_TCPIP_CORE() do { assert(!locked); locked=true; } while(0)
#define UNLOCK_TCPIP_CORE() do { assert(locked); locked=false; } while(0)
// lwIP TCP: PCBs are heap cells on two lists; the on-demand timer holds one
// sys_timeo cell and re-arms (a fresh cell) while either list is non-empty.
constexpr uint32_t TCP_TMR_INTERVAL=250;
struct tcp_pcb {int cell; tcp_pcb* next;};
tcp_pcb *tcp_active_pcbs=nullptr,*tcp_tw_pcbs=nullptr;
uint32_t now=1000, timerDue=0; int timerCell=-1;
uint32_t sys_now(){return now;}
void armTimer(){timerCell=take();timerDue=now+TCP_TMR_INTERVAL;}
tcp_pcb* reg(tcp_pcb*& list,int cell){auto p=new tcp_pcb{cell,list};list=p;if(timerCell<0)armTimer();return p;}
void tcp_abort(tcp_pcb* pcb){
 assert(locked);
 for(auto list:{&tcp_active_pcbs,&tcp_tw_pcbs}) for(auto at=list;*at;at=&(*at)->next) if(*at==pcb){*at=pcb->next;used[pcb->cell]=false;delete pcb;return;}
 assert(false);
}
unsigned checks=0;
void sys_check_timeouts(){
 assert(locked);++checks;
 if(timerCell<0||static_cast<int32_t>(now-timerDue)<0) return;
 used[timerCell]=false;timerCell=-1;
 if(tcp_active_pcbs||tcp_tw_pcbs) armTimer();
}
#include "HalSyncNetwork.h"
int main(){
 for(int i=0;i<kFrameEnd;++i) used[i]=true;  // low owners + framebuffer
 for(int i=kFrame;i<kFrameEnd;++i) used[i]=false;  // framebuffer lent
 // The session's connections and the timer's latest cell landed in the extent.
 reg(tcp_tw_pcbs,take()); reg(tcp_active_pcbs,take());
 used[timerCell]=false; armTimer();
 assert(!extentWhole());
 // Wi-Fi OFF: PCBs go at once, the timer's cell stays until it is due.
 now+=10;
 assert(!HalSyncNetwork::releaseTcp());
 assert(!locked&&!tcp_tw_pcbs&&!tcp_active_pcbs&&timerCell>=0&&!extentWhole());
 now+=TCP_TMR_INTERVAL-1;
 assert(!HalSyncNetwork::releaseTcp()&&!locked&&timerCell>=0);
 now+=1;
 assert(HalSyncNetwork::releaseTcp());
 assert(!locked&&timerCell<0&&extentWhole());
 // A PCB registered after the abort re-arms the timer: the next poll starts over.
 reg(tcp_active_pcbs,take());
 assert(!HalSyncNetwork::releaseTcp()&&!tcp_active_pcbs);
 reg(tcp_tw_pcbs,take());
 now+=TCP_TMR_INTERVAL;
 assert(!HalSyncNetwork::releaseTcp()&&!locked);
 assert(!HalSyncNetwork::releaseTcp()&&!tcp_tw_pcbs);
 now+=TCP_TMR_INTERVAL;
 assert(HalSyncNetwork::releaseTcp()&&timerCell<0&&extentWhole()&&!locked);
 // Nothing left: still waits out one interval for a timer it cannot see.
 assert(!HalSyncNetwork::releaseTcp());
 now+=TCP_TMR_INTERVAL;
 assert(HalSyncNetwork::releaseTcp());
}
'''
with tempfile.TemporaryDirectory(prefix='network-tcp-release-') as temporary:
    path=Path(temporary)
    for name in ('Network.h','WiFi.h','esp_random.h','lwip/priv/tcp_priv.h','lwip/sockets.h','lwip/tcp.h','lwip/tcpip.h','lwip/timeouts.h','mbedtls/sha256.h'):
        target=path/name
        target.parent.mkdir(parents=True,exist_ok=True)
        target.write_text('#pragma once\n')
    (path/'test.cpp').write_text(code)
    subprocess.run(['c++','-std=c++20','-I'+str(path),'-I'+str(root/'lib/hal'),str(path/'test.cpp'),'-o',str(path/'test')],check=True)
    subprocess.run([str(path/'test')],check=True)
network=(root/'src/booksync/system/NetworkPhase.cpp').read_text()
stop=network[network.index('bool stop('):network.index('}  // namespace\n',network.index('bool stop('))]
# Wi-Fi OFF first; the TCP release decides whether stop is done.
assert stop.index('WiFi.mode(WIFI_OFF)') < stop.index('return HalSyncNetwork::releaseTcp();')
print('dead TCP PCBs and the on-demand TCP timer released before the framebuffer reclaim PASS')
