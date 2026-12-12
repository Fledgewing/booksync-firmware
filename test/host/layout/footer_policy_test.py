"""Exercise production footer policy for touch and button device capabilities."""
from pathlib import Path
import subprocess,tempfile,sys
root=Path(__file__).resolve().parents[3]
source=Path(sys.argv[1]).read_text() if len(sys.argv)>1 else (root/'src/components/BookSyncPresentation.cpp').read_text()
a=source.index('void footer(');b=source.index('\n}',a)+2
production=source[a:b]
if 'static bool physicalFooterHint' in source:
 a=source.index('static bool physicalFooterHint');b=source.index('\n}',a)+2
 production='#if CROSSINK_APP_CAP_TOUCH\n'+source[a:b]+'\n#endif\n'+production
code=r'''
#include <algorithm>
#include <cassert>
#include <cstring>
#include <cstdio>
#include <string>
#include <vector>
struct Rect { int x,y,width,height; };
struct Frame { bool touch=false, surface=false; Rect footer() const { return {0,0,480,50}; } int unit(int n) const { return n; } };
struct GfxRenderer { void drawLine(int,int,int,int) const {} };
enum class Type { Caption, CoverCaption };
enum Key { STR_BACK, STR_SELECT, STR_HOME_PREV, STR_HOME_NEXT, STR_BOOKSYNC_FOOTER_HINT, STR_BOOKSYNC_FOOTER_BRAND };
const char* tr(Key key) { static const char* labels[]={"Back","Select","Previous","Next","Tap a choice","BookSync"}; return labels[key]; }
std::vector<std::string> painted;
Type paintedType=Type::Caption;
void text(const GfxRenderer&,const Frame&,Rect,const char* label,Type type,bool centered=false) { if(*label) { assert(centered); painted.emplace_back(label); paintedType=type; } }
int roleFont(Type,const Frame&) { return 1; } int weight(Type) { return 1; }
int textWidth(const GfxRenderer&,int,const char* label,int,int) { return 10*int(std::strlen(label)); }
'''+production+r'''
int main() {
 GfxRenderer renderer; Frame frame;
 for(const char* label:{"Back · Select", "Back · Select · Previous · Next", "Select", "Previous"}) {
  painted.clear(); footer(renderer,frame,"",label,nullptr);
  bool found=!painted.empty() && painted.front().find(label)!=std::string::npos;
  assert(found == !CROSSINK_APP_CAP_TOUCH);
 }
 // A hint too wide for the native caption keeps every word on surfaces by
 // using the compact caption face; it is never cut to an ellipsis.
 frame.surface=true; painted.clear();
 footer(renderer,frame,"","Back · Select · Previous · Next","BookSync · Series");
 if(!CROSSINK_APP_CAP_TOUCH) assert(painted.size()==1 && painted[0]=="Back · Select · Previous · Next · BookSync · Series" && paintedType==Type::CoverCaption);
 painted.clear(); footer(renderer,frame,"","Select",nullptr);
 if(!CROSSINK_APP_CAP_TOUCH) assert(paintedType==Type::Caption);
 frame.surface=false;
 painted.clear();footer(renderer,frame,"","Tap a choice",nullptr);
 assert(painted.empty() == bool(CROSSINK_APP_CAP_TOUCH));
 // The current native kit combines bezel hints. Touch pagination controls
 // are drawn/hit-tested by CatalogScreen, independently of optional footer copy.
 for(bool touch:{false,true}) {
  frame.touch=touch; painted.clear();footer(renderer,frame,"","Library","‹ 1 / 6 ›");
  if(touch || CROSSINK_APP_CAP_TOUCH) assert(painted.empty());
  else assert(painted.size()==1 && painted[0]=="Library · ‹ 1 / 6 ›");
 }
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'test.cpp').write_text(code)
 for touch in (0,1):
  subprocess.run(['c++','-std=c++17',f'-DCROSSINK_APP_CAP_TOUCH={touch}',str(p/'test.cpp'),'-o',str(p/'test')],check=True)
  subprocess.run([str(p/'test')],check=True)
print('Production footer: touch capability suppresses physical hints; button and touch guidance preserved PASS')
