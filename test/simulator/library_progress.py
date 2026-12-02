#!/usr/bin/env python3
"""Normal Library worker -> scoped progress/F20 -> real Library rows and badge."""
from pathlib import Path
import os, subprocess, sys, tempfile
from PIL import Image
root=Path(__file__).resolve().parents[2]
profile=sys.argv[1]
assert profile in ('x4-pro-simulator','x4-classic-simulator','simulator-X3')
out=Path(sys.argv[2]).resolve();out.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-progress-') as tmp:
    sd=Path(tmp)/'fs_';sd.mkdir()
    for title in ('Alpha progress','Beta complete','Gamma finished','Delta absent','Unmatched local'):
        (sd/(title+'.txt')).write_text(title+'\nRetained local content.\n')
    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',CROSSPOINT_SIM_SD=str(sd),BOOKSYNC_NORMAL_PROGRESS_SCENARIO=str(out))
    result=subprocess.run([str(root/'.pio/build'/profile/'program')],cwd=tmp,env=env,capture_output=True,text=True,timeout=180)
    log=result.stdout+result.stderr;(out/'scenario.log').write_text(log)
    if result.returncode or 'BookSync normal progress scenario PASS' not in log:
        raise SystemExit(f'Progress scenario failed ({result.returncode}); see {out / "scenario.log"}')
    positions=list((sd/'.crosspoint').glob('txt_*/progress.bin'))
    assert len(positions)==4
    assert all(p.read_bytes()==bytes([7, 0, 19, 0, 0, 0]) for p in positions)
    Image.open(out/'normal-sync-progress.pgm').save(out/'normal-sync-progress.png')
print(profile+': real normal sync, once-per-book fetch, 404, percentages and finished badges PASS')

# Actual native book/global files recover from both asymmetric transaction cuts.
for cut in ('book', 'totals'):
    with tempfile.TemporaryDirectory(prefix='booksync-incoming-') as tmp:
        sd=Path(tmp)/'fs_';sd.mkdir()
        for title in ('Alpha progress','Beta complete','Gamma finished','Delta absent'):
            (sd/(title+('.TXT' if title=='Alpha progress' else '.txt'))).write_text(title+'\nRetained local content.\n')
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',CROSSPOINT_SIM_SD=str(sd),
                 BOOKSYNC_NORMAL_PROGRESS_SCENARIO=str(out),BOOKSYNC_NORMAL_PROGRESS_COMPLETION_ONLY='1')
        program=str(root/'.pio/build'/profile/'program')
        interrupted=subprocess.run([program],cwd=tmp,env=dict(env,BOOKSYNC_INCOMING_COMPLETION_CUT=cut),capture_output=True,text=True,timeout=120)
        assert interrupted.returncode==86, (cut,interrupted.returncode)
        positions={p:p.read_bytes() for p in (sd/'.crosspoint').glob('txt_*/progress.bin')}
        recovered=subprocess.run([program],cwd=tmp,env=env,capture_output=True,text=True,timeout=120)
        (out/('incoming-reboot-'+cut+'.log')).write_text(recovered.stdout+recovered.stderr)
        assert recovered.returncode==0 and 'BookSync incoming completion reboot PASS' in recovered.stdout+recovered.stderr, cut
        assert all(p.read_bytes()==data for p,data in positions.items())
print(profile+': incoming native book/global crash recovery and duplicate completion PASS')
