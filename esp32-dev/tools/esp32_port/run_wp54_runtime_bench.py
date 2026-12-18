#!/usr/bin/env python3
import argparse,pathlib,subprocess,tempfile
root=pathlib.Path(__file__).resolve().parent
parser=argparse.ArgumentParser();parser.add_argument('--root',type=pathlib.Path,default=root/'runtime_bench');args=parser.parse_args()
with tempfile.TemporaryDirectory() as tmp:
    exe=pathlib.Path(tmp)/'scenario'
    subprocess.run(['g++','-std=c++17','-O1','-g1','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie','-I'+str(args.root/'include'),str(root/'runtime_bench_tests/scenario.cpp'),'-o',str(exe)],check=True,timeout=180)
    subprocess.run([str(exe)],check=True,timeout=120)
