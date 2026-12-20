#!/usr/bin/env python3
import pathlib, subprocess, tempfile, time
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

with tempfile.TemporaryDirectory(prefix='gaggia-wp19-') as t:
    exe=pathlib.Path(t)/'live-display'
    timed_run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-pthread','-I',str(HERE/'host/nvs_test_shim'),'-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_live_display.cpp'),'-o',str(exe)],check=True)
    timed_run([str(exe)],check=True,timeout=30)
    exe=pathlib.Path(t)/'lcd-projection'
    timed_run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-pthread','-I',str(HERE/'host/nvs_test_shim'),'-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'host/lcd_preview/test_graph_projection.cpp'),'-o',str(exe)],check=True)
    timed_run([str(exe)],check=True,timeout=30)
    exe=pathlib.Path(t)/'lcd-wifi-provisioning'
    timed_run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-pthread','-I',str(HERE/'host/nvs_test_shim'),'-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'host/lcd_preview/test_wifi_provisioning_gate.cpp'),'-o',str(exe)],check=True)
    timed_run([str(exe)],check=True,timeout=30)
    exe=pathlib.Path(t)/'lcd-wifi-scan-catalog'
    timed_run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-pthread','-I',str(HERE/'host/nvs_test_shim'),'-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'host/lcd_preview/test_wifi_scan_catalog.cpp'),'-o',str(exe)],check=True)
    timed_run([str(exe)],check=True,timeout=30)
    exe=pathlib.Path(t)/'station-join'
    timed_run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-pthread','-I',str(HERE/'host/nvs_test_shim'),'-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_station_join.cpp'),'-o',str(exe)],check=True)
    timed_run([str(exe)],check=True,timeout=30)
    for name,source in [('scan-session','target/test_scan_session.cpp'),('brew-screen','host/lcd_preview/test_brew_screen.cpp'),('auto-stop-policy','target/test_auto_stop_policy.cpp'),('hmi-page-wire','target/test_hmi_page_wire.cpp'),('hmi-bench-session','target/test_hmi_bench_session.cpp'),('hmi-graph-display','target/test_hmi_graph_display.cpp'),('integrated-usb-brew','target/test_synthetic_brew_runtime.cpp')]:
        exe=pathlib.Path(t)/name
        timed_run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-pthread','-I',str(HERE/'host/nvs_test_shim'),'-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/source),'-o',str(exe)],check=True)
        timed_run([str(exe)],check=True,timeout=30)

timed_run(['python3',str(HERE/'host/lcd_preview/test_hmi_contract.py')],check=True,timeout=30)
