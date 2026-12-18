#!/usr/bin/env python3
import pathlib, subprocess, tempfile, json
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp27-') as tmp:
    exe=pathlib.Path(tmp)/'profile-api-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_profile_api.cpp'),'-o',str(exe)],check=True)
    run=subprocess.run([str(exe)],check=True,timeout=90,capture_output=True,text=True)
    print(run.stdout,end='')
    catalog=json.loads(next(x[8:] for x in run.stdout.splitlines() if x.startswith('CATALOG ')))
    assert catalog['entries'][0]['name']=='Café "double" \\ <script>' and catalog['total']==1
    print('Independent Python JSON decoding of escaped catalog name passed.')
