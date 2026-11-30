#!/usr/bin/env python3
"""C5 live production Library/store/screens, synthetic input and card failures."""
from pathlib import Path
import os, subprocess, sys, tempfile
from presentation_kit import check_geometry
root=Path(__file__).resolve().parents[2]
profile=sys.argv[1]
assert profile in ('x4-pro-simulator','x4-classic-simulator','simulator-X3')
out=Path(sys.argv[2]).resolve()
MODES=('empty','summary','export','failed','basic','clear','first','news','setup','review','upgrader','confirm-back','progress-back','basic-back','clear-back','active-back','storage','storage-ready','storage-low','storage-missing','storage-unknown')
selected=sys.argv[3:] or MODES
assert all(mode in MODES for mode in selected)
for mode in selected:
    target=out/mode
    target.mkdir(parents=True,exist_ok=True)
    for pattern in ('*.pgm','*.png','scenario.log','export.txt'):
        for generated in target.glob(pattern):generated.unlink()
    if (target/'reboot').exists():
        for generated in (target/'reboot').glob('*'):
            if generated.is_file():generated.unlink()
    geometry=target/'geometry.txt'; geometry.write_text('')
    with tempfile.TemporaryDirectory(prefix='booksync-c5-') as tmp:
        sd=Path(tmp)/'fs_'; sd.mkdir()
        (sd/'books').mkdir(); (sd/'books/preserved.txt').write_text('Saved reading remains here.\n')
        (sd/'.booksync').mkdir(); (sd/'.booksync/preserved.pending').write_bytes(b'pending preservation proof')
        if mode=='upgrader':(sd/'.crosspoint').mkdir()
        if mode in ('failed','storage'):
            (sd/'BookSync').mkdir(); (sd/'BookSync/recovery').write_text('storage failure: path is a file')
        preview=mode.startswith('storage-')
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',CROSSPOINT_SIM_SD=str(sd),
                 BOOKSYNC_RECOVERY_CAPTURES=str(target),BOOKSYNC_RECOVERY_MODE='storage-preview' if preview else mode,BOOKSYNC_KIT_GEOMETRY=str(geometry))
        if preview:env['BOOKSYNC_RECOVERY_STORAGE_FACTS']=mode.removeprefix('storage-')
        if mode in ('summary','export','failed','storage','clear','clear-back'):env['BOOKSYNC_RECOVERY_TEST_PANIC']='1'
        run=subprocess.run([str(Path(os.environ.get('PLATFORMIO_BUILD_DIR', str(root/'.pio/build')))/profile/'program')],cwd=tmp,env=env,capture_output=True,text=True,timeout=120)
        (target/'scenario.log').write_text(run.stdout+run.stderr)
        assert run.returncode==0 and 'BookSync C5 PASS' in run.stdout+run.stderr,(mode,target/'scenario.log')
        required={'confirm-back':'export-confirm','progress-back':'export-progress',
                  'basic-back':'recovery-start','active-back':'recovery-active','clear-back':'report-clear'}
        if mode in required:assert (target/(required[mode]+'.pgm')).is_file(),('missing live modal',mode)
        check_geometry(geometry)
        if preview:assert all((target/(label+'.pgm')).is_file() for label in ('settings-entry','storage','back'))
        exported=sd/'BookSync/recovery/reports.txt'
        if mode in ('export','storage'):
            text=exported.read_text(); assert text.startswith('BookSync recovery format 2\n') and text.count('Report ')==1 and 'Firmware ' in text and 'identity unavailable' not in text and '; source ' in text
            (target/'export.txt').write_text(text)
        if mode=='storage':
            assert all((target/(label+'.pgm')).is_file() for label in ('storage','storage-back','retry-done','settings-storage','back'))
            assert (target/'export-failed.pgm').read_bytes()==(target/'storage-back.pgm').read_bytes(), 'Back restores exact failed-report pixels'
        if mode in ('clear','confirm-back','progress-back'):assert not exported.exists()
        assert (sd/'books/preserved.txt').read_text()=='Saved reading remains here.\n'
        assert (sd/'.booksync/preserved.pending').read_bytes()==b'pending preservation proof'
        if mode in ('basic','first','news','clear','upgrader'):
            restart=target/'reboot'; restart.mkdir(exist_ok=True)
            env['BOOKSYNC_RECOVERY_CAPTURES']=str(restart); env['BOOKSYNC_RECOVERY_MODE']='persisted'
            env.pop('BOOKSYNC_RECOVERY_TEST_PANIC',None)
            again=subprocess.run([str(Path(os.environ.get('PLATFORMIO_BUILD_DIR', str(root/'.pio/build')))/profile/'program')],cwd=tmp,env=env,capture_output=True,text=True,timeout=120)
            (restart/'scenario.log').write_text(again.stdout+again.stderr)
            assert again.returncode==0 and 'BookSync C5 PASS' in again.stdout+again.stderr,(mode,restart/'scenario.log')
print(f'C5 {profile}: {len(selected)} live scenarios PASS')
