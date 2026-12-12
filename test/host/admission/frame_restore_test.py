"""Run production park/restore and HAL placement with a heap extent oracle."""
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]


def method(source, signature):
    start = source.index(signature)
    brace = source.index("{", start)
    end, depth = brace + 1, 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


source = (ROOT / "src/booksync/system/NetworkPhase.cpp").read_text()
hal = (ROOT / "lib/hal/HalDisplay.cpp").read_text()
code = r'''
#include <cassert>
#include <cstdint>
#include <cstddef>
#include <array>
#include <algorithm>
#include <memory>
#include <new>
bool frame=true,permanent=false,fragment=false,failControl=false,failRelease=false;
bool home=true,library=true,identityWarm=false,denyReserve=false;
unsigned radioStarts=0,errors=0,frameAllocations=0;
std::array<size_t,4> blocks{100000,60000,20000,13000};
size_t reserveSlot=0,reserveHeld=0;
struct MemorySnapshot {size_t internalFree=0,internalLargest=0;};
MemorySnapshot memorySnapshot(){MemorySnapshot h;for(auto n:blocks){h.internalFree+=n;h.internalLargest=std::max(h.internalLargest,n);}return h;}
struct Admission {static constexpr size_t minimumFree=32768,minimumLargest=16384;};
size_t fit(size_t bytes){size_t slot=blocks.size();for(size_t i=0;i<blocks.size();++i)if(blocks[i]>=bytes&&(slot==blocks.size()||blocks[i]<blocks[slot]))slot=i;return slot;}
struct ReturnReserve {void operator()(uint8_t* p)const{if(p){blocks[reserveSlot]+=reserveHeld;reserveHeld=0;delete[]p;}}};
using HeapByteBuffer=std::unique_ptr<uint8_t[],ReturnReserve>;
HeapByteBuffer makeInternalByteBufferNoThrow(size_t bytes){
 if(denyReserve)return {};
 const auto slot=fit(bytes);if(slot==blocks.size())return {};
 auto p=new(std::nothrow)uint8_t[1];if(!p)return {};
 assert(!reserveHeld);reserveHeld=bytes;reserveSlot=slot;blocks[slot]-=bytes;return HeapByteBuffer(p);
}
enum class MemoryPool {Internal};
struct ByteHeapSnapshot {size_t largest;};
ByteHeapSnapshot byteHeapSnapshot(MemoryPool){return {memorySnapshot().internalLargest};}
bool tailnet_enabled(){identityWarm=true;if(!frame)fragment=true;return false;}
bool tailnet_joined(){identityWarm=true;if(!frame)fragment=true;return false;}
struct NetworkControl {bool begin(){if(failControl)return false;if(!permanent){permanent=true;fragment=!frame;}return true;}} Network;
struct Wifi {int status(){return 0;}bool mode(int){++radioStarts;return true;}void begin(const char*,const char*){}} WiFi;
constexpr int WL_CONNECTED=1,WIFI_STA=1;
unsigned millis(){return 0;}void delay(unsigned){}
void esp_fill_random(void*,size_t){}
#include "HalSyncNetwork.h"
// Return check: must run while the frame is still out and before the reserve.
namespace LentRange {unsigned checks=0,forgets=0;bool verifyReturn(){assert(!frame&&!reserveHeld);++checks;return true;}void forget(){++forgets;}}
struct RenderLock {};
struct HalSpiBus {struct Lock {};};
#define LOG_ERR(...) (++errors)
void reportMemory(const char*){}
struct Fonts {void releaseSdFontCaches(){}} fontCacheManager;
struct Eink {
 uint8_t* getFrameBuffer(){return frame?reinterpret_cast<uint8_t*>(this):nullptr;}
 bool reallocBuffers(){if(fragment)return false;if(frame)return true;auto slot=fit(48000);if(slot==blocks.size())return false;blocks[slot]-=48000;frame=true;++frameAllocations;return true;}
} einkDisplay;
struct HalDisplay {
 void* getFrameBuffer(){return einkDisplay.getFrameBuffer();}
 size_t getBufferSize(){return 48000;}
 bool releaseNetworkBuffers(){if(failRelease)return false;frame=false;return true;}
 bool restoreNetworkBuffers(size_t reserveInternalBytes=0,bool* deferred=nullptr);
} display;
struct Renderer {bool bound=true;void detachFrameBufferBinding(){bound=false;}bool restoreFrameBufferBinding(){bound=frame;return bound;}} renderer;
struct Activities {void parkNetworkCaches(){home=false;}void restoreNetworkCaches(){home=true;}void requestUpdate(){}} activityManager;
void parkLocalLibrary(){library=false;}
void restoreLocalLibrary(){library=memorySnapshot().internalLargest>=Admission::minimumLargest;}
// The prepared lease's named warm-up window: opened once per park, always closed.
struct tailnet_service_lease_t {uint32_t epoch;};
unsigned warmups=0;bool warmupOpen=false;
tailnet_service_lease_t tailnet_service_begin_warmup(){++warmups;warmupOpen=true;return {256};}
void tailnet_service_end_warmup(tailnet_service_lease_t lease){assert(lease.epoch==256&&warmupOpen);warmupOpen=false;}
'''
code += method(hal, "bool HalDisplay::restoreNetworkBuffers(") + "\n"
code += method(source, "bool park(void*)") + "\n" + method(source, "bool restore(void*)")
code += r'''
void reset(){assert(!reserveHeld);LentRange::checks=LentRange::forgets=0;frame=true;permanent=fragment=failControl=failRelease=false;home=library=true;renderer.bound=true;radioStarts=errors=frameAllocations=warmups=0;warmupOpen=false;identityWarm=denyReserve=false;blocks={100000,60000,20000,13000};}
int main(){
 reset();assert(park(nullptr));assert(!frame&&!home&&!library&&!renderer.bound&&identityWarm);
 assert(warmups==1&&!warmupOpen);
 assert(HalSyncNetwork::prepareControl());
 assert(restore(nullptr));assert(frame&&home&&library&&renderer.bound);assert(radioStarts==0&&frameAllocations==1&&!reserveHeld);
 assert(LentRange::checks==1&&LentRange::forgets==1);
 reset();failControl=true;assert(!park(nullptr));assert(frame&&home&&library&&warmups==0);
 reset();failRelease=true;assert(!park(nullptr));assert(frame&&home&&library);
 // One 63,348-byte extent cannot supply both frame and foreground floor.
 reset();assert(park(nullptr));blocks={63348,13000,13000,13000};
 assert(!restore(nullptr));assert(!frame&&!home&&!library&&!renderer.bound&&!reserveHeld&&errors==0);
 assert(LentRange::forgets==0);
 blocks[0]=70516;assert(restore(nullptr));assert(LentRange::forgets==1);assert(frame&&home&&library&&renderer.bound&&!reserveHeld);
 // Separate extents suffice: never wait for one frame+reserve-sized block.
 reset();assert(park(nullptr));blocks={59380,22000,13000,13000};
 assert(restore(nullptr));assert(frame&&home&&library&&renderer.bound&&!reserveHeld&&errors==0);
 assert(memorySnapshot().internalLargest>=Admission::minimumLargest);
 // Protect total free heap even while the temporary reservation is held.
 reset();assert(park(nullptr));blocks={70516,10,10,10};
 assert(!restore(nullptr));assert(!frame&&!home&&!library&&!reserveHeld);
 // Actual allocation failure remains an observable error, not a soft defer.
 reset();assert(park(nullptr));denyReserve=true;
 assert(!restore(nullptr));assert(!frame&&!home&&!library&&!reserveHeld&&errors>0);
}
'''
with tempfile.TemporaryDirectory(prefix="booksync-frame-restore-") as temporary:
    folder = Path(temporary)
    for header in ("Network.h", "WiFi.h", "esp_random.h"):
        (folder / header).write_text("#pragma once\n")
    (folder / "test.cpp").write_text(code)
    subprocess.run(["c++", "-std=c++20", "-I" + str(folder), "-I" + str(ROOT / "lib/hal"),
                    str(folder / "test.cpp"), "-o", str(folder / "test")], check=True)
    subprocess.run([str(folder / "test")], check=True)
print("PASS production framebuffer reservation, separate heap regions, retry and allocation failure")
