#!/usr/bin/env python3
"""Free local host checks. Never invokes SDK install, GitHub, flash or release."""
import argparse
import pathlib
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
PORT = ROOT / 'esp32-dev/tools/esp32_port'
SCRIPTS = ROOT / '.github/scripts'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=pathlib.Path, required=True,
                        help='New log directory outside source checkout')
    parser.add_argument('--full', action='store_true',
                        help='Run complete existing host-only diagnostics instead of focused checks')
    parser.add_argument('--dom', action='store_true',
                        help='Also run real Chromium synthetic API DOM checks (Playwright required)')
    args = parser.parse_args()
    out = args.out.resolve()
    if out == ROOT or ROOT in out.parents or out.exists():
        parser.error('--out must be new and outside the source tree')
    out.mkdir(parents=True)
    py = [sys.executable, '-B']
    checks = [('source_lock', py + [str(SCRIPTS/'stage_wp54_development.py'), '--check-only'], 60)]
    # Mirror the hosted early gate before expensive host or target checks.
    checks.extend([
        ('diagnostic_cost_guard', py + [str(SCRIPTS/'test_diagnostic_cost_guard.py')], 90),
        ('compile_orchestration', py + [str(PORT/'diagnostics/test_compile_sdk_targets.py')], 90),
        ('release_gate_rejection', py + [str(SCRIPTS/'test_verify_runtime_release.py')], 120),
        ('packaging_gate_cache', py + [str(SCRIPTS/'test_package_runtime_bench.py'), '--root', str(PORT/'runtime_bench'), '--inspector', str(PORT/'diagnostics/inspect_runtime_bench.py')], 180),
        ('frozen_bench_dependencies', py + [str(PORT/'diagnostics/check_runtime_bench_dependencies.py')], 30),
        ('frozen_bench_composition', py + [str(PORT/'diagnostics/inspect_runtime_bench.py'), '--root', str(PORT/'runtime_bench')], 30),
    ])
    if args.full:
        checks.append(('full_host', py + [str(PORT/'diagnostics/run_diagnostics.py'), '--source', str(ROOT), '--out', str(out/'diagnostics'), '--full-regression'], 3600))
    else:
        for name, script in [('live_display', 'run_wp19_display.py'), ('profile_journal', 'run_wp22_journal.py'), ('profile_api', 'run_wp27_profile_api.py'), ('task_launch', 'run_wp18_tasks.py'), ('monitor_api', 'run_wp33_monitor.py'), ('enrollment', 'run_wp37_enrollment.py'), ('machine_settings', 'run_wp39_settings.py'), ('runtime_integration', 'run_wp52_runtime_integration.py'), ('persistence', 'run_wp40_persistence.py'), ('browser_editor', 'run_wp35_browser_profiles.py'), ('runtime_bench', 'run_wp54_runtime_bench.py')]:
            checks.append((name, py + [str(PORT/script)], 420 if name == 'profile_api' else 360))
    checks.append(('isolated_web_gate', py + [str(PORT/'diagnostics/test_isolated_web.py')], 60))
    if args.dom:
        checks.append(('dashboard_asset', py + [str(PORT/'web/embed_dashboard.py'), '--check'], 60))
        checks.append(('chromium_dom', py + [str(PORT/'web/test_profile_dom.py')], 180))
        checks.append(('delivery_wizard_dom', py + [str(PORT/'web/test_delivery_wizard_dom.py')], 180))
        checks.append(('native_web', py + [str(PORT/'web/test_native_web.py')], 360))
        checks.append(('browser_preview', py + [str(PORT/'web/test_browser_preview.py')], 180))
        checks.append(('wifi_panel', py + [str(PORT/'web/test_wifi_panel.py')], 180))
    with (out/'summary.txt').open('x', encoding='utf-8') as summary:
        print('LOCAL HOST PREFLIGHT ONLY; not a release or physical qualification.', file=summary, flush=True)
        failures = []
        for name, cmd, timeout in checks:
            start = time.monotonic()
            log = out/(name+'.txt')
            with log.open('xb') as stream:
                try:
                    result = subprocess.run(cmd, cwd=ROOT, stdout=stream, stderr=subprocess.STDOUT, timeout=timeout)
                    code = result.returncode
                except (OSError, subprocess.TimeoutExpired) as exc:
                    stream.write(str(exc).encode('utf-8', errors='replace'))
                    code = 1
            line = f'{name}: {"PASS" if code == 0 else "FAIL"} ({time.monotonic()-start:.1f}s) {log}'
            print(line, flush=True)
            print(line, file=summary, flush=True)
            if code:
                failures.append(name)
                # A mismatched baseline invalidates all subsequent evidence.
                if name in ('source_lock', 'diagnostic_cost_guard', 'compile_orchestration', 'release_gate_rejection', 'packaging_gate_cache', 'frozen_bench_dependencies', 'frozen_bench_composition'):
                    return 1
        if failures:
            print('Failed checks: ' + ', '.join(failures), file=summary, flush=True)
            return 1
        print('All selected local checks passed. Target CI and physical gates remain required.', file=summary)
    return 0


if __name__ == '__main__':
    sys.exit(main())
