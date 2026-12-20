#!/usr/bin/env python3
"""Validate the exact Windows CI distribution before granting release visibility."""
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import sys
import zipfile

NAME = 'GaggiaFlasher-Windows-x64.zip'
VERSION = '1.8.0'


def require(value, reason):
    if not value:
        raise ValueError(reason)


def verify(root, portable):
    require({p.name for p in root.iterdir()} == {NAME, NAME+'.sha256', 'size-report.json'}, 'Unexpected release assets')
    path = root/NAME
    require(path.is_file() and 0 < path.stat().st_size <= 512*1024*1024, 'Invalid ZIP size')
    h = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda: f.read(1024*1024), b''):
            h.update(block)
    digest = h.hexdigest()
    require(re.fullmatch(digest+r'  '+re.escape(NAME)+r'\n?', (root/(NAME+'.sha256')).read_text()) is not None, 'ZIP checksum mismatch')
    report = json.loads((root/'size-report.json').read_text(encoding='utf-8-sig'))
    mode = 'portable-self-contained' if portable else 'compact-framework-dependent'
    require(report['version'] == VERSION and report['mode'] == mode and report['zip_sha256'] == digest and report['zip_bytes'] == path.stat().st_size, 'Size report or version mismatch')
    with zipfile.ZipFile(path) as z:
        entries = z.infolist()
        names = {e.filename for e in entries}
        require(len(names) == len(entries) and len({n.casefold() for n in names}) == len(names), 'Duplicate ZIP entries')
        require(all(n.startswith('GaggiaFlasher/') and '\\' not in n and '..' not in PurePosixPath(n).parts for n in names), 'Unexpected ZIP path')
        required = {'GaggiaFlasher/'+n for n in ('GaggiaFlasher.exe','GaggiaFlasher.dll','GaggiaFlasher.runtimeconfig.json','build-info.json','README.md','tools/esptool.exe','tools/UPSTREAM.txt')}
        require(required <= names, 'Missing required distribution files')
        require(('GaggiaFlasher/coreclr.dll' in names) == portable, 'Incorrect bundled runtime')
        require(sum(e.file_size for e in entries) <= 1024*1024*1024 and z.testzip() is None, 'Corrupt or oversized archive')
        info = json.loads(z.read('GaggiaFlasher/build-info.json').decode('utf-8-sig'))
        require(all(report.get(k)==v for k,v in info.items()) and info.get('version')==VERSION and info.get('mode')==mode, 'Embedded build-info mismatch')
        require(report['distribution_bytes'] == sum(e.file_size for e in entries), 'Uncompressed size mismatch')
        for name in ('GaggiaFlasher/GaggiaFlasher.exe','GaggiaFlasher/tools/esptool.exe'):
            with z.open(name) as f:
                require(f.read(2)==b'MZ', 'Missing Windows executable signature')
    print(f'Validated flasher release {VERSION}, {mode}, SHA256 {digest}')


if __name__ == '__main__':
    require(os.environ.get('PORTABLE') in ('true','false'), 'Missing explicit build mode')
    verify(Path(sys.argv[1]), os.environ['PORTABLE']=='true')
