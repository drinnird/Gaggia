#!/usr/bin/env python3
"""Package only the WP53 USB-isolated bench. No upload, erase, or device access."""
import argparse
import ast
import hashlib
import json
import pathlib
import re
import struct
import zipfile

ENV = 'esp32-wroom-passive-bench'
MARKER = b'GAGGIA WP53 PASSIVE USB BENCH - MACHINE DISCONNECTED'
FLASH_BYTES = 4 * 1024 * 1024
LOCK = {
    'platformio.ini': '1f071e4193fc12bfd6b037ff9f90e410a260b4c75fce141e31e1d1e0a46776f1',
    'src/main.cpp': 'a9d2a5168737bf15561e33bccec3d60bb643212cde81ca3c12c27a5e7126f81a',
}
INSPECTOR_SHA = 'cbaf87d5400105d45d3f26b57d43122126f3f6d8c3e8db7771281545c8328851'
WARNING = ('PASSIVE USB BENCH ONLY. Original ESP32 module, powered solely by USB, '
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
        require(not p.is_symlink() and digest(p.read_bytes()) == expected, 'WP53 source lock mismatch: ' + name)
    require(digest(inspector.read_bytes()) == INSPECTOR_SHA, 'WP53 composition inspector changed')


def stage_source(source, inspector, destination):
    """Build only the two pinned files, never the checkout's project tree."""
    require(source.is_dir() and not source.is_symlink(), 'Missing or symlinked bench directory: ' + str(source))
    require(inspector.is_file() and not inspector.is_symlink() and digest(inspector.read_bytes()) == INSPECTOR_SHA,
            'WP53 composition inspector missing or changed')
    locked = {}
    for name, expected in LOCK.items():
        path = source / name
        require(not any((source / pathlib.Path(*pathlib.Path(name).parts[:i])).is_symlink()
                        for i in range(1, len(pathlib.Path(name).parts)+1)),
                'Symlink in locked bench source: ' + name)
        require(path.is_file(), 'Missing locked bench source: ' + name)
        data = path.read_bytes()
        require(digest(data) == expected, 'WP53 source lock mismatch: ' + name)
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
    print('Verified exact two-file WP53 isolated build: ' + str(destination))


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
    require(MARKER in data[0x10000], 'Missing bench identity')
    partitions, app_size = partition_table(data[0x8000])
    require(len(data[0x1000]) <= 0x7000 and len(data[0xe000]) == 0x2000 and len(data[0x10000]) <= app_size, 'Image does not fit its region')
    evidence = json.loads(report.read_text())
    require(evidence.get('machine_symbols') == 0 and evidence.get('forced_anchors') == 0 and evidence.get('project_machine_sources') == 0 and evidence.get('hardware_qualification') is False, 'Composition evidence failed')
    require(evidence.get('binary_sha256') == digest(data[0x10000]) and evidence.get('binary_bytes') == len(data[0x10000]), 'Application does not match inspected ELF evidence')
    parts = [{'path': paths[o].name, 'offset': o, 'bytes': len(data[o]), 'sha256': digest(data[o])} for o in sorted(paths)]
    manifest = {'schema_version': 1, 'name': 'Gaggia WP53 Passive USB Bench', 'kind': 'passive-usb-bench',
                'chip': 'esp32', 'flash_size_bytes': FLASH_BYTES, 'flash_mode': 'dio', 'flash_frequency_hz': 40000000, 'monitor_baud': 115200,
                'machine_firmware': False, 'hardware_qualified': False, 'requires_isolated_usb_module': True,
                'automatic_erase': False, 'warning': WARNING, 'source_commit': commit,
                'github_run_id': run, 'github_run_attempt': attempt, 'verified_source_checkpoint': '50238071348-1',
                'platformio': '6.1.18', 'platform': 'espressif32@6.12.0', 'partitions': partitions, 'parts': parts}
    readme = WARNING + '\n\nVerify manifest SHA-256 and chip/flash size before explicit user-confirmed flashing.\nOffsets are decimal in JSON; do not infer offsets from filenames.\nSerial monitor: 115200 baud.\n'
    out.mkdir(parents=True, exist_ok=False)
    zip_path = out / 'Gaggia-WP53-Passive-USB-Bench.zip'
    with zipfile.ZipFile(zip_path, 'x', zipfile.ZIP_DEFLATED) as z:
        for o, blob in data.items():
            z.writestr(paths[o].name, blob)
        z.writestr('manifest.json', json.dumps(manifest, indent=2) + '\n')
        z.writestr('composition-evidence.json', json.dumps(evidence, indent=2) + '\n')
        z.writestr('README.txt', readme)
    with zipfile.ZipFile(zip_path) as z:
        require(z.testzip() is None, 'ZIP integrity failed')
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
        print('Verified exact WP53 bench source and inspector')
        return
    require(all(getattr(a, name) is not None for name in ('envdump', 'core', 'report', 'out', 'commit', 'run', 'attempt')), 'Missing packaging arguments')
    package(a.root, a.inspector, a.envdump, a.core, a.report, a.out, a.commit, a.run, a.attempt)


if __name__ == '__main__':
    main()
