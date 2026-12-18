#!/usr/bin/env python3
import pathlib,subprocess,tempfile,time
HERE=pathlib.Path(__file__).resolve().parent
# Split independent assertions into separate translation units. Preserve O1,
# sanitizer coverage, all seeds and comparisons. Bound each invocation.
with tempfile.TemporaryDirectory(prefix='gaggia-wp51-') as tmp:
    for case in ('runtime_efficiency','provenance','paired'):
        exe=pathlib.Path(tmp)/case
        start=time.monotonic()
        subprocess.run(['g++','-std=c++17','-O1','-g1','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie',str(HERE/f'target/test_wp51_{case}.cpp'),'-o',str(exe)],check=True,timeout=180)
        print(f'{case} compiled in {time.monotonic()-start:.2f}s',flush=True)
        subprocess.run([str(exe)],check=True,timeout=120)
