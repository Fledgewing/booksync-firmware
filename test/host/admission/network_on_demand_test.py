"""Exercise the production display-park handoff to the C3 on-demand tunnel."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
source = (root / 'src/booksync/system/NetworkPhase.cpp').read_text()
start = source.index('bool park(void*)')
opened = source.index('{', start)
depth, end = 1, opened + 1
while depth:
    depth += (source[end] == '{') - (source[end] == '}')
    end += 1
body = source[start:end]
code = r'''
#include <cassert>
#define LOG_ERR(...) ((void)0)
struct RenderLock {};
bool controlOk=true, releaseOk=true, released=false, detached=false;
unsigned permits=0, restores=0, controlCalls=0, flagReads=0;
struct Fonts {void releaseSdFontCaches(){}} fontCacheManager;
struct Activities {void parkNetworkCaches(){} void restoreNetworkCaches(){++restores;}} activityManager;
struct Renderer {void detachFrameBufferBinding(){assert(released);detached=true;}} renderer;
struct Display {bool releaseNetworkBuffers(){released=releaseOk;return released;}} display;
namespace HalSyncNetwork {bool prepareControl(){++controlCalls;return controlOk;}}
void parkLocalLibrary(){} void restoreLocalLibrary(){++restores;}
void reportMemory(const char*){}
bool tailnet_enabled(){++flagReads;return true;}
bool tailnet_joined(){++flagReads;return true;}
void tailnet_permit_on_demand(){assert(released && detached);++permits;}
''' + body + r'''
int main(){
  controlOk=false; assert(!park(nullptr));
  assert(!released && !detached && permits==0 && restores==2 && flagReads==0);
  controlOk=true;releaseOk=false;assert(!park(nullptr));
  assert(!released && !detached && permits==0 && restores==4 && flagReads==2);
  releaseOk=true;assert(park(nullptr));
  assert(released && detached && restores==4 && controlCalls==3 && flagReads==4);
  assert(permits == (FREEINK_FB_PSRAM ? 0 : 1));
}
'''
with tempfile.TemporaryDirectory(prefix='network-on-demand-') as temporary:
    path = Path(temporary)
    (path / 'test.cpp').write_text(code)
    for psram in (0, 1):
        binary = path / ('test-' + str(psram))
        subprocess.run(['c++', '-std=c++20', '-DFREEINK_FB_PSRAM='+str(psram),
                        str(path/'test.cpp'), '-o', str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
print('On-demand tunnel: C3 successful display loan only; control/release failures and S3 unchanged PASS')
