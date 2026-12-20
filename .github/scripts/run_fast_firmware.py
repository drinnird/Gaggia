#!/usr/bin/env python3
"""Fresh development-only checks. No firmware assets, release evidence or publishing."""
import argparse
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
PORT = ROOT / 'esp32-dev/tools/esp32_port'
D = PORT / 'diagnostics'
S = ROOT / '.github/scripts'
# Fresh safety, operational and recently changed memory/persistence paths.
# Full browser, legacy benches and historical experimental suites remain in the release workflow.
HOST = (
    ('host_regressions', 'run_wp11.py', 420, ('--source', str(ROOT))),
    ('machine_integration', 'run_wp13_machine.py', 120, ()),
    ('timing_placement_regressions', 'run_wp17_timing.py', 120, ()),
    ('task_launch_regressions', 'run_wp18_tasks.py', 120, ()),
    ('profile_journal_regressions', 'run_wp22_journal.py', 180, ()),
    ('profile_selection_regressions', 'run_wp23_selection.py', 180, ()),
    ('station_owner_regressions', 'run_wp32_station.py', 120, ()),
    ('local_enrollment_regressions', 'run_wp37_enrollment.py', 300, ()),
    ('machine_settings_regressions', 'run_wp39_settings.py', 360, ()),
    ('persistence_owner_regressions', 'run_wp40_persistence.py', 120, ()),
    ('calibration_evidence_regressions', 'run_wp41_calibration.py', 120, ()),
    ('delivery_calibration_regressions', 'run_wp42_delivery.py', 120, ()),
    ('runtime_integration_regressions', 'run_wp52_runtime_integration.py', 240, ()),
)

class Runner:
    def __init__(self, out):
        self.out, self.steps = out, []
    def run(self, name, args, limit, env=None):
        args = [str(x) for x in args]
        print('Running ' + name, flush=True)
        start = time.monotonic()
        status, code = 'ERROR', None
        with (self.out / (name + '.txt')).open('x') as log:
            print('Command:', repr(args), file=log, flush=True)
            try:
                with subprocess.Popen(args, cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT, start_new_session=True) as p:
                    try:
                        code = p.wait(timeout=limit)
                        status = 'PASS' if code == 0 else 'FAIL'
                    except subprocess.TimeoutExpired:
                        os.killpg(p.pid, signal.SIGKILL)
                        code = p.wait()
                        status = 'TIMEOUT'
                        print('Timed out after', limit, 'seconds', file=log)
            except OSError as exc:
                print(exc, file=log)
        self.steps.append(dict(name=name, status=status, exit_code=code, seconds=round(time.monotonic()-start, 2)))
        print(name + ': ' + status, flush=True)
        if status != 'PASS':
            raise RuntimeError(name + ': ' + status)
    def finish(self, ok, error=None):
        result = dict(schema=1, mode='development-compile-only', overall='PASS' if ok else 'FAIL',
                      release_eligible=False, hardware_qualified=False, deployable_firmware=False,
                      commit=os.environ.get('GITHUB_SHA'), steps=self.steps, error=error)
        (self.out/'fast-results.json').write_text(json.dumps(result, indent=2)+'\n')
        lines = ['# RC10 fast development build', 'Result: **'+result['overall']+'**',
                 'Compile-only; no release, no flashable assets, no physical qualification.',
                 'Full release checks are not executed by this workflow.', '', '| Check | Result | Seconds |', '|---|---|---:|']
        lines += [f"| {s['name']} | {s['status']} | {s['seconds']} |" for s in self.steps]
        if error: lines += ['', 'Stopped: '+error]
        (self.out/'SUMMARY.md').write_text('\n'.join(lines)+'\n')


def preflight(r):
    py = [sys.executable, '-B']
    r.run('source_lock', [*py, S/'stage_wp54_development.py', '--check-only'], 60)
    r.run('compile_orchestration', [*py, D/'test_compile_sdk_targets.py'], 90)
    r.run('partition_budget_regressions', [*py, D/'test_partition_budget.py'], 60)
    r.run('dashboard_asset_consistency', [*py, PORT/'web/embed_dashboard.py', '--check'], 60)


def compile_firmware(r, pio, sdk_python, core):
    env = dict(os.environ, PLATFORMIO_CORE_DIR=str(core), PLATFORMIO_SETTING_ENABLE_TELEMETRY='no')
    # Preserve identical compiler flags and the reviewed/denied setup policy.
    with tempfile.TemporaryDirectory(prefix='gaggia-fast-sdk-') as tmp:
        staged = Path(tmp)/'esp32-dev'
        shutil.copytree(ROOT/'esp32-dev', staged, ignore=shutil.ignore_patterns('.pio','__pycache__','.git'))
        probe = staged/'tools/esp32_port/sdk_probe'
        nm = core/'packages/toolchain-xtensa-esp32/bin/xtensa-esp32-elf-nm'
        r.run('sdk_compile', [sdk_python, '-B', D/'compile_sdk_targets.py', '--pio', pio, '--probe', probe, '--nm', nm, '--out', r.out], 3000, env)
        b = probe/'.pio/build/esp32-wroom-sdk-probe'
        r.run('sdk_partition_budget', [sys.executable, '-B', D/'inspect_partition_budget.py', '--csv', probe/'partitions_gaggia_4mb.csv', '--partitions', b/'partitions.bin', '--firmware', b/'firmware.bin', '--elf', b/'firmware.elf', '--nm', nm, '--compile-log', r.out/'sdk_compile.txt', '--out', r.out/'sdk-partition-budget.json'], 90, env)
        r.run('sdk_isr_inventory', [sys.executable, '-B', D/'inspect_isr_elf.py', nm.with_name('xtensa-esp32-elf-objdump'), b/'firmware.elf', '--require-project-iram', '--evidence-dir', r.out], 120, env)
        r.run('sdk_packages', [pio, 'pkg', 'list', '-d', probe, '-e', 'esp32-wroom-sdk-probe'], 60, env)


def host(r):
    for name, script, timeout, extra in HOST:
        r.run(name, [sys.executable, '-u', '-B', PORT/script, *extra], timeout)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--out', type=Path, required=True)
    p.add_argument('--pio', type=Path, required=True)
    p.add_argument('--sdk-python', type=Path, required=True)
    p.add_argument('--core', type=Path, required=True)
    a = p.parse_args()
    out = a.out.resolve()
    if out == ROOT or ROOT in out.parents or out.exists(): p.error('New output directory outside checkout required')
    out.mkdir(parents=True)
    r = Runner(out)
    try:
        preflight(r)
        # Fast compiler feedback instead of waiting for the entire host matrix.
        compile_firmware(r, a.pio.absolute(), a.sdk_python.absolute(), a.core.resolve())
        host(r)
    except Exception as exc:
        r.finish(False, str(exc))
        print(exc, file=sys.stderr)
        return 1
    r.finish(True)
    return 0

if __name__ == '__main__':
    sys.exit(main())
