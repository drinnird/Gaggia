import csv
import unittest
import tempfile
from pathlib import Path
from pincheck_rev_b import MAP, HEADER, validate, render, FIELDS
class RevBTests(unittest.TestCase):
    def setUp(self):
        with MAP.open(newline='') as f: self.rows=list(csv.DictReader(f))
    def check_mutation(self, c,p,k,v):
        next(r for r in self.rows if (r['Connector'],r['Pad'])==(c,str(p)))[k]=v
        self.reject()
    def reject(self):
        with tempfile.TemporaryDirectory() as d:
            f=Path(d)/'bad.csv'
            with f.open('w',newline='') as out:
                w=csv.DictWriter(out,fieldnames=FIELDS); w.writeheader(); w.writerows(self.rows)
            with self.assertRaises(ValueError): validate(f)
    def test_map(self): self.assertEqual(validate(MAP),102)
    def test_header(self): self.assertEqual(HEADER.read_text(),render())
    def test_bypass_clock_jumper(self): self.check_mutation('J5',2,'Net','SCALE_CLK_ESP')
    def test_bypass_data_jumper(self): self.check_mutation('J6',2,'Net','SCALE_D1_ESP')
    def test_swapped_data(self): self.check_mutation('J3',16,'Net','SCALE_D2_MB')
    def test_clock_wrong_gpio(self): self.check_mutation('J1',7,'Net','SPARE33')
    def test_regulators_tied(self): self.check_mutation('J3',20,'Net','ESP_3V3')
    def test_wrong_expansion_power(self): self.check_mutation('J8',1,'Net','5V')
    def test_actuator_conflict(self): self.check_mutation('J1',9,'Net','HEATER')
    def test_wrong_jumper_coordinate(self): self.check_mutation('J7',1,'Y_mm','20.9')
    def test_missing_pad(self): self.rows.pop(); self.reject()
    def test_duplicate_pad(self): self.rows.append(self.rows[0]); self.reject()
if __name__=='__main__': unittest.main(verbosity=2)
