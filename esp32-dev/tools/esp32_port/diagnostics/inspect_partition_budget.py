#!/usr/bin/env python3
"""Verify the generated ESP32 partition table and report actual build size.
No flashing, partition writes, runtime memory claims, or machine policy.
The selected layout intentionally retains two equally sized application slots.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess

FLASH = 0x400000
SLOT = 0x1c0000
ENTRY = struct.Struct('<HBBII16sI')
# Independent reviewed layout contract; not inferred from the generated binary.
EXPECTED = [
    ('nvs', 1, 2, 0x9000, 0x5000, 0),
    ('otadata', 1, 0, 0xe000, 0x2000, 0),
    ('app0', 0, 0x10, 0x10000, SLOT, 0),
    ('app1', 0, 0x11, 0x1d0000, SLOT, 0),
    ('spiffs', 1, 0x82, 0x390000, 0x60000, 0),
    ('coredump', 1, 3, 0x3f0000, 0x10000, 0),
]
TYPES = {'app': 0, 'data': 1}
SUB = {('data','nvs'):2, ('data','ota'):0, ('app','ota_0'):0x10,
       ('app','ota_1'):0x11, ('data','spiffs'):0x82, ('data','coredump'):3}

def require(condition, message):
    if not condition:
        raise ValueError(message)

def csv_layout(text):
    rows=[]
    for raw in csv.reader(line for line in text.splitlines() if line.strip() and not line.lstrip().startswith('#')):
        require(len(raw)==6, 'Expected six explicit CSV fields')
        name, typ, subtype, offset, size, flags=map(str.strip,raw)
        require((typ,subtype) in SUB and not flags, 'Unreviewed type, subtype or flags')
        rows.append((name,TYPES[typ],SUB[(typ,subtype)],int(offset,0),int(size,0),0))
    return rows

def binary_layout(data):
    require(len(data)==0xc00, 'Unexpected ESP-IDF partition binary length')
    rows=[]
    for pos in range(0,len(data),ENTRY.size):
        raw=data[pos:pos+ENTRY.size]
        if raw[:2]==b'\xeb\xeb':
            require(raw[:16]==b'\xeb\xeb'+b'\xff'*14,'Malformed MD5 entry')
            require(raw[16:]==hashlib.md5(data[:pos]).digest(),'Partition MD5 mismatch')
            require(data[pos+32:]==b'\xff'*(len(data)-pos-32),'Unexpected bytes after MD5')
            return rows
        magic,typ,sub,offset,size,label,flags=ENTRY.unpack(raw)
        require(magic==0x50aa,'Invalid entry magic or missing MD5')
        label=label.rstrip(b'\0')
        require(b'\0' not in label,'Invalid label padding')
        rows.append((label.decode('ascii'),typ,sub,offset,size,flags))
    raise ValueError('Missing partition MD5')

def check_layout(rows):
    end=0x9000
    names=set()
    for name,typ,sub,offset,size,flags in rows:
        require(name and name not in names,'Duplicate or empty partition name')
        names.add(name)
        require(offset>=end and offset%0x1000==0 and size>0 and size%0x1000==0,'Overlap or alignment error')
        require(typ!=0 or offset%0x10000==0,'App offset not 64 KiB aligned')
        end=offset+size
        require(end<=FLASH,'Partition exceeds assumed 4 MiB flash')
    require(rows==EXPECTED,'Layout differs from reviewed contract')

def image_budget(log, file_size):
    metrics={}
    for label,key in [('RAM','static_ram'),('Flash','application_flash')]:
        matches=re.findall(r'^'+label+r':\s+.*?\(used\s+(\d+)\s+bytes\s+from\s+(\d+)\s+bytes\)',log,re.M)
        require(len(matches)==1, f'Missing or ambiguous {label} size report')
        used,total=map(int,matches[0]);require(0<used<=total,f'Invalid {label} size report')
        metrics[key]={'used_bytes':used,'reported_limit_bytes':total,'remaining_bytes':total-used}
    require(metrics['application_flash']['reported_limit_bytes']==SLOT,'Reported app partition size differs from actual slot')
    require(0<file_size<=SLOT,'Firmware binary does not fit either slot')
    metrics['binary_bytes']=file_size
    metrics['binary_headroom_bytes']=SLOT-file_size
    metrics['binary_headroom_pct']=round(100*(SLOT-file_size)/SLOT,2)
    metrics['headroom_advisory']=file_size>SLOT*0.8
    return metrics

def largest_symbols(text):
    result={'static_data':[],'code_and_rodata':[]}
    for line in text.splitlines():
        fields=line.split(None,3)
        if len(fields)!=4 or not fields[0].isdigit() or not fields[1].isdigit():continue
        _,size,kind,name=fields
        bucket='static_data' if kind in 'bBdD' else 'code_and_rodata' if kind in 'tTrR' else None
        if bucket and int(size)>0:result[bucket].append({'symbol':name,'bytes':int(size),'type':kind})
    return {k:sorted(v,key=lambda x:x['bytes'],reverse=True)[:20] for k,v in result.items()}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--csv',type=Path,required=True);p.add_argument('--partitions',type=Path,required=True)
    p.add_argument('--firmware',type=Path,required=True);p.add_argument('--compile-log',type=Path,required=True)
    p.add_argument('--elf',type=Path,required=True);p.add_argument('--nm',type=Path,required=True);p.add_argument('--out',type=Path,required=True)
    a=p.parse_args()
    report={'scope':'compile-only; no runtime heap, actual flash capacity or deployment qualification','assumed_flash_bytes':FLASH}
    try:
        source=csv_layout(a.csv.read_text());check_layout(source)
        data=a.partitions.read_bytes();actual=binary_layout(data);check_layout(actual)
        require(actual==source,'Generated table does not match CSV')
        report['partition_sha256']=hashlib.sha256(data).hexdigest()
        report['partitions']=[dict(name=n,type=t,subtype=s,offset=o,size=z,flags=f) for n,t,s,o,z,f in actual]
        report.update(image_budget(a.compile_log.read_text(),a.firmware.stat().st_size))
        raw=subprocess.run([str(a.nm),'-S','--size-sort','--radix=d',str(a.elf)],check=True,capture_output=True,text=True,timeout=45).stdout
        report['largest_symbols']=largest_symbols(raw)
        require(all(report['largest_symbols'].values()),'Missing size-bearing ELF symbols')
        report['status']='PASS'
    except Exception as exc:
        report['status']='FAIL';report['error']=str(exc)
    a.out.write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
    return 0 if report['status']=='PASS' else 1
if __name__=='__main__':raise SystemExit(main())
