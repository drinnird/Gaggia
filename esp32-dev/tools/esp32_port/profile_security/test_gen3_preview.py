from dataclasses import FrozenInstanceError, replace
from decimal import Decimal as D
import json
import random
import unittest
from gen3_preview import (parse_profile_preview, screen_preview, preview_dict,
                          ScreeningLimits, PhaseType, Curve, MAX_PHASES, Rejected)

# Synthetic examples exercise documented shapes; not downloaded community recipes.
def sample():
    return {'name':'Synthetic mixed-mode test', 'id':123, 'waterTemperature':93,
        'phases':[
            {'name':'Fill','type':'FLOW','target':{'start':0,'end':7,'curve':'INSTANT','time':0},
             'restriction':3,'stopConditions':{'time':10000,'pressureAbove':3,'waterPumpedInPhase':30},'skip':False},
            {'name':'Soak','type':'FLOW','target':{'end':0,'curve':'INSTANT','time':0},
             'restriction':0,'stopConditions':{'time':5000,'pressureBelow':0.7},'waterTemperature':0},
            {'name':'Extraction','type':'PRESSURE','target':{'start':0,'end':8,'curve':'LINEAR','time':2000},
             'restriction':2,'stopConditions':{'time':0,'weight':0}}],
        'globalStopConditions':{'time':0,'weight':35,'waterPumped':0},
        'recipe':{'coffeeIn':18,'coffeeOut':35,'ratio':0}}

def encode(x):
    return json.dumps(x, ensure_ascii=True, separators=(',',':')).encode()

# Arbitrary test limits only: NOT qualified Gaggia hardware limits.
POLICY=ScreeningLimits(D(80),D(100),D(10),D(8),60000,D(120),D(80),D(30),D(4))

class PreviewTests(unittest.TestCase):
    def test_mixed_and_zero(self):
        p=screen_preview(encode(sample()),POLICY)
        self.assertFalse(p.executable)
        self.assertEqual(p.phases[0].type,PhaseType.FLOW)
        self.assertEqual(p.phases[0].target.start,0)
        self.assertIsNone(p.phases[1].target.start)
        self.assertEqual(p.phases[1].target.end,0)
        self.assertEqual(p.phases[2].target.curve,Curve.LINEAR)
        self.assertEqual(p.phases[2].stops.time_ms,0)
        self.assertIsNone(p.phases[2].stops.pressure_above_bar)
        self.assertEqual(p.global_stops.weight_g,35)
        self.assertEqual(p.recipe.ratio,0)
        self.assertIn('weight_termination_not_qualified',p.issues)
        self.assertIn('phase_2_ramp_start_unresolved',p.issues)
        result=preview_dict(p)
        self.assertNotIn('id',result)
        self.assertFalse(result['executable'])
        self.assertIsNone(result['phases'][1]['target']['start'])
        self.assertEqual(result['phases'][1]['target']['end'],'0')
        self.assertNotEqual(p.source_sha256,parse_profile_preview(encode({**sample(),'id':124})).source_sha256)
        with self.assertRaises(FrozenInstanceError): p.name='mutated'
        with self.assertRaises(FrozenInstanceError): p.phases[0].target.end=D(9)
    def test_exact_decimal(self):
        raw=encode(sample()).replace(b'"end":7',b'"end":0.000000000000000000000001',1)
        p=screen_preview(raw,POLICY)
        self.assertEqual(p.phases[0].target.end,D('1e-24'))
        self.assertNotEqual(p.phases[0].target.end,0)
        with self.assertRaises(Rejected): screen_preview(raw.replace(b'0.000000000000000000000001',b'1e-9999'),POLICY)
        raw=encode(sample()).replace(b'"time":10000',b'"time":10000.00000000000000000001',1)
        with self.assertRaises(Rejected): parse_profile_preview(raw)
    def test_extended_preserved(self):
        x=sample(); x['phases'][0]['skip']=True; x['phases'][1]['waterTemperature']=94
        x['phases'][2]['target']['volume']=20
        x['globalStopConditions']['switchToManualPressureCtrl']=True
        x['globalStopConditions']['switchToManuaFlowCtrl']=True
        p=parse_profile_preview(encode(x))
        self.assertEqual(p.phases[2].target.volume_wire,20)
        self.assertEqual(p.phases[1].water_temperature_c,94)
        self.assertTrue(p.phases[0].skip)
        self.assertTrue(p.global_stops.switch_to_manual_flow)
        for issue in ('phase_0_skip_mapping_not_qualified','phase_1_temperature_override_not_qualified','phase_2_volume_transition_not_qualified','global_manual_transition_not_supported'):
            self.assertIn(issue,p.issues)
        with self.assertRaises(Rejected): screen_preview(encode(x),POLICY)
        x=sample(); x['phases'][2]['target']['volume']=1
        with self.assertRaises(Rejected): screen_preview(encode(x),POLICY)
        x=sample(); x['phases'].append({'type':'MANUAL'})
        self.assertIn('phase_3_manual_not_supported',parse_profile_preview(encode(x)).issues)
        with self.assertRaises(Rejected): screen_preview(encode(x),POLICY)
    def test_minimal_documented_shape(self):
        x={'name':'minimal','waterTemperature':93,'phases':[{'type':'PRESSURE','target':{'end':3,'curve':'LINEAR','time':5000}}]}
        p=screen_preview(encode(x),POLICY)
        self.assertFalse(p.executable); self.assertIn('no_explicit_global_numeric_stop',p.issues)
        self.assertIn('phase_0_no_explicit_numeric_stop',p.issues)
    def test_unknown_fields_at_each_level(self):
        paths=[(),('phases',0),('phases',0,'target'),('phases',0,'stopConditions'),('globalStopConditions',),('recipe',)]
        for path in paths:
            for bad in ('heaterPower','machineLimits','__proto__'):
                x=sample(); node=x
                for part in path: node=node[part]
                node[bad]=True
                with self.subTest(path=path,bad=bad), self.assertRaises(Rejected): parse_profile_preview(encode(x))
    def test_invalid_types_and_ranges(self):
        cases=[(('waterTemperature',),v) for v in (True,'93',None,0,-1)]
        cases += [(('phases',),v) for v in ([],{},[None], [sample()['phases'][0]]*(MAX_PHASES+1))]
        cases += [(('phases',0,'target','end'),v) for v in (True,'7',None,-1)]
        cases += [(('phases',0,'target','time'),v) for v in (-1,1.1,2**32,False)]
        cases += [(('phases',0,'type'),'STEAM'),(('phases',0,'target','curve'),'UNKNOWN'),(('phases',0,'skip'),1),
                  (('phases',0,'restriction'),-1),(('phases',0,'stopConditions'),None),(('globalStopConditions',),None),
                  (('recipe','ratio'),-1),(('id',),-1),(('name',),'   '),(('name',),'bad\ncommand'),(('name',),'x'*129),
                  (('name',),'bad\u202e')]
        for path,v in cases:
            x=sample(); node=x
            for part in path[:-1]: node=node[part]
            node[path[-1]]=v
            with self.subTest(path=path,value=str(v)[:40]), self.assertRaises(Rejected): parse_profile_preview(encode(x))
        x=sample()
        for p in x['phases']: p['skip']=True
        with self.assertRaises(Rejected): parse_profile_preview(encode(x))
    def test_screen_all_numeric_fields(self):
        cases=[(('waterTemperature',),101),(('waterTemperature',),79),
               (('phases',0,'target','start'),9),(('phases',0,'target','end'),9),(('phases',0,'target','time'),60001),
               (('phases',0,'target','volume'),121),(('phases',0,'restriction'),11),(('phases',0,'waterTemperature'),101),
               (('phases',2,'target','end'),11),(('phases',2,'restriction'),9),
               (('globalStopConditions','time'),60001),(('globalStopConditions','weight'),81),(('globalStopConditions','waterPumped'),121),
               (('recipe','coffeeIn'),31),(('recipe','coffeeOut'),81),(('recipe','ratio'),5)]
        cases += [(('phases',0,'stopConditions',k),v) for k,v in [('time',60001),('pressureAbove',11),('pressureBelow',11),('flowAbove',9),('flowBelow',9),('weight',81),('waterPumpedInPhase',121)]]
        for path,v in cases:
            x=sample(); node=x
            for part in path[:-1]: node=node[part]
            node[path[-1]]=v
            with self.subTest(path=path), self.assertRaises(Rejected): screen_preview(encode(x),POLICY)
        # Even skipped phases must pass screening.
        x=sample(); x['phases'][0]['skip']=True; x['phases'][0]['restriction']=999
        with self.assertRaises(Rejected): screen_preview(encode(x),POLICY)
    def test_policy_not_profile_controlled(self):
        with self.assertRaises(Rejected): screen_preview(encode(sample()),None)
        for field,value in [('max_pressure_bar',D('NaN')),('max_flow_ml_s',D(0)),('max_shot_ms',True),('min_temp_c',D(101))]:
            with self.subTest(field=field), self.assertRaises(Rejected): replace(POLICY,**{field:value})
        x=sample(); x['machineLimits']={'maxTemp':999}
        with self.assertRaises(Rejected): screen_preview(encode(x),POLICY)
    def test_text_remains_data(self):
        x=sample(); x['name']='../../<script>alert(1)</script>"'
        p=screen_preview(encode(x),POLICY)
        self.assertEqual(p.name,x['name']); self.assertFalse(p.executable)
        self.assertNotIn('path',preview_dict(p))
    def test_seeded_mutations(self):
        rng=random.Random(4217); base=encode(sample()); accepted=rejected=0
        for _ in range(3000):
            raw=bytearray(base)
            for _ in range(rng.randint(1,5)):
                idx=rng.randrange(len(raw)); raw[idx]=rng.randrange(256)
            try:
                p=parse_profile_preview(bytes(raw)); self.assertFalse(p.executable); json.dumps(preview_dict(p)); accepted+=1
            except Rejected: rejected+=1
        self.assertEqual(accepted+rejected,3000)
        print(f'Seeded mutation cases: {accepted} preview-only, {rejected} rejected; zero executable')

if __name__=='__main__': unittest.main(verbosity=2)
