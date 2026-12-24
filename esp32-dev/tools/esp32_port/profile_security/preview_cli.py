#!/usr/bin/env python3
"""Inspect local profile(s) without network, persistence or machine interaction."""
import argparse
import json
from pathlib import Path
from preflight import MAX_BYTES, Rejected
from gen3_preview import parse_profile_preview, preview_dict

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('profiles', nargs='+', type=Path)
    args=ap.parse_args()
    failed=0
    for path in args.profiles:
        try:
            with path.open('rb') as f:
                data=f.read(MAX_BYTES+1)
            result=preview_dict(parse_profile_preview(data))
            print(json.dumps({'file':str(path),'status':'preview_only','profile':result},ensure_ascii=True))
        except (Rejected,OSError) as e:
            failed+=1
            print(json.dumps({'file':str(path),'status':'rejected','reason':str(e)},ensure_ascii=True))
    return 1 if failed else 0

if __name__=='__main__': raise SystemExit(main())
