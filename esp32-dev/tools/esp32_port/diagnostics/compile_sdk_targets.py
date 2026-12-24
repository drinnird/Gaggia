#!/usr/bin/env python3
"""Compile all SDK entry points in the disposable CI tree; never export images.
The primary build's stdout remains the existing sdk_compile size-report input.
Supplemental logs and partition evidence are distinct, not new release stages.
"""
import argparse
import hashlib
import gzip
import shutil
import json
from pathlib import Path
import subprocess
import sys

PRIMARY = 'esp32-wroom-sdk-probe'
EXTRA = ('esp32-wroom-peripheral-commissioning', 'esp32-wroom-local-commissioned')
HEADER = 'reviewed_local_config.h'
PRIMARY_OUTPUT = '.ci-primary-output'
PRIMARY_FILES = ('firmware.elf', 'firmware.bin', 'partitions.bin')
EXCLUDED_ANCHORS = frozenset('gaggia_'+name+'_link_check' for name in (
    'adaptive_profile_preview', 'brew', 'calibration', 'calibration_lifecycle',
    'pump_wizard_evidence', 'session', 'thermal', 'wizard_capture',
    'wizard_runtime', 'wizard_sequence', 'wizard_service', 'wizard_review', 'wizard_ui'))
# Type-check the reviewed-config branch without supplying any approvals or values.
DENIED_HEADER = '''#pragma once
__attribute__((noinline)) inline bool loadReviewedLocalConfig(gaggia::target::MachineSettings&,
    gaggia::target::Pcbv3aOutputApproval&, gaggia::target::DeliveryBootInput&) {
    // Volatile prevents optimization of the real setup branch out of the ELF.
    // No writer exists; this compile-only fixture always denies on reset.
    static volatile bool denied = false;
    return denied;
}
'''


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def preserve_failed_map(probe, target, out):
    # GNU ld normally emits this even when region placement fails. Preserve
    # it outside the disposable build tree before the runner cleans up.
    path = probe / '.pio/build' / target / 'firmware.map'
    if not path.is_file():
        print('No linker map produced for ' + target, flush=True)
        return
    name = target + '-failed-link.map.gz'
    with path.open('rb') as src, gzip.open(out / name, 'wb') as dest:
        shutil.copyfileobj(src, dest)
    print('Saved failed linker map: ' + name, flush=True)


def compile_target(pio, probe, target, out, **kwargs):
    try:
        subprocess.run([str(pio), 'run', '-d', str(probe), '-e', target], check=True, timeout=900, **kwargs)
    except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
        preserve_failed_map(probe, target, out)
        raise


def preserve_primary_outputs(probe):
    # PlatformIO may clean other environments on a subsequent run. Capture
    # the exact primary build before changing environments or the header.
    source = probe / '.pio/build' / PRIMARY
    dest = probe / PRIMARY_OUTPUT
    for name in PRIMARY_FILES:
        f = source / name
        if not f.is_file() or f.is_symlink() or f.stat().st_size == 0:
            raise RuntimeError('Missing primary SDK output immediately after compile: ' + name)
    dest.mkdir()  # exclusive: never reuse stale evidence
    for name in PRIMARY_FILES:
        shutil.copyfile(source / name, dest / name)
        if sha(source / name) != sha(dest / name):
            raise RuntimeError('Primary SDK output copy mismatch: ' + name)
    print('Preserved primary SDK outputs in disposable project', flush=True)


def compile_all(pio, probe, nm, out):
    header = probe / 'src' / HEADER
    if header.is_symlink():
        raise RuntimeError('Unsafe reviewed local config symlink')
    reviewed = header.is_file()
    # The staged source lock, not this script, establishes the reviewed file bytes.
    # Even a supplied header does not make CI output deployable.
    compile_target(pio, probe, PRIMARY, out)
    preserve_primary_outputs(probe)
    evidence = []
    for target in EXTRA:
        log = out / (target + '-compile.txt')
        report = out / (target + '-partition.json')
        print('Compile-only additional target: ' + target, flush=True)
        # The explicit denied fixture is confined to the disposable tree. No
        # synthetic approval is passed to setup, and the image is never exported.
        temporary_header = target == EXTRA[1] and not reviewed
        if temporary_header:
            with header.open('x') as f:
                f.write(DENIED_HEADER)
        try:
            with log.open('x') as f:
                compile_target(pio, probe, target, out, stdout=f, stderr=subprocess.STDOUT)
            b = probe / '.pio/build' / target
            subprocess.run([sys.executable, '-B', str(Path(__file__).with_name('inspect_partition_budget.py')),
                            '--csv', str(probe / 'partitions_gaggia_4mb.csv'), '--partitions', str(b / 'partitions.bin'),
                            '--firmware', str(b / 'firmware.bin'), '--elf', str(b / 'firmware.elf'), '--nm', str(nm),
                            '--compile-log', str(log), '--out', str(report)], stdout=subprocess.DEVNULL, check=True, timeout=90)
            # Verify the actual setup call path survived dead-code removal.
            symbols = subprocess.check_output([str(nm), '--defined-only', str(b / 'firmware.elf')], text=True, timeout=45)
            present = {line.split()[-1] for line in symbols.splitlines() if line.split()}
            required = 'gaggia_local_commissioned_boot' if target == EXTRA[1] else 'gaggia_peripheral_startup_compile_check'
            if required not in present:
                raise RuntimeError('Missing actual setup call path: ' + required)
            unwanted = EXCLUDED_ANCHORS & present
            if unwanted:
                raise RuntimeError('Diagnostic-only code linked into lean target: ' + ', '.join(sorted(unwanted)))
            evidence.append({'target': target, 'configuration': ('staged reviewed input; not qualified by CI' if reviewed else 'always-denied CI fixture') if target == EXTRA[1] else 'acquisition only',
                             'entry_symbol': required, 'excluded_anchor_symbols_present': sorted(unwanted), 'reviewed_header_sha256': sha(header) if target == EXTRA[1] else None,
                             'compile_log_sha256': sha(log), 'partition_report_sha256': sha(report),
                             'firmware_sha256': sha(b / 'firmware.bin'), 'elf_sha256': sha(b / 'firmware.elf'),
                             'firmware_bytes': (b / 'firmware.bin').stat().st_size})
        finally:
            if temporary_header:
                header.unlink()
        print('Compile and partition audit PASS: ' + target, flush=True)
    (out / 'sdk-additional-targets.json').write_text(json.dumps({'schema': 1, 'hardware_qualified': False,
        'deployable_firmware': False, 'targets': evidence}, indent=2) + '\n')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for arg in ('pio', 'probe', 'nm', 'out'):
        p.add_argument('--' + arg, required=True, type=Path)
    a = p.parse_args()
    compile_all(a.pio, a.probe, a.nm, a.out)


if __name__ == '__main__':
    main()
