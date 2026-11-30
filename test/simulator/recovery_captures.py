#!/usr/bin/env python3
"""Package original framebuffer PGM files into outside-repo C5 review triples."""
from pathlib import Path
import html,json,shutil,struct,sys,zlib
root=Path(sys.argv[1]).resolve()
audit=root.parent/'par-B'
rows={
 'crash-summary':('summary','crash-summary'), 'crash-empty':('empty','crash-empty'),
 'diagnostics':('export','diagnostics'), 'export-confirm':('export','export-confirm'),
 'export-progress':('export','export-progress'), 'export-done':('export','export-done'),
 'export-failed':('storage','export-failed'), 'recovery-start':('basic','recovery-start'),
 'report-clear':('clear','report-clear'), 'first-run':('first','first-run'),
 'upgrade-news':('news','upgrade-news'), 'recovery-active':('basic','recovery-active')}
def png(pgm,target):
 data=pgm.read_bytes(); magic,dims,maximum,pixels=data.split(b'\n',3)
 assert magic==b'P5' and maximum==b'255'
 w,h=map(int,dims.split());assert len(pixels)==w*h
 def chunk(kind,payload):return struct.pack('>I',len(payload))+kind+payload+struct.pack('>I',zlib.crc32(kind+payload)&0xffffffff)
 raw=b''.join(b'\0'+pixels[y*w:(y+1)*w] for y in range(h))
 target.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,0,0,0,0))+chunk(b'IDAT',zlib.compress(raw))+chunk(b'IEND',b''))
for p in root.glob('live/**/*.pgm'):png(p,p.with_suffix('.png'))
(root/'mockup').mkdir(exist_ok=True);(root/'before').mkdir(exist_ok=True)
manifest={'baseline':'origin/main 06e66e2fd95ea2be5d3dc6e419067233e1431135','source':'Orbify origin/feature/0.12.1 c8c514c5feb7a77d5e68748cb1677024d670465d','rows':{}}
body=['<!doctype html><meta charset="utf-8"><title>C5 restart reports and getting started</title><style>body{font:16px system-ui;margin:24px}table{border-collapse:collapse}td,th{border:1px solid #ddd;padding:10px;vertical-align:top}img{max-width:360px;width:100%;height:auto}p{max-width:1000px}.note{background:#fff5d1;padding:14px}</style><h1>C5 — restart reports and getting started</h1><p>Unretouched source mockups and simulator framebuffers. No devices accessed. Source mockup review/provenance stamps are not product UI. The before frame is the actual baseline Settings screen: all C5 routes were absent, so it is intentionally repeated rather than fabricating a baseline state. The coordinator approved the original Pro and Classic comparisons; follow-up Storage views and X3 are supplied for review.</p>']
body.append('<p class="note">12 C5 rows close implementation parity. Coordinator approved the Pro and Classic mockup comparisons and settled Storage as the device Storage screen. The added live Storage / Back / successful retry captures below cover all three profiles. X3 and added Storage views remain available for review. <a href="https://github.com/Fledgewing/booksync-firmware/pull/116">Service #116</a> · <a href="https://github.com/Fledgewing/booksync-firmware/pull/122">UI #122</a>.</p>')
for state,(mode,label) in rows.items():
 shutil.copyfile(audit/'mockup'/f'{state}.png',root/'mockup'/f'{state}.png')
 shutil.copyfile(root.parents[2]/'HOMEMENU012/x4-pro-simulator/before/menu.png',root/'before'/f'{state}.png')
 after=root/'live/x4-pro-simulator'/mode/f'{label}.png'
 assert after.is_file(),after
 paths=[root/'mockup'/f'{state}.png',root/'before'/f'{state}.png',after]
 manifest['rows'][state]=[str(p.relative_to(root)) for p in paths]
 body+=['<h2 id="'+state+'">'+state+'</h2><table><tr><th>Approved mockup</th><th>Before — C5 route absent</th><th>After — live service</th></tr><tr>']
 body += [f'<td><a href="{p.relative_to(root)}"><img src="{p.relative_to(root)}"></a></td>' for p in paths]
 body += ['</tr></table>']
body+=['<h2>Classic and X3 comparisons</h2><p>Source gallery and device usable areas retain their original dimensions. No screenshot pixels are retouched.</p>']
for profile in ('x4-classic-simulator','simulator-X3'):
 body.append(f'<details><summary>{profile}: 12 mockup / before / after triples</summary>')
 (root/'before'/profile).mkdir(parents=True,exist_ok=True)
 manifest[profile]={}
 for state,(mode,label) in rows.items():
  source=root/'mockup'/profile/f'{state}.png'
  before=root/'before'/profile/f'{state}.png'
  shutil.copyfile(root.parents[2]/'HOMEMENU012'/profile/'before/menu.png',before)
  after=root/'live'/profile/mode/f'{label}.png'
  assert source.is_file() and after.is_file(),(source,after)
  paths=[source,before,after]
  manifest[profile][state]=[str(p.relative_to(root)) for p in paths]
  body += [f'<h3>{state}</h3><table><tr><th>Approved mockup</th><th>Before — C5 route absent</th><th>After — live service</th></tr><tr>']
  body += [f'<td><a href="{p.relative_to(root)}"><img loading="lazy" src="{p.relative_to(root)}"></a></td>' for p in paths]
  body += ['</tr></table>']
 body.append('</details>')
body.append('<h2 id="storage-follow-up">Settled Storage navigation — live follow-up</h2><p>The same read-only Storage screen opens from failed export and Settings. Back restores the exact failed report; Try again succeeds after repairing the simulated card path. The scenario compares original report-ledger bytes and preserves reading/pending data.</p>')
manifest['storage_follow_up']={}
for profile in ('x4-pro-simulator','x4-classic-simulator','simulator-X3'):
 paths=[root/'live'/profile/'storage'/f'{label}.png' for label in ('export-failed','storage','storage-back','retry-done','settings-storage-entry','settings-storage','back')]
 assert all(p.is_file() for p in paths),profile
 manifest['storage_follow_up'][profile]=[str(p.relative_to(root)) for p in paths]
 body.append(f'<h3>{profile}</h3><table><tr>')
 body += [f'<td>{p.stem}<br><a href="{p.relative_to(root)}"><img loading="lazy" src="{p.relative_to(root)}"></a></td>' for p in paths]
 body.append('</tr></table>')
body.append('<h2 id="storage-polish">Storage status and decimal capacity</h2><p>Live production Library/projector/screen visits through Settings, using explicit simulator hardware facts. READY uses 34.9 GB free of 59.6 GB. At 10% free or less, or missing/unreadable card evidence, the house eyebrow says NEEDS ATTENTION. The known total remains visible when free space is unavailable. Every state has a live Back capture.</p>')
manifest['storage_polish']={}
for profile in ('x4-pro-simulator','x4-classic-simulator','simulator-X3'):
 paths=[root/'storage-polish-before'/profile/'storage.png']+[root/'live'/profile/f'storage-{state}'/'storage.png' for state in ('ready','low','missing','unknown')]
 assert all(p.is_file() for p in paths),profile
 manifest['storage_polish'][profile]=[str(p.relative_to(root)) for p in paths]
 body.append(f'<h3>{profile}</h3><table><tr><th>Before polish — prior live HAL view</th><th>Ready</th><th>Nearly full</th><th>Missing card</th><th>Unknown free space, known total</th></tr><tr>')
 for p in paths:
  back=f'<br><a href="{p.parent.relative_to(root)}/back.png">Back to Settings</a>' if (p.parent/'back.png').is_file() else ''
  body.append(f'<td><a href="{p.relative_to(root)}"><img loading="lazy" src="{p.relative_to(root)}"></a>{back}</td>')
 body.append('</tr></table>')
body+=['<p>Each live mode directory also contains its scenario.log, geometry.txt, real service transitions and a Back capture. No fixture Library supplies screen states. Export failure uses an actual unusable simulated-card directory. A simulated reset evidence port supplies panic/no-panic at boot.</p>']
(root/'index.html').write_text('\n'.join(body))
(root/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
print(root/'index.html')
