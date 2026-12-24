#!/usr/bin/env python3
import pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp47-') as tmp:
    exe=pathlib.Path(tmp)/'wizard-service-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_wizard_service.cpp'),str(HERE/'sdk_probe/src/target_wizard_service.cpp'),str(HERE/'sdk_probe/src/target_pump_wizard.cpp'),'-pthread','-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
