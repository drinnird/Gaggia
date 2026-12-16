#!/usr/bin/env python3
"""No SDK needed. Run legacy tests and review candidates in a temporary source copy."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import tempfile

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[1]
H=HERE/'host'
def run(*args,**kw):
    return subprocess.run([str(a) for a in args],check=True,text=True,**kw)
def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--source',type=Path,required=True); a=ap.parse_args(); source=a.source.resolve()
    for line in (HERE/'source-sha256.txt').read_text().splitlines():
        digest,rel=line.split('  ',1)
        if hashlib.sha256((source/rel).read_bytes()).hexdigest()!=digest:
            raise SystemExit(f'Baseline differs: {rel}')
    run('python3',HERE/'pincheck.py'); run('python3',HERE/'test_pincheck.py')
    run('python3',HERE/'pincheck_rev_b.py'); run('python3',HERE/'test_pincheck_rev_b.py')
    run('python3',HERE/'run_host.py','--source',source)
    with tempfile.TemporaryDirectory(prefix='gaggia-wp02-') as d:
        d=Path(d); work=d/'src'; shutil.copytree(source,work,ignore=shutil.ignore_patterns('.git','.pio','node_modules'))
        common=['g++','-std=gnu++17','-O1','-g','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer','-no-pie','-I',H/'shims','-I',work/'src','-I',work/'lib/Common',work/'lib/Common/profiling_phases.cpp',work/'lib/Common/utils.cpp']
        run(*common,H/'phase_regression.cpp','-o',d/'before')
        before=run(d/'before',capture_output=True).stdout
        run('git','apply','--check',ROOT/'review-patches/B02-phase-ownership.patch',cwd=work)
        run('git','apply',ROOT/'review-patches/B02-phase-ownership.patch',cwd=work)
        run(*common,'-DCANDIDATE',H/'phase_regression.cpp','-o',d/'after')
        after=run(d/'after',capture_output=True).stdout
        if before!=after: raise SystemExit('Ordinary phase trace mismatch')
        print(f'PASS: {len(after.splitlines())} ordinary phase trace rows match baseline exactly',flush=True)
        run(d/'after','regressions')
        run(*common,'-I',H/'unity_shim',work/'test/tests/test_pressure_profiler.cpp',H/'run_legacy_phase_tests.cpp','-o',d/'original-phase-tests')
        run(d/'original-phase-tests')
        flags=['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=undefined','-fno-sanitize-recover=all']
        for test in ('test_psm','test_pump_timing'):
            run(*flags,HERE/'psm'/f'{test}.cpp','-o',d/test); run(d/test)
    print('PASS: WP02 review candidates; no SDK compilation or hardware actuation')
if __name__=='__main__': main()
