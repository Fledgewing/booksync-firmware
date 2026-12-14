"""lwIP cyclic timers that moved into the lent framebuffer extent are re-homed around the reclaim."""
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[3]
code=r'''
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>
#define ARDUINO_ARCH_ESP32 1
#define FREEINK_FB_PSRAM 0
// SDK seams HalSyncNetwork.h references; only the timer boundary runs here.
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

// Toy first-fit heap of unit cells: small allocations take the lowest free cell.
constexpr int kCells=100, kFrame=20, kFrameEnd=80, kTimers=3;
bool used[kCells]{};
int take(){for(int i=0;i<kCells;++i) if(!used[i]){used[i]=true;return i;} return -1;}
std::vector<int> timers;
bool locked=false, armed=true;
unsigned lockCount=0;
#define LOCK_TCPIP_CORE() do { assert(!locked); locked=true; ++lockCount; } while(0)
#define UNLOCK_TCPIP_CORE() do { assert(locked); locked=false; } while(0)
// lwIP: deinit frees every cyclic sys_timeo, init allocates them afresh.
void sys_timeouts_deinit(){assert(locked&&armed);for(int t:timers) used[t]=false;timers.clear();armed=false;}
void sys_timeouts_init(){assert(locked&&!armed);for(int i=0;i<kTimers;++i) timers.push_back(take());armed=true;}
// One cyclic period: free the expired timeout, then allocate its successor.
void tick(size_t i){used[timers[i]]=false;timers[i]=take();}
bool extentWhole(){for(int i=kFrame;i<kFrameEnd;++i) if(used[i]) return false;return true;}
struct tcp_pcb; tcp_pcb *tcp_active_pcbs=nullptr,*tcp_tw_pcbs=nullptr; void tcp_abort(tcp_pcb*){}
constexpr uint32_t TCP_TMR_INTERVAL=250; uint32_t sys_now(){return 0;} void sys_check_timeouts(){}
#include "HalSyncNetwork.h"
int main(){
 for(int i=0;i<kFrameEnd;++i) used[i]=true;  // low owners + framebuffer
 for(int i=0;i<kTimers;++i) timers.push_back(take());
 for(int i=kFrame;i<kFrameEnd;++i) used[i]=false;  // framebuffer lent
 // Network work fills the lower hole; one timer's freed cell is taken by
 // another owner during its handler, so its successor lands in the extent.
 const int stolen=timers[1];
 used[stolen]=false; used[stolen]=true; timers[1]=take();
 assert(timers[1]>=kFrame&&timers[1]<kFrameEnd&&!extentWhole());
 tick(0); tick(2);
 bool sawWhole=false;
 const bool restored=HalSyncNetwork::reclaimOutsideTimers([&]{
   assert(locked&&!armed);
   sawWhole=extentWhole();
   if(!sawWhole) return false;
   for(int i=kFrame;i<kFrameEnd;++i) used[i]=true;  // frame placed back whole
   return true;
 });
 assert(restored&&sawWhole&&!locked&&armed&&lockCount==1);
 assert(timers.size()==kTimers);
 for(int t:timers) assert(t>=kFrameEnd);
 // A deferred reclaim still re-arms every timer and releases the lock.
 for(int i=kFrame;i<kFrameEnd;++i) used[i]=false;
 assert(!HalSyncNetwork::reclaimOutsideTimers([]{return false;}));
 assert(!locked&&armed&&timers.size()==kTimers&&lockCount==2);
}
'''
with tempfile.TemporaryDirectory(prefix='network-timer-rehome-') as temporary:
    path=Path(temporary)
    for name in ('Network.h','WiFi.h','esp_random.h','lwip/priv/tcp_priv.h','lwip/sockets.h','lwip/tcp.h','lwip/tcpip.h','lwip/timeouts.h','mbedtls/sha256.h'):
        target=path/name
        target.parent.mkdir(parents=True,exist_ok=True)
        target.write_text('#pragma once\n')
    (path/'test.cpp').write_text(code)
    subprocess.run(['c++','-std=c++20','-I'+str(path),'-I'+str(root/'lib/hal'),str(path/'test.cpp'),'-o',str(path/'test')],check=True)
    subprocess.run([str(path/'test')],check=True)
network=(root/'src/booksync/system/NetworkPhase.cpp').read_text()
restore=network[network.index('bool restore('):network.index('bool stop(')]
# The lent frame is reclaimed only through the timer boundary.
assert 'HalSyncNetwork::reclaimOutsideTimers(reclaim)' in restore
assert restore.index('display.restoreNetworkBuffers(') < restore.index('HalSyncNetwork::reclaimOutsideTimers(reclaim)')
assert restore.count('display.restoreNetworkBuffers(')==1
print('lwIP cyclic timers released during the framebuffer reclaim and re-armed outside it PASS')
