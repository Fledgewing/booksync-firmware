import json
import importlib.util
from pathlib import Path
import unittest

SPEC=importlib.util.spec_from_file_location('routes_timing',Path(__file__).resolve().parents[1]/'emu012_routes_timing.py')
m=importlib.util.module_from_spec(SPEC);SPEC.loader.exec_module(m)
# The Library tap comes from the tour data, so a Home layout change moves it in one place.
LIBRARY_TAP=json.loads((Path(__file__).resolve().parents[1]/'emu012-data/x4pro.json').read_text())['library'][0]

def case(ms=2000,offset=0):
    draw=dict(panel=3,root=7,offset=offset,rows=5,state=1,ms=ms,queryMs=400,paintMs=50,displayMs=1450,
              meta=dict(matched=10020,total=10020,known=1,more=1,entry=0,source=0,scoped=0,loading=0))
    return dict(route='reading',action='first',root=7,panel=3,offset=offset,draw=draw,observationUpperMs=2250)

class RouteTimingTest(unittest.TestCase):
    def test_readiness_must_belong_to_the_current_library_owner(self):
        ready='[BSQI] Ready books=10020 textBytes=1000'
        self.assertTrue(m.catalog_ready(ready))
        self.assertFalse(m.catalog_ready(ready+'\n[BSQI] Start books=10020'))
        self.assertTrue(m.catalog_ready(ready+'\n[BSQI] Start books=10020\n'+ready))
        self.assertFalse(m.catalog_ready(ready+' PRIVATE'))
        self.assertTrue(m.catalog_ready('[BSGI] Prepared books=10020 ms=8134'))

    def test_query_and_actual_input_completion_budgets_are_independent(self):
        self.assertTrue(m.qualify([case()])['ok'])
        self.assertFalse(m.qualify([case(2001)])['ok'])
        row=case();row['observationUpperMs']=2251
        self.assertFalse(m.qualify([row])['ok'])
    def test_missing_draw_metadata_wrong_page_and_error_never_qualify(self):
        self.assertFalse(m.qualify([])['ok'])
        for kind in ('missing','metadata','offset','error'):
            row=case()
            if kind=='missing':row.pop('draw')
            if kind=='metadata':row['draw'].pop('meta')
            if kind=='offset':row['draw']['offset']=5
            if kind=='error':row['draw']['state']=5
            self.assertFalse(m.qualify([row])['ok'],kind)
    def test_baseline_is_evidence_never_qualification(self):
        proof=m.qualify([case(105000)],True)
        self.assertFalse(proof['ok']);self.assertTrue(proof['baselineOnly'])
    def test_unavailable_route_cannot_be_paged(self):
        row=case();row['draw']['state']=4
        self.assertTrue(m.qualify([row])['ok'])
        row['action']='next'
        self.assertFalse(m.qualify([row])['ok'])
    def test_separate_series_screen_must_be_fast_and_explicitly_unavailable(self):
        row=dict(route='series-members',action='first',seriesDraw=dict(scene=0,state=2,rows=0,offset=0,ms=1500),observationUpperMs=1600)
        self.assertTrue(m.qualify([row])['ok'])
        row['seriesDraw']['ms']=2001;self.assertFalse(m.qualify([row])['ok'])
        row['seriesDraw'].update(ms=1500,state=1,rows=3)
        self.assertFalse(m.qualify([row])['ok'])

    def test_signed_resume_uncover_home_before_waiting_for_sliced_preparation(self):
        import json,tempfile
        from types import SimpleNamespace
        from unittest.mock import patch
        class Session:
            args=SimpleNamespace(device='x4pro',signed_identity=True)
            capture=False
            def __init__(self):self.home=False;self.now=0;self.frames=0;self.events=[];self.lines=[]
            def log(self):
                return ('[BSQI] Ready books=10020 textBytes=1000\n' if self.home else '')+'\n'.join(self.lines)
            def command(self,verb,*steps):
                for step in steps:
                    self.events.append(step);self.now+=100
                    if step=='press:home':self.home=True
                    if step==LIBRARY_TAP:self.lines.append('[BSLIST] Scene panel=1 root=0')
                    if step=='touch:350,140':
                        self.frames+=1
                        row=case(100)['draw'];row['meta']['more']=0
                        self.lines.append('[BSLIST] Draw '+' '.join(k+'='+str(row[k]) for k in m.t.FIELDS))
                        self.lines.append('[BSLIST] Meta '+' '.join(k+'='+str(row['meta'][k]) for k in m.META_FIELDS))
                return json.dumps(dict(step=steps[-1].split(':')[0],guest_ms=self.now,panel_refreshes=self.frames))
        session=Session()
        with tempfile.TemporaryDirectory() as folder,patch.object(m,'ACTIVE_ROUTES',['reading']):
            result=m.exercise(session,Path(folder),[])
        self.assertTrue(result['listTiming']['ok'])
        self.assertIn('press:home',session.events)
        self.assertNotIn('touch:240,416',session.events)

    def test_parser_pairs_only_strict_numeric_metadata(self):
        row=case()['draw'];line='[BSLIST] Draw '+' '.join(k+'='+str(row[k]) for k in m.t.FIELDS)
        meta='[BSLIST] Meta '+' '.join(k+'='+str(row['meta'][k]) for k in m.META_FIELDS)
        self.assertEqual(m.records(line+'\n'+meta),[row])
        self.assertNotIn('meta',m.records(line+'\n'+meta+' PRIVATE')[0])
        self.assertNotIn('meta',m.records(line+'\n'+meta.replace('more=1','more=2'))[0])

    def test_series_render_log_cannot_replace_a_completed_panel_activation(self):
        import json,tempfile
        from types import SimpleNamespace
        from unittest.mock import patch
        class Session:
            args=SimpleNamespace(device='x4pro',signed_identity=True)
            capture=False
            def __init__(self,activate):
                self.activate=activate;self.now=0;self.frames=0;self.lines=[]
            def log(self):return '[BSQI] Ready books=10020 textBytes=1000\n'+'\n'.join(self.lines)
            def command(self,verb,*steps):
                for step in steps:
                    self.now+=100
                    if step==LIBRARY_TAP:self.lines.append('[BSLIST] Scene panel=1 root=0')
                    if step=='touch:350,450':
                        self.frames+=1
                        row=case(100)['draw'];row.update(root=2,panel=4,rows=3)
                        self.lines.append('[BSLIST] Draw '+' '.join(k+'='+str(row[k]) for k in m.t.FIELDS))
                        self.lines.append('[BSLIST] Meta '+' '.join(k+'='+str(row['meta'][k]) for k in m.META_FIELDS))
                    if step=='touch:120,180':
                        self.frames+=int(self.activate)
                        self.lines.append('[BSLIST] Series scene=0 state=3 rows=0 offset=0 ms=100')
                return json.dumps(dict(step=steps[-1].split(':')[0],guest_ms=self.now,panel_refreshes=self.frames))
        with tempfile.TemporaryDirectory() as folder,patch.object(m,'ACTIVE_ROUTES',['series-members']),patch.object(m.time,'sleep'):
            self.assertTrue(m.exercise(Session(True),Path(folder),[])['listTiming']['ok'])
            with self.assertRaisesRegex(ValueError,'series-route-draw-deadline'):
                m.exercise(Session(False),Path(folder),[])
            failure=json.loads((Path(folder)/'series-failure.json').read_text())
            self.assertEqual(failure['before']['panel_refreshes'],failure['last']['panel_refreshes'])
            self.assertEqual(len(failure['newDraws']),1)

if __name__=='__main__':unittest.main()
