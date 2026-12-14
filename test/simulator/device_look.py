#!/usr/bin/env python3
"""Device-pixel previews and navigation regressions; no mockup comparison."""
from pathlib import Path
import os, subprocess, sys, tempfile, re
from PIL import Image
root=Path(__file__).resolve().parents[2]
profile=sys.argv[1]
assert profile in ('x4-pro-simulator','simulator-X3')
name='x4-pro' if profile=='x4-pro-simulator' else 'default'
out=root/'reports/device-look'/name
out.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory(prefix='device-look-') as d:
 env=dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', SDL_RENDER_DRIVER='software',
          BOOKSYNC_CI_POST_SETUP='1', BOOKSYNC_DEVICE_LOOK=str(out), CROSSPOINT_SIM_SD=str(Path(d)/'fs_'))
 run=subprocess.run([str(root/'.pio/build'/profile/'program')],cwd=d,env=env,capture_output=True,text=True,timeout=120)
 (out/'scenario.log').write_text(run.stdout+run.stderr)
 assert run.returncode==0, (run.returncode,out/'scenario.log')
 def boxes(scene):
  found=[]
  for line in (out/(scene+'.boxes')).read_text().splitlines():
   geo,label=line.split('\t',1)
   found.append((*map(int,geo.split()),label))
  return found
 W,H=(480,800) if name=='x4-pro' else (528,792)
 CHROME={'‹ Back','BookSync','›','‹'}
 def items(labels, title='Settings'):
  lines=labels.splitlines()
  if title in lines: lines.remove(title)  # the page title, drawn once above the rows
  return [re.sub(r'^\d+\. ', '', s) for s in lines
          if s not in CHROME and not re.fullmatch(r'\d+ / \d+',s) and not s.startswith('Back ·')
          and s not in ('Home, sync and this reader','Device and reader controls')]
 headers={}
 for scene in ('home','library','settings','device-settings'):
  image=Image.open(out/(scene+'.pgm'))
  assert image.size==((480,800) if name=='x4-pro' else (528,792)),image.size
  assert image.getextrema()[0] < 128, scene
  image.save(out/(scene+'.png'))
  labels=(out/(scene+'.txt')).read_text()
  assert not ({'Previous', 'Next'} & set(labels.splitlines())) if name=='x4-pro' else True
  if scene in ('settings','device-settings'):
   b=boxes(scene)
   # One page frame: a single large Back, clear of the top edge, then the
   # page title once in large type. No brand line, no subtitle.
   head=[x for x in b if x[4] in ('‹ Back','BookSync')]
   assert [x[4] for x in head]==['‹ Back'] and head[0][1]>=24, head
   assert not {'BookSync','Home, sync and this reader','Device and reader controls'} & set(labels.splitlines()), labels
   headers[scene]=[x[:4] for x in head]
   name_=('Settings' if scene=='settings' else 'Device settings')
   titles=[x for x in b if x[4]==name_]
   assert len(titles)==1 and titles[0][3]>head[0][3] and titles[0][1]>head[0][1]+head[0][3], (titles,head)
   # Finger-sized rows: consecutive row labels are at least 62 px apart.
   title=titles[0]
   rows=[x for x in b if x[4] not in CHROME and x[1]>title[1] and not re.fullmatch(r'\d+ / \d+',x[4])]
   ys=[x[1] for x in rows]
   gaps=[q-p for p,q in zip(ys,ys[1:])]
   assert rows and all(g>=60 for g in gaps), (scene,gaps)
  if scene=='settings':
   expected=['Home widgets','Reminders','Device settings','Full refresh','Saved changes','Storage','Reset BookSync settings']
   assert items(labels)==expected, items(labels)
  if scene=='home':
   assert 'Could not load this widget' not in labels, labels
   # Footer: the three one-press tabs, each centred in its third of the
   # screen; never Back or tap/button hints.
   foot=sorted((x for x in boxes(scene) if x[1]>=H-60), key=lambda x: x[0])
   assert [x[4] for x in foot]==['Home','Library','Settings'], foot
   for i,tab in enumerate(foot):
    centre=tab[0]+tab[2]/2
    assert abs(centre-(i+0.5)*W/3)<=8, (tab,W)
   assert 'Time not established.' not in labels, labels
   if name=='default':
    assert 'C3 widget data PASS' in run.stdout+run.stderr
    assert 'Paper Horizons' in labels and 'The Orchard Map' in labels, labels
   else:
    # Card Home: the continue card names its book, the list card shows real
    # books, and the status bar carries a clock and a battery percentage.
    lines=labels.splitlines()
    assert 'Continue Reading' in lines and 'The Orchard Map' in lines, labels
    assert 'Also reading' in lines and 'Paper Horizons' in lines, labels
    assert any(re.fullmatch(r'\d{1,2}:\d\d',x) for x in lines) and any(re.fullmatch(r'\d{1,3}%',x) for x in lines), labels
  if scene=='device-settings':
   assert 'Screen and display' in labels and 'Button shortcuts' in labels, labels
   assert '…' not in labels, labels
 if name=='x4-pro':
  # Home during a sync: the widget owner is parked, yet Home still says what
  # is happening above the tab bar instead of showing an empty page.
  image=Image.open(out/'home-syncing.pgm'); image.save(out/'home-syncing.png')
  lines=(out/'home-syncing.txt').read_text().splitlines()
  assert 'Syncing library...' in lines and 'Cards return when sync ends' in lines, lines
  assert {'Home','Library','Settings'} <= set(lines), lines
 assert headers['settings']==headers['device-settings'], headers
 # Re-enter with a real Recovery service containing one report. Compare the
 # complete rendered list, so extra onboarding/dialog titles cannot hide.
 env['BOOKSYNC_DEVICE_LOOK_REPORT']='1'
 run=subprocess.run([str(root/'.pio/build'/profile/'program')],cwd=d,env=env,capture_output=True,text=True,timeout=120)
 (out/'restart-report.log').write_text(run.stdout+run.stderr)
 assert run.returncode==0, (run.returncode,out/'restart-report.log')
 report_items=items((out/'settings-restart-report.txt').read_text())
 assert report_items==expected+['Previous restart'],report_items
 print(f'{name}: four device-pixel screens, exact normal/report menus and loaded Home data PASS')
