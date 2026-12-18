#!/usr/bin/env python3
import pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp49-') as tmp:
    exe=pathlib.Path(tmp)/'consolidated-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_wp49_calibration_adaptive.cpp'),str(HERE/'sdk_probe/src/target_pump_wizard.cpp'),str(HERE/'sdk_probe/src/target_calibration_lifecycle.cpp'),str(HERE/'sdk_probe/src/target_adaptive_preview.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe),tmp],check=True,timeout=120)
    subprocess.run(['node',str(HERE/'web/test_wizard_ui.js')],check=True,timeout=30)
