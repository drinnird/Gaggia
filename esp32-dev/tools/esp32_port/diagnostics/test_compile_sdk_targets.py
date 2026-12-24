#!/usr/bin/env python3
"""Host orchestration tests; no SDK installation or compiled-image claims."""
import configparser
import gzip
import json
from pathlib import Path
import subprocess
import shutil
import tempfile
import unittest
from unittest.mock import patch

import compile_sdk_targets as sdk


class CompileTargets(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.probe = self.root / 'probe'
        self.out = self.root / 'logs'
        self.out.mkdir()
        (self.probe / 'src').mkdir(parents=True)
        self.header = self.probe / 'src' / sdk.HEADER
        self.targets = []
        self.fail = None
        self.missing_symbol = False
        self.unwanted_symbol = False
        self.reviewed = False
        self.clean_previous = False
        self.missing_primary = False

    def command(self, args, **kwargs):
        if '-e' in args:
            target = args[args.index('-e')+1]
            self.targets.append(target)
            if target == sdk.EXTRA[1]:
                self.assertEqual(self.header.read_text(), 'reviewed input' if self.reviewed else sdk.DENIED_HEADER)
            elif not self.reviewed:
                self.assertFalse(self.header.exists())
            if self.clean_previous and target != sdk.PRIMARY:
                shutil.rmtree(self.probe / '.pio/build', ignore_errors=True)
            b = self.probe / '.pio/build' / target
            b.mkdir(parents=True)
            if target == self.fail:
                (b / 'firmware.map').write_bytes(b'failed linker map fixture')
                raise subprocess.CalledProcessError(1, args)
            for name in ('firmware.elf', 'firmware.bin', 'partitions.bin'):
                if not (target == sdk.PRIMARY and self.missing_primary and name == 'firmware.bin'):
                    (b / name).write_bytes(('host test placeholder; NOT firmware: ' + target + name).encode())
        else:
            Path(args[args.index('--out')+1]).write_text('{"status":"PASS"}\n')
        return subprocess.CompletedProcess(args, 0)

    def symbols(self, args, **kwargs):
        if self.missing_symbol:
            return ''
        return ('0 T gaggia_local_commissioned_boot\n0 T gaggia_peripheral_startup_compile_check\n'
                + ('0 T gaggia_wizard_ui_link_check\n' if self.unwanted_symbol else ''))

    def compile(self):
        with patch.object(sdk.subprocess, 'run', side_effect=self.command), patch.object(sdk.subprocess, 'check_output', side_effect=self.symbols):
            sdk.compile_all(Path('pio'), self.probe, Path('nm'), self.out)

    def test_denied_compile_only(self):
        self.compile()
        self.assertEqual(self.targets, [sdk.PRIMARY, *sdk.EXTRA])
        self.assertFalse(self.header.exists())
        evidence = json.loads((self.out/'sdk-additional-targets.json').read_text())
        self.assertFalse(evidence['deployable_firmware'])
        self.assertFalse(evidence['hardware_qualified'])
        self.assertEqual(len(evidence['targets']), 2)
        self.assertEqual(evidence['targets'][1]['configuration'], 'always-denied CI fixture')

    def test_primary_survives_environment_cleanup(self):
        self.clean_previous = True
        self.compile()
        self.assertFalse((self.probe / '.pio/build' / sdk.PRIMARY).exists())
        for name in sdk.PRIMARY_FILES:
            self.assertEqual((self.probe / sdk.PRIMARY_OUTPUT / name).read_bytes(),
                             ('host test placeholder; NOT firmware: ' + sdk.PRIMARY + name).encode())
        self.assertFalse(any(p.suffix in ('.bin', '.elf') for p in self.out.iterdir()))

    def test_missing_primary_fails_before_other_targets(self):
        self.missing_primary = True
        with self.assertRaisesRegex(RuntimeError, 'Missing primary SDK output'):
            self.compile()
        self.assertEqual(self.targets, [sdk.PRIMARY])
        self.assertFalse((self.probe / sdk.PRIMARY_OUTPUT).exists())

    def test_failed_build_cleans_up(self):
        self.fail = sdk.EXTRA[1]
        with self.assertRaises(subprocess.CalledProcessError):
            self.compile()
        self.assertFalse(self.header.exists())
        self.assertFalse((self.out/'sdk-additional-targets.json').exists())
        self.assertEqual(gzip.decompress((self.out/(sdk.EXTRA[1]+'-failed-link.map.gz')).read_bytes()), b'failed linker map fixture')

    def test_primary_failure_preserves_map(self):
        self.fail = sdk.PRIMARY
        with self.assertRaises(subprocess.CalledProcessError):
            self.compile()
        self.assertEqual(gzip.decompress((self.out/(sdk.PRIMARY+'-failed-link.map.gz')).read_bytes()), b'failed linker map fixture')
        self.assertFalse((self.out/'sdk-additional-targets.json').exists())

    def test_missing_entry_rejects(self):
        self.missing_symbol = True
        with self.assertRaisesRegex(RuntimeError, 'Missing actual setup'):
            self.compile()
        self.assertFalse((self.out/'sdk-additional-targets.json').exists())

    def test_unwanted_anchor_rejects(self):
        self.unwanted_symbol = True
        with self.assertRaisesRegex(RuntimeError, 'Diagnostic-only code linked'):
            self.compile()
        self.assertFalse((self.out/'sdk-additional-targets.json').exists())

    def test_reviewed_input_preserved(self):
        self.reviewed = True
        self.header.write_text('reviewed input')
        self.compile()
        self.assertEqual(self.header.read_text(), 'reviewed input')
        evidence = json.loads((self.out/'sdk-additional-targets.json').read_text())
        self.assertEqual(evidence['targets'][1]['reviewed_header_sha256'], sdk.sha(self.header))
        self.assertFalse(evidence['deployable_firmware'])

    def test_lean_flags(self):
        cfg = configparser.ConfigParser(interpolation=None)
        cfg.read(Path(__file__).resolve().parents[1]/'sdk_probe/platformio.ini')
        self.assertGreaterEqual(cfg['env:'+sdk.PRIMARY]['build_flags'].count('--undefined='), 45)
        self.assertNotIn('--undefined=', cfg['sdk_common']['build_flags'])
        self.assertIn('-fno-fast-math', cfg['sdk_common']['build_flags'])
        self.assertEqual(cfg['sdk_common']['build_src_filter'].count('-<target_'), 11)
        for target in sdk.EXTRA:
            self.assertIn('${sdk_common.build_flags}', cfg['env:'+target]['build_flags'])
            self.assertNotIn('--undefined=', cfg['env:'+target]['build_flags'])
            self.assertEqual(cfg['env:'+target]['build_src_filter'], '${sdk_common.build_src_filter}')


if __name__ == '__main__':
    unittest.main()
