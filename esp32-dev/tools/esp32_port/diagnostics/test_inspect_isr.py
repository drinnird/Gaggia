import unittest
from inspect_isr_elf import report, functions

class AuditTests(unittest.TestCase):
    def test_sample(self):
        table = '''400d0000 l F .flash.text 00000020 _zeroEdgeEPv
400d0020 l F .flash.text 00000020 _alarmExpiredEPv
40080000 g F .iram0.text 00000020 helper'''
        disasm = '''400d0000 <_zeroEdgeEPv>:
 400d0000: 004136  entry a1, 32
 400d0003: 000025  call8 40080000 <helper>
 400d0006: 000006  j 400d0009 <_zeroEdgeEPv+0x9>
400d0020 <_alarmExpiredEPv>:
 400d0020: 0000e0  callx8 a3
40080000 <helper>:
 40080000: 000025  call8 40090000 <unknown>
'''
        fs = functions(disasm)
        self.assertEqual(fs[0x400d0000]['calls'], [(0x40080000,'helper')])
        self.assertEqual(len(fs[0x400d0020]['unresolved']),1)
        text = report(table,disasm)
        self.assertIn('1 flash-section functions',text)
        self.assertIn('UNKNOWN destination 0x40090000',text)
        self.assertIn('NOT IRAM QUALIFICATION',text)
        self.assertIn('UNRESOLVED 400d0020 callx8 a3',text)
    def test_missing_roots(self):
        with self.assertRaises(ValueError): report('', '')

if __name__ == '__main__': unittest.main()
