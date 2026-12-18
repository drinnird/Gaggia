#!/usr/bin/env python3
"""Verify the complete development snapshot and ignore unrelated stale branch files in CI only."""
import hashlib, pathlib, shutil, tempfile, os
root=pathlib.Path(__file__).resolve().parents[2]; dev=root/'esp32-dev'
lock=pathlib.Path(__file__).with_name('wp54-development-sha256.txt')
assert os.environ.get('GITHUB_ACTIONS')=='true', 'CI staging only; do not modify local working copy'
assert root==pathlib.Path(os.environ['GITHUB_WORKSPACE']).resolve()
assert dev.is_dir() and not dev.is_symlink()
expected={}
for row in lock.read_text().splitlines():
    h,n=row.split('  ',1); p=pathlib.PurePosixPath(n)
    assert not p.is_absolute() and '..' not in p.parts and n not in expected
    f=dev/n; assert not any((dev/pathlib.Path(*p.parts[:i])).is_symlink() for i in range(1,len(p.parts)+1)),n
    data=f.read_bytes(); assert hashlib.sha256(data).hexdigest()==h,n; expected[n]=data
extra={p.relative_to(dev).as_posix() for p in dev.rglob('*') if p.is_file() or p.is_symlink()}-expected.keys()
print(f'Verified {len(expected)} development files. Ignored stale files in disposable checkout only: {sorted(extra)}')
with tempfile.TemporaryDirectory(dir=root,prefix='.wp54-stage-') as t:
    stage=pathlib.Path(t)/'esp32-dev';stage.mkdir()
    for n,data in expected.items():
        p=stage/n;p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(data)
    # Do not change branch or tracked history; this is an ephemeral Actions checkout.
    dev.rename(pathlib.Path(t)/'inherited-dev');stage.rename(dev)
