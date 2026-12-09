import importlib.util
from pathlib import Path
import unittest

SPEC=importlib.util.spec_from_file_location('routes_timing',Path(__file__).resolve().parents[1]/'emu012_routes_timing.py')
m=importlib.util.module_from_spec(SPEC);SPEC.loader.exec_module(m)

def case(ms=2000,offset=0):
    draw=dict(panel=3,root=7,offset=offset,rows=5,state=1,ms=ms,queryMs=400,paintMs=50,displayMs=1450,
              meta=dict(matched=10020,total=10020,known=1,more=1,entry=0,source=0,scoped=0,loading=0))
    return dict(route='reading',action='first',root=7,panel=3,offset=offset,draw=draw,observationUpperMs=2250)

class RouteTimingTest(unittest.TestCase):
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

    def test_parser_pairs_only_strict_numeric_metadata(self):
        row=case()['draw'];line='[BSLIST] Draw '+' '.join(k+'='+str(row[k]) for k in m.t.FIELDS)
        meta='[BSLIST] Meta '+' '.join(k+'='+str(row['meta'][k]) for k in m.META_FIELDS)
        self.assertEqual(m.records(line+'\n'+meta),[row])
        self.assertNotIn('meta',m.records(line+'\n'+meta+' PRIVATE')[0])
        self.assertNotIn('meta',m.records(line+'\n'+meta.replace('more=1','more=2'))[0])

if __name__=='__main__':unittest.main()
