#!/usr/bin/env python3
"""B3 through the production Library, admitted worker, F32, renderer and input.
Only transport and flash hardware are synthetic; reboot uses a fresh process.
"""
from pathlib import Path
import os,sys,subprocess,tempfile,json,hashlib
from presentation_kit import check_geometry
ROOT=Path(__file__).resolve().parents[2]
profile=sys.argv[1];assert profile in ('x4-pro-simulator','x4-classic-simulator','simulator-X3')
out=Path(sys.argv[2]).resolve();out.mkdir(parents=True,exist_ok=True)
modes=sys.argv[3:] or ['cancel','network','signature','root','board','layout','space','deferred','no-rollback','install','fault']
program=ROOT/'.pio/build'/profile/'program'
receipts=[]
for mode in modes:
 with tempfile.TemporaryDirectory(prefix='booksync-c3-ui-') as tmp:
  sd=Path(tmp)/'sd';sd.mkdir();(sd/'books').mkdir();(sd/'books/preserved.txt').write_text('Saved books remain here.\n')
  def run(current,expected):
   dest=out/current;dest.mkdir(parents=True,exist_ok=True)
   for old in dest.glob('*.pgm'):old.unlink()
   geometry=dest/'geometry.txt';geometry.write_text('')
   env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',CROSSPOINT_SIM_SD=str(sd),BOOKSYNC_UPDATE_UI_CAPTURES=str(dest),BOOKSYNC_UPDATE_UI_MODE=current,BOOKSYNC_KIT_GEOMETRY=str(geometry))
   with (dest/'scenario.log').open('w') as log:
    p=subprocess.run([str(program)],cwd=tmp,env=env,text=True,stdout=log,stderr=subprocess.STDOUT,timeout=120)
   assert p.returncode==expected,(current,p.returncode,dest/'scenario.log')
   frames,texts=check_geometry(geometry)
   assert (sd/'books/preserved.txt').read_text()=='Saved books remain here.\n'
   receipts.append(dict(mode=current,exit=p.returncode,frames=frames,text_runs=texts,captures=sorted(f.name for f in dest.glob('*.pgm'))))
  run(mode,86 if mode=='install' else 87 if mode=='fault' else 0)
  if mode=='install':run('success',86);run('returned',0)
  if mode=='fault':run('interrupted',0)
(out/'receipt.json').write_text(json.dumps(dict(profile=profile,program_sha256=hashlib.sha256(program.read_bytes()).hexdigest(),scenarios=receipts),indent=2)+'\n')
print(f'C3 UI {profile}: {len(receipts)} live scenarios PASS')
