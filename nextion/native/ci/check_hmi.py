#!/usr/bin/env python3
"""Compatibility entry point; R2 uses semantic v0x21 audit."""
from pathlib import Path
import argparse
from audit_saved_hmi import audit

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('hmi',type=Path);p.add_argument('--report',type=Path,required=True);p.add_argument('--review',type=Path);p.add_argument('--fonts-out',type=Path);a=p.parse_args();audit(a.hmi,a.report,a.fonts_out,a.review)
