"""Home paint dispatch must link only enabled card renderers, including C3 opt-ins."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
source = (root / 'src/booksync/system/Bootstrap.cpp').read_text()
start = source.index('        switch (shape) {', source.index('  void paintDeviceHome()'))
end = source.index('\n      }\n      // More cards', start)
dispatch = source[start:end]
start = source.index('  bool textEditorLayout() const {')
end = source.index('  bool deviceHome()', start)
policy = source[start:end]
code = r'''
#include <cassert>
#include "booksync/ui/HomeCards.h"
using namespace booksync;
using homecards::Shape;
Shape painted;
unsigned calls;
struct Widgets { struct Page { bool textOnly = false; } value; const Page& page() const { return value; } };
struct Home {
  Widgets* widgets = nullptr;
POLICY
};
#define PAINTER(name, value) void name(int, int) { painted = Shape::value; ++calls; }
PAINTER(paintHeroCard, Hero)
PAINTER(paintListCard, List)
PAINTER(paintPlainCard, Plain)
#if BOOKSYNC_WIDGET_STATS || BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_BATTERY
PAINTER(paintStatCard, Stat)
#endif
#if BOOKSYNC_WIDGET_SYNC
PAINTER(paintActionCard, Action)
#endif
#if BOOKSYNC_WIDGET_LIBRARY || BOOKSYNC_WIDGET_QUICK_CONTROLS || BOOKSYNC_WIDGET_LIGHT
PAINTER(paintMenuCard, Menu)
#endif
void paint(Shape shape) {
  const int b = 0, i = 0;
DISPATCH
}
int main() {
  Home home;
#if CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
  // X3's device policy must not need the projected flag (or its owner) to
  // select its only supported editor presentation.
  assert(home.textEditorLayout());
#else
  Widgets widgets;
  home.widgets = &widgets;
  assert(!home.textEditorLayout());
  widgets.value.textOnly = true;
  assert(home.textEditorLayout());
#endif
  for (unsigned k = 0; k < unsigned(WidgetKind::Count); ++k) {
    const auto kind = WidgetKind(k);
    if (!widgetBuilt(kind)) continue;
    calls = 0;
    paint(homecards::cardShape(kind));
    assert(calls == 1 && painted == homecards::cardShape(kind));
  }
}
'''.replace('DISPATCH', dispatch).replace('POLICY', policy)
with tempfile.TemporaryDirectory(prefix='home-card-dispatch-') as directory:
    work = Path(directory)
    (work / 'test.cpp').write_text(code)
    profiles = [[], ['BOOKSYNC_WIDGET_C3=1']]
    profiles += [['BOOKSYNC_WIDGET_C3=1', 'BOOKSYNC_WIDGET_' + feature + '=1']
                 for feature in ('WEEK', 'CLOCK', 'BATTERY', 'SYNC', 'LIBRARY', 'QUICK_CONTROLS', 'LIGHT')]
    for flags in profiles:
        flags = [*flags, 'CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS=' + ('1' if flags else '0')]
        subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-Wall', '-Wextra',
                        '-I' + str(root / 'src'), *['-D' + flag for flag in flags],
                        str(work / 'test.cpp'), '-o', str(work / 'test')], check=True)
        subprocess.run([str(work / 'test')], check=True)
print('Home card dispatch: full, C3 and seven C3 feature opt-ins PASS')
