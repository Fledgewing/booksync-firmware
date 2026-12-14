"""Compile the physical control warm-up with SDK seams and a DMA-input oracle."""
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[3]
code=r'''
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#define ARDUINO_ARCH_ESP32 1
#define FREEINK_FB_PSRAM 0
bool control=true, socketOk=true, hashOk=true, dma=false;
bool startOk=true, stopOk=true;
unsigned radio=0, sockets=0, closes=0, freed=0, starts=0, stops=0;
struct Control {bool begin(){return control;}} Network;
constexpr int WL_CONNECTED=1,WIFI_OFF=0,WIFI_STA=1,AF_INET=2,SOCK_STREAM=1,IPPROTO_TCP=6;
struct Wifi {int status(){return 0;} bool mode(int m){++radio;if(m==WIFI_STA){++starts;return startOk;}++stops;return stopOk;} void begin(const char*,const char*){}} WiFi;
unsigned millis(){return 0;} void delay(unsigned){}
void esp_fill_random(void*,size_t){}
int lwip_socket(int,int,int){++sockets;return socketOk?3:-1;}
int lwip_close(int fd){assert(fd==3);++closes;return 0;}
struct mbedtls_sha256_context {};
void mbedtls_sha256_init(mbedtls_sha256_context*){}
void mbedtls_sha256_free(mbedtls_sha256_context*){++freed;}
int mbedtls_sha256_starts(mbedtls_sha256_context*,int){return 0;}
int mbedtls_sha256_update(mbedtls_sha256_context*,const uint8_t* p,size_t n){
 uint8_t stack=0;
 auto a=reinterpret_cast<uintptr_t>(p),b=reinterpret_cast<uintptr_t>(&stack);
 // Flash/static input is not DMA accessible. Both pointers must be in this
 // bounded stack neighborhood, and the complete update must cross 128 bytes.
 dma=(a>b?a-b:b-a)<65536 && n>128 && n<=256 && a%4==0;
 return dma&&hashOk?0:-1;
}
int mbedtls_sha256_finish(mbedtls_sha256_context*,uint8_t*){return 0;}
#define LOCK_TCPIP_CORE() do {} while(0)
#define UNLOCK_TCPIP_CORE() do {} while(0)
void sys_timeouts_init(){} void sys_timeouts_deinit(){}
struct tcp_pcb; tcp_pcb *tcp_active_pcbs=nullptr,*tcp_tw_pcbs=nullptr; void tcp_abort(tcp_pcb*){}
constexpr uint32_t TCP_TMR_INTERVAL=250; uint32_t sys_now(){return 0;} void sys_check_timeouts(){}
#include "HalSyncNetwork.h"
int main(){
 assert(HalSyncNetwork::prepareControl());
 assert(dma&&sockets==1&&closes==1&&freed==1&&radio==0);
 control=false;assert(!HalSyncNetwork::prepareControl());assert(sockets==1);
 control=true;socketOk=false;assert(!HalSyncNetwork::prepareControl());assert(closes==1&&freed==1);
 socketOk=true;hashOk=false;assert(!HalSyncNetwork::prepareControl());assert(closes==2&&freed==2&&radio==0);
 // Radio controls: start then stop without joining; a refused start still
 // stops and retries next session; a failed stop fails; once warm, no radio.
 startOk=false;assert(HalSyncNetwork::warmRadioControls());assert(starts==1&&stops==1);
 startOk=true;stopOk=false;assert(!HalSyncNetwork::warmRadioControls());assert(starts==2&&stops==2);
 stopOk=true;assert(HalSyncNetwork::warmRadioControls());assert(starts==3&&stops==3);
 assert(HalSyncNetwork::warmRadioControls());assert(starts==3&&stops==3&&radio==6);
}
'''
with tempfile.TemporaryDirectory(prefix='network-control-warmup-') as temporary:
    path=Path(temporary)
    for name in ('Network.h','WiFi.h','esp_random.h','lwip/priv/tcp_priv.h','lwip/sockets.h','lwip/tcp.h','lwip/tcpip.h','lwip/timeouts.h','mbedtls/sha256.h'):
        target=path/name
        target.parent.mkdir(parents=True,exist_ok=True)
        target.write_text('#pragma once\n')
    (path/'test.cpp').write_text(code)
    subprocess.run(['c++','-std=c++20','-I'+str(path),'-I'+str(root/'lib/hal'),str(path/'test.cpp'),'-o',str(path/'test')],check=True)
    subprocess.run([str(path/'test')],check=True)
network=(root/'src/booksync/system/NetworkPhase.cpp').read_text()
park=network[network.index('bool park('):network.index('bool restore(')]
# Driver controls outlive Wi-Fi OFF: create them before the framebuffer is lent,
# through the lease's named warm-up path, and close that path straight after.
assert park.index('tailnet_service_begin_warmup()') < park.index('HalSyncNetwork::warmRadioControls()') \
    < park.index('tailnet_service_end_warmup(warmup)') < park.index('display.releaseNetworkBuffers()')
# Permanent locks created on first use must not be created inside the lent
# extent: control prep takes libstdc++'s shared_ptr count lock once, and the
# sync TLS arena lock lives in static storage rather than a lazy std::mutex.
control=(root/'lib/hal/HalSyncNetwork.h').read_text()
prepare=control[control.index('inline bool prepareControl()'):control.index('inline bool warmRadioControls()')]
assert 'std::make_shared' in prepare and 'const auto copy = shared;' in prepare
assert park.index('HalSyncNetwork::prepareControl()') < park.index('display.releaseNetworkBuffers()')
memory=(root/'src/booksync/system/Memory.cpp').read_text()
assert 'xSemaphoreCreateMutexStatic' in memory and 'std::mutex arenaMutex' not in memory
assert 'lock_guard<std::mutex> lock(arenaMutex)' not in memory
print('Physical warm-up: DMA-capable bounded input, no radio in control prep, socket/hash failure cleanup, '
      'one gated radio warm-up before the framebuffer loan PASS')
