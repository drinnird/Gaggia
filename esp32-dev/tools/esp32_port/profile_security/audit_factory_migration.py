#!/usr/bin/env python3
"""Host-only extraction of original factory phase builder; never emits executable recipes."""
import argparse, json, pathlib, re, subprocess, tempfile
HERE=pathlib.Path(__file__).resolve().parent
ROOT=HERE.parents[3]

def audit(root):
    root=pathlib.Path(root).resolve()
    ino=(root/'src/gaggiuino.ino').read_text()
    # Deliberately compile the actual original builder, not a hand-translated copy.
    begin=ino.index('static void updateProfilerPhases(void) {')
    end=ino.index('void onProfileReceived(',begin)
    builder=ino[begin:end]
    header=(root/'src/eeprom_data/default_profiles.h').read_text()
    declarations=header.split('typedef struct {',1)[1].split('} profileDefaults_t;',1)[0]
    fields=re.findall(r'(?:char|bool|uint16_t|float)\s+(\w+)(?:\[\d+\])?\s*;',declarations)
    assert len(fields)==55 and fields[0]=='name' and fields[-1]=='shotPreset',fields
    assignments='\n'.join('p.'+x+'=d.'+x+';' for x in fields[1:])
    preamble=r'''
#include <iostream>
#include <iomanip>
#include <cstring>
#include <cassert>
#include "profiling_phases.h"
#include "eeprom_data/default_profiles.h"
#include "LegacyProgram.h"
using namespace gaggia::target;
Profile profile; eepromValues_t runningCfg{}; int preInfusionFinishedPhaseIdx=0;
void addPreinfusionPhases(); void addSoakPhase(); void addMainExtractionPhasesAndRamp();
void insertRampPhaseIfNeeded(size_t); void addFillBasketPhase(float);
void addPressurePhase(Transition,float,int,float,float,float,float);
void addFlowPhase(Transition,float,int,float,float,float,float);
void addPhase(PHASE_TYPE,Transition,float,int,float,float,float,float);
'''
    driver=r'''
int main(){
    const PhaseLimits limits{12,12,100,200,180000,85,98}; // unchanged isolated test envelope
    const float expectedWater[]={600,650,600,600,650};
    for(size_t i=0;i<MAX_PROFILES;++i){
        const auto& d=defaultsProfile[i];auto& p=ACTIVE_PROFILE(runningCfg);
        std::strcpy(p.name,d.name);
        ASSIGNMENTS
        for(int fill=0;fill<2;++fill){
            runningCfg.basketPrefill=fill;updateProfilerPhases();
            assert(profile.phaseCount()>0&&profile.phaseCount()<=Program::Capacity);
            assert(profile.phases[fill].stopConditions.waterPumpedInPhase==expectedWater[i]);
            assert(profile.globalStopConditions.weight==d.shotDose*d.shotPreset);
            Program probe{};probe.count=profile.phaseCount();probe.temperatureC=d.setpoint;
            probe.stop={int32_t(profile.globalStopConditions.time),profile.globalStopConditions.weight,profile.globalStopConditions.waterPumped};
            std::cout<<std::setprecision(9)<<"{\"name\":\""<<d.name<<"\",\"basket_prefill\":"<<(fill?"true":"false")<<",\"temperature_c\":"<<d.setpoint<<",\"dose_g\":"<<d.shotDose<<",\"ratio\":"<<d.shotPreset<<",\"global_weight_g\":"<<probe.stop.weight<<",\"preinfusion_finished_index\":"<<preInfusionFinishedPhaseIdx<<",\"phases\":[";
            for(size_t j=0;j<probe.count;++j){
                const auto& a=profile.phases[j];auto& b=probe.phases[j];const auto& s=a.stopConditions;
                b.meta.pressureMode=a.type==PHASE_TYPE::PHASE_TYPE_PRESSURE;
                b.meta.preinfusionFinished=int(j)>=preInfusionFinishedPhaseIdx-(p.preinfusionState&&p.soakState?1:0);
                b.meta.soakEnabled=p.soakState&&(b.meta.pressureMode?p.soakTimePressure:p.soakTimeFlow)>0;
                b.meta.preinfusionTarget=b.meta.pressureMode?p.preinfusionBar:p.preinfusionFlowPressureTarget;
                b.meta.reduceRisingFlow=p.mfProfileState||p.tpType;b.meta.multiFlowStart=p.mfProfileStart;b.meta.transitionFlowStart=p.tfProfileStart;
                b.start=a.target.start;b.end=a.target.end;b.restriction=a.restriction;
                b.curve=static_cast<gaggia::target::Curve>(a.target.curve);b.transitionMs=a.target.time;
                b.stop={int32_t(s.time),s.pressureAbove,s.pressureBelow,s.flowAbove,s.flowBelow,s.weight,s.waterPumpedInPhase};
                if(j)std::cout<<',';
                std::cout<<"{\"mode\":\""<<(b.meta.pressureMode?"pressure":"flow")<<"\",\"start\":"<<b.start<<",\"end\":"<<b.end<<",\"restriction\":"<<b.restriction<<",\"curve\":"<<unsigned(b.curve)<<",\"ramp_ms\":"<<b.transitionMs<<",\"time_ms\":"<<s.time<<",\"pressure_above\":"<<s.pressureAbove<<",\"pressure_below\":"<<s.pressureBelow<<",\"flow_above\":"<<s.flowAbove<<",\"flow_below\":"<<s.flowBelow<<",\"weight_g\":"<<s.weight<<",\"water_ml\":"<<s.waterPumpedInPhase<<"}";
            }
            assert(!LegacyProgram::validate(probe,limits));
            // Diagnostic isolation only: never emit or load a modified recipe.
            // A positive control proves the other fields are representable if this one blocker is excluded.
            Program diagnostic=probe;diagnostic.phases[fill].stop.water=200;
            bool otherFields=LegacyProgram::validate(diagnostic,limits);
            std::cout<<"],\"native_policy_accepts\":false,\"other_fields_pass_diagnostic\":"<<(otherFields?"true":"false")<<",\"executable\":false}"<<'\n';
        }
    }
}
'''.replace('ASSIGNMENTS',assignments)
    with tempfile.TemporaryDirectory(prefix='gaggia-factory-migration-') as t:
        t=pathlib.Path(t);cpp=t/'audit.cpp';exe=t/'audit'
        cpp.write_text(preamble+builder+driver)
        subprocess.run(['g++','-std=gnu++17','-O1','-g','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie','-I',str(HERE.parent/'host/shims'),'-I',str(HERE.parent/'target'),'-I',str(root/'src'),'-I',str(root/'lib/Common'),str(cpp),'-o',str(exe)],check=True,timeout=60)
        data=subprocess.check_output([str(exe)],text=True,timeout=30)
    rows=[json.loads(x) for x in data.splitlines()]
    assert len(rows)==10 and len({r['name'] for r in rows})==5
    for i in range(0,10,2):
        a,b=rows[i:i+2];assert a['name']==b['name'] and not a['basket_prefill'] and b['basket_prefill']
        assert a['phases']==b['phases'][1:] and b['preinfusion_finished_index']==a['preinfusion_finished_index']+1
        assert not a['native_policy_accepts'] and not b['native_policy_accepts']
        assert not a['executable'] and not b['executable']
    return rows

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--source',type=pathlib.Path,default=ROOT);ap.add_argument('--report',type=pathlib.Path);args=ap.parse_args()
    rows=audit(args.source)
    for r in rows: print(f"{r['name']} / prefill={r['basket_prefill']}: {len(r['phases'])} original phases; unchanged native policy rejects; other fields diagnostic={r['other_fields_pass_diagnostic']}")
    if args.report: args.report.write_text(json.dumps({'schema':'legacy-migration-review-v1','executable':False,'profiles':rows},indent=2)+'\n')
    print('PASS: 10 original factory phase expansions, exact prefill insertion, preserved weight/water conditions; no executable migration.')
