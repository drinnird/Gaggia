import contextlib
import io
import gzip
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from inspect_isr_elf import ROOTS, report, functions, literal_evidence

Z, A = ROOTS
H = '_ZN6gaggia6helperEv'

class AuditTests(unittest.TestCase):
    def gate_fails(self, table, disasm):
        with contextlib.redirect_stdout(io.StringIO()) as output:
            with self.assertRaises(ValueError):
                report(table, disasm, require_project_iram=True)
        self.assertIn('Project direct-call IRAM placement: FAIL', output.getvalue())
        return output.getvalue()

    def setUp(self):
        self.table = f'''40081268 l F .iram0.text 00000020 {Z}
400824dc l F .iram0.text 00000020 {A}
400d0010 g F .flash.text 00000020 {H}
400d1000 l F .flash.text 00000020 {Z}.constprop.0'''
        self.disasm = f'''40081268 <{Z}>:
 40081268: 004136 entry a1, 32
 4008126b: 000006 j 40081270 <{Z}+0x8>
40081270 <{Z}+0x8>:
 40081270: 000025 call8 400d0010 <{H}>
400824dc <{A}>:
 400824dc: 0000e0 callx8 a3
400d0010 <{H}>:
 400d0010: 000025 call8 40090000 <unknown>
400d1000 <{Z}.constprop.0>:
 400d1000: 000000 nop
'''

    def test_split_label_does_not_create_root_or_lose_call(self):
        fs = functions(self.table, self.disasm)
        self.assertEqual(fs[0x40081268]['calls'], [(0x400d0010, H)])
        self.assertNotIn(0x40081270, fs)
        text = self.gate_fails(self.table, self.disasm)
        self.assertEqual(text.count('Root '), 2)
        self.assertIn('1 flash-section functions', text)
        self.assertIn('UNKNOWN destination 0x40090000', text)
        self.assertIn('UNRESOLVED 400824dc callx8 a3', text)
        self.assertIn('NOT IRAM QUALIFICATION', text)

    def test_project_gate_pass_with_iram_helper(self):
        table = self.table.replace(f'.flash.text 00000020 {H}', f'.iram0.text 00000020 {H}')
        text = report(table, self.disasm, require_project_iram=True)
        self.assertIn('Project direct-call IRAM placement: PASS', text)
        self.assertIn('UNKNOWN destination', text)
        self.assertNotIn('.constprop.0', text)

    def test_reachable_clone_is_audited(self):
        table = self.table.replace(f'.flash.text 00000020 {H}', f'.iram0.text 00000020 {H}')
        disasm = self.disasm.replace('400d0010: 000025 call8 40090000 <unknown>', f'400d0010: 000025 call8 400d1000 <{Z}.constprop.0>')
        self.assertIn('.constprop.0', self.gate_fails(table, disasm))

    def test_missing_root(self):
        self.gate_fails('', '')
        self.gate_fails(self.table.replace(A, 'other'), self.disasm)

    def test_duplicate_exact_root(self):
        self.gate_fails(self.table + f'\n40082500 l F .iram0.text 00000020 {A}', self.disasm)

    def test_shared_root_address(self):
        self.gate_fails(self.table.replace('400824dc l F', '40081268 l F'), self.disasm)

    def test_flash_root(self):
        self.gate_fails(self.table.replace('40081268 l F .iram0.text', '40081268 l F .flash.text'), self.disasm)

    def test_missing_instructions(self):
        self.gate_fails(self.table, self.disasm.replace(' 400824dc: 0000e0 callx8 a3\n', ''))

    def test_unknown_project_destination(self):
        self.assertIn('without auditable extent', self.gate_fails(self.table, self.disasm.replace('400d0010 <'+H+'>\n', '400d002f <'+H+'+0x1f>\n', 1)))

    def test_cli_preserves_raw_evidence_on_gate_failure(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            fake = root / 'objdump'
            fake.write_text('#!' + sys.executable + '\nimport sys\nprint(' + repr(self.table) + ' if sys.argv[1] == \'-t\' else ' + repr(self.disasm) + ', end=\'\')\n')
            fake.chmod(0o700)
            run = subprocess.run([sys.executable, '-B', str(Path(__file__).with_name('inspect_isr_elf.py')), str(fake), 'fixture.elf', '--require-project-iram', '--evidence-dir', str(root)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=15)
            self.assertNotEqual(run.returncode, 0)
            self.assertIn('Project direct-call IRAM placement: FAIL', run.stdout)
            self.assertEqual(gzip.decompress((root / 'sdk_isr_symbols.txt.gz').read_bytes()).decode(), self.table)
            self.assertEqual(gzip.decompress((root / 'sdk_isr_disassembly.txt.gz').read_bytes()).decode(), self.disasm)

    def test_adjacent_literal_hint_does_not_clear_unresolved(self):
        table = self.table.replace(f'.flash.text 00000020 {H}', f'.iram0.text 00000020 {H}')
        table += '\n400ed93c g F .flash.text 0000010a compare_and_set_extram'
        disasm = self.disasm.replace('400824dc: 0000e0 callx8 a3','400824dc: cf6581 l32r a8, 40081050 <literal>\n 400824df: 0008e0 callx8 a8')
        disasm += '\n40081050: 3c d9 0e 40 \n'
        self.assertEqual(literal_evidence(table, disasm)[0x400824df][:2], (0x40081050,0x400ed93c))
        text=report(table,disasm,require_project_iram=True)
        self.assertIn('FLASH TARGET CANDIDATE',text)
        self.assertIn('UNRESOLVED 400824df',text)
        self.assertIn('reachability unproven',text)
        self.assertFalse(literal_evidence(table,disasm.replace('callx8 a8','callx8 a7')))
        self.assertFalse(literal_evidence(table,disasm.replace('3c d9 0e 40','3c d9')))

    def test_traversal_limit(self):
        with self.assertRaises(ValueError), contextlib.redirect_stdout(io.StringIO()):
            report(self.table,self.disasm,max_functions=1,require_project_iram=True)

if __name__ == '__main__': unittest.main()
