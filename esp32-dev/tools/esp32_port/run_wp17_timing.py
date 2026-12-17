#!/usr/bin/env python3
"""Host checks with the same forced inline attributes used on ESP32."""
import pathlib,subprocess,tempfile,sys
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp17-') as t:
    for name in ('timing_placement','phase_noise','shadow'):
        exe=pathlib.Path(t)/name
        subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fno-jump-tables','-fno-tree-switch-conversion','-DGAGGIA_TEST_TIMING_INLINE','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/f'target/test_{name}.cpp'),'-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True,timeout=60)
subprocess.run([sys.executable,'-B',str(HERE/'diagnostics/test_inspect_isr.py')],check=True)
