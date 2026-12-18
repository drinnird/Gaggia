#!/usr/bin/env python3
"""Synthetic fixtures only: no hardware or actual SDK build."""
import argparse
import copy
import hashlib
import json
import pathlib
import shutil
import struct
import tempfile
import zipfile
import package_runtime_bench as p
from flasher_v11_fixtures import fixed


def rejects(fn):
    try:
        fn()
    except (ValueError, SyntaxError, OSError):
        return
    raise AssertionError('Invalid input accepted')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--root', type=pathlib.Path, required=True)
    parser.add_argument('--inspector', type=pathlib.Path, required=True)
    a = parser.parse_args()
    p.check_source(a.root, a.inspector)
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        root = tmp / 'bench'
        root.mkdir()
        for name in p.LOCK:
            (root / name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(a.root / name, root / name)
        # Checkout metadata or stray code must never be included in the build.
        (root / '.gitignore').write_text('.pio\\n')
        (root / 'src/extra.cpp').write_text('must never compile')
        (root / 'extra-link.cpp').symlink_to(root / 'src/extra.cpp')
        staged = tmp / 'staged'
        p.stage_source(root, a.inspector, staged)
        assert {x.relative_to(staged).as_posix() for x in staged.rglob('*') if x.is_file()} == set(p.LOCK)
        rejects(lambda: p.stage_source(root, a.inspector, staged))
        rejects(lambda: p.stage_source(root, a.inspector, root / 'nested'))
        for name in ('.gitignore', 'src/extra.cpp', 'extra-link.cpp'):
            (root / name).unlink()
        original = (root / 'src/main.cpp').read_bytes()
        (root / 'src/main.cpp').unlink()
        rejects(lambda: p.stage_source(root, a.inspector, tmp / 'missing'))
        (root / 'src/main.cpp').write_bytes(b'changed')
        rejects(lambda: p.stage_source(root, a.inspector, tmp / 'changed'))
        (root / 'src/main.cpp').unlink()
        (tmp / 'other.cpp').write_bytes(original)
        (root / 'src/main.cpp').symlink_to(tmp / 'other.cpp')
        rejects(lambda: p.stage_source(root, a.inspector, tmp / 'symlink'))
        (root / 'src/main.cpp').unlink()
        (root / 'src/main.cpp').write_bytes(original)
        (tmp / 'changed-inspector.py').write_text('changed')
        rejects(lambda: p.stage_source(root, tmp / 'changed-inspector.py', tmp / 'bad-inspector'))
        core = tmp / 'pio'
        boot_app = core / 'packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin'
        boot_app.parent.mkdir(parents=True)
        boot_app.write_bytes(fixed('boot_app0.bin'))
        build = root / '.pio/build' / p.ENV
        build.mkdir(parents=True)
        header = bytes([0xe9, 1, 2, 0x20]) + bytes(20)
        (build / 'bootloader.bin').write_bytes(header + b'bootloader fixture')
        app = header + p.MARKER + p.REVISION_MARKER + p.RC_MARKER + b' ONLY SYNTHETIC TEST FIXTURE'
        (build / 'firmware.bin').write_bytes(app)
        table = fixed('partitions.bin')
        (build / 'partitions.bin').write_bytes(table)
        env = tmp / 'env.txt'
        extra = [('0x1000', str(build / 'bootloader.bin')), ('0x8000', '$BUILD_DIR/partitions.bin'), ('0xe000', str(boot_app))]
        env.write_text(repr({'ESP32_APP_OFFSET':'0x10000','FLASH_EXTRA_IMAGES':extra}))
        report = tmp / 'report.json'
        evidence = {'build_completed_utc':'2026-12-18T20:00:00+00:00','machine_driver_symbols':0,'forced_anchors':0,'project_machine_driver_sources':0,'runtime_tasks':3,'synthetic_only':True,'synthetic_controller_headers':25,'hardware_qualification':False,'binary_sha256':p.digest(app),'binary_bytes':len(app),'development_revision':60,'network_bench':True,'network_transport':'http-and-tls12-open-ap-only'}
        report.write_text(json.dumps(evidence))
        args = (root,a.inspector,env,core,report,tmp/'bundle','1'*40,'12345','1')
        p.package(*args)
        with zipfile.ZipFile(tmp/'bundle/Gaggia-WP54-Runtime-USB-Bench.zip') as z:
            m = json.loads(z.read('manifest.json'))
            assert [x['offset'] for x in m['parts']] == [0x1000,0x8000,0xe000,0x10000]
            assert m['development_revision']==60 and m['release_protocol']=='wp54-runtime-v1'
            assert not m['machine_firmware'] and not m['hardware_qualified'] and not m['automatic_erase']
            for part in m['parts']:
                assert p.digest(z.read(part['path'])) == part['sha256']
        assert p.extra_images(repr({'FLASH_EXTRA_IMAGES':extra})) == {int(x,0): y for x,y in extra}
        assert p.extra_images(repr({'FLASH_EXTRA_IMAGES':[list(x) for x in extra]})) == {int(x,0): y for x,y in extra}
        for invalid in [extra[:2], extra+extra[:1], [('0x2000', extra[0][1])]+extra[1:], [('0x1000','x'),('0x8000','y'),('0x9000','z')]]:
            rejects(lambda: p.extra_images(repr({'FLASH_EXTRA_IMAGES':invalid})))
        rejects(lambda:p.extra_images("{'FLASH_EXTRA_IMAGES': [__import__('os').getcwd()]}"))
        rejects(lambda:p.partition_table(table[:-1]))
        bad = bytearray(table); bad[8] ^= 1
        rejects(lambda:p.partition_table(bytes(bad)))
        rejects(lambda:p.partition_table(b'\xff'*0xc00))
        bad = bytearray(app); bad[12] = 5
        rejects(lambda:p.image(bad,'wrong chip'))
        bad = bytearray(app); bad[3] = 0x30
        rejects(lambda:p.image(bad,'wrong flash size'))
        bad = bytearray(app); bad[2] = 0
        rejects(lambda:p.image(bad,'wrong flash mode'))
        assert p.fixed_compatible('partitions.bin',table) and not p.fixed_compatible('partitions.bin',table+b'x')
        assert p.fixed_compatible('boot_app0.bin',boot_app.read_bytes()) and not p.fixed_compatible('boot_app0.bin',b'\xff'*8192)
        invalid_report=copy.deepcopy(evidence); invalid_report['machine_driver_symbols']=1
        report.write_text(json.dumps(invalid_report))
        rejects(lambda:p.package(*args[:5],tmp/'bad-bundle',*args[6:]))
        report.write_text(json.dumps(evidence))
        env.write_text(repr({'ESP32_APP_OFFSET':'0x20000','FLASH_EXTRA_IMAGES':extra}))
        rejects(lambda:p.package(*args[:5],tmp/'bad-offset',*args[6:]))
        env.write_text(repr({'ESP32_APP_OFFSET':'0x10000','FLASH_EXTRA_IMAGES':[extra[0],extra[1],('0xe000', str(tmp/'wrong.bin'))]}))
        rejects(lambda:p.package(*args[:5],tmp/'bad-path',*args[6:]))
        (root/'unexpected.cpp').write_text('unexpected')
        rejects(lambda:p.check_source(root,a.inspector))
        (root/'unexpected.cpp').unlink()
        (root/'src/main.cpp').write_text('tampered')
        rejects(lambda:p.check_source(root,a.inspector))
    print('PASS: synthetic packaging, exact offsets, SHA-256, source lock, 16 original rejection checks and six isolated staging rejection checks. No SDK compile or physical testing.')
    from test_verify_runtime_release import main as gate_tests
    gate_tests()
    import subprocess,sys
    subprocess.run([sys.executable,"-B",str(a.inspector.with_name("test_regression_cache.py"))],check=True)

if __name__ == '__main__':
    main()
