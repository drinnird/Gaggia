#!/usr/bin/env python3
import pathlib, subprocess, tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp19-') as t:
    exe=pathlib.Path(t)/'live-display'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-pthread','-I',str(HERE/'host/nvs_test_shim'),'-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_live_display.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=30)
    exe=pathlib.Path(t)/'lcd-projection'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-pthread','-I',str(HERE/'host/nvs_test_shim'),'-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'host/lcd_preview/test_graph_projection.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=30)
    exe=pathlib.Path(t)/'lcd-wifi-provisioning'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-pthread','-I',str(HERE/'host/nvs_test_shim'),'-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'host/lcd_preview/test_wifi_provisioning_gate.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=30)
    exe=pathlib.Path(t)/'lcd-wifi-scan-catalog'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-pthread','-I',str(HERE/'host/nvs_test_shim'),'-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'host/lcd_preview/test_wifi_scan_catalog.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=30)
    exe=pathlib.Path(t)/'station-join'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-pthread','-I',str(HERE/'host/nvs_test_shim'),'-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_station_join.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=30)
    for name,source in [('scan-session','target/test_scan_session.cpp'),('brew-screen','host/lcd_preview/test_brew_screen.cpp'),('auto-stop-policy','target/test_auto_stop_policy.cpp'),('hmi-page-wire','target/test_hmi_page_wire.cpp'),('hmi-bench-session','target/test_hmi_bench_session.cpp'),('hmi-graph-display','target/test_hmi_graph_display.cpp'),('integrated-usb-brew','target/test_synthetic_brew_runtime.cpp')]:
        exe=pathlib.Path(t)/name
        subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-pthread','-I',str(HERE/'host/nvs_test_shim'),'-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/source),'-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True,timeout=30)

subprocess.run(['python3',str(HERE/'host/lcd_preview/test_hmi_contract.py')],check=True,timeout=30)
