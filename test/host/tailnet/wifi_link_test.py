"""Compile the production Wi-Fi event callback; unrelated events retain readiness."""
from pathlib import Path
import runpy
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
method = runpy.run_path(str(root / 'tailnet/path_sources.py'))['method']
callback = method((root / 'tailnet/shim/Tailnet.cpp').read_text(), 'void onWifiEvent(')
code = r'''
#include <atomic>
#include <cassert>
#include <initializer_list>
enum arduino_event_id_t { ARDUINO_EVENT_WIFI_STA_GOT_IP, ARDUINO_EVENT_WIFI_STA_LOST_IP,
 ARDUINO_EVENT_WIFI_STA_DISCONNECTED, ARDUINO_EVENT_WIFI_STA_STOP,
 ARDUINO_EVENT_WIFI_SCAN_DONE, ARDUINO_EVENT_WIFI_STA_GOT_IP6, ARDUINO_EVENT_OTHER };
enum Request { REQ_WIFI_UP, REQ_WIFI_DOWN };
std::atomic<bool> s_link_up{false};
unsigned up=0, down=0, dns=0;
void post(Request r) { r==REQ_WIFI_UP ? ++up : ++down; }
void dns_clear_cache() { ++dns; }
void tcpip_callback(void (*fn)(void*), void* context) { fn(context); }
''' + callback + r'''
int main() {
 onWifiEvent(ARDUINO_EVENT_WIFI_STA_GOT_IP);
 assert(up==1 && down==0 && dns==1);
#if TAILNET_LAZY_WORKER
 assert(s_link_up.load());
#endif
 for(auto event: {ARDUINO_EVENT_WIFI_SCAN_DONE, ARDUINO_EVENT_WIFI_STA_GOT_IP6, ARDUINO_EVENT_OTHER}) {
  onWifiEvent(event);
#if TAILNET_LAZY_WORKER
  assert(s_link_up.load()); // A later admission must still be able to start its worker.
#endif
  assert(up==1 && down==0 && dns==1);
 }
 for(auto event: {ARDUINO_EVENT_WIFI_STA_LOST_IP, ARDUINO_EVENT_WIFI_STA_DISCONNECTED, ARDUINO_EVENT_WIFI_STA_STOP}) {
  onWifiEvent(event);
#if TAILNET_LAZY_WORKER
  assert(!s_link_up.load());
#endif
  onWifiEvent(ARDUINO_EVENT_WIFI_STA_GOT_IP);
#if TAILNET_LAZY_WORKER
  assert(s_link_up.load());
#endif
 }
 assert(up==4 && down==3 && dns==4);
}
'''
with tempfile.TemporaryDirectory(prefix='tailnet-link-') as directory:
 folder=Path(directory);source=folder/'test.cpp';source.write_text(code)
 for lazy in (0,1):
  binary=folder/('test-'+str(lazy))
  subprocess.run(['c++','-std=c++17','-UNDEBUG','-DTAILNET_LAZY_WORKER='+str(lazy),str(source),'-o',str(binary)],check=True)
  subprocess.run([str(binary)],check=True)
print('Production Wi-Fi readiness survives scan/IPv6/other events and clears on disconnect: PASS')
