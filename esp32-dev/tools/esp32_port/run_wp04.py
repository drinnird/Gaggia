#!/usr/bin/env python3
"""Run all inherited and new host regressions. No target build or flashing."""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile
HERE=Path(__file__).resolve().parent

def main():
    p=argparse.ArgumentParser(description=__doc__); p.add_argument('--source',type=Path,required=True); a=p.parse_args()
    subprocess.run([sys.executable,'-B',str(HERE/'run_wp03.py'),'--source',str(a.source.resolve())],check=True)
    with tempfile.TemporaryDirectory(prefix='gaggia-wp04-') as tmp:
        for test in ('test_control','test_services'):
            source=HERE/'control'/f'{test}.cpp'; binary=Path(tmp)/test
            subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(source),'-o',str(binary)],check=True)
            subprocess.run([str(binary)],check=True)
        rejected=subprocess.run(['g++','-std=c++17','-ffast-math','-fsyntax-only',str(HERE/'control'/'test_control.cpp')],capture_output=True,text=True)
        if rejected.returncode==0 or 'Safety-related code requires finite-number checks' not in rejected.stderr:
            raise SystemExit('Expected fast-math compile guard rejection')
        print('PASS: unsafe fast-math build rejected')
    print('PASS: cumulative WP04 host suite; no embedded build or deployment')
if __name__=='__main__': main()
