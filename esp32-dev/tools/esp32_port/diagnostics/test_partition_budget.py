import hashlib
import pathlib
import sys
import unittest
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parent))
import inspect_partition_budget as p

CSV=pathlib.Path(__file__).resolve().parents[1]/'sdk_probe/partitions_gaggia_4mb.csv'
def pack(rows):
    body=b''.join(p.ENTRY.pack(0x50aa,t,s,o,z,n.encode(),f) for n,t,s,o,z,f in rows)
    body+=b'\xeb\xeb'+b'\xff'*14+hashlib.md5(body).digest()
    return body.ljust(0xc00,b'\xff')

def buildlog(app=1098429,total=p.SLOT):
    return f'RAM: [=== ] 32.1% (used 105108 bytes from 327680 bytes)\nFlash: [====== ] 59.9% (used {app} bytes from {total} bytes)\n'

class TestBudget(unittest.TestCase):
    def test_exact(self):
        source=p.csv_layout(CSV.read_text());p.check_layout(source)
        actual=p.binary_layout(pack(source));self.assertEqual(actual,p.EXPECTED);p.check_layout(actual)
        self.assertEqual(p.image_budget(buildlog(),1105008)['binary_headroom_bytes'],730000)
    def test_all_single_bit_table_corruption(self):
        original=pack(p.EXPECTED)
        for bit in range((len(p.EXPECTED)+1)*32*8):
            altered=bytearray(original);altered[bit//8]^=1<<(bit%8)
            with self.assertRaises(ValueError):p.check_layout(p.binary_layout(altered))
    def test_recomputed_checksum_layout_errors(self):
        for i,row in enumerate(p.EXPECTED):
            for field in (1,2,3,4,5):
                altered=list(p.EXPECTED);r=list(row);r[field]^=0x1000 if field in (3,4) else 1;altered[i]=tuple(r)
                with self.assertRaises(ValueError):p.check_layout(p.binary_layout(pack(altered)))
    def test_bad_padding_truncation(self):
        raw=pack(p.EXPECTED)
        for n in (0,32,224,3071):
            with self.assertRaises(ValueError):p.binary_layout(raw[:n])
        with self.assertRaises(ValueError):p.binary_layout(raw[:-1]+b'\0')
    def test_size_report(self):
        for log,size in [(buildlog(total=1310720),1105008),(buildlog(),p.SLOT+1),(buildlog(),0),(buildlog(app=p.SLOT+1),1105008),(buildlog()*2,1105008),('',1105008)]:
            with self.assertRaises(ValueError):p.image_budget(log,size)
        self.assertTrue(p.image_budget(buildlog(),p.SLOT)['headroom_advisory'])
        self.assertFalse(p.image_budget(buildlog(),1105008)['headroom_advisory'])
    def test_symbols(self):
        data=p.largest_symbols('100 1 b a\n200 32 B big\n400 6 T fn\n300 2 t small\n')
        self.assertEqual(data['static_data'][0]['symbol'],'big');self.assertEqual(data['code_and_rodata'][0]['symbol'],'fn')
if __name__=='__main__':unittest.main(verbosity=2)
