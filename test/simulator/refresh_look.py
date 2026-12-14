#!/usr/bin/env python3
"""Native device pixels from production refresh, persisted stage and recovery controller."""
from pathlib import Path
import os,subprocess,sys,tempfile
from PIL import Image
root=Path(__file__).resolve().parents[2];profile=sys.argv[1]
assert profile in ('x4-pro-simulator','simulator-X3')
name='x4-pro' if profile=='x4-pro-simulator' else 'default'
out=root/'reports/device-look/refresh'/name;out.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory(prefix='refresh-look-') as d:
 env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',SDL_RENDER_DRIVER='software',
   BOOKSYNC_CI_POST_SETUP='1',BOOKSYNC_REFRESH_LOOK=str(out),CROSSPOINT_SIM_SD=str(Path(d)/'sd'))
 r=subprocess.run([str(root/'.pio/build'/profile/'program')],cwd=d,env=env,capture_output=True,text=True,timeout=180)
 (out/'scenario.log').write_text(r.stdout+r.stderr)
 assert r.returncode==0,(r.returncode,out/'scenario.log')
 for state in ('progress','preparing','memory-pause'):
  im=Image.open(out/(state+'.pgm'));assert im.size==((480,800) if name=='x4-pro' else (528,792));assert im.getextrema()[0]<128
  im.save(out/(state+'.png'));labels=(out/(state+'.txt')).read_text();flat=' '.join(labels.split())
  assert 'Library refresh' in labels and 'Back' in labels
  if name=='x4-pro':
   assert 'Select' not in labels and 'Back ·' not in labels
   assert labels.splitlines().count('Back')==0, 'Touch uses only header Back'
  else:assert sum(line in ('Back','› Back') for line in labels.splitlines())==1, 'Button devices use one Back action'
  if state=='progress':
   assert 'This step: 7600 / 10020 books' in labels and 'Step 2 of 3: Saving book details' in flat
   assert 'Overall: 60%' in labels and 'min remaining' not in labels
  if state=='preparing':assert 'Preparing…' in labels and 'Not enough free memory.' not in labels
  if state=='memory-pause':
   assert 'Refresh paused to free memory. Nothing is lost.' in flat and 'Start over' in labels
   assert 'Start over resumes the saved refresh.' in flat and 'saved library stays available' in flat
 print(name,'refresh progress/Preparing/memory pause: real device pixels PASS')

# Two actual native process lifetimes, same SD. First must exit through the
# production restart branch; boot consumes Pending before recovery, and the
# second failed attempt must paint Preparing then stop at Memory without reboot.
with tempfile.TemporaryDirectory(prefix='refresh-restart-') as d:
 env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',SDL_RENDER_DRIVER='software',
   BOOKSYNC_CI_POST_SETUP='1',BOOKSYNC_REFRESH_LOOK=str(out),BOOKSYNC_REFRESH_RESTART_PROBE='1',
   CROSSPOINT_SIM_SD=str(Path(d)/'sd'))
 for boot,expected in ((1,75),(2,0)):
  r=subprocess.run([str(root/'.pio/build'/profile/'program')],cwd=d,env=env,capture_output=True,text=True,timeout=180)
  (out/('restart-'+str(boot)+'.log')).write_text(r.stdout+r.stderr)
  assert r.returncode==expected,(boot,r.returncode,out/('restart-'+str(boot)+'.log'))
 print(name,'two-process persisted one-time warm restart PASS')
