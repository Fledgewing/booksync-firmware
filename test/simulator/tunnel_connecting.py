#!/usr/bin/env python3
"""Production Library tunnel status and Back route, using synthetic fixtures only."""
from pathlib import Path
import os,sys,subprocess,tempfile,json,hashlib,time
root=Path(__file__).resolve().parents[2]
profile=sys.argv[1];out=Path(sys.argv[2]).resolve();out.mkdir(parents=True,exist_ok=True)
program=root/'.pio/build'/profile/'program'
started=time.time()
with tempfile.TemporaryDirectory(prefix='tunnel-status-') as d:
 env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',SDL_RENDER_DRIVER='software',
          BOOKSYNC_CI_POST_SETUP='1',BOOKSYNC_CATALOG_CAPTURES=str(out),BOOKSYNC_SYNC_FAILURE='connecting',
          BOOKSYNC_KIT_GEOMETRY=str(out/'kit-geometry.txt'),
          CROSSPOINT_SIM_SD=str(Path(d)/'fs_'))
 run=subprocess.run([str(program)],cwd=d,env=env,capture_output=True,text=True,timeout=90)
 (out/'native.log').write_text(run.stdout+run.stderr)
 assert run.returncode==0 and 'BookSync tunnel status PASS' in run.stdout+run.stderr, (run.returncode, (run.stdout+run.stderr)[-1200:])
 geometry=json.loads((out/'library.geometry.json').read_text())
 labels=[t['label'] for t in geometry['texts']]
 assert 'Connecting through Tailscale…' in ' '.join(labels),labels
 assert 'Retry' not in labels
 assert (out/'library.pgm').stat().st_size>1000
 if profile=='x4-pro-simulator':assert not any('Back · Select' in s for s in labels)
if profile!='simulator-X3':
 widget=out/'widget';widget.mkdir(exist_ok=True)
 with tempfile.TemporaryDirectory(prefix='tunnel-widget-') as d:
  env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',BOOKSYNC_CI_POST_SETUP='1',
           BOOKSYNC_SYNC_WIDGET_CAPTURES=str(widget),BOOKSYNC_TUNNEL_WIDGET='1',CROSSPOINT_SIM_SD=str(Path(d)/'fs_'))
  run=subprocess.run([str(program)],cwd=d,env=env,capture_output=True,text=True,timeout=120)
  (widget/'native.log').write_text(run.stdout+run.stderr)
  assert run.returncode==0 and 'BookSync Sync widget PASS' in run.stdout+run.stderr
  assert 'BookSync tunnel widget projection PASS' in run.stdout+run.stderr
  assert (widget/'empty.pgm').stat().st_size>1000
memory=out/'copy-memory';memory.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(prefix='copy-memory-') as d:
 env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',SDL_RENDER_DRIVER='software',
          BOOKSYNC_CI_POST_SETUP='1',BOOKSYNC_CATALOG_CAPTURES=str(memory),BOOKSYNC_COPY_MEMORY='1',
          BOOKSYNC_KIT_GEOMETRY=str(memory/'kit-geometry.txt'),
          CROSSPOINT_SIM_SD=str(Path(d)/'fs_'))
 run=subprocess.run([str(program)],cwd=d,env=env,capture_output=True,text=True,timeout=180)
 (memory/'native.log').write_text(run.stdout+run.stderr)
 assert run.returncode==0 and 'BookSync copy memory PASS' in run.stdout+run.stderr
 labels=[t['label'] for t in json.loads((memory/'download-failed.geometry.json').read_text())['texts']]
 text=' '.join(labels)
 assert 'Not enough free memory.' in text,text
 assert 'Connection lost' not in text and "Can't reach your server" not in text,text
 geometry=json.loads((memory/'download-failed.geometry.json').read_text())
 body=next(t for t in geometry['texts'] if 'Not enough free memory.' in t['label'])
 body_bottom=max(t['ink'][1]+t['ink'][3] for t in geometry['texts'] if t['slot']==body['slot'])
 button_top=min(c['bounds'][1] for c in geometry['controls'] if c['layer']==body['layer'])
 assert body_bottom+8<=button_top, (body_bottom,button_top,'memory text crowds actions')
(out/'tunnel-result.json').write_text(json.dumps(dict(profile=profile,exit=0,started_at_unix=started,
 program_sha256=hashlib.sha256(program.read_bytes()).hexdigest(),status='translated tunnel status; live Back'),indent=2))
print(profile+': translated Library tunnel status, native Back and widget fixture PASS')
