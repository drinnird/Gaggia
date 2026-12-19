#!/usr/bin/env python3
"""Package WP60 in the existing WP54-compatible USB bench release family. No upload, erase, or device access."""
import argparse
import ast
import hashlib
import json
import pathlib
import re
import struct
import zipfile

ENV = 'esp32-wroom-runtime-bench'
MARKER = b'GAGGIA WP54 RUNTIME USB BENCH - MACHINE DISCONNECTED'
REVISION_MARKER = b'WP60 NETWORK RUNTIME - WP54-compatible release protocol v1'
RC_MARKER = b'WP60 RC8.3 DEVICE REGRESSION SUMMARY'
FLASH_BYTES = 4 * 1024 * 1024
FIXED_IMAGES = {
    'partitions.bin': (3072, '148b959cbff1c38aa8e1d5c0ba9d612c54997b945e56a63f41223eef650653a1'),
    'boot_app0.bin': (8192, 'f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0'),
}
def fixed_compatible(name, blob):
    return name not in FIXED_IMAGES or (len(blob), hashlib.sha256(blob).hexdigest()) == FIXED_IMAGES[name]
LOCK = {
    'include/BenchHttp.h': 'eca4857c698e5e944b5c6f7d578385e69f1599ffad9066ace9d360b03ee9dfba',
    'include/BenchNetwork.h': 'ca04d2e5a3a75efcd2aba13ac445996c619febc0fa0bf6316ce79d81a35f2354',
    'include/BenchScenario.h': '137661aacf6b061b09c59f393adf75e5b6375f92af25f31d1dbb9b793b8010ab',
    'include/control/ControlPrimitives.h': '978518beb4220be313d3956181b4a1a32bc8f70eb4445bf0bdf45c3fc19e75f5',
    'include/control/ServicePrimitives.h': '00f6686aa5464baee9a6487d642ca4435259d8c407a190fb11f47b830abfde11',
    'include/psm/PsmCore.h': '4b1be622ed84450521e9034a9750f667c5f57260960dc2fab814fb9ac7764a68',
    'include/psm/PumpTimingModel.h': 'e2da1f3c21284eb532f2f3f2fe8560da7e7a3584bcf6a192ffcfb5cb179fb158',
    'include/psm/TimingInline.h': 'e730c64812468fbe5b35d2304ba092b2ec6f9000bc846a6bd1eaf7ac68d580e0',
    'include/target/AdaptiveProfilePreview.h': '7ca5ec66f0f08961b635460a4e8a32bed543b7b4cef34fe9ec92edf5a8a6a175',
    'include/target/AdaptiveRelief.h': '198903049509f25bcd69eb3466b168404f55411589dcaed99b35ba2759b2e3bf',
    'include/target/AdaptiveRuntimeObserver.h': '889b79ddf1d0392b3b9fd5ac536524551af5e3cc45fc34e9e4ed69348557fae6',
    'include/target/BrewControl.h': 'ff47af51b92a8a5f45943de882baad154c566c40a5607d8a171954a0187756da',
    'include/target/DisplayOutput.h': 'c4d0eed846b825239adf0ad254e31616a7cb9b850810f34352ffeb056b26c081',
    'include/target/IdleRelief.h': 'bc4eabd6608281e83e15ca0cb0d9e5b3aee33326625170f1f4f3787a71915f82',
    'include/target/LegacyProgram.h': 'e887061d3718049eae43a1b0dc50083eb44f026a5852c547dc3db8b22dcb4b16',
    'include/target/LinePhase.h': '8b70c67bc1e55a6b9a2a89017f774e3973db7a274cba68296eb5cf8356a37bd7',
    'include/target/LiveDisplay.h': '4087ca9ee217b9f5ede80c316a515d8be5b029b49212fba7f39ca95f28e69afc',
    'include/target/LiveTelemetry.h': '7cc1e75efe411f9b0fe222e0f978343487b6f240ceed3c5b310c164614dc1901',
    'include/target/LocalInputs.h': '5a603d8598f034ee0b3f880037304f48ceb543623e5759917cdb73409050b031',
    'include/target/MachineShadow.h': '1be534752493416292098351e549d8b3c152e66857eddd3d3552585af357ca06',
    'include/target/PumpRegulation.h': 'a097a146f5374109fea755268610ae36a8ccd8b1232e0f96bdb7a78aa4f29be0',
    'include/target/SessionCoordinator.h': '78e23d9440a1d7e270c7412f8942c6e2e44a5d5e954e8d4b07e3ea000cdc9246',
    'include/target/ShadowPump.h': '545f8fb2f2cafa2ef8ee414a20e71ab664c3cc284419706ac0c21bc0d15413f5',
    'include/target/ShadowTransaction.h': '9b08102d628b6d962f8d3d4875813addd95dddf016bb38eb8d77c8d06fdaed35',
    'include/target/ShotEstimator.h': '193d4c1af12ade8a3812de3fa180acac299f444640373a1144ad0e4c109ea3dd',
    'include/target/ShotTrace.h': '2f5ab742f1e1b8d470fbe83a2f0c74d977c061ef42122d048b0befd699f56d9d',
    'include/target/TelemetryJson.h': '1b547eb9f443c8a3e046a0c40774b5e6ee4e5985ad5ac05c366b9d228cf86b5f',
    'include/target/ThermalPlan.h': '8ca221a07cd92c881bc63bc5b20b110fbb73d3dce3bb27fd36229ea84ff2720b',
    'platformio.ini': '7c4dd125201f508f20e1422d9e727d244adf81af4b9fcd3e17856b8fe57629aa',
    'src/main.cpp': '9a02bc32f473b44f63a8d879433ea2fc6fbe2f4f49d3314d1d2d7fdb21ba5b3f',
}
INSPECTOR_SHA = '9b3d38b6f15265bde10cdaf137a5424735c05c79c9024708b59dee033c910a6f'
WARNING = ('SYNTHETIC RUNTIME USB BENCH ONLY. Original ESP32 module, powered solely by USB, '
           'physically disconnected from the espresso machine, adapter, mains, sensors and actuators. '
           'Not operational machine firmware. Flashing overwrites the existing bootloader, '
           'partition table, OTA selection and application. Do not automatically erase or flash.')


def require(condition, message):
    if not condition:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def check_source(root, inspector):
    files = {p.relative_to(root).as_posix() for p in root.rglob('*')
             if p.is_file() and '.pio' not in p.relative_to(root).parts}
    require(files == set(LOCK), 'Unexpected bench source files')
    for name, expected in LOCK.items():
        p = root / name
        require(not p.is_symlink() and digest(p.read_bytes()) == expected, 'WP60 source lock mismatch: ' + name)
    require(digest(inspector.read_bytes()) == INSPECTOR_SHA, 'WP60 composition inspector changed')


def stage_source(source, inspector, destination):
    """Build only the locked files, never the checkout's project tree."""
    require(source.is_dir() and not source.is_symlink(), 'Missing or symlinked bench directory: ' + str(source))
    require(inspector.is_file() and not inspector.is_symlink() and digest(inspector.read_bytes()) == INSPECTOR_SHA,
            'WP60 composition inspector missing or changed')
    locked = {}
    for name, expected in LOCK.items():
        path = source / name
        require(not any((source / pathlib.Path(*pathlib.Path(name).parts[:i])).is_symlink()
                        for i in range(1, len(pathlib.Path(name).parts)+1)),
                'Symlink in locked bench source: ' + name)
        require(path.is_file(), 'Missing locked bench source: ' + name)
        data = path.read_bytes()
        require(digest(data) == expected, 'WP60 source lock mismatch: ' + name)
        locked[name] = data
    entries = {p.relative_to(source).as_posix() for p in source.rglob('*')
               if p.is_file() or p.is_symlink()}
    print('Checkout bench files: ' + json.dumps(sorted(entries)))
    print('Not copied to isolated build: ' + json.dumps(sorted(entries - set(LOCK))))
    require(not destination.exists() and not destination.is_symlink(), 'Isolated build destination already exists')
    require(not destination.resolve().is_relative_to(source.resolve()), 'Build destination must be outside checkout bench')
    destination.mkdir(parents=True, exist_ok=False)
    for name, data in locked.items():
        path = destination / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    check_source(destination, inspector)
    print('Verified exact WP60 isolated build: ' + str(destination))


def extra_images(text):
    # Read only the list from SCons envdump, never evaluate its code or other values.
    m = re.search(r"['\"]FLASH_EXTRA_IMAGES['\"]\s*:\s*", text)
    require(m is not None, 'No FLASH_EXTRA_IMAGES in resolved PlatformIO environment')
    tail = text[m.end():].lstrip()
    require(tail.startswith('['), 'Unexpected flash image list')
    # Find balanced brackets, accounting for quoted strings and escape sequences.
    depth = 0
    quote = None
    escaped = False
    for i, c in enumerate(tail):
        if quote:
            if escaped:
                escaped = False
            elif c == '\\':
                escaped = True
            elif c == quote:
                quote = None
        elif c in "'\"":
            quote = c
        elif c == '[':
            depth += 1
        elif c == ']':
            depth -= 1
            if not depth:
                value = ast.literal_eval(tail[:i + 1])
                require(isinstance(value, list), 'Bad flash image list')
                result = {}
                for pair in value:
                    require(isinstance(pair, (list, tuple)) and len(pair) == 2 and isinstance(pair[1], str), 'Bad flash image entry')
                    offset = int(str(pair[0]), 0)
                    require(offset not in result, 'Duplicate flash address')
                    result[offset] = pair[1]
                require(set(result) == {0x1000, 0x8000, 0xe000}, 'Unexpected framework flash offsets')
                return result
    raise ValueError('Incomplete flash image list')


def partition_table(data):
    require(len(data) >= 32 and len(data) <= 0x1000 and len(data) % 32 == 0, 'Invalid partition table length')
    entries = []
    verified_md5 = False
    for pos in range(0, len(data), 32):
        row = data[pos:pos + 32]
        if row[:2] == b'\xeb\xeb':
            require(row[2:16] == b'\xff' * 14 and hashlib.md5(data[:pos]).digest() == row[16:], 'Partition MD5 mismatch')
            require(all(b == 0xff for b in data[pos + 32:]), 'Unexpected partition trailer')
            verified_md5 = True
            break
        require(row[:2] == b'\xaa\x50', 'Invalid partition magic')
        _, kind, subtype, offset, size, label, flags = struct.unpack('<HBBII16sI', row)
        name = label.split(b'\0', 1)[0].decode('ascii')
        require(size > 0 and offset >= 0x9000 and offset % 0x1000 == 0 and size % 0x1000 == 0 and offset + size <= FLASH_BYTES, 'Partition out of range')
        require(all(offset + size <= e['offset'] or e['offset'] + e['size'] <= offset for e in entries), 'Overlapping partitions')
        entries.append(dict(name=name, type=kind, subtype=subtype, offset=offset, size=size, flags=flags))
    require(verified_md5, 'Missing partition MD5')
    ota = [e for e in entries if e['type'] == 1 and e['subtype'] == 0 and e['offset'] == 0xe000 and e['size'] == 0x2000]
    app = [e for e in entries if e['type'] == 0 and e['subtype'] == 0x10 and e['offset'] == 0x10000]
    require(len(ota) == len(app) == 1, 'Unexpected OTA/app layout')
    return entries, app[0]['size']


def image(data, label):
    require(len(data) >= 24 and data[0] == 0xe9 and data[1] > 0, label + ': invalid ESP image header')
    require(int.from_bytes(data[12:14], 'little') == 0, label + ': not original ESP32')
    require(data[3] == 0x20 and data[2] == 2, label + ': expected 4 MB / 40 MHz / DIO header')


def package(root, inspector, envdump, core, report, out, commit, run, attempt):
    check_source(root, inspector)
    require(re.fullmatch('[0-9a-f]{40}', commit) is not None, 'Invalid source commit')
    require(run.isdecimal() and attempt.isdecimal(), 'Invalid CI identity')
    build = root / '.pio/build' / ENV
    framework = core / 'packages/framework-arduinoespressif32'
    expected = {0x1000: build / 'bootloader.bin', 0x8000: build / 'partitions.bin',
                0xe000: framework / 'tools/partitions/boot_app0.bin'}
    resolved_env = envdump.read_text()
    require(re.search(r"['\"]ESP32_APP_OFFSET['\"]\s*:\s*['\"]0x10000['\"]", resolved_env) is not None, 'Unexpected app offset')
    resolved = extra_images(resolved_env)
    for offset, path in resolved.items():
        path = path.replace('${BUILD_DIR}', str(build)).replace('$BUILD_DIR', str(build))
        require((root / path).resolve() == expected[offset].resolve(), 'Unexpected resolved image at ' + hex(offset))
    paths = dict(expected)
    paths[0x10000] = build / 'firmware.bin'
    data = {offset: path.read_bytes() for offset, path in paths.items()}
    image(data[0x1000], 'bootloader')
    image(data[0x10000], 'application')
    require(MARKER in data[0x10000] and REVISION_MARKER in data[0x10000] and RC_MARKER in data[0x10000], 'Missing WP60 bench identity')
    require(all(fixed_compatible(paths[o].name, blob) for o, blob in data.items()), 'Existing flasher requires exact WP53/WP54 partition and boot-app images')
    partitions, app_size = partition_table(data[0x8000])
    require(len(data[0x1000]) <= 0x7000 and len(data[0xe000]) == 0x2000 and len(data[0x10000]) <= app_size, 'Image does not fit its region')
    evidence = json.loads(report.read_text())
    require(evidence.get('machine_driver_symbols') == 0 and evidence.get('runtime_tasks') == 3 and evidence.get('synthetic_only') is True and evidence.get('forced_anchors') == 0 and evidence.get('project_machine_driver_sources') == 0 and evidence.get('synthetic_controller_headers') == 25 and evidence.get('hardware_qualification') is False, 'Composition evidence failed')
    require(evidence.get('development_revision') == 60 and evidence.get('network_bench') is True and evidence.get('network_transport') == 'http-and-tls12-open-ap-only', 'Wrong WP60 network composition')
    require(evidence.get('binary_sha256') == digest(data[0x10000]) and evidence.get('binary_bytes') == len(data[0x10000]), 'Application does not match inspected ELF evidence')
    parts = [{'path': paths[o].name, 'offset': o, 'bytes': len(data[o]), 'sha256': digest(data[o])} for o in sorted(paths)]
    manifest = {'schema_version': 1, 'firmware_version': 'WP60 RC8.3', 'build_completed_utc': evidence['build_completed_utc'], 'name': 'Gaggia WP60 RC8.3 Network Runtime USB Bench', 'development_revision': 60, 'release_protocol': 'wp54-runtime-v1', 'kind': 'runtime-usb-bench',
                'chip': 'esp32', 'flash_size_bytes': FLASH_BYTES, 'flash_mode': 'dio', 'flash_frequency_hz': 40000000, 'monitor_baud': 115200,
                'machine_firmware': False, 'hardware_qualified': False, 'requires_isolated_usb_module': True,
                'automatic_erase': False, 'warning': WARNING, 'source_commit': commit,
                'github_run_id': run, 'github_run_attempt': attempt, 'verified_source_checkpoint': '50238071348-1', 'synthetic_only': True,
                'platformio': '6.1.18', 'platform': 'espressif32@6.12.0', 'partitions': partitions, 'parts': parts}
    readme = 'WP60 RC8.3 network runtime bench with device regression summary. WP54 file/tag names are the frozen asset naming protocol; WP60 requires flasher v1.3, not a revision claim. Open AP-only HTTP/TLS, no machine authority.\n' + WARNING + '\n\nVerify manifest SHA-256 and chip/flash size before explicit user-confirmed flashing.\nOffsets are decimal in JSON; do not infer offsets from filenames.\nSerial monitor: 115200 baud.\n'
    out.mkdir(parents=True, exist_ok=False)
    zip_path = out / 'Gaggia-WP54-Runtime-USB-Bench.zip'
    with zipfile.ZipFile(zip_path, 'x', zipfile.ZIP_DEFLATED) as z:
        for o, blob in data.items():
            z.writestr(paths[o].name, blob)
        z.writestr('manifest.json', json.dumps(manifest, indent=2) + '\n')
        z.writestr('composition-evidence.json', json.dumps(evidence, indent=2) + '\n')
        z.writestr('README.txt', readme)
    with zipfile.ZipFile(zip_path) as z:
        require(z.testzip() is None, 'ZIP integrity failed')
        expected_names = {'bootloader.bin', 'partitions.bin', 'boot_app0.bin', 'firmware.bin', 'manifest.json', 'composition-evidence.json', 'README.txt'}
        require(len(z.namelist()) == 7 and set(z.namelist()) == expected_names, 'ZIP must contain exactly seven flat root files')
        for part in parts:
            require(digest(z.read(part['path'])) == part['sha256'], 'ZIP hash mismatch')
    (out / (zip_path.name + '.sha256')).write_text(digest(zip_path.read_bytes()) + '  ' + zip_path.name + '\n')
    print(json.dumps(manifest, indent=2))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--root', type=pathlib.Path, required=True)
    p.add_argument('--inspector', type=pathlib.Path, required=True)
    p.add_argument('--check-source', action='store_true')
    p.add_argument('--stage-to', type=pathlib.Path)
    for name in ('envdump', 'core', 'report', 'out'):
        p.add_argument('--' + name, type=pathlib.Path)
    for name in ('commit', 'run', 'attempt'):
        p.add_argument('--' + name)
    a = p.parse_args()
    require(not (a.check_source and a.stage_to is not None), 'Choose one source validation mode')
    if a.stage_to is not None:
        stage_source(a.root, a.inspector, a.stage_to)
        return
    if a.check_source:
        check_source(a.root, a.inspector)
        print('Verified exact WP60 bench source and inspector')
        return
    require(all(getattr(a, name) is not None for name in ('envdump', 'core', 'report', 'out', 'commit', 'run', 'attempt')), 'Missing packaging arguments')
    package(a.root, a.inspector, a.envdump, a.core, a.report, a.out, a.commit, a.run, a.attempt)


if __name__ == '__main__':
    main()
