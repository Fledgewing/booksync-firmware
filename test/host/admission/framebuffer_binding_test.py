"""Exercise the production renderer binding across a moved display allocation."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
source = (root / 'lib/GfxRenderer/GfxRenderer.cpp').read_text()
def method(signature):
    start = source.index(signature)
    opened = source.index('{', start)
    depth = 1
    end = opened + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]
methods = '\n'.join(method(s) for s in (
    'void GfxRenderer::detachFrameBufferBinding()',
    'bool GfxRenderer::restoreFrameBufferBinding()',
    'void GfxRenderer::drawPixel('))
code = r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
struct Display { uint8_t* pixels=nullptr; uint8_t* getFrameBuffer(){return pixels;} };
void rotateCoordinates(int,int x,int y,int* px,int* py,int,int){*px=x;*py=y;}
struct GfxRenderer {
 Display& display; uint8_t* frameBuffer=nullptr;
 bool textClipActive_=false,_stripActive=false;
 int textClipLeft_=0,textClipRight_=8,textClipTop_=0,textClipBottom_=8;
 int orientation=0,panelWidth=8,panelHeight=8,panelWidthBytes=1,_stripY0=0,_stripRows=0;
 uint8_t* _stripBuf=nullptr;
 void detachFrameBufferBinding(); bool restoreFrameBufferBinding();
 void drawPixel(int,int,bool) const;
};
''' + methods + r'''
int main(){
 std::array<uint8_t,8> freedHeap{}, replacement{}, third{};
 freedHeap.fill(0xa5); replacement.fill(0xff); third.fill(0xff);
 Display display{freedHeap.data()}; GfxRenderer renderer{display,display.pixels};
 renderer.detachFrameBufferBinding(); assert(!renderer.frameBuffer);
 display.pixels=nullptr; assert(!renderer.restoreFrameBufferBinding());
 display.pixels=replacement.data(); assert(renderer.restoreFrameBufferBinding());
 renderer.drawPixel(0,0,true); assert(replacement[0]==0x7f);
 assert(std::all_of(freedHeap.begin(),freedHeap.end(),[](auto b){return b==0xa5;}));
 renderer.detachFrameBufferBinding(); display.pixels=third.data();
 assert(renderer.restoreFrameBufferBinding()); renderer.drawPixel(1,0,true);
 assert(third[0]==0xbf && replacement[0]==0x7f);
}
'''
with tempfile.TemporaryDirectory(prefix='framebuffer-binding-') as temporary:
    path=Path(temporary)
    (path/'test.cpp').write_text(code)
    subprocess.run(['c++','-std=c++20',str(path/'test.cpp'),'-o',str(path/'test')],check=True)
    subprocess.run([str(path/'test')],check=True)
network=(root/'src/booksync/system/NetworkPhase.cpp').read_text()
assert network.index('renderer.detachFrameBufferBinding()') > network.index('display.releaseNetworkBuffers()')
assert network.index('renderer.restoreFrameBufferBinding()') < network.index('activityManager.restoreNetworkCaches()',network.index('bool restore('))
print('Moved framebuffer: failed adoption, two loans, production pixel writes and retained heap canaries PASS')
