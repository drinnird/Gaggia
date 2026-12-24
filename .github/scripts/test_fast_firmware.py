#!/usr/bin/env python3
"""Host-only tests for the fast pipeline; no ESP32 binary claims."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import run_fast_firmware as fast

class FastTests(unittest.TestCase):
    def test_modes_and_order(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp); out = root/'out'; calls=[]
            py = root/'venv/bin/python'; py.parent.mkdir(parents=True); py.symlink_to(sys.executable)
            argv=['fast','--out',str(out),'--pio',str(root/'pio'),'--sdk-python',str(py),'--core',str(root/'core')]
            def pre(r): calls.append('preflight')
            def compile(r,pio,sdk,core):
                calls.append('compile'); self.assertEqual(sdk,py); self.assertTrue(sdk.is_symlink())
            def host(r): calls.append('host')
            with patch.object(sys,'argv',argv), patch.object(fast,'preflight',pre), patch.object(fast,'compile_firmware',compile), patch.object(fast,'host',host):
                self.assertEqual(fast.main(),0)
            self.assertEqual(calls,['preflight','compile','host'])
            report=json.loads((out/'fast-results.json').read_text())
            self.assertEqual(report['overall'],'PASS')
            self.assertFalse(report['release_eligible']); self.assertFalse(report['deployable_firmware']); self.assertFalse(report['hardware_qualified'])
    def test_compile_failure_skips_host(self):
        with tempfile.TemporaryDirectory() as tmp:
            out=Path(tmp)/'out'; argv=['fast','--out',str(out),'--pio','pio','--sdk-python','python','--core',tmp]
            with patch.object(sys,'argv',argv), patch.object(fast,'preflight'), patch.object(fast,'compile_firmware',side_effect=RuntimeError('synthetic link failure')), patch.object(fast,'host') as h:
                self.assertEqual(fast.main(),1); h.assert_not_called()
            self.assertEqual(json.loads((out/'fast-results.json').read_text())['overall'],'FAIL')
    def test_real_subprocess_failure(self):
        with tempfile.TemporaryDirectory() as tmp:
            r=fast.Runner(Path(tmp))
            r.run('success',[sys.executable,'-c','print("ok")'],10)
            with self.assertRaises(RuntimeError): r.run('failure',[sys.executable,'-c','raise SystemExit(9)'],10)
            with self.assertRaises(RuntimeError): r.run('timeout',[sys.executable,'-c','import time; time.sleep(5)'],.1)
            self.assertEqual([s['status'] for s in r.steps],['PASS','FAIL','TIMEOUT'])
    def test_policy(self):
        names=[x[0] for x in fast.HOST]
        self.assertEqual(len(names),len(set(names)))
        for _,script,_,_ in fast.HOST: self.assertTrue((fast.PORT/script).is_file())
        text=(fast.ROOT/'.github/workflows/gaggia-passive-bench-firmware.yml').read_text()
        self.assertIn("inputs.build_mode == 'fast'",text)
        self.assertNotIn('gh release',text);self.assertNotIn('contents: write',text)
        self.assertNotIn('verify_build:',text);self.assertNotIn('production_gate:',text)

if __name__=='__main__': unittest.main()
