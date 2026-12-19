#!/usr/bin/env python3
"""Simulated host failure must not start a target compile or publish a release."""
import contextlib
import io
import json
import os
from pathlib import Path
import sys
import tempfile
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'esp32-dev/tools/esp32_port/diagnostics'))
import run_diagnostics as runner


def test():
    for failed in ('profile_api_regressions', 'scenario_compile', 'runtime_packager_regressions'):
        with tempfile.TemporaryDirectory() as tmp:
            output = Path(tmp) / 'diagnostics'
            bundle = Path(tmp) / 'bundle'
            calls = []
            def simulate(self, name, command, cwd, timeout, env=None):
                calls.append(name)
                assert not name.startswith('sdk_'), 'SDK started after failed host evidence'
                self.record(name, name != failed, 'Synthetic cost-guard test only')
                return name != failed
            argv = ['run_diagnostics.py', '--source', str(ROOT), '--out', str(output), '--target', '--release-bundle', str(bundle)]
            with patch.object(runner.Diagnostic, 'run', simulate), patch.object(sys, 'argv', argv), patch.dict(os.environ, {'GITHUB_SHA': '1'*40, 'GITHUB_RUN_ID':'1', 'GITHUB_RUN_ATTEMPT':'1'}), contextlib.redirect_stdout(io.StringIO()):
                assert runner.main() == 1
            report = json.loads((output/'results.json').read_text())
            assert report['overall']=='FAIL' and not bundle.exists()
            assert failed in calls
            assert {s['name']:s['status'] for s in report['steps']}['sdk_install']=='SKIPPED'
            assert output.with_suffix('.zip').is_file()
    print('PASS: three injected host failures block all SDK subprocesses and release output; diagnostic reports/archives retained. No actual SDK or firmware build.')


if __name__ == '__main__':
    test()
