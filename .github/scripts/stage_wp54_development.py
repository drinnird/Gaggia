#!/usr/bin/env python3
"""Verify the complete development snapshot; stage only in disposable CI."""
import argparse, hashlib, pathlib, tempfile, os

root = pathlib.Path(__file__).resolve().parents[2]
dev = root / 'esp32-dev'
lock = pathlib.Path(__file__).with_name('wp54-development-sha256.txt')
args = argparse.ArgumentParser(description=__doc__)
args.add_argument('--check-only', action='store_true', help='Verify locally without changing any files')
check_only = args.parse_args().check_only
if not check_only:
    assert os.environ.get('GITHUB_ACTIONS') == 'true', 'CI staging only; use --check-only locally'
    assert root == pathlib.Path(os.environ['GITHUB_WORKSPACE']).resolve()
assert dev.is_dir() and not dev.is_symlink(), 'Missing or unsafe esp32-dev directory'
expected = {}
issues = []
for row in lock.read_text().splitlines():
    h, n = row.split('  ', 1)
    p = pathlib.PurePosixPath(n)
    assert not p.is_absolute() and '..' not in p.parts and n not in expected
    expected[n] = None
    f = dev / n
    if any((dev / pathlib.Path(*p.parts[:i])).is_symlink() for i in range(1, len(p.parts)+1)):
        issues.append(f'UNSAFE SYMLINK: esp32-dev/{n}')
        continue
    try:
        data = f.read_bytes()
    except OSError as exc:
        issues.append(f'MISSING OR UNREADABLE: esp32-dev/{n} ({exc.strerror})')
        continue
    if hashlib.sha256(data).hexdigest() != h:
        issues.append(f'SHA256 MISMATCH: esp32-dev/{n}')
        continue
    expected[n] = data
# Check the audited legacy source before spending runner time on diagnostics.
baseline = (dev / 'tools/esp32_port/source-sha256.txt')
if expected.get('tools/esp32_port/source-sha256.txt') is not None:
    for row in baseline.read_text().splitlines():
        h, n = row.split('  ', 1)
        p = pathlib.PurePosixPath(n)
        assert not p.is_absolute() and '..' not in p.parts
        f = root / n
        if any((root / pathlib.Path(*p.parts[:i])).is_symlink() for i in range(1, len(p.parts)+1)):
            issues.append(f'UNSAFE LEGACY SYMLINK: {n}')
            continue
        try:
            data = f.read_bytes()
        except OSError as exc:
            issues.append(f'MISSING OR UNREADABLE LEGACY FILE: {n} ({exc.strerror})')
            continue
        if hashlib.sha256(data).hexdigest() != h:
            issues.append(f'LEGACY SHA256 MISMATCH: {n}')
if issues:
    raise SystemExit('Source verification failed. Restore the exact files from the complete source ZIP:\n' + '\n'.join(issues))
extra = {p.relative_to(dev).as_posix() for p in dev.rglob('*') if p.is_file() or p.is_symlink()} - expected.keys()
print(f'Verified {len(expected)} development files and audited legacy source. Extra development files: {sorted(extra)}')
if not check_only:
    with tempfile.TemporaryDirectory(dir=root, prefix='.wp54-stage-') as t:
        stage = pathlib.Path(t) / 'esp32-dev'; stage.mkdir()
        for n, data in expected.items():
            p = stage / n; p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(data)
        dev.rename(pathlib.Path(t) / 'inherited-dev'); stage.rename(dev)
