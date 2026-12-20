#!/usr/bin/env python3
"""Accurate copied-state qualification of every production-reachable 0.12 list family."""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import shutil
import time

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('route_clocks', ROOT/'tools/emu012_list_timing.py')
t = importlib.util.module_from_spec(spec)
spec.loader.exec_module(t)
m = None  # Budget/navigation regressions also run on CI without the local emulator checkout.
SCRIPT_SHA = hashlib.sha256(Path(__file__).read_bytes()).hexdigest()
META = re.compile(r'\[BSLIST\] Meta matched=(\d+) total=(\d+) known=([01]) more=([01]) entry=(\d+) source=(\d+) scoped=([01]) loading=([01])\s*$')
META_FIELDS = ('matched','total','known','more','entry','source','scoped','loading')
# Logical UI coordinates, never server or book identities. Route IDs are local test labels.
ROUTES = {
    'all': (0,3,'touch:120,140'), 'reading': (7,3,'touch:350,140'),
    'recent': (8,3,'touch:120,240'), 'on-card': (3,3,'touch:350,240'),
    'libraries': (5,5,'touch:120,340'), 'collections': (6,5,'touch:350,340'),
    'authors': (1,4,'touch:120,450'), 'series': (2,4,'touch:350,450'),
    'lists': (4,5,'touch:120,550'), 'author-books': (1,3,'touch:390,180'),
    'series-members': (2,0,'touch:120,180'),
}
ACTIVE_ROUTES = list(ROUTES)
BASELINE = False
COLD = False


def records(log):
    result=[]
    for line in log.splitlines():
        draw=t.DRAW.search(line)
        if draw: result.append(dict(zip(t.FIELDS,map(int,draw.groups()))))
        meta=META.search(line)
        if meta and result: result[-1]['meta']=dict(zip(META_FIELDS,map(int,meta.groups())))
    return result


def catalog_ready(log):
    ready=False
    for line in log.splitlines():
        if re.search(r'\[BSQI\] Start books=10020$',line) or re.search(r'\[BSGI\] Stage stage=[0-2] done=\d+ total=\d+$',line):ready=False
        if re.search(r'\[(?:BSGI|BSQI)\] (?:Prepared|Ready) books=10020 (?:ms|textBytes)=\d+$',line):ready=True
    return ready


def qualify(cases, baseline=False):
    reasons=[]
    if not cases: reasons.append('missing-route-evidence')
    for case in cases:
        if case.get('pagingDisabled'): continue
        if 'seriesDraw' in case:
            row=case['seriesDraw']
            if row['ms']>2000:reasons.append('list-latency-budget')
            if case['observationUpperMs']>2250:reasons.append('input-or-observation-budget')
            if row['scene']!=0 or row['offset']!=0 or row['state'] not in (0,2,3) or row['rows']:
                reasons.append('series-members-require-data-paging-coverage')
            continue
        draw=case.get('draw',{})
        if not draw: reasons.append('missing-draw');continue
        if (draw['root'],draw['panel'],draw['offset']) != (case['root'],case['panel'],case['offset']):
            reasons.append('wrong-route-or-page')
        if draw['ms']>2000: reasons.append('list-latency-budget')
        if case['observationUpperMs']>2250: reasons.append('input-or-observation-budget')
        if draw['state'] in (3,4):
            if case['action']!='first': reasons.append('paged-unavailable-source')
        elif draw['state'] not in (1,2): reasons.append('list-error')
        if not baseline and 'meta' not in draw: reasons.append('missing-page-metadata')
    return dict(ok=not reasons and not baseline, baselineOnly=baseline,reasons=sorted(set(reasons)),cases=cases,
                mode='accurate',maximumMs=2000, observationMaximumMs=2250)


def cold_preparation(session, output):
    if session.args.signed_identity or session.args.device!='x4pro':
        raise ValueError('synthetic-pro-required-for-visible-progress-proof')
    nav=json.loads((ROOT/'tools/emu012-data/x4pro.json').read_text())
    session.command('do','wait:30',*nav['settings'],'wait:3',*nav['back'])
    for _ in range(600):
        log=session.log()
        if re.search(r'\[BSQI\] Progress done=\d+ total=10020 phase=3',log):break
        if re.search(r'\[BSQI\] Ready',log):raise ValueError('missing-cold-progress-window')
        session.command('do','wait:1')
    else:raise ValueError('cold-preparation-not-started')
    text,_=m.capture_text(session,'cold-visible-progress')
    visible=bool(re.search(r'Indexing\s+\d+\s*/\s*10020',text,re.I))
    before=t.guest_snapshot(session,'cold-before-input')
    cutoff=len(re.findall(r'\[BSQI\] Input preparing=1 action=1',session.log()))
    began=t.deliver_input(session,before,*nav['settings'])
    accepted=None
    for _ in range(500):
        snap=t.guest_snapshot(session,'cold-after-input')
        if len(re.findall(r'\[BSQI\] Input preparing=1 action=1',session.log()))>cutoff:
            accepted=snap['guest_ms']-began['guest_ms'];break
        if snap['guest_ms']-began['guest_ms']>2000:break
        time.sleep(.01)
    proof=dict(visibleProgress=visible,inputAcceptedWhilePreparing=accepted is not None,
               inputObservationUpperMs=accepted,mode='accurate',capture='validated synthetic only')
    proof['ok']=visible and accepted is not None and accepted<=2000
    return dict(listTiming=proof)


def exercise(session, output, steps):
    if COLD:return cold_preparation(session,output)
    if session.args.device=='x3':
        # r10 already has numeric draw instrumentation. Collect all three pages
        # with the completed-panel observer; its pre-r10 baseline mode returned
        # after a settled screenshot and intentionally omitted Previous.
        prior=session.args.baseline;session.args.baseline=False
        try:result=t.exercise(session,output,steps)
        finally:session.args.baseline=prior
        result['listTiming']['baselineOnly']=BASELINE
        return result
    nav=json.loads((ROOT/'tools/emu012-data/x4pro.json').read_text())
    # A no-image real-account route starts only from an unvisited canonical full-refresh copy.
    session.command('do','wait:30',*nav['settings'],'wait:3',*nav['back'],'wait:30')
    if session.args.signed_identity:
        # A resumed refresh can cover Home. Sliced preparation needs Home's
        # loop to be current; old synchronous onEnter preparation did not.
        session.command('do',*nav['back'],*nav['back'],'press:home','wait:5')
        session.command('do',*nav['settings'],'wait:3',*nav['back'],'wait:3')
    for _ in range(600):
        if catalog_ready(session.log()):
            session.command('do','wait:5');break
        session.command('do','wait:1')
    else: raise ValueError('catalog-preparation-not-complete')
    if session.args.signed_identity:
        session.command('do',*nav['library_page'],'wait:3')
        scenes=len(re.findall(r'\[BSLIST\] Scene panel=1 root=0$',session.log(),re.M))
        session.command('do',*nav['library'],'wait:3')
        entered=len(re.findall(r'\[BSLIST\] Scene panel=1 root=0$',session.log(),re.M))>scenes
        if BASELINE or not entered:session.command('do','touch:240,416','wait:3')
        session.command('do','touch:120,560','wait:3')
    else:
        # Synthetic fixtures retain different Home pager positions. Only these
        # validated credential-free copies may use OCR to select their controls.
        for _ in range(8):
            text,_=m.capture_text(session,'route-home-navigation')
            if re.search(r'(?m)^Home\s*$',text):break
            session.command('do',*nav['back'])
        m.ensure_home(session,output)
        for _ in range(20):
            text,_=m.capture_text(session,'route-library-navigation')
            if re.search(r'(?m)^Library\s*$',text):break
            session.command('do',*nav['library_page'])
        else:raise ValueError('library-page-unavailable')
        session.command('do',*nav['library'])
        for _ in range(12):
            text,_=m.capture_text(session,'route-library-entry')
            if re.search(r'Authors.*Series.*On card',text,re.I|re.S):break
            if re.search(r'A familiar place for your books|Use saved books',text,re.I):
                session.command('do','touch:240,416')
        else:raise ValueError('catalog-dashboard-unavailable')
        session.command('do','touch:120,560','wait:3')
    cases=[]

    def action(route,kind,step,offset):
        root,panel,_=ROUTES[route]
        session.command('do','wait:3')
        cutoff=len(records(session.log()))
        before=t.guest_snapshot(session,'route-before')
        began=t.deliver_input(session,before,step)
        completed=None
        for _ in range(20000):
            matches=[r for r in records(session.log())[cutoff:] if r['root']==root and r['panel']==panel and r['offset']==offset]
            snap=t.guest_snapshot(session,'route-panel')
            if completed is None and snap['panel_refreshes']>before['panel_refreshes']: completed=snap
            if matches and completed and (BASELINE or 'meta' in matches[-1]):
                row=matches[-1]
                # Fast queries defer Loading. For a slow baseline the UART draw
                # remains the exact request-to-completed-display measurement.
                observed=completed if row.get('meta',{}).get('loading',int(row['queryMs']>=250))==0 else snap
                case=dict(route=route,action=kind,root=root,panel=panel,offset=offset,draw=row,
                          inputGuestMs=began['guest_ms'],drawObservedGuestMs=observed['guest_ms'],
                          observationUpperMs=observed['guest_ms']-began['guest_ms'],
                          logObservedGuestMs=snap['guest_ms'],panelCompletionCount=observed['panel_refreshes'])
                cases.append(case)
                (output/'route-progress.json').write_text(json.dumps(dict(cases=cases),indent=2)+'\n')
                session.command('do','heap:route-page')
                return row
            elapsed=snap['guest_ms']-began['guest_ms']
            if BASELINE and kind=='next' and elapsed>6000 and completed is None:
                cases.append(dict(route=route,action=kind,root=root,panel=panel,offset=offset,pagingDisabled=True,
                                  evidence='no activation after settled footer control; verify against candidate metadata'))
                return None
            if elapsed>(900000 if BASELINE else 6000):
                requests=[dict(zip(('panel','root','offset'),map(int,match.groups())))
                          for line in session.log().splitlines()
                          if(match:=re.search(r'\[BSLIST\] Request panel=(\d+) root=(\d+) offset=(\d+)$',line))]
                (output/'route-failure.json').write_text(json.dumps(dict(route=route,action=kind,elapsedGuestMs=elapsed,
                    expected=dict(root=root,panel=panel,offset=offset),lastRequests=requests[-3:],
                    recentDraws=records(session.log())[cutoff:]),indent=2)+'\n')
                if session.capture:session.command('do','shot:failed-route')
                raise ValueError('route-draw-deadline')
            if BASELINE: session.command('do','wait:1')
            else: time.sleep(0.01)
        raise ValueError('route-observation-exhausted')

    def series_members():
        group=action('series','setup',ROUTES['series'][2],0)
        if group['state']!=1 or not group['rows']:
            raise ValueError('series-group-entry-unavailable')
        pattern=re.compile(r'\[BSLIST\] Series scene=(\d+) state=(\d+) rows=(\d+) offset=(\d+) ms=(\d+)\s*$')
        session.command('do','wait:3')
        cutoff=sum(bool(pattern.search(line)) for line in session.log().splitlines())
        before=t.guest_snapshot(session,'series-before')
        began=t.deliver_input(session,before,ROUTES['series-members'][2])
        completed=None
        for _ in range(10000):
            snap=t.guest_snapshot(session,'series-panel')
            if completed is None and snap['panel_refreshes']>before['panel_refreshes']:completed=snap
            found=[match for line in session.log().splitlines() if (match:=pattern.search(line))]
            if len(found)>cutoff and completed:
                row=dict(zip(('scene','state','rows','offset','ms'),map(int,found[-1].groups())))
                cases.append(dict(route='series-members',action='first',seriesDraw=row,
                                  observationUpperMs=completed['guest_ms']-began['guest_ms'],
                                  paging='not available: no production member provider'))
                (output/'route-progress.json').write_text(json.dumps(dict(cases=cases),indent=2)+'\n')
                return
            if snap['guest_ms']-began['guest_ms']>6000:
                (output/'series-failure.json').write_text(json.dumps(dict(before=before,began=began,last=snap,
                    newDraws=[list(map(int,match.groups())) for match in found[cutoff:]]),indent=2)+'\n')
                raise ValueError('series-route-draw-deadline')
            time.sleep(.01)
        raise ValueError('series-route-observation-exhausted')

    for route in ACTIVE_ROUTES:
        if route=='series-members':
            if BASELINE:raise ValueError('old-series-route-requires-independent-baseline-capture')
            series_members()
            session.command('do',*nav['back'],'wait:3',*nav['back'],'wait:3')
            continue
        if route=='author-books':
            action('authors','setup',ROUTES['authors'][2],0)
            action('authors','setup','touch:410,755',3)
        first=action(route,'first',ROUTES[route][2],0)
        rows=first['rows']
        more=first.get('meta',{}).get('more',route in ('all','reading','recent','authors','series','author-books'))
        if first['state']==1 and rows and more:
            nextrow=action(route,'next','touch:410,755',rows)
            if nextrow: action(route,'previous','touch:290,755',0)
        else:
            cases.append(dict(route=route,action='next-previous',pagingDisabled=True,
                              evidence='empty, unavailable, or no further page',root=first['root'],panel=first['panel'],offset=0))
        session.command('do',*nav['back'],'wait:3')
        if route=='author-books': session.command('do',*nav['back'],'wait:3')
    timing=qualify(cases,BASELINE)
    preparations=[];started=None
    for line in session.log().splitlines():
        start=re.search(r'^\[(\d+)\].*\[BSQI\] Start books=10020$',line)
        end=re.search(r'^\[(\d+)\].*\[BSQI\] Ready books=10020 textBytes=\d+$',line)
        if start:started=int(start[1])
        if end and started is not None:preparations.append(dict(startGuestMs=started,readyGuestMs=int(end[1]),elapsedMs=int(end[1])-started));started=None
    stats=[dict(zip(('slices','maxSliceMs','restored'),map(int,match.groups())))
           for line in session.log().splitlines()
           if(match:=re.search(r'\[BSQI\] Stats slices=(\d+) maxSliceMs=(\d+) restored=([01])$',line))]
    timing.update(capture=not session.args.signed_identity,catalogBooks=10020,entry='normal Home and Library controls',
                  directoryPreparations=preparations,directoryStats=stats)
    return dict(listTiming=timing)


def main():
    global BASELINE,ACTIVE_ROUTES,COLD,m
    m = t.adapter()
    t.m = m
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary',type=Path)
    parser.add_argument('--device',choices=('x4pro','x3'),default='x4pro')
    origins=parser.add_mutually_exclusive_group(required=True)
    origins.add_argument('--signed-state',type=Path)
    origins.add_argument('--synthetic-state',type=Path)
    parser.add_argument('--fixture-state',type=Path)
    parser.add_argument('--baseline',action='store_true')
    parser.add_argument('--cold-preparation',action='store_true')
    parser.add_argument('--routes',default=','.join(ROUTES))
    m.run_state.add_keep_state(parser)
    a=parser.parse_args();BASELINE=a.baseline;COLD=a.cold_preparation;ACTIVE_ROUTES=a.routes.split(',')
    if any(r not in ROUTES for r in ACTIVE_ROUTES):raise ValueError('unknown-route')
    os.umask(0o077)
    source=a.signed_state or a.synthetic_state
    if not source.resolve().is_relative_to((m.BASE/'emu-runs').resolve()):raise ValueError('owned-source-required')
    if a.signed_state:
        if a.device!='x4pro' or source.name!='full-refresh' or not source.parent.name.startswith('emu012-'):
            raise ValueError('canonical-full-refresh-origin-required')
        stamp=source.parent.name.removeprefix('emu012-')
        proof=json.loads((m.BASE/'captures/emu012'/stamp/'x4pro/full-refresh/result.json').read_text())
        if not proof['ok'] or not proof['evidence']['complete']:raise ValueError('completed-source-proof-required')
        if m.host_diag._wireguard_key(source/'x4pro/flash.bin') is None:raise ValueError('signed-origin-required')
    stamp="routes-timing-012-"+time.strftime("%Y%m%d-%H%M%S")+"-"+str(os.getpid())
    output=m.BASE/"captures/emu012"/stamp
    with m.run_state.run_state(m.BASE, stamp, keep=a.keep_state) as owned:
        output.mkdir(parents=True, mode=0o700)
        state=owned/'state';bins=owned/'binary';bins.mkdir(parents=True)
        shutil.copyfile(Path(__file__),output/'timing-script.py')
        for name in ('firmware.bin','firmware.elf','firmware.map','partitions.bin'):
            shutil.copyfile(a.binary if name=='firmware.bin' else a.binary.parent/name,bins/name)
        if hashlib.sha256((bins/'firmware.elf').read_bytes()).digest() != (bins/'firmware.bin').read_bytes()[176:208]:
            raise ValueError('matching-elf-required')
        proxy=None
        if a.signed_state:
            m.host_diag.wait_signed_identity(m.BASE);m.clone(source/'x4pro',state/'x4pro')
        else:
            port=m.clone_synthetic(source,a.device,state,allow_x3=a.device=='x3')
            proxy=m.start_test_proxy(False,m.fixture_ports(a.fixture_state),port)
            if a.device=='x3':t.prepare_x3_files(state)
        args=m.arguments(state,a.device,output,bins/'firmware.bin',not bool(a.signed_state),14400)
        args.signed_identity=bool(a.signed_state);args.baseline=BASELINE
        if not a.signed_state:args.test_port=port
        if COLD:
            original_startup=m.startup_command
            def cold_startup(command,args):
                command=original_startup(command,args)
                command[3:3]=['--input-quiet','0']
                return command
            m.startup_command=cold_startup
        m.tour_or_stress=exercise
        host=m.r.module(ROOT/'tools/emu012_host.py','route_identity_supervision')
        try:
            with host.Supervisor(output/'identity-isolation.jsonl') as m.SUPERVISOR:
                lease=m.host_diag.acquire_identity(m.r,args,m.BASE) if a.signed_state else None
                try:result=m.drive(args,bins/'firmware.bin','routes',['tour'])
                finally:
                    if lease:lease.close()
        finally:
            m.SUPERVISOR=None
            if proxy:proxy.shutdown();proxy.server_close()
        timing=result.get('evidence',{}).get('listTiming',{})
        report=dict(ok=result['ok'] and timing.get('ok',False),baselineOnly=BASELINE,realCatalog=bool(a.signed_state),
                    firmwareSHA256=result['firmwareSHA256'],runnerSHA256=result['runnerSHA256'],
                    adapterSHA256=result['adapterSHA256'],timingScriptSHA256=SCRIPT_SHA,
                    timing=timing,gateReasons=result['reasons'])
        (output/'summary.json').write_text(json.dumps(report,indent=2)+'\n')
        print(json.dumps(dict(ok=report['ok'],baselineOnly=BASELINE,report=str(output/'summary.json'))))
        return 0 if report['ok'] or (BASELINE and result['ok']) else 1
if __name__=='__main__':
    try:raise SystemExit(main())
    except Exception as exc:
        import traceback
        frame=traceback.extract_tb(exc.__traceback__)[-1]
        print(json.dumps(dict(ok=False,errorType=type(exc).__name__,source=Path(frame.filename).name,line=frame.lineno)))
        raise SystemExit(1)
