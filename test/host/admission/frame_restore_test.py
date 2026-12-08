"""Run production park/restore bodies with a persistent-allocation lifetime oracle."""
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
code = r'''
#include <cassert>
#include <cstdint>
#include <cstddef>
bool frame = true, permanent = false, fragment = false, failControl = false, failRelease = false;
bool home = true, library = true;
unsigned radioStarts = 0;
struct MemorySnapshot { size_t internalFree=160000,internalLargest=100000; } heap;
MemorySnapshot memorySnapshot(){return heap;}
struct Admission { static constexpr size_t minimumFree=32768,minimumLargest=16384; };
bool identityWarm=false;
bool tailnet_enabled(){identityWarm=true;if(!frame)fragment=true;return false;}
bool tailnet_joined(){identityWarm=true;if(!frame)fragment=true;return false;}
struct NetworkControl {
 bool begin() { if (failControl) return false; if (!permanent) { permanent=true; fragment=!frame; } return true; }
} Network;
struct Wifi { int status(){return 0;} bool mode(int){++radioStarts;return true;} void begin(const char*,const char*){} } WiFi;
constexpr int WL_CONNECTED=1,WIFI_STA=1;
unsigned millis(){return 0;} void delay(unsigned){}
void esp_fill_random(void*,size_t){}
#include "HalSyncNetwork.h"
struct RenderLock {};
#define LOG_ERR(...) ((void)0)
void reportMemory(const char*){}
struct Fonts { void releaseSdFontCaches(){} } fontCacheManager;
struct Display {
 void* getFrameBuffer(){return frame?this:nullptr;}
 size_t getBufferSize(){return 48000;}
 bool releaseNetworkBuffers(){if(failRelease)return false;frame=false;return true;}
 bool restoreNetworkBuffers(){if(fragment)return false;if(!frame){heap.internalFree-=getBufferSize();heap.internalLargest-=getBufferSize();}frame=true;return true;}
} display;
struct Renderer {
 bool bound=true;
 void detachFrameBufferBinding(){bound=false;}
 bool restoreFrameBufferBinding(){bound=frame;return bound;}
} renderer;
struct Activities {void parkNetworkCaches(){home=false;}void restoreNetworkCaches(){home=true;}void requestUpdate(){} } activityManager;
void parkLocalLibrary(){library=false;}void restoreLocalLibrary(){library=heap.internalLargest>=Admission::minimumLargest;}
'''
code += method(source, "bool park(void*)") + "\n" + method(source, "bool restore(void*)")
code += r'''
void reset(){frame=true;permanent=fragment=failControl=failRelease=false;home=library=true;renderer.bound=true;radioStarts=0;identityWarm=false;heap={};}
int main(){
 reset();assert(park(nullptr));assert(!frame&&!home&&!library&&!renderer.bound&&identityWarm);
 // Wi-Fi would initialize the shared control layer here if park did not.
 assert(HalSyncNetwork::prepareControl());
 assert(restore(nullptr));assert(frame&&home&&library&&renderer.bound);assert(radioStarts==0);
 reset();failControl=true;assert(!park(nullptr));assert(frame&&home&&library);
 reset();failRelease=true;assert(!park(nullptr));assert(frame&&home&&library);
 // Exact failing X3 extent: taking 48 KiB now would leave only 15,348
 // contiguous bytes, too small for the warm 16,328-byte Home owner.
 reset();assert(park(nullptr));heap.internalLargest=48000+15348;
 assert(!restore(nullptr));assert(!frame&&!home&&!library&&!renderer.bound);
 // Deferred network frees coalesce on a later main-loop turn.
 heap.internalLargest=48000+22516;
 assert(restore(nullptr));assert(frame&&home&&library&&renderer.bound);
 // Enough contiguous space alone must not spend the existing free-heap floor.
 reset();assert(park(nullptr));heap.internalFree=48000+Admission::minimumFree-1;
 assert(!restore(nullptr));assert(!frame&&!home&&!library);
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
print("PASS persistent network control precedes framebuffer release; failures restore foreground owners")
