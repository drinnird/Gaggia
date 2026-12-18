#!/usr/bin/env python3
import argparse, pathlib, subprocess, sys, tempfile
HERE=pathlib.Path(__file__).resolve().parent
p=argparse.ArgumentParser();p.add_argument('--source',type=pathlib.Path,required=True);a=p.parse_args()
subprocess.run([sys.executable,'-B',str(HERE/'run_wp05.py'),'--source',str(a.source.resolve())],check=True)
with tempfile.TemporaryDirectory(prefix='gaggia-wp06-') as t:
    for name in ('shadow','local_inputs','shadow_integration'):
        exe=pathlib.Path(t)/name
        subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/f'target/test_{name}.cpp'),'-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True)
print('PASS: cumulative WP06 host suite; target shadow and mailbox adapters not executed')
