#!/usr/bin/env python3
"""Owned UI short/hold intent and explicit unsupported-quick offer regression."""
from pathlib import Path
import subprocess
import tempfile
import os
import sys
root=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parents[3]
def read(name):return (root/name).read_text()
commands=read('src/booksync/interface/Commands.h')
widgets=read('src/booksync/ui/WidgetHost.cpp')
catalog=read('src/booksync/ui/Catalog.cpp')
home=read('src/booksync/system/Bootstrap.cpp')
screen=read('src/booksync/system/CatalogScreen.cpp')
runtime=read('src/booksync/system/LibrarySync.cpp')
offer=read('src/booksync/system/RefreshScreen.cpp')
assert 'Intent::QuickSync' in commands, 'short activation needs an independent public Library intent'
assert 'return library_.submit(refreshIntent(fullRefresh));' in widgets
assert 'focus_ == 14) return library_.submit(refreshIntent(fullRefresh))' in catalog
assert 'catalog_->activateCatalog(true)' in screen and 'catalog_->activateCatalog(heldMs >= 1000)' in screen
assert 'refreshHoldInput()' in home and 'suppressNextConfirmRelease()' in home
assert home.index('if (refreshHoldInput()) return;') < home.index('if (deviceHomeInput()) return;')
quick=runtime[runtime.index('bool submitQuick('):runtime.index('bool submitRefresh(DeliveryTicket owner, bool full) {')]
assert 'offerFullRefresh(' in quick and 'RefreshControl::request(' not in quick
assert 'return submitRefresh(owner, false);' in quick, 'supported quick selects delta'
assert 'bool submit(void*, DeliveryTicket owner) { return submitRefresh(owner, true); }' in runtime
assert 'RefreshControl::request(full)' in runtime
assert 'RefreshControl::Full' in runtime, 'full intent must survive warm restart'
assert 'adapter->capabilities().quickRefresh' in quick, 'capability gate must be neutral'
assert 'approved.owner == state.owner.owner' in runtime and 'approved.epoch == state.owner.epoch' in runtime
assert '!state.reading && state.selected && state.credentials' in runtime
assert 'fullApproval = {}' in offer
header=read('src/booksync/system/RefreshScreen.h')
klass=offer[offer.index('DeliveryTicket fullApproval{};'):offer.index('class RefreshScreen final')]
take=offer[offer.index('bool takeFullRefreshApproval('):offer.index('bool showLibraryRefresh(')]
code=r'''
#include <cassert>
#include <functional>
#include <string>
#include <cstdint>
#include "booksync/interface/Commands.h"
using namespace booksync;
struct GfxRenderer{};
struct MappedInputManager{};
struct RenderLock{};
struct DeliveryTicket{uint32_t owner=0;uint64_t epoch=0;};
enum class FullRefreshReason:uint8_t {FirstSync,Repair,QuickUnavailable};
namespace StrId {enum {STR_REFRESH_QUICK_REPAIR,STR_REFRESH_QUICK_FIRST,STR_REFRESH_QUICK_UNAVAILABLE,STR_BACK,STR_REFRESH_FULL};}
using namespace StrId;
const char* tr(int n){static const char* text[]={"repair","first","unavailable","Back","Full refresh"};return text[n];}
struct Translator {const char* get(int n){return tr(n);}} I18N;
struct Manager {bool open=true;bool hasActivityNamed(const char*){return open;}} activityManager;
struct Activity {
 GfxRenderer& renderer;MappedInputManager& mappedInput;bool closed=false;
 Activity(const char*,GfxRenderer& r,MappedInputManager& i):renderer(r),mappedInput(i){}
 virtual void onEnter(){}virtual void loop(){}virtual void render(RenderLock&&){}
 void finish(){closed=true;}void requestUpdate(){}
};
struct OptionPopup {
 inline static std::function<void(int)> choose;inline static int initial=-1;
 void show(const char*,const char* const* labels,int count,int focus,std::function<void(int)> f){
  assert(count==2);assert(std::string(labels[0])=="Back");assert(std::string(labels[1])=="Full refresh");initial=focus;choose=f;
 }
 void setPrimaryOptionIndex(int){}
 bool handleInput(MappedInputManager&,std::function<void()>){return true;}
 void processRender(GfxRenderer&,MappedInputManager&){}
};
''' + klass + take + r'''
int main(){
 for(bool touch:{false,true})for(unsigned duration:{100u,600u,999u,1000u,1200u}){
  (void)touch;
  assert(refreshIntent(duration>=1000)==(duration>=1000?Intent::Sync:Intent::QuickSync));
 }
 GfxRenderer renderer;MappedInputManager input;
 for(auto reason:{FullRefreshReason::FirstSync,FullRefreshReason::Repair,FullRefreshReason::QuickUnavailable})
 for(int choice:{0,1}){
  fullApproval={};activityManager.open=true;FullRefreshOffer offer(renderer,input,{7,19},reason);offer.onEnter();
  assert(OptionPopup::initial==0);assert(!fullApproval.owner);
  OptionPopup::choose(choice);assert(offer.closed);
  DeliveryTicket result;assert(!takeFullRefreshApproval(result));
  activityManager.open=false;assert(takeFullRefreshApproval(result)==bool(choice));
  if(choice){assert(result.owner==7 && result.epoch==19);assert(!takeFullRefreshApproval(result));}
 }
}
'''
with tempfile.TemporaryDirectory() as directory:
 d=Path(directory);(d/'test.cpp').write_text(code)
 subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-I'+str(root/'src'),str(d/'test.cpp'),'-o',str(d/'test')],check=True)
 subprocess.run([str(d/'test')],check=True)

# Compile the shipping dispatch decision too: a short input must reach delta,
# while first sync/repair can only offer Full, never silently launch it.
quick_method=quick[quick.index('bool submitQuick('):]
dispatch=r"""
#include <cassert>
#include <cstdint>
#include "booksync/interface/Commands.h"
using namespace booksync;
struct DeliveryTicket{uint32_t owner;uint64_t epoch;};
enum class Availability{Ready,Missing};
enum class FullRefreshReason{FirstSync,Repair,QuickUnavailable};
namespace storage {struct RefreshControl{
 enum{Quarantine=1,Active=2};inline static unsigned state=0;static unsigned flags(){return state;}
};}
struct Context{bool reading=false;};Context state;Context context(){return state;}
struct Snapshot{DeliveryTicket ticket{7,19};Availability catalog=Availability::Ready;bool quickRefreshReady=true;};
struct Account{Snapshot value;Snapshot snapshot(){return value;}} accountValue,*account=&accountValue;
struct Adapter{struct Capabilities{bool quickRefresh=true;} value;Capabilities capabilities(){return value;}} adapterValue,*adapter=&adapterValue;
struct Library{Snapshot value;Snapshot snapshot(){return value;}} library;
Library& offlineLibrary(){return library;}
int renderer=0,mappedInputManager=0,delta=0,offers=0;FullRefreshReason offered;
bool submitRefresh(DeliveryTicket,bool full){assert(!full);++delta;return true;}
bool offerFullRefresh(int,int,DeliveryTicket,FullRefreshReason reason){++offers;offered=reason;return true;}
"""+quick_method+r"""
int main(){
 for(unsigned entry=0;entry<4;++entry)for(unsigned ms:{100u,600u,999u,1000u,1200u}){
  (void)entry;delta=offers=0;library.value.catalog=Availability::Ready;library.value.quickRefreshReady=true;storage::RefreshControl::state=0;
  const auto intent=refreshIntent(ms>=1000);
  if(ms<1000){assert(intent==Intent::QuickSync);assert(submitQuick(nullptr,{7,19}));assert(delta==1&&offers==0);}
  else assert(intent==Intent::Sync);
  for(auto flags:{0u,unsigned(storage::RefreshControl::Quarantine),unsigned(storage::RefreshControl::Active)}){
   delta=offers=0;storage::RefreshControl::state=flags;library.value.catalog=Availability::Missing;library.value.quickRefreshReady=false;
   assert(submitQuick(nullptr,{7,19}));assert(delta==0&&offers==1);
   assert(offered==(flags?FullRefreshReason::Repair:FullRefreshReason::FirstSync));
  }
 }
 // A readable old catalog without a watermark/fingerprints still needs approval.
 delta=offers=0;storage::RefreshControl::state=0;library.value.catalog=Availability::Ready;
 library.value.quickRefreshReady=false;assert(submitQuick(nullptr,{7,19}));
 assert(delta==0&&offers==1&&offered==FullRefreshReason::FirstSync);
 delta=offers=0;assert(!submitQuick(nullptr,{8,19}));assert(!delta&&!offers);
 state.reading=true;assert(!submitQuick(nullptr,{7,19}));assert(!delta&&!offers);
}
"""
with tempfile.TemporaryDirectory() as directory:
 d=Path(directory);(d/'dispatch.cpp').write_text(dispatch)
 subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-include','initializer_list','-I'+str(root/'src'),str(d/'dispatch.cpp'),'-o',str(d/'dispatch')],check=True)
 subprocess.run([str(d/'dispatch')],check=True)
print('PASS Home/Library touch/Confirm duration intent; explicit first-sync/repair/unsupported offer, Back and same-account one-use approval')
