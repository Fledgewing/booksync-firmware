#!/usr/bin/env python3
"""Approved Discover/Recommended states, native actions and X3 exclusion."""
from pathlib import Path
import os,subprocess,sys,tempfile
def check_recommended_pixels(path, classic=False):
 magic,size,maximum,data=path.read_bytes().split(b'\n',3)
 assert magic==b'P5' and size==b'480 800' and maximum==b'255'
 def bounds(box):
  points=[(x,y) for y in range(box[1],box[3]) for x in range(box[0],box[2]) if data[(302+y)*480+12+x]<128]
  assert points
  return min(x for x,y in points),min(y for x,y in points),max(x for x,y in points)+1,max(y for x,y in points)+1
 assert any(data[(302+y)*480+12+x]<=96 for y in (85,86) for x in range(22,43)), 'compact approved cover must retain artwork strokes instead of faint footer specks'
 cover=bounds((9,28,56,105));assert cover==(11,32,53,96),('approved Recommended cover',cover)
 # The Classic focused fixture has a one-pixel earlier ink edge than the touch fixture.
 title_x=62 if classic else 63
 title=bounds((58,30,190,65));assert title[0]==title_x and abs(title[1]-48)<=1,('approved Recommended title',title)
 caption=bounds((58,66,215,85));assert caption[0]==63 and abs(caption[1]-73)<=1 and caption[3]-caption[1]<=10,('approved Recommended caption',caption)

root=Path(__file__).resolve().parents[2];profile=sys.argv[1]
assert profile in ('x4-pro-simulator','x4-classic-simulator','simulator-X3')
out=root/'reports'/profile/'personal-cards';out.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-personal-cards-') as directory:
 env=dict(os.environ,SDL_VIDEODRIVER='dummy',BOOKSYNC_APPROVED_COVERS=str(root/'test/fixtures/f40w-covers'), SDL_AUDIODRIVER='dummy',BOOKSYNC_PERSONAL_CARDS_CAPTURES=str(out),CROSSPOINT_SIM_SD=str(Path(directory)/'fs_'))
 result=subprocess.run([str(root/'.pio/build'/profile/'program')],cwd=directory,env=env,capture_output=True,text=True,timeout=900)
 log=result.stdout+result.stderr;(out/'cards.log').write_text(log)
 assert result.returncode==0 and 'BookSync personal cards PASS:' in log,f'Personal cards {profile} failed: {out}/cards.log'
 assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
 assert len(list(out.glob('*.pgm')))==(1 if profile=='simulator-X3' else 25 if profile=='x4-classic-simulator' else 17)
if profile!='simulator-X3': check_recommended_pixels(out/('known-recommended-focused.pgm' if profile=='x4-classic-simulator' else 'known.pgm'), profile=='x4-classic-simulator')
print(f'BookSync personal cards {profile}: states/Another/All/Back/X3 PASS')

if profile != 'simulator-X3':
    from widget_action_pixels import shape
    expected=shape(out/'history.reference',(0,0,240,64))
    for scene in ('known','stale'):
        assert shape(out/(scene+'.pgm'),(70,368,230,387)) == expected, 'complete native 10px regular Recommended provenance'
