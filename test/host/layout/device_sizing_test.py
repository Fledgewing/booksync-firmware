"""Keep 0.11 physical sizing and device-first navigation independent of profile."""
from pathlib import Path
import re, subprocess, tempfile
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
# Compile the exact production destinations and labels in both report states.
with tempfile.TemporaryDirectory() as d:
 p=Path(d)
 labels=['STR_HOME_WIDGETS','STR_REMINDERS','STR_C4_HUB_TITLE','STR_REFRESH_FULL',
         'STR_SAVED_CHANGES','STR_C4_STORAGE','STR_SAVED_RESET','STR_RECOVERY_CRASH_SUMMARY_TITLE','STR_BACK']
 (p/'I18nKeys.h').write_text('enum class StrId { '+','.join(labels)+' };\n')
 pairs=list(zip(('Widgets','RemindersPage','Device','Sync','ChangesPage','StoragePage','Reset'),labels))
 checks=[]
 for report in (False,True):
  state='true' if report else 'false'
  expected=pairs+([('Restart','STR_RECOVERY_CRASH_SUMMARY_TITLE')] if report else [])
  checks.append(f'static_assert(Menu::count({state})=={len(expected)});')
  for i,(dest,label) in enumerate(expected):
   checks.append(f'static_assert(Menu::item({i},{state}).destination==Menu::Destination::{dest});')
   checks.append(f'static_assert(settingsMenuLabel(Menu::item({i},{state}).label)==StrId::{label});')
  checks.append(f'static_assert(Menu::item({len(expected)},{state}).destination==Menu::Destination::Back);')
 label_source=s[s.index('constexpr StrId settingsMenuLabel('):s.index('class HomeSettingsActivity final')]
 (p/'menu.cpp').write_text('#include <I18nKeys.h>\n#include "booksync/ui/settings/HomeSettingsMenu.h"\nusing namespace booksync;\nusing Menu=booksync::HomeSettingsMenu;\n'+label_source+'\n'.join(checks)+'\nint main(){}\n')
 subprocess.run(['c++','-std=c++17','-I'+str(p),'-I'+str(root/'src'),str(p/'menu.cpp'),'-o',str(p/'menu')],check=True)
assert 'homeLibrary().recoveryView().reports' in menu
assert 'RecoveryScene::FirstRun' not in menu and 'RecoveryScene::News' not in menu
home=s[s.index('void paintDeviceHome()'):s.index('const char* pageLabel')]
assert 'tr(STR_HOME_PREV)' not in home and 'tr(STR_HOME_NEXT)' not in home
# Card Home: every tab and focus move is one action; geometry lives in HomeCards.h.
assert 'homecards::plan(' in s and 'openTab(homecards::Tab::Library)' in s
assert 'openTab(homecards::Tab::Settings)' in s
catalog=(root/'src/booksync/system/CatalogScreen.cpp').read_text()
# A role qualifier may precede the native-face check. Inspect the selector,
# rather than requiring a particular conjunction order at its declaration.
selector = re.search(r'const bool nativeBody\s*=\s*([^;]+);', catalog)
assert selector and 'face == UI_10_FONT_ID' in selector.group(1)
assert '!paintingDialog_' in selector.group(1) and 'size >= 18' in selector.group(1)
assert 'size < 29' in selector.group(1) and 'nativeBody ? 256' in catalog
print('Device sizing/navigation: 44px rows, 12px padding, 8px gap, native font IDs, exact normal/report menus (7/8 destinations) and touch hints PASS')
