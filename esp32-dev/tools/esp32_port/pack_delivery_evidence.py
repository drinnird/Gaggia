#!/usr/bin/env python3
"""Prepare six reviewed dashboard captures for the local commissioning importer.
Does not calculate or authorize a calibration; the ESP32 revalidates and fits.
Supply measured reference_ml, reference_start_us and reference_end_us in each
JSON file. All captures must be distinct ordered shots from one boot session.
"""
import argparse
import json
import math
import pathlib
import re
import struct
import zlib


def require(ok, message):
    if not ok:
        raise ValueError(message)


def u64(s):
    require(isinstance(s, str) and re.fullmatch(r'0|[1-9][0-9]{0,19}', s) is not None, 'Expected exact decimal timestamp/count string')
    v = int(s)
    require(v <= 2**64 - 1, 'Timestamp/count overflow')
    return v


def integer(x, low, high):
    require(type(x) is int and low <= x <= high, 'Invalid integer field')
    return x


def positive(x):
    require(type(x) in (int, float) and math.isfinite(x) and x > 0, 'Independent measured positive reference_ml required')
    return float(x)


def pack(captures):
    require(len(captures) == 6, 'Exactly six independent captures, first three fit / last three holdout')
    data = bytearray(b'GDI1' + struct.pack('<I', 6))
    last_id = last_end = 0
    boot_ids = {d["interval"].get("boot_id") for d in captures}
    require(len(boot_ids) == 1 and (None in boot_ids or all(isinstance(v, str) and re.fullmatch(r"[0-9a-f]{16}", v) for v in boot_ids)), "Mixed or invalid capture boot identifiers")
    for d in captures:
        require(type(d['schema']) is int and d['schema'] == 1, 'Unsupported capture schema')
        h = d['interval']
        require(h['state'] == 'complete' and h['reference_volume_required'] is True, 'Capture must be complete')
        ident, start, initial, end = map(u64, (h['shot_id'], h['initial_us'], h['initial_activations'], h['end_us']))
        require(ident > last_id and start > last_end and end > start, 'Distinct chronological shots from a single boot required')
        require(u64(d['reference_start_us']) == start and u64(d['reference_end_us']) == end, 'Measured interval does not match capture markers')
        rate = integer(h['edge_rate'], 50, 120)
        require(rate in (50, 60, 100, 120), 'Unsupported mains edge rate')
        count = integer(h['count'], 1, 512)
        require(isinstance(d['windows'], list) and len(d['windows']) == count, 'Missing measurement windows')
        data.extend(struct.pack('<QQQQIId', ident, start, initial, end, rate, count, positive(d['reference_ml'])))
        prev, clicks = start, initial
        for row in d['windows']:
            t, c, p = map(u64, (row['count_us'], row['activations'], row['pressure_us']))
            bar = row['pressure_bar']
            require(type(bar) in (int, float) and math.isfinite(bar), 'Invalid pressure')
            require(integer(row['edge_rate'], 50, 120) == rate and 50000 <= t-prev <= 100000 and prev <= p <= t and c >= clicks, 'Invalid window timing, rate or counter')
            hz = rate//2 if rate > 60 else rate
            require(c-clicks <= ((t-prev)*hz+999999)//1000000+1, 'Excess activations')
            data.extend(struct.pack('<QQQfI', t, c, p, bar, rate))
            prev, clicks = t, c
        require(prev == end, 'End marker mismatch')
        last_id, last_end = ident, end
    data.extend(struct.pack('<I', zlib.crc32(data)))
    return bytes(data)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('output', type=pathlib.Path)
    p.add_argument('captures', nargs='+', type=pathlib.Path, help='Six separate captures or one six-run wizard JSON bundle')
    a = p.parse_args()
    try:
        require(len(a.captures) in (1, 6), 'Supply a wizard bundle or six separate capture files')
        docs = []
        if len(a.captures) == 1:
            f = a.captures[0]
            require(f.stat().st_size <= 6*512*512, 'Wizard bundle too large')
            bundle = json.loads(f.read_text())
            require(type(bundle['schema']) is int and bundle['schema'] == 1 and isinstance(bundle['captures'], list), 'Invalid wizard bundle')
            docs = bundle['captures']
            require(all(d['interval'].get('boot_id') is not None for d in docs), 'Wizard bundle requires boot identifiers')
        else:
            require(len({v.resolve() for v in a.captures}) == 6, 'Duplicate capture file')
            for f in a.captures:
                require(f.stat().st_size <= 512*512, 'Capture JSON too large')
                docs.append(json.loads(f.read_text()))
        blob = pack(docs)
        with a.output.open('xb') as out:
            out.write(blob)
        print(f'{len(blob)} bytes prepared for local review; no approval or calibration applied.')
    except (ValueError, KeyError, TypeError, OverflowError, OSError, struct.error) as e:
        p.exit(1, f'Import rejected: {e}\n')

if __name__ == '__main__':
    main()
