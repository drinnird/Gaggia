#!/usr/bin/env python3
import json,pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
subprocess.run(['node',str(HERE/'web/test_community_preview.js')],check=True,timeout=30)
with tempfile.TemporaryDirectory(prefix='gaggia-wp36-') as tmp:
    exe=pathlib.Path(tmp)/'community-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_community_preview_api.cpp'),'-o',str(exe)],check=True)
    output=subprocess.run([str(exe)],check=True,timeout=60,text=True,stdout=subprocess.PIPE).stdout
    docs=[json.loads(line) for line in output.splitlines() if line.startswith('{')];assert len(docs)==4
    a,b,c,d=docs;assert all(x['schema']==1 and x['executable'] is False for x in docs)
    assert a['screening']=='within_preview_envelope' and a['temperature_token']=='9.3e1' and a['phases'][0]['start_token']=='0' and a['phases'][0]['end_token']=='9.000'
    assert b['screening']=='unsupported' and b['active_phases']==1 and b['phases'][0]['gaps']&(1<<8) and b['phases'][1]['type']=='MANUAL'
    assert c['screening']=='outside_preview_envelope' and d['phase_count']==32 and len(d['phases'])==32
    print('\n'.join(line for line in output.splitlines() if not line.startswith('{')))
    print('Four independently decoded compatibility reports verified against exact source tokens and feature flags.')
# Host-only volume-clock model; never linked into target or profile API.
with tempfile.TemporaryDirectory(prefix='gaggia-volume-ramp-') as tmp:
    exe=pathlib.Path(tmp)/'volume-ramp-model'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'profile_security/test_volume_ramp_model.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
# Shared draft component regression; isolated web API tested in WP27.
with tempfile.TemporaryDirectory(prefix='gaggia-temporary-draft-') as tmp:
    exe=pathlib.Path(tmp)/'temporary-native-draft'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'profile_security/test_temporary_native_draft.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
subprocess.run(['python3','-B',str(HERE/'profile_security/test_factory_source_review.py')],check=True,timeout=30)
# Compile the actual online worker against the narrow IDF 4.4 HTTP client
# fixture (no certificate-bundle function supplied) and exercise its transport.
# This is not a target compile, TLS handshake, or catalog parser qualification.
with tempfile.TemporaryDirectory(prefix='gaggia-online-transport-') as tmp:
    exe=pathlib.Path(tmp)/'online-transport'
    fixtures=HERE/'runtime_bench_tests'
    subprocess.run(['g++','-std=c++17','-O1','-Wall','-Wextra','-Werror','-ffunction-sections','-fdata-sections','-I',str(fixtures/'online_sdk_stubs'),'-I',str(fixtures/'sdk_stubs'),'-Wl,--gc-sections',str(fixtures/'test_online_transport.cpp'),'-o',str(exe)],check=True,timeout=30)
    subprocess.run([str(exe)],check=True,timeout=30)
