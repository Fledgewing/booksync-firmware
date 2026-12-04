"""Keep 0.11 physical sizing and device-first navigation independent of profile."""
from pathlib import Path
import subprocess, tempfile
root=Path(__file__).resolve().parents[3]
with tempfile.TemporaryDirectory() as d:
 p=Path(d)
 (p/'test.cpp').write_text('#include "booksync/interface/DeviceMetrics.h"\nusing booksync::DeviceMetrics;\nstatic_assert(DeviceMetrics::target(true)==44 && DeviceMetrics::target(false)==44);\nstatic_assert(DeviceMetrics::padding==12 && DeviceMetrics::gap==8);\nint main(){}\n')
 subprocess.run(['c++','-std=c++17','-I'+str(root/'src'),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
s=(root/'src/components/BookSyncPresentation.cpp').read_text()
font=s[s.index('int font('):s.index('PixelFace sansFace')]
assert 'return UI_12_FONT_ID' in font and 'return UI_10_FONT_ID' in font
assert 'textDevice ? UI_12' not in font
s=(root/'src/booksync/system/Bootstrap.cpp').read_text()
menu=s[s.index('class HomeSettingsActivity final'):s.index('class ShellActivity final')]
assert 'StrId::STR_SETTINGS_TITLE,' not in menu
assert 'return labels[actionIndex(i)]' in menu
# Compile the production index mapping; every retained route must keep its original action.
a=menu.index('  static unsigned actionIndex(');b=menu.index('\n',a)
production=menu[a:b].strip().replace('static unsigned','constexpr unsigned')
with tempfile.TemporaryDirectory() as d:
 p=Path(d)
 expected=[0,1,2,3,4,6,7,8,9,10,11,12,13]
 checks='\n'.join(f'static_assert(actionIndex({i})=={value});' for i,value in enumerate(expected))
 (p/'mapping.cpp').write_text(production+'\n'+checks+'\nint main(){}\n')
 subprocess.run(['c++','-std=c++17',str(p/'mapping.cpp'),'-o',str(p/'mapping')],check=True)
home=s[s.index('void paintDeviceHome()'):s.index('const char* pageLabel')]
assert 'tr(STR_HOME_PREV)' not in home and 'tr(STR_HOME_NEXT)' not in home
assert 'std::min(maximum, 50 + rows * physicalTarget() + 12)' in s
catalog=(root/'src/booksync/system/CatalogScreen.cpp').read_text()
assert 'const bool nativeBody = face == UI_10_FONT_ID' in catalog and 'nativeBody ? 256' in catalog
print('Device sizing/navigation: 44px rows, 12px padding, 8px gap, native font IDs, menu actions and touch hints PASS')
