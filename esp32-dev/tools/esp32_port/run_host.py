#!/usr/bin/env python3
"""Run standalone characterization against legacy source; patch only a temporary copy."""
import argparse
import hashlib
import shutil
import subprocess
import tempfile
from pathlib import Path

HERE=Path(__file__).resolve().parent
PACK=HERE.parents[1]
FILES=['lib/Common/utils.cpp','lib/Common/profiling_phases.cpp','lib/Common/measurements.cpp','src/peripherals/pump.cpp']

def run(args,**kwargs):
    return subprocess.run([str(x) for x in args],check=True,text=True,**kwargs)

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--source',type=Path,required=True,help='Root of extracted legacy source or matching current checkout')
    a=ap.parse_args(); source=a.source.resolve()
    if not shutil.which('g++') or not shutil.which('git'):
        raise SystemExit('Requires g++ and git')
    # Match inspected source, not merely the archive name.
    for line in (HERE/'source-sha256.txt').read_text().splitlines():
        digest,rel=line.split('  ',1)
        p=source/rel
        if not p.is_file() or hashlib.sha256(p.read_bytes()).hexdigest()!=digest:
            raise SystemExit(f'Baseline differs: {rel}; review current source before adapting tests')
    with tempfile.TemporaryDirectory(prefix='gaggia-host-') as tmp:
        tmp=Path(tmp); work=tmp/'src'; shutil.copytree(source,work,ignore=shutil.ignore_patterns('.git','.pio','node_modules'))
        def build(name):
            exe=tmp/name
            cmd=['g++','-std=gnu++17','-O1','-g','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer','-no-pie',
                 '-I',HERE/'host/shims','-I',work/'src','-I',work/'src/peripherals','-I',work/'lib/Common','-I',PACK/'hardware/ESP32-Adapter/Rev-A',HERE/'host/characterize.cpp',*[work/f for f in FILES],'-o',exe]
            run(cmd); return exe
        base=build('baseline')
        run([base,'normal']); run([base,'zero-baseline'])
        for mode,expected in [('empty','runtime error'),('finish','AddressSanitizer')]:
            r=subprocess.run([str(base),mode],text=True,capture_output=True)
            if r.returncode==0 or expected not in r.stderr:
                raise SystemExit(f'Expected B02 sanitizer report for {mode}; got {r.returncode}: {r.stderr[:1000]}')
            print(f'EXPECTED DEFECT B02 ({mode}): {r.stderr.splitlines()[0]}',flush=True)
        before=run([base,'sweep'],capture_output=True).stdout.splitlines()
        run(['git','apply','--check',PACK/'review-patches/B03-zero-pressure.patch'],cwd=work)
        run(['git','apply',PACK/'review-patches/B03-zero-pressure.patch'],cwd=work)
        fixed=build('candidate'); run([fixed,'normal']); run([fixed,'zero-candidate'])
        after=run([fixed,'sweep'],capture_output=True).stdout.splitlines()
        assert len(before)==len(after)==2400
        errors=[]
        for x,y in zip(before,after):
            hx,px,vx=x.split(); hy,py,vy=y.split(); assert (hx,px)==(hy,py)
            errors.append(abs(float(vx)-float(vy)))
        maxerr=max(errors)
        if maxerr>1e-6: raise SystemExit(f'Candidate differs: {maxerr}')
        print(f'PASS: B03 candidate vs baseline: 2400 points (50/60 Hz, 0.01-12.00 bar); max abs difference {maxerr:.9g} mL/click')
    print('PASS: standalone host characterization; B02 intentionally unresolved; no embedded firmware built')
if __name__=='__main__': main()
