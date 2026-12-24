#!/usr/bin/env python3
import pathlib, subprocess, tempfile, time, json
HERE=pathlib.Path(__file__).resolve().parent

def timed_run(command, **kwargs):
    # Flush the active command before launch so a killed suite identifies the
    # exact compiler/test subprocess, including commands that capture output.
    start = time.monotonic()
    print('BEGIN ' + ' '.join(map(str, command)), flush=True)
    try:
        return subprocess.run(command, **kwargs)
    finally:
        print(f'END elapsed={time.monotonic()-start:.2f}s', flush=True)

with tempfile.TemporaryDirectory(prefix='gaggia-wp27-') as tmp:
    exe=pathlib.Path(tmp)/'profile-api-test'
    timed_run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_profile_api.cpp'),'-o',str(exe)],check=True)
    run=timed_run([str(exe)],check=True,timeout=90,capture_output=True,text=True)
    print(run.stdout,end='')
    catalog=json.loads(next(x[8:] for x in run.stdout.splitlines() if x.startswith('CATALOG ')))
    assert catalog['entries'][0]['name']=='Café "double" \\ <script>' and catalog['total']==1
    print('Independent Python JSON decoding of escaped catalog name passed.')
    exe=pathlib.Path(tmp)/'selection-only-test'
    timed_run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_hmi_selection_only.cpp'),'-o',str(exe)],check=True)
    timed_run([str(exe)],check=True,timeout=30)
    exe=pathlib.Path(tmp)/'temporary-profile-api-test'
    timed_run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_temporary_profile_api.cpp'),'-o',str(exe)],check=True)
    timed_run([str(exe)],check=True,timeout=30)
    exe=pathlib.Path(tmp)/'local-catalog-test'
    timed_run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_hmi_local_catalog.cpp'),'-o',str(exe)],check=True)
    timed_run([str(exe)],check=True,timeout=30)
    exe=pathlib.Path(tmp)/'native-wifi-panel-test'
    timed_run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_native_wifi_panel.cpp'),'-o',str(exe)],check=True)
    timed_run([str(exe)],check=True,timeout=30)
    timed_run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsyntax-only','-idirafter',str(HERE/'runtime_bench_tests/sdk_stubs'),str(HERE/'sdk_probe/src/target_profiles.cpp')],check=True)
    timed_run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-DGAGGIA_LOCAL_COMMISSIONED_RUNTIME=1','-fsyntax-only','-idirafter',str(HERE/'runtime_bench_tests/sdk_stubs'),str(HERE/'sdk_probe/src/target_profiles.cpp')],check=True)
    print('PASS: actual target profile service host syntax audit, probe and native branches (SDK declarations only).')
