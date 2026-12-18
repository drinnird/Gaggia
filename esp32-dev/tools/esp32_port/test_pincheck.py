#!/usr/bin/env python3
import csv
import tempfile
import unittest
from pathlib import Path
from pincheck import MAP, validate, render, HEADER

class PinContractTests(unittest.TestCase):
    def setUp(self):
        with MAP.open(newline='') as f:
            reader=csv.DictReader(f)
            self.fields=reader.fieldnames
            self.rows=list(reader)
    def write_and_validate(self,rows):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'test.csv'
            with p.open('w',newline='') as f:
                w=csv.DictWriter(f,fieldnames=self.fields); w.writeheader(); w.writerows(rows)
            return validate(p)
    def change(self,connector,pad,field,value):
        row=next(r for r in self.rows if r['Connector']==connector and r['Pad']==str(pad))
        row[field]=value
        with self.assertRaises(ValueError): self.write_and_validate(self.rows)
    def test_original(self): self.assertEqual(validate(MAP),92)
    def test_header(self): self.assertEqual(HEADER.read_text(),render())
    def test_duplicate(self):
        with self.assertRaises(ValueError): self.write_and_validate(self.rows+[self.rows[0]])
    def test_missing(self):
        with self.assertRaises(ValueError): self.write_and_validate(self.rows[1:])
    def test_pump_heater_mixup(self): self.change('J1',9,'Net','HEATER')
    def test_boot_pin_connection(self): self.change('J2',14,'Net','BREW')
    def test_3v3_tied(self): self.change('J1',1,'Net','5V')
    def test_wrong_geometry(self): self.change('J4',1,'X_mm','25.5')
    def test_wrong_label(self): self.change('J1',5,'Pin_label_top_view','GPIO35')
    def test_secondary_ssr_missing_bias_footprint_net(self): self.change('R4',1,'Net','NC')
    def test_testpoint_wrong_net(self): self.change('TP4',1,'Net','PUMP')

if __name__=='__main__': unittest.main(verbosity=2)
