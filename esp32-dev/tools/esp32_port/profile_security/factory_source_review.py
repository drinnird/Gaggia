#!/usr/bin/env python3
"""Review the five exact downloaded Gen 3 sources, not executable defaults.
No network or machine access. No inferred values, clamping, or automatic conversion.
"""
import argparse
import json
from pathlib import Path
from gen3_preview import parse_profile_preview, preview_dict, Rejected, screen_preview, ScreeningLimits
from decimal import Decimal as D
from preflight import MAX_BYTES
FACTORY = (
    ('iuiuiu-classic','IUIUIU Classic'), ('londinium','Londinium'),
    ('adaptive','Adaptive'), ('filter-21','Filter 2.1'),
    ('blooming-espresso','Blooming espresso'),
)
BASE = 'https://sprofiler.io/community-profiles/'
# Same provisional screening envelope as the existing Gen3 differential tests.
# Not machine operating limits or an installation decision.
SCREEN=ScreeningLimits(D(80),D(100),D(10),D(8),60000,D(120),D(80),D(30),D(4))
def migration_review(raw,p):
    g=p.global_stops
    try:
        screen_preview(raw,SCREEN)
        screen_error=None
    except Rejected as e:
        screen_error=str(e)
    phase_weight=[i for i,phase in enumerate(p.phases) if phase.stops.weight_g is not None and phase.stops.weight_g>0]
    return {'suggested_stop':{'weight_g':str(g.weight_g) if g.weight_g is not None else None,
                              'time_ms':g.time_ms,'water_ml':str(g.water_ml) if g.water_ml is not None else None},
            'auto_stop_armed':False,'phase_weight_dependencies':phase_weight,
            'global_weight_is_suggestion_only':True,
            'unresolved_semantics':list(p.issues), 'screening_error':screen_error,
            'executable':False,'installed':False}
def review(directory):
    result=[]
    for slug,name in FACTORY:
        source=directory/(slug+'.json')
        with source.open('rb') as handle:
            raw=handle.read(MAX_BYTES+1)
        p=parse_profile_preview(raw)
        if p.name.casefold()!=name.casefold():
            raise Rejected('Factory source name mismatch: '+slug)
        result.append({'source':BASE+slug+'/download','file':source.name,'profile':preview_dict(p),'migration':migration_review(raw,p)})
    return {'schema':'factory-gen3-source-review-v1','executable':False,'installed':False,'profiles':result}
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory',type=Path)
    a=parser.parse_args()
    try: result=review(a.directory)
    except (OSError,Rejected) as e: parser.exit(1,'Factory review rejected: '+str(e)+'\n')
    print(json.dumps(result,ensure_ascii=True,indent=2))
if __name__=='__main__': main()
