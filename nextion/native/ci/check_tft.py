#!/usr/bin/env python3
"""Independent compiler output checks, for recognized TFT format only."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from generate_hmi import MODEL, SERIES, DIRECTION, check


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('tft',type=Path);p.add_argument('pre',type=Path);p.add_argument('post',type=Path);p.add_argument('report',type=Path);a=p.parse_args()
    before,after=json.loads(a.pre.read_text()),json.loads(a.post.read_text())
    for key in ('pages','native_pages','components','paired_controls','pictures','series_mark','model_crc_hex','direction_raw'):
        check(before[key]==after[key],f'Editor changed {key}')
    data=a.tft.read_bytes()
    check(0x10000<len(data)<=4*1024*1024,'TFT size outside NX3224F028 4 MiB bounds')
    # Header field locations corroborated against both supplied reference TFTs;
    # model value matches the supplied Discovery reference, not Basic.
    check(data[3:6]==b'N2E' and data[0x15]==SERIES,'TFT is not recognized Discovery format')
    check(struct.unpack_from('<HH',data,12)==(320,240),'TFT display geometry differs')
    check(data[20]==DIRECTION,'TFT raw direction differs')
    check(struct.unpack_from('<I',data,46)[0]==MODEL,'TFT model CRC differs from Discovery reference')
    from nextion_tools import tft
    check(tft.checksums_ok(data),'TFT checksums did not validate (or format unsupported)')
    # The third-party TFT reader is a checksum cross-check only. In particular,
    # Discovery compiled picture compression has not been independently decoded here.
    result={'sha256':hashlib.sha256(data).hexdigest(),'bytes':len(data),'dimensions':[320,240],'series_mark':data[21],'direction_raw':data[20],'model_crc_hex':data[46:50].hex(),'checksums':'pass','scope':'recognized compiled header and checksum checks; compiled drawing/panel behavior and exact Editor model selection require review'}
    a.report.write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))


if __name__=='__main__':main()
