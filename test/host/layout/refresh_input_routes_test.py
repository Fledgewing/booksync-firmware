#!/usr/bin/env python3
"""Compile the production Home/Library input handlers against event-only ports."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[3]
home = (root / 'src/booksync/system/Bootstrap.cpp').read_text()
library = (root / 'src/booksync/system/CatalogScreen.cpp').read_text()

def method(source, signature):
    start = source.index(signature)
    opening = source.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]

home_input = method(home, 'bool refreshHoldInput()')
start = library.index('if (!longConfirmHandled_ &&')
end = library.index('      if (!catalog_->catalogLive())', start)
library_input = library[start:end]
library_swipe = method(library, 'MappedInputManager::SwipeDir catalogSwipe()')
library_loading = method(library, 'bool deferCatalogLoading() const')
code = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <vector>
#include "booksync/ui/HomeGesture.h"
using booksync::HomeGesture;
unsigned long tick=0;
unsigned long millis(){return tick;}
struct Rect {int x,y,width,height;};
enum class WidgetKind {Sync,QuickControls,Browse};
enum class CatalogRoot {Series};
struct Input {
 enum class Button {Confirm,Back,Down,Up,Right,Left};
 enum class SwipeDir {None,Up,Down,Left,Right};
 SwipeDir swipe=SwipeDir::None;
 bool down=false,held=false,released=false;int startX=240,startY=600;
 bool wasScreenTouchDown(int& a,int& b){a=startX;b=startY;bool v=down;down=false;return v;}
 bool isScreenTouchHeld(int& a,int& b){a=x;b=y;return held;}
 bool wasScreenTouchReleased(){return released;}
 SwipeDir wasSwipe() const {return swipe;}
 bool pressed=false,release=false,candidate=false,tap=false,confirmSuppressed=false;
 unsigned long duration=0; int x=0,y=0;unsigned confirmSuppressions=0,touchSuppressions=0;
 bool isPressed(Button b) const {return b==Button::Confirm && pressed;}
 unsigned long getHeldTime() const {return duration;}
 Button menuButton(Button b) const {return b;}
 bool wasReleased(Button b) {
  if(b!=Button::Confirm || !release)return false;
  release=false;
  if(confirmSuppressed){confirmSuppressed=false;return false;}
  return true;
 }
 void suppressNextConfirmRelease(){confirmSuppressed=true;++confirmSuppressions;}
 void suppressCurrentTouchContact(){candidate=false;tap=false;++touchSuppressions;}
 bool isScreenTouchTapCandidate(int& a,int& b,unsigned long& t) const {
  a=x;b=y;t=duration;return candidate;
 }
 bool wasScreenTapped(int& a,int& b,unsigned long& t){a=x;b=y;t=duration;bool v=tap;tap=false;return v;}
};
using MappedInputManager=Input;
// Card geometry stub: the real hit-testing is covered by HomeCardsTest; here a
// tap's row is its 44 px band below the card heading, and -2 is a miss.
namespace homecards {
struct Box {int x,y,width,height;};
struct Plan {};
inline int cardHit(WidgetKind,Box b,int x,int y){
 if(x<b.x||x>=b.x+b.width||y<b.y||y>=b.y+b.height)return -2;
 return (y-52)/44;
}
}
struct Widgets {
 struct Widget {WidgetKind kind=WidgetKind::Sync;};
 struct Page {unsigned count=1;Widget widgets[1];} value;
 std::vector<bool> dispatched;
 unsigned row=0;
 Page& page(){return value;}
 unsigned hitWidgetRow(uint8_t,Rect,int,int) const{return row;}
 void dispatchWidget(uint8_t,unsigned,bool full){dispatched.push_back(full);}
};
struct Home {
 Input mappedInput; Widgets storage;Widgets* widgets=&storage;
 unsigned focus=0,focusRow=0,cardFirst=0;bool refreshConfirmHeld=false,native=false;
 bool deviceHome() const{return native;}
 unsigned visibleCards() const{return 1;}
 int physicalTarget() const{return 44;}
 homecards::Plan cardPlan() const{return {};}
 homecards::Box cardBox(const homecards::Plan&,unsigned) const{return {0,0,480,800};}
 Rect tileRect(unsigned) const{return {0,0,480,800};}
 Rect widgetBox(unsigned) const{return {0,0,480,800};}
''' + home_input + r'''
};
struct CatalogSurface {
 enum class Panel {Dashboard,Groups,Books};enum class Dialog {None,Other};enum class State {Loading,Ready};
};
struct Catalog {
 std::vector<bool> dispatched;
 std::vector<int> pages;
 CatalogSurface::State state=CatalogSurface::State::Ready;
 CatalogSurface::State catalogState() const{return state;}
 bool pageCatalog(int direction){pages.push_back(direction);return true;}
 CatalogSurface::Panel catalogPanel() const{return CatalogSurface::Panel::Dashboard;}
 CatalogSurface::Dialog catalogDialog() const{return CatalogSurface::Dialog::None;}
 unsigned catalogFocus() const{return 14;}
 unsigned catalogVisibleRows() const{return 0;}
 CatalogRoot catalogRoot() const{return CatalogRoot::Series;}
 void activateCatalog(bool full=false){dispatched.push_back(full);}
 void selectCatalogControl(unsigned){}
 void backCatalog(){assert(false);} void stepCatalog(int){assert(false);}
 void catalogDetails(unsigned){assert(false);} void catalogSeries(unsigned){assert(false);}
 void activateCatalogGroupPreview(unsigned,unsigned){assert(false);}
 void catalogFilter(){assert(false);}
};
struct Presentation {Rect backLink() const{return {0,0,44,44};}};
struct Library {
 Input mappedInput;Catalog storage;Catalog* catalog_=&storage;
 bool longConfirmHandled_=false,inputFocus_=false;
 struct Hit {Rect box;unsigned index,action;};
 Hit hits_[1]={{{100,100,100,80},14,0}};uint8_t hitCount_=1;
 booksync::HomeGesture listGesture_;
 struct GPIO {bool multi=false;struct Snapshot {int reportedCount;};Snapshot getTouchSnapshot(){return {multi?2:1};}} gpio;
 struct Renderer {bool direct=true,inverted=false;int getScreenHeight(){return 800;}
  bool supportsDirectGrayscale() const{return direct;}bool isDisplayInverted() const{return inverted;}} renderer;
 bool listTimingPending_=true,listLoadingShown_=false,textOnly_=false;unsigned long listStarted_=0;
 int catalogPixels(int v){return v;}
''' + library_swipe + '\n' + library_loading + r'''
 Presentation presentation() const{return {};}
 Rect catalogBack() const{return {0,0,44,44};}
 void input(){bool update=false;const bool errorActions=false;
  if(!mappedInput.isPressed(Input::Button::Confirm))longConfirmHandled_=false;
''' + library_input + r'''
 }
};
int main(){
 for(bool native:{false,true})for(auto kind:{WidgetKind::Sync,WidgetKind::QuickControls})
 for(unsigned long duration:{100ul,600ul,999ul,1000ul,1200ul}){
  const unsigned row=kind==WidgetKind::Sync?0:3;
  Home touch;touch.native=native;touch.storage.value.widgets[0].kind=kind;touch.storage.row=row;
  touch.mappedInput.candidate=true;touch.mappedInput.duration=duration;
  touch.mappedInput.x=20;touch.mappedInput.y=52+row*44;
  assert(touch.refreshHoldInput());
  assert(touch.storage.dispatched.size()==unsigned(duration>=1000));
  assert(touch.mappedInput.touchSuppressions==unsigned(duration>=1000));
  if(duration>=1000){assert(touch.storage.dispatched[0]);touch.refreshHoldInput();assert(touch.storage.dispatched.size()==1);}
  Home button;button.native=native;button.storage.value.widgets[0].kind=kind;button.focusRow=row;
  button.mappedInput.pressed=true;button.mappedInput.duration=duration;
  assert(button.refreshHoldInput()==(duration>=1000));
  assert(button.storage.dispatched.size()==unsigned(duration>=1000));
  if(duration>=1000){assert(button.storage.dispatched[0]);assert(button.refreshHoldInput());assert(button.storage.dispatched.size()==1);}
  assert(button.mappedInput.confirmSuppressions==unsigned(duration>=1000));
  button.mappedInput.pressed=false;button.mappedInput.release=true;button.refreshHoldInput();
  assert(button.mappedInput.wasReleased(Input::Button::Confirm)==(duration<1000));
 }
 for(unsigned long duration:{100ul,600ul,999ul,1000ul,1200ul}){
  Library touch;touch.mappedInput.tap=true;touch.mappedInput.x=130;touch.mappedInput.y=130;touch.mappedInput.duration=duration;
  touch.input();assert(touch.storage.dispatched.size()==1);assert(touch.storage.dispatched[0]==(duration>=1000));
  touch.input();assert(touch.storage.dispatched.size()==1);
  Library button;button.mappedInput.pressed=true;button.mappedInput.duration=duration;
  button.input();assert(button.storage.dispatched.size()==unsigned(duration>=1000));
  button.input();assert(button.storage.dispatched.size()==unsigned(duration>=1000));
  button.mappedInput.pressed=false;button.mappedInput.release=true;button.input();
  assert(button.storage.dispatched.size()==1);assert(button.storage.dispatched[0]==(duration>=1000));
  assert(button.mappedInput.confirmSuppressions==unsigned(duration>=1000));
 }
 for(auto swipe:{Input::SwipeDir::Up,Input::SwipeDir::Down,Input::SwipeDir::Left,Input::SwipeDir::Right}) {
  Library list;list.mappedInput.swipe=swipe;list.input();
  if(swipe==Input::SwipeDir::Up || swipe==Input::SwipeDir::Down) {
   assert(list.storage.pages.size()==1);
   assert(list.storage.pages[0]==(swipe==Input::SwipeDir::Up ? 1 : -1));
  } else assert(list.storage.pages.empty());
  assert(list.storage.dispatched.empty());
 }
 // The physical combined-gray path retains the old frame for one short query,
 // while genuine loading, fallback and night mode retain their normal paints.
 { Library list;list.storage.state=CatalogSurface::State::Loading;
   tick=0;assert(list.deferCatalogLoading());tick=249;assert(list.deferCatalogLoading());
   tick=250;assert(!list.deferCatalogLoading());tick=0;
   list.renderer.direct=false;assert(!list.deferCatalogLoading());list.renderer.direct=true;
   list.renderer.inverted=true;assert(!list.deferCatalogLoading());list.renderer.inverted=false;
   list.textOnly_=true;assert(!list.deferCatalogLoading());list.textOnly_=false;
   list.listLoadingShown_=true;assert(!list.deferCatalogLoading());list.listLoadingShown_=false;
   list.listStarted_=~0ul-100;tick=100;assert(list.deferCatalogLoading());tick=200;assert(!list.deferCatalogLoading());
 }
 // Exercise the actual gesture adapter, including a queued down whose latest
 // held point has already moved, slow strokes, repeat release and multi-touch.
 for(unsigned duration:{250u,950u})for(bool up:{false,true})for(bool multi:{false,true}) {
  Library list;list.gpio.multi=multi;list.mappedInput.down=true;list.mappedInput.held=true;
  list.mappedInput.startY=up?600:200;list.mappedInput.x=240;list.mappedInput.y=up?300:500;
  tick=0;list.input();assert(list.storage.pages.empty());
  list.mappedInput.held=false;list.mappedInput.released=true;tick=duration;list.input();
  if(multi)assert(list.storage.pages.empty());
  else {assert(list.storage.pages.size()==1);assert(list.storage.pages[0]==(up?1:-1));}
  list.input();assert(list.storage.pages.size()==unsigned(!multi));
 }
 Home other;other.storage.value.widgets[0].kind=WidgetKind::Browse;other.mappedInput.candidate=true;other.mappedInput.duration=1200;
 assert(!other.refreshHoldInput());assert(other.storage.dispatched.empty());
}
'''
with tempfile.TemporaryDirectory() as directory:
    path = Path(directory)
    (path/'test.cpp').write_text(code)
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-I'+str(root/'src'),str(path/'test.cpp'),'-o',str(path/'test')],check=True)
    subprocess.run([str(path/'test')],check=True)
print('PASS production Home Sync/Quick Controls and Library touch/Confirm handlers: durations, full holds, release suppression and unrelated widgets')
