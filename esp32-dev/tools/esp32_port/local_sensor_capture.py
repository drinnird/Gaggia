#!/usr/bin/env python3
"""Interactive independent reference capture on acquisition-only firmware.
No actuator commands. Use only a qualified isolated low-voltage reference fixture.
"""
import argparse
import json
import math
import pathlib
import time
from decimal import Decimal, InvalidOperation


def decimal(raw):
    try:
        value = Decimal(raw)
        if not value.is_finite() or abs(value) > 1000000 or abs(value.as_tuple().exponent)>24: raise ValueError
        text = format(value, 'f')
        if len(text) > 24: raise ValueError
        return text
    except (InvalidOperation, ValueError):
        raise argparse.ArgumentTypeError('Expected a bounded decimal') from None


def response(port, expected, timeout=20):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try: r = json.loads(port.readline())
        except (ValueError, UnicodeError): continue
        if not isinstance(r, dict): continue
        event = r.get('calibration')
        if event in expected: return r
        if event in ('denied','rejected','busy','invalid_policy','save_failed','no_accepted_fit','invalid_command','unknown_command'):
            raise RuntimeError('Device rejected capture: ' + event)
    raise TimeoutError('Missing calibration receipt')


def command(port, text, expected):
    port.write(text.encode('ascii') + b'\n')
    return response(port, expected)


def capture(port, kind, refs, fit, confirm=input):
    expected = 'pressure' if kind == 'P' else 'temperature'
    command(port,'CAL RESET '+kind,('reset',))
    points=[]
    for i, ref in enumerate(refs,1):
        if confirm(f'Confirm the independent {expected} reference reads {ref} ({"bar" if kind == "P" else "C"}); type CAPTURE: ') != 'CAPTURE':
            command(port,'CAL CANCEL',('cancelled',)); raise RuntimeError('Capture cancelled')
        command(port,'CAL POINT '+ref,('collecting',))
        r=response(port,('point',),timeout=15)
        if r.get('kind') != expected or r.get('index') != i or r.get('count') != 16 or not math.isclose(float(r.get('reference',float('nan'))),float(ref),rel_tol=1e-9,abs_tol=1e-9):
            command(port,'CAL CANCEL',('cancelled',)); raise RuntimeError('Unexpected point receipt')
        if int(r['last_us']) < int(r['first_us']) or (points and int(r['first_us']) <= int(points[-1]['last_us'])):
            raise RuntimeError('Nonchronological point receipt')
        points.append(r)
    result=command(port,'CAL FIT '+' '.join(fit),('fit',))
    return {'schema':1,'source':'operator-supplied independent references; device USB receipts','kind':expected,'reference_values':refs,'fit_policy':fit,'points':points,'fit':result,'saved':False}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port',required=True);p.add_argument('--kind',choices=['P','T'],required=True)
    p.add_argument('--references',nargs=3,type=decimal,required=True,help='Three independently measured increasing values')
    p.add_argument('--fit',nargs=6,type=decimal,required=True,metavar=('MIN_SPAN','MIN_INTERIOR','MIN_SLOPE','MAX_SLOPE','MAX_RESIDUAL','MAX_OFFSET'))
    p.add_argument('--report',type=pathlib.Path,required=True)
    a=p.parse_args(); refs=list(map(Decimal,a.references))
    if not refs[0]<refs[1]<refs[2]:p.error('References must strictly increase')
    if a.report.exists():p.error('Report destination already exists')
    import serial
    with serial.Serial(a.port,115200,timeout=1,write_timeout=5) as port:
        time.sleep(2);port.reset_input_buffer()
        report=capture(port,a.kind,a.references,a.fit)
        # Preserve the complete receipt before committing. A failed save does
        # not become an accepted record, and a fit is not machine approval.
        with a.report.open('x') as out:json.dump(report,out,indent=2);out.write('\n')
        print(json.dumps(report['fit'],indent=2))
        if report['fit'].get('accepted') is True and report['fit'].get('applied') is False and input('Type SAVE to store the reviewed diagnostic fit: ')=='SAVE':
            command(port,'CAL SAVE',('saved_diagnostic_only',));report['saved']=True
            a.report.write_text(json.dumps(report,indent=2)+'\n')
            print('Stored diagnostic coefficients; machine qualification remains separate.')
        else:command(port,'CAL CANCEL',('cancelled',));print('No calibration written.')
if __name__=='__main__':main()
