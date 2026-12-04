#!/usr/bin/env python3
"""Device-pixel previews and navigation regressions; no mockup comparison."""
from pathlib import Path
import os, subprocess, sys, tempfile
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
 for scene in ('home','library','settings','device-settings'):
  image=Image.open(out/(scene+'.pgm'))
  assert image.size==((480,800) if name=='x4-pro' else (528,792)),image.size
  assert image.getextrema()[0] < 128, scene
  image.save(out/(scene+'.png'))
  labels=(out/(scene+'.txt')).read_text()
  assert not ({'Previous', 'Next'} & set(labels.splitlines())) if name=='x4-pro' else True
  if scene=='settings':
   assert 'Device settings' in labels, labels
   assert 'Older software may miss changes' not in labels
   assert labels.splitlines().count('Settings')==1, labels
  if scene=='device-settings':
   assert 'Screen and display' in labels and 'Button shortcuts' in labels, labels
   assert '…' not in labels, labels
 print(f'{name}: four device-pixel screens, footer capability and menu regressions PASS')
