#!/usr/bin/env python3
"""Build the actual operational target, with optional genuine reviewed configuration.
No device access, upload, erase, OTA or public release. Missing review means interface-only.
"""
import argparse
import hashlib
import gzip
import re
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from contextlib import contextmanager

ROOT = Path(__file__).resolve().parents[2]
PORT = ROOT / 'esp32-dev/tools/esp32_port'
TARGET = 'esp32-wroom-local-commissioned'
HEADER = 'tools/esp32_port/sdk_probe/src/reviewed_local_config.h'
sys.path.insert(0, str(PORT))
from generate_reviewed_startup import generate
sys.path.insert(0, str(PORT / 'diagnostics'))
from compile_sdk_targets import EXCLUDED_ANCHORS


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(*args, **kwargs):
    subprocess.run([str(x) for x in args], check=True, **kwargs)


def load_review(path, require_reviewed=False):
    # Source-controlled platform configuration is optional; a repository secret
    # or explicit local file can still supply private engineering information.
    text = path.read_text(encoding='utf-8') if path else os.environ.get('GAGGIA_REVIEWED_STARTUP_JSON', '')
    if path is None and not text.strip():
        platform = ROOT / 'FACTORY-PLATFORM.json'
        if platform.is_file():
            text = platform.read_text(encoding='utf-8')
    if not text.strip():
        if require_reviewed:
            raise ValueError("Operational build requested but no FACTORY-PLATFORM.json or GAGGIA_REVIEWED_STARTUP_JSON supplied; no diagnostic substitution.")
        return None  # same target, interface-only boot; no physical approval
    doc = json.loads(text)
    header = generate(doc)
    if doc.get('deliverySource') != 'factory' and not (doc.get('runtimeCalibration') or {}).get('pressure'):
        raise ValueError('Reviewed pressure fit limits are mandatory for operational boot.')
    return header


def preflight_review_header(header):
    """Run the real portable configuration predicates; never touch hardware."""
    if header is None:
        return {'mode': 'diagnostic', 'factory_nominal': False,
                'pressure_zero_adjustment': False, 'pump_wizard': False,
                'adaptive_relief': False}
    source = r'''#include "local_commissioning.h"
#include "legacy_startup_defaults.h"
#include "reviewed_local_config.h"
#include <iostream>
using namespace gaggia::target;
int main(){
    LocalCommissioning local{};
    local.config=legacyStartupDefaults();
    local.config.requireLocalFill=true;
    const bool admitted=loadReviewedLocalConfig(local.config,local.output,local.delivery);
    const auto reject=[](const char* reason){std::cerr<<reason<<"\n";return 1;};
    if(!reviewedStartupConsistent(local.config))return reject("Machine operating limits, timing, or factory profile envelope inconsistent");
    if(local.delivery.allowFactoryBaseline&&!usablePumpDomain(local.config.calibration))return reject("Nominal pump polynomial invalid over declared operating pressure domain");
    if(!admitted||!local.valid())return reject("Startup policy or approval inputs incomplete");
#if defined(GAGGIA_REVIEWED_RECALIBRATION)
    if(!loadReviewedRuntimeCalibration(local.recalibration))return reject("Runtime calibration limits invalid");
#endif
    if(!local.delivery.allowFactoryBaseline&&(!local.recalibration.reviewed||!local.recalibration.pressure.valid()))return reject("Pressure calibration policy missing or invalid");
    if(local.delivery.allowFactoryBaseline&&local.recalibration.pressure.valid()){
        const auto& p=local.recalibration.pressure;
        if(p.minSlope>gaggia::control::Pressure1015NominalCountsPerBar||p.maxSlope<gaggia::control::Pressure1015NominalCountsPerBar)return reject("Pressure calibration limits exclude nominal ADS1015 sensitivity");
    }
#if defined(GAGGIA_REVIEWED_AUTOMATED_PUMP)
    if(!loadReviewedPumpWizard(local.automatedPump)||!local.automatedPump.valid(local.config))return reject("Quick/Advanced pump wizard policy incompatible with machine limits and nominal model");
    // Validate real plans on the factory registry, not merely field ranges.
    // This is a host-only necessary-condition check, not an actuator grant.
    const auto& pump=local.automatedPump;
    wizard::PumpCalibrationRegistry factory(local.config.calibration,1,pump.edgeRate,pump.evidence);
    // In automatic mode check the existing plans for either possible edge
    // rate; the controller selects the actual rate at runtime.
    for(unsigned rate:{local.config.calibration.mainsHz,2*local.config.calibration.mainsHz}){
        if(!pump.acceptsRate(rate,local.config.calibration.mainsHz))continue;
        wizard::SequencePlan quick{},advanced{},verify{};
        if(!factory.configured()||!pump.makePlan(false,local.config.calibration,factory,quick,false,rate)||
           !pump.makePlan(true,local.config.calibration,factory,advanced,false,rate)||
           !pump.makePlan(false,local.config.calibration,factory,verify,true,rate))
            return reject("Pump wizard cannot construct all nominal Quick, Advanced and Verify plans");
        // One logical pump activation per mains cycle, regardless of edge divider.
        const auto reachable=[&](const wizard::StageLimits& stage){
            return double(stage.targetClicks)<=1.+double(stage.maxUs)*local.config.calibration.mainsHz/1000000.;
        };
        if(!reachable(quick.prime)||!reachable(quick.training))return reject("Pump wizard prime or Quick training count cannot fit stage time even at full mains rate");
        for(const auto& stage:advanced.volumeTraining)if(!reachable(stage))return reject("Advanced training count cannot fit stage time even at full mains rate");
    }
#endif
    if(local.config.adaptiveRelief.enabled&&!local.config.adaptiveRelief.valid(local.config.thermal.brewTemp+local.config.thermal.brewOffset,local.config.policy.maxPressure))return reject("Adaptive relief policy invalid for factory thermal target");
    MachineShadow machine(local.config);
    if(machine.view().fault!=MachineFault::None)return reject("Machine controller rejects startup configuration");
    for(const auto& p:NativeFactoryProfiles)if(!machine.load(p.program))return reject("Machine controller rejects a factory profile");
    std::cout<<"{\"mode\":\"reviewed\",\"factory_nominal\":"<<(local.delivery.allowFactoryBaseline?"true":"false")
             <<",\"pressure_zero_adjustment\":"<<((local.delivery.allowFactoryBaseline||local.recalibration.pressure.valid())?"true":"false")
             <<",\"pump_wizard\":"<<(local.automatedPump.reviewed?"true":"false")
             <<",\"adaptive_relief\":"<<(local.config.adaptiveRelief.enabled?"true":"false")<<"}\n";
    return 0;
}
'''
    with tempfile.TemporaryDirectory(prefix='gaggia-config-preflight-') as tmp:
        t = Path(tmp)
        (t/'reviewed_local_config.h').write_text(header, encoding='utf-8')
        (t/'check.cpp').write_text(source, encoding='utf-8')
        exe = t/('check.exe' if os.name == 'nt' else 'check')
        compiler = os.environ.get('CXX', 'g++')
        env = dict(os.environ)
        env.pop('GAGGIA_REVIEWED_STARTUP_JSON', None)
        run(compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
            '-I', t, '-I', PORT/'sdk_probe/src',
            '-idirafter', PORT/'runtime_bench_tests/commissioning_stubs',
            '-idirafter', PORT/'runtime_bench_tests/sdk_stubs',
            t/'check.cpp', '-o', exe, timeout=90, env=env)
        result = subprocess.run([str(exe)], check=True, timeout=15, env=env,
                                stdout=subprocess.PIPE, text=True)
    features = json.loads(result.stdout)
    print('Portable startup configuration checks passed; no physical qualification inferred.')
    print('Configured features: '+json.dumps(features, sort_keys=True))
    return features


@contextmanager
def preserve_diagnostics(evidence, destination):
    """Retain only allowlisted build logs, even on failure. Never export partial images."""
    if destination is not None:
        destination = destination.resolve()
        if destination == ROOT or ROOT in destination.parents or destination.exists():
            raise ValueError('Use a new diagnostics directory outside the source checkout.')
        destination.mkdir(parents=True)
    try:
        yield
    finally:
        if destination is not None:
            for name in ('compile.txt', 'partition-report.json', 'isr-inspection.txt',
                         'dashboard-compression.json'):
                log = evidence / name
                if log.is_file():
                    shutil.copyfile(log, destination / name)


def build(args, header):
    out = args.out.resolve()
    if out.exists() or out == ROOT or ROOT in out.parents:
        raise ValueError('Use a new output directory outside the source checkout.')
    features = preflight_review_header(header)
    core = args.core.resolve()
    env = dict(os.environ, PLATFORMIO_CORE_DIR=str(core), PLATFORMIO_SETTING_ENABLE_TELEMETRY='no')
    # Never propagate the review secret into compiler subprocesses.
    env.pop('GAGGIA_REVIEWED_STARTUP_JSON', None)
    with tempfile.TemporaryDirectory(prefix='gaggia-operational-') as tmp, preserve_diagnostics(Path(tmp) / 'output', args.diagnostics):
        work = Path(tmp)
        dev = work / 'esp32-dev'
        # Build the current checkout in an isolated directory. Never import a
        # stale locally generated configuration or PlatformIO build cache.
        shutil.copytree(ROOT / 'esp32-dev', dev, ignore=shutil.ignore_patterns(
            '.git', '.pio', '__pycache__', '*.pyc', '.ci-primary-output', 'reviewed_local_config.h'))
        snapshot = [(sha(path), path.relative_to(dev).as_posix())
                    for path in sorted(dev.rglob('*')) if path.is_file()]
        local = dev / HEADER
        if header is not None:
            with local.open('x', encoding='utf-8') as f:
                f.write(header)
        probe = dev / 'tools/esp32_port/sdk_probe'
        evidence = work / 'output'
        evidence.mkdir()
        log = evidence / 'compile.txt'
        try:
            with log.open('x') as f:
                run(args.pio.absolute(), 'run', '-d', probe, '-e', TARGET, env=env, stdout=f, stderr=subprocess.STDOUT, timeout=1800)
        except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
            # No binaries are exported on a failed build.
            print(log.read_text(errors='replace')[-18000:], file=sys.stderr)
            raise
        b = probe / '.pio/build' / TARGET
        suffix = '.exe' if os.name == 'nt' else ''
        nm = core / 'packages/toolchain-xtensa-esp32/bin' / ('xtensa-esp32-elf-nm' + suffix)
        run(sys.executable, '-B', PORT / 'diagnostics/inspect_partition_budget.py', '--csv', probe / 'partitions_gaggia_4mb.csv', '--partitions', b / 'partitions.bin', '--firmware', b / 'firmware.bin', '--elf', b / 'firmware.elf', '--nm', nm, '--compile-log', log, '--out', evidence / 'partition-report.json', timeout=90)
        symbols = subprocess.check_output([str(nm), '--defined-only', str(b / 'firmware.elf')], text=True, timeout=60)
        present = {line.split()[-1] for line in symbols.splitlines() if line.split()}
        if (header is not None and 'gaggia_local_commissioned_boot' not in present) or EXCLUDED_ANCHORS & present:
            raise ValueError('Unexpected operational composition or diagnostic-only linked anchors.')
        objdump = nm.with_name('xtensa-esp32-elf-objdump' + suffix)
        if header is not None:
            with (evidence / 'isr-inspection.txt').open('x') as f:
                run(sys.executable, '-B', PORT / 'diagnostics/inspect_isr_elf.py', objdump, b / 'firmware.elf', '--require-project-iram', '--evidence-dir', evidence, stdout=f, timeout=150)
        else:
            (evidence / 'isr-inspection.txt').write_text('No reviewed config: physical controller launch unavailable; no operational ISR qualification claimed.\n')
        images = {name: b / name for name in ('firmware.bin', 'bootloader.bin', 'partitions.bin')}
        images['boot_app0.bin'] = core / 'packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin'
        if any(not p.is_file() or not p.stat().st_size for p in images.values()):
            raise ValueError('Missing build image; no package exported.')
        asset = (dev / 'tools/esp32_port/target/DashboardAsset.h').read_text()
        identity = asset.split('R"GAGGIAHTML(',1)[1].split(')GAGGIAHTML"',1)[0].encode()
        literal = asset.split('inline constexpr char DashboardGzip[]=',1)[1].split(';',1)[0]
        compressed = bytes(int(b,8) for b in re.findall(r'\\([0-7]{3})',literal))
        if gzip.decompress(compressed) != identity:
            raise ValueError('Compressed operational dashboard does not match identity source.')
        firmware = images['firmware.bin'].read_bytes()
        if compressed not in firmware or identity in firmware or identity[:512] in firmware:
            raise ValueError('Operational image must contain gzip dashboard only.')
        (evidence / 'dashboard-compression.json').write_text(json.dumps({
            'identity_bytes': len(identity), 'gzip_bytes': len(compressed),
            'saved_asset_bytes': len(identity)-len(compressed),
            'firmware_bytes': len(firmware), 'identity_linked': False,
            'gzip_linked': True}, indent=2)+'\n')
        if images['boot_app0.bin'].stat().st_size != 8192 or images['bootloader.bin'].stat().st_size > 0x7000:
            raise ValueError('Boot image layout mismatch.')
        for name, path in images.items():
            shutil.copyfile(path, evidence / name)
        (evidence / 'source-sha256.txt').write_text(''.join(f'{digest}  {name}\n' for digest, name in snapshot))
        if header is not None:
            with (evidence / 'source-sha256.txt').open('a') as f:
                f.write(f'{sha(local)}  {HEADER}\n')
        manifest = {'schema': 'gaggia-local-operational-build-v1', 'target': TARGET,
                    'hardware_qualified': False, 'automatic_flash_authorized': False,
                    'commit': os.environ.get('GITHUB_SHA'), 'reviewed_header_sha256': sha(local) if header is not None else None,
                    'flash_bytes': 4194304, 'application_slot_bytes': 1835008,
                    'configured_features': features,
                    'files': {name: {'bytes': (evidence/name).stat().st_size, 'sha256': sha(evidence/name)} for name in images}}
        (evidence / 'operational-build.json').write_text(json.dumps(manifest, indent=2)+'\n')
        shutil.copyfile(ROOT / 'INSTALL.md', evidence / 'README.md')
        import zipfile
        with zipfile.ZipFile(evidence / 'Gaggia-operational-firmware.zip', 'w', compression=zipfile.ZIP_DEFLATED) as z:
            for name in ['operational-build.json', *images]: z.write(evidence/name,name)
        # Publish only after all checks; do not create a legacy flasher manifest.
        out.parent.mkdir(parents=True, exist_ok=True)
        shutil.copytree(evidence, out)
        print('Operational target build and image checks passed; physical qualification is not established.')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--review', type=Path, help='Actual local platform JSON; otherwise use repository secret or FACTORY-PLATFORM.json')
    modes = p.add_mutually_exclusive_group()
    modes.add_argument('--check-config', action='store_true', help='Check reviewed configuration using host C++ only; no SDK build')
    modes.add_argument('--preflight', action='store_true', help='Check selected build mode without compiling the ESP32 image')
    p.add_argument('--require-reviewed', action='store_true', default=os.environ.get('GAGGIA_REQUIRE_REVIEWED') == 'true', help='Fail if reviewed configuration is absent, rather than substitute a diagnostic image')
    p.add_argument('--diagnostics', type=Path, help='New directory outside source for allowlisted build logs, even on failure')
    p.add_argument('--pio', type=Path)
    p.add_argument('--core', type=Path)
    p.add_argument('--out', type=Path)
    a = p.parse_args()
    try:
        header = load_review(a.review, require_reviewed=a.require_reviewed)
        if a.preflight:
            preflight_review_header(header)
            print('Reviewed candidate selected.' if header else 'Diagnostic candidate selected: no actuator authority.')
        elif a.check_config:
            if header is None: raise ValueError('Supply a reviewed configuration; generic image remains interface-only.')
            preflight_review_header(header)
        else:
            if not all((a.pio,a.core,a.out)): p.error('--pio, --core and --out are required for a firmware build')
            build(a, header)
    except Exception as exc:
        # Avoid dumping JSON or sensitive evidence references in hosted logs.
        print('Operational build stopped: ' + str(exc), file=sys.stderr)
        return 1
    return 0

if __name__ == '__main__':
    sys.exit(main())
