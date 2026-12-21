#!/usr/bin/env python3
"""Negative checks for locally generated candidate; no compiler emulation."""
import argparse
from pathlib import Path
import tempfile
import struct
from generate_hmi import unpack, pack, stamp, audit, block_crc, get32, parse_page, MODEL, SERIES, DIRECTION
from audit_saved_hmi import audit as semantic_audit


def main():
    p=argparse.ArgumentParser();p.add_argument('candidate',type=Path);p.add_argument('--reference-hmi',type=Path);p.add_argument('--reference-tft',type=Path);a=p.parse_args()
    data=a.candidate.read_bytes();audit(data);entries=unpack(data)
    with tempfile.TemporaryDirectory() as tmp:
        tmp=Path(tmp);f=tmp/'candidate.HMI';report=tmp/'audit.json'
        semantic_audit(a.candidate,report)
        for name,field,replace,kind in [('20.pa',b'sendme',b'sendxy','page'),('main.HMI',bytes([0x21,100,1,3]),bytes([0x21,0,1,3]),'main')]:
            modified=dict(entries);b=modified[name];assert b.count(field)==1 or kind=='page';modified[name]=stamp(b.replace(field,replace,1),kind);f.write_bytes(pack(modified))
            try:semantic_audit(f,report)
            except ValueError as exc:print('PASS rejected tampered',name,':',exc)
            else:raise AssertionError('mutated project was accepted')
    if a.reference_hmi:
        refs=unpack(a.reference_hmi.read_bytes());m=refs['main.HMI'];assert block_crc(m,'main')==get32(m)
        n=0
        for name,data in refs.items():
            if name.endswith('.pa'):parse_page(data);n+=1
        print(f'PASS reference manifest and {n} page CRCs/component tables')
    if a.reference_tft:
        data=a.reference_tft.read_bytes();assert data[21]==SERIES and data[20]==DIRECTION and struct.unpack_from('<HH',data,12)==(320,240) and get32(data,46)==MODEL
        print('PASS supplied reference TFT header fingerprint/dimensions/direction')
    print('No Editor, hardware, or TFT compilation performed in these tests.')

if __name__=='__main__':main()
