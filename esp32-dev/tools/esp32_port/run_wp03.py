#!/usr/bin/env python3
"""Cumulative WP03 host-only tests. No SDK, flashing or source edits."""
import argparse
from pathlib import Path
import subprocess
import sys
HERE=Path(__file__).resolve().parent

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--source',type=Path,required=True)
    args=p.parse_args()
    subprocess.run([sys.executable,'-B',str(HERE/'run_wp02.py'),'--source',str(args.source.resolve())],check=True)
    subprocess.run([sys.executable,'-B','-m','unittest','-v','test_preflight','test_gen3_preview'],cwd=HERE/'profile_security',check=True)
    print('PASS: cumulative WP03 host suite; no embedded build or deployment')

if __name__=='__main__': main()
