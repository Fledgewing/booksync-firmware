#!/usr/bin/env python3
"""C4 real Settings -> Library -> retained stores; no scene assignment fixtures."""
from pathlib import Path
import os, subprocess, sys, tempfile, zlib, struct, json, shutil
from presentation_kit import check_geometry
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
mode = sys.argv[3] if len(sys.argv)>3 else "settings"
security = mode=="security"
assert profile in ('x4-pro-simulator','x4-classic-simulator','simulator-X3')
out = Path(sys.argv[2]).resolve()
out.mkdir(parents=True,exist_ok=True)
geometry = out/'geometry.txt'
geometry.write_text('')
with tempfile.TemporaryDirectory(prefix='booksync-c4-') as temp:
    sd = Path(temp)/'fs_'; sd.mkdir()
    if mode=='reader':
        (sd/'Books').mkdir()
        shutil.copy2(root/'test/epubs/test_reader_rendering_matrix.epub',sd/'Books/Synthetic.epub')
        # Real UTF-8 TXT; repeated bounded lines keep native pagination cheap.
        text=('A quiet room with a light.\n'*4000)
        text=text[:100]+'lantern'+text[107:]
        text=text[:8192]+'lantern'+text[8199:]
        text=text[:24000]+'lantern'+text[24007:]
        # Real section headings exercise chapter destination rows; page values
        # still come from native pagination at each exact match offset.
        text='Chapter 2\n'+text[:7990]+'\nChapter 5\n'+text[7990:22980]+'\nChapter 9\n'+text[22980:]
        (sd/'Books/The Lantern Room.txt').write_text(text)
        folder=sd/'dictionaries/Pocket dictionary';folder.mkdir(parents=True)
        definition=b'A light carried inside a cover that shelters its flame.'
        (folder/'pocket.dict').write_bytes(definition)
        (folder/'pocket.idx').write_bytes(b'lantern\0'+struct.pack('>II',0,len(definition)))
        (folder/'pocket.ifo').write_text("StarDict's dict ifo file\nversion=2.4.2\nbookname=Pocket dictionary\nwordcount=1\nidxfilesize=16\nsametypesequence=m\n")
        (sd/'.crosspoint').mkdir()
        (sd/'.crosspoint/dictionary.bin').write_text('/dictionaries/Pocket dictionary/pocket')
    env = dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',CROSSPOINT_SIM_SD=str(sd),
               BOOKSYNC_KIT_GEOMETRY=str(geometry))
    env['BOOKSYNC_C4_'+{'settings':'SETTINGS','security':'SECURITY','card':'CARD','fonts':'FONTS','reader':'READER','card-boot':'CARD_BOOT','power-off':'POWER_OFF'}[mode]] = str(out)
    env['CROSSINK_SETTINGS_PIN_PATH'] = str(Path(temp)/'settings-pin')
    result = subprocess.run([str(Path(os.environ.get('PLATFORMIO_BUILD_DIR',root/'.pio/build'))/profile/'program')],cwd=temp,env=env,
                            capture_output=True,text=True,timeout=180)
    (out/'scenario.log').write_text(result.stdout+result.stderr)
    assert result.returncode == 0 and {'settings':'Settings controls PASS','security':'Settings security PASS','card':'Card controls PASS','fonts':'Font assets PASS','reader':'Reader tools PASS','card-boot':'Card startup PASS','power-off':'Card power-off PASS'}[mode] in result.stdout+result.stderr, out/'scenario.log'
    assert len(list(out.glob('*.pgm'))) >= {'settings':13,'security':9,'card':10,'fonts':3,'reader':14,'card-boot':1,'power-off':1}[mode]
    for path in out.glob('*.pgm'):
        magic,dim,maximum,data = path.read_bytes().split(b'\n',3)
        assert magic == b'P5' and maximum == b'255'
        w,h = map(int,dim.split()); assert len(data) == w*h
        def chunk(tag,payload):
            return struct.pack('>I',len(payload))+tag+payload+struct.pack('>I',zlib.crc32(tag+payload)&0xffffffff)
        scan = b''.join(b'\0'+data[y*w:(y+1)*w] for y in range(h))
        path.with_suffix('.png').write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,0,0,0,0))+
                                            chunk(b'IDAT',zlib.compress(scan))+chunk(b'IEND',b''))
frames,texts = check_geometry(geometry)
(out/'metrics.json').write_text(json.dumps({'profile':profile,'frames':frames,'text_runs':texts,
    'note':'Production Library, services and retained stores; backend faults injected at private ports. No device or network access.'},indent=2)+'\n')
print(f'C4 {profile}: real settings/Library/store transitions, Back and geometry PASS')
