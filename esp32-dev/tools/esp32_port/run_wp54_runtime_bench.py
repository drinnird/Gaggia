#!/usr/bin/env python3
import argparse,pathlib,subprocess,tempfile
root=pathlib.Path(__file__).resolve().parent
parser=argparse.ArgumentParser();parser.add_argument('--root',type=pathlib.Path,default=root/'runtime_bench');args=parser.parse_args()
subprocess.run(["python3","-B",str(root/"diagnostics/qualification_ledger.py"),"--ledger",str(root.parents[1]/"WP60-PHYSICAL-QUALIFICATION.json")],check=True,timeout=30)
with tempfile.TemporaryDirectory() as tmp:
    exe=pathlib.Path(tmp)/'scenario'
    subprocess.run(['g++','-std=c++17','-O1','-g1','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie','-I'+str(args.root/'include'),str(root/'runtime_bench_tests/scenario.cpp'),'-o',str(exe)],check=True,timeout=180)
    subprocess.run([str(exe)],check=True,timeout=120)
    # The stable diagnostic group retains every WP54 assertion and adds WP60.
    net=pathlib.Path(tmp)/'network'
    subprocess.run(['g++','-std=c++17','-O1','-g1','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie','-I'+str(args.root/'include'),str(root/'runtime_bench_tests/network_protocol.cpp'),'-o',str(net)],check=True,timeout=60)
    subprocess.run([str(net)],check=True,timeout=60)
    # Syntax check of the embedded real browser script, not a claimed DOM/TLS test.
    js=(args.root/'include/BenchHttp.h').read_text().split('R"JS(',1)[1].split(')JS"',1)[0]
    assert 'd.revision!==60' in js, 'Browser and API revision mismatch'
    asset=pathlib.Path(tmp)/'bench.js';asset.write_text(js)
    subprocess.run(['node','--check',str(asset)],check=True,timeout=30)
    print('WP60 browser asset JavaScript syntax passed; real network execution pending.')
    # Test the actual network state machine against deterministic SDK doubles.
    # The target-specific SDK still compiles/links in the later mandatory gate.
    state=pathlib.Path(tmp)/'network-state';stubs=root/'runtime_bench_tests/sdk_stubs'
    subprocess.run(['g++','-std=c++17','-O1','-g1','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie','-I'+str(stubs),'-I'+str(args.root/'include'),str(root/'runtime_bench_tests/network_state.cpp'),'-o',str(state)],check=True,timeout=60)
    subprocess.run([str(state)],check=True,timeout=60)
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fsyntax-only','-I'+str(stubs),'-I'+str(args.root/'include'),str(args.root/'src/main.cpp')],check=True,timeout=60)
    print('WP60 runtime translation unit syntax passed against test-only SDK declarations.')
