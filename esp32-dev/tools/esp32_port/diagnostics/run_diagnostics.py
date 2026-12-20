#!/usr/bin/env python3
"""Single unattended diagnostic entry point. Linux; no hardware or flashing."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import signal
import subprocess
import sys
import tempfile
import time
import traceback
import zipfile
from regression_cache import Evidence
from compile_sdk_targets import PRIMARY_OUTPUT

HERE = Path(__file__).resolve().parent
PORT = HERE.parent
DEV = PORT.parents[1]

def sha(p):
    h = hashlib.sha256()
    with p.open('rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()

class Diagnostic:
    def __init__(self, out, cache):
        self.out = out
        self.steps = []
        self.cache = cache
    def run(self, name, command, cwd, timeout, env=None):
        reused=self.cache.reuse(name,command)
        if reused:
            self.steps.append(reused); print(f"{name}: PASS (reused verified evidence)",flush=True); return True
        log = self.out / (name + '.txt')
        start = time.monotonic()
        code = None
        status = 'ERROR'
        print(f'Running {name}', flush=True)
        with log.open('w', encoding='utf-8') as f:
            f.write('Command: ' + repr([str(x) for x in command]) + '\n\n'); f.flush()
            try:
                with subprocess.Popen([str(x) for x in command], cwd=cwd, env=env, stdout=f, stderr=subprocess.STDOUT, start_new_session=True) as p:
                    try:
                        code = p.wait(timeout=timeout)
                        status = 'PASS' if code == 0 else 'FAIL'
                    except subprocess.TimeoutExpired:
                        os.killpg(p.pid, signal.SIGKILL)
                        code = p.wait()
                        status = 'TIMEOUT'
                        f.write(f'\nTimed out after {timeout} seconds.\n')
            except OSError as exc:
                f.write(f'\nExecution error: {exc}\n')
        self.steps.append(dict(name=name,status=status,exit_code=code,seconds=round(time.monotonic()-start,2),log=log.name,execution="FRESH"))
        self.cache.capture(name,command,self.steps[-1])
        print(f'{name}: {status}', flush=True)
        return status == 'PASS'
    def skip(self,name,reason):
        self.steps.append(dict(name=name,status='SKIPPED',reason=reason))
    def record(self,name,ok,detail):
        self.steps.append(dict(name=name,status='PASS' if ok else 'FAIL',detail=detail))
    def finish(self, target, release=False):
        bad = any(s['status'] not in ('PASS','SKIPPED') for s in self.steps)
        required = {'environment_python','environment_gcc','environment_git','source_integrity','host_regressions','legacy_behavior_regressions','machine_integration','runtime_display_regressions','adaptive_pressure_regressions','timing_placement_regressions','task_launch_regressions','live_display_regressions','shot_trace_regressions','profile_library_regressions','profile_journal_regressions','profile_selection_regressions','native_json_regressions','gen3_wire_preview_regressions','compat_editor_regressions','profile_api_regressions','web_session_regressions','web_password_regressions','web_connection_regressions','https_lifecycle_regressions','station_owner_regressions','monitor_api_regressions','dashboard_regressions','browser_profile_regressions','community_preview_regressions','local_enrollment_regressions','profile_temperature_regressions','machine_settings_regressions','persistence_owner_regressions','calibration_evidence_regressions','delivery_calibration_regressions','pump_wizard_evidence_regressions','pump_wizard_sequence_regressions','resource_efficiency_regressions','response_budget_regressions','wizard_service_regressions','wizard_capture_regressions','calibration_adaptive_regressions','adaptive_guide_regressions','runtime_provenance_efficiency_regressions','runtime_integration_regressions','passive_bench_composition','runtime_bench_dependencies','runtime_bench_composition','runtime_bench_regressions','partition_budget_regressions','scenario_compile','scenario_run'}
        if target:
            required |= {'sdk_venv','sdk_install','sdk_version','sdk_compile','sdk_packages','sdk_outputs','sdk_python_packages','sdk_link_symbols','sdk_link_anchor','sdk_isr_inventory','sdk_partition_budget','sdk_passive_compile','sdk_passive_symbols','sdk_runtime_compile','sdk_runtime_symbols'}
        if release:
            required |= {'runtime_packager_regressions','sdk_runtime_envdump','sdk_runtime_package'}
        passed = {s['name'] for s in self.steps if s['status']=='PASS'}
        ok = not bad and required <= passed
        overall = 'PASS' if ok else 'FAIL'
        report = {'format_version':1,'suite':'Gaggia WP60 RC8.1 automated diagnostics + mandatory legacy behavioral, machine, runtime and adaptive pressure gates','overall':overall,'scope':'host + compile-only ESP32 SDK probe, peripheral, shadow timer, input, session, worker, flow, brew, profile, thermal, integrated machine, pressure relief, runtime, popup, adaptive pressure and task launch and read-only live display and shot trace and native profile library and profile journal and selection and native JSON interchange and Gen3 wire preview, compatibility inventory, native editor, profile API and authenticated web session and owner password, HTTP framing and established TLS connection and station-bound HTTPS admission and station ownership, authenticated read-only monitor, embedded browser dashboard, native profile editor, authenticated Gen3 community preview, local enrollment, native temperature targets, controller-owned brew settings, maintenance-only profile/settings persistence, local sensor calibration evidence, delivery/weight calibration preview, pump wizard evidence and frozen holdout preview and shadow maintenance sequence, resource efficiency, bounded response workspace, wizard service handoff and standalone verification, captured-run orchestration, calibration observation registry and pattern preview, native v3 adaptive observation profiles, guided adaptive editor and observation evidence integrity, runtime shot provenance and pump polynomial reuse, shadow adaptive observation integration, wizard verification preparation barrier and startup health, legacy HMI page/trigger framing and shared local/web profile selection, shadow calibration service/API coordination and qualified advisory evidence publication, and candidate partition budget, interface report consistency and separate standalone USB passive and synthetic runtime benches including WP60 open AP-only HTTP/TLS and read-only dashboard protocol' if target else 'host only','hardware_qualification':'NOT PERFORMED','deployable_firmware':False,'steps':self.steps}
        (self.out/'results.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
        cache_report=self.cache.finish(self.steps,ok)
        lines = ['# Gaggia automated diagnostics',f'Fresh stages: {cache_report["fresh_count"]}; reused verified stages: {len(cache_report["reused"])}',f'Overall: **{overall}**',f'Scope: {report["scope"]}', '', 'No physical machine testing, actual firmware execution, release or deployment was performed.', 'Legacy defect reproduction messages are expected within a passing host suite; candidate repairs are tested in disposable copies.', '', '| Stage | Status | Details |','|---|---|---|']
        for s in self.steps:
            detail=s.get('log',s.get('reason',s.get('detail',''))).replace('|','/')
            if s.get("execution")=="REUSED_VERIFIED": detail="Reused from run "+s["origin"]["run"]+"-"+s["origin"]["attempt"]+"; "+detail
            lines.append(f'| {s["name"]} | {s["status"]} | {detail} |')
        (self.out/'SUMMARY.md').write_text('\n'.join(lines)+'\n',encoding='utf-8')
        print('\n'.join(lines),flush=True)
        return ok

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--source',required=True,type=Path,help='Root of verified legacy Gaggia checkout')
    p.add_argument('--out',required=True,type=Path,help='New empty output directory outside source tree')
    p.add_argument('--target',action='store_true',help='Install pinned candidate PlatformIO and compile SDK probe (network needed)')
    p.add_argument('--release-bundle',type=Path,help='Optional new output directory for exact inspected runtime bench images; CI target mode only')
    p.add_argument("--web-candidate",type=Path,help="Separate RC10-integrated synthetic web candidate output, CI target only")
    p.add_argument("--regression-cache",type=Path)
    p.add_argument("--full-regression",action="store_true")
    a=p.parse_args(); source=a.source.resolve(); out=a.out.resolve()
    if a.release_bundle is not None:
        a.release_bundle=a.release_bundle.resolve()
        if not a.target or a.release_bundle.exists() or a.release_bundle==source or source in a.release_bundle.parents or a.release_bundle==out or out in a.release_bundle.parents or a.release_bundle in out.parents:
            p.error('--release-bundle requires target mode and a new separate directory outside source and diagnostics')
        if not all(os.environ.get(k) for k in ('GITHUB_SHA','GITHUB_RUN_ID','GITHUB_RUN_ATTEMPT')):
            p.error('--release-bundle requires GitHub run identity')
    if a.web_candidate is not None:
        a.web_candidate=a.web_candidate.resolve()
        if not a.target or a.release_bundle is None or a.web_candidate.exists() or any(a.web_candidate==x or x in a.web_candidate.parents or a.web_candidate in x.parents for x in (source,out,a.release_bundle)):
            p.error('--web-candidate requires a new independent directory and the full release bundle gate')
    archive=out.with_suffix('.zip') if not out.suffix else Path(str(out)+'.zip')
    if out==source or source in out.parents or out.exists() or archive.exists():
        p.error('--out and its corresponding ZIP must not exist and must be outside the source tree')
    out.mkdir(parents=True); d=Diagnostic(out,Evidence(source,a.regression_cache,out,a.full_regression))
    try:
        (out/'context.json').write_text(json.dumps({'python':sys.version,'platform':platform.platform(),'machine':platform.machine(),'github_sha':os.environ.get('GITHUB_SHA'),'github_run_id':os.environ.get('GITHUB_RUN_ID'),'github_run_attempt':os.environ.get('GITHUB_RUN_ATTEMPT')},indent=2)+'\n')
        d.run('environment_python',[sys.executable,'--version'],HERE,30)
        d.run('environment_gcc',['g++','--version'],HERE,30)
        d.run('environment_git',['git','--version'],HERE,30)
        # Commit is supplementary: archive-based host runs need not have .git.
        if (source/'.git').exists(): d.run('source_commit',['git','rev-parse','HEAD'],source,30)
        checked=[]; ok=True
        for line in (PORT/'source-sha256.txt').read_text().splitlines():
            expected,rel=line.split('  ',1); f=source/rel
            actual=sha(f) if f.is_file() else None
            checked.append({'path':rel,'expected':expected,'actual':actual,'matches':expected==actual}); ok &= expected==actual
        (out/'baseline-hashes.json').write_text(json.dumps(checked,indent=2)+'\n')
        d.record('source_integrity',ok,f'{sum(x["matches"] for x in checked)}/{len(checked)} audited files match')
        manifest=[]
        for f in sorted(DEV.rglob('*')):
            rel=f.relative_to(DEV)
            if f.is_file() and not f.is_symlink() and not any(x in {'.git','.pio','__pycache__'} for x in rel.parts): manifest.append(f'{sha(f)}  {rel.as_posix()}')
        (out/'development-sha256.txt').write_text('\n'.join(manifest)+'\n')
        if ok: d.run('host_regressions',[sys.executable,'-u','-B',PORT/'run_wp11.py','--source',source],PORT,420)
        else: d.skip('host_regressions','Baseline mismatch: do not patch or characterize unreviewed sources')
        if ok: d.run('legacy_behavior_regressions',[sys.executable,'-u','-B',PORT/'run_wp12_behavior.py','--source',source],PORT,180)
        else: d.skip('legacy_behavior_regressions','Baseline mismatch')
        if ok: d.run('machine_integration',[sys.executable,'-u','-B',PORT/'run_wp13_machine.py'],PORT,120)
        else: d.skip('machine_integration','Baseline mismatch')
        if ok: d.run('runtime_display_regressions',[sys.executable,'-u','-B',PORT/'run_wp14_runtime.py'],PORT,120)
        else: d.skip('runtime_display_regressions','Baseline mismatch')
        if ok: d.run('adaptive_pressure_regressions',[sys.executable,'-u','-B',PORT/'run_wp15_adaptive.py'],PORT,120)
        else: d.skip('adaptive_pressure_regressions','Baseline mismatch')
        if ok: d.run('timing_placement_regressions',[sys.executable,'-u','-B',PORT/'run_wp17_timing.py'],PORT,120)
        else: d.skip('timing_placement_regressions','Baseline mismatch')
        if ok: d.run('task_launch_regressions',[sys.executable,'-u','-B',PORT/'run_wp18_tasks.py'],PORT,120)
        else: d.skip('task_launch_regressions','Baseline mismatch')
        # Sanitized compilation dominates these multi-executable suites. Keep
        # individual test limits unchanged; allow bounded runner-speed variance.
        if ok: d.run('live_display_regressions',[sys.executable,'-u','-B',PORT/'run_wp19_display.py'],PORT,300)
        else: d.skip('live_display_regressions','Baseline mismatch')
        if ok: d.run('shot_trace_regressions',[sys.executable,'-u','-B',PORT/'run_wp20_trace.py'],PORT,120)
        else: d.skip('shot_trace_regressions','Baseline mismatch')
        if ok: d.run('profile_library_regressions',[sys.executable,'-u','-B',PORT/'run_wp21_profiles.py'],PORT,180)
        else: d.skip('profile_library_regressions','Baseline mismatch')
        if ok: d.run('profile_journal_regressions',[sys.executable,'-u','-B',PORT/'run_wp22_journal.py'],PORT,180)
        else: d.skip('profile_journal_regressions','Baseline mismatch')
        if ok: d.run('profile_selection_regressions',[sys.executable,'-u','-B',PORT/'run_wp23_selection.py'],PORT,180)
        else: d.skip('profile_selection_regressions','Baseline mismatch')
        if ok: d.run('native_json_regressions',[sys.executable,'-u','-B',PORT/'run_wp24_native_json.py'],PORT,180)
        else: d.skip('native_json_regressions','Baseline mismatch')
        if ok: d.run('gen3_wire_preview_regressions',[sys.executable,'-u','-B',PORT/'run_wp25_gen3_preview.py'],PORT,180)
        else: d.skip('gen3_wire_preview_regressions','Baseline mismatch')
        if ok: d.run('compat_editor_regressions',[sys.executable,'-u','-B',PORT/'run_wp26_compat_editor.py'],PORT,180)
        else: d.skip('compat_editor_regressions','Baseline mismatch')
        if ok: d.run('profile_api_regressions',[sys.executable,'-u','-B',PORT/'run_wp27_profile_api.py'],PORT,420)
        else: d.skip('profile_api_regressions','Baseline mismatch')
        if ok: d.run('web_session_regressions',[sys.executable,'-u','-B',PORT/'run_wp28_web_session.py'],PORT,180)
        else: d.skip('web_session_regressions','Baseline mismatch')
        if ok: d.run('web_password_regressions',[sys.executable,'-u','-B',PORT/'run_wp29_web_password.py'],PORT,300)
        else: d.skip('web_password_regressions','Baseline mismatch')
        if ok: d.run('web_connection_regressions',[sys.executable,'-u','-B',PORT/'run_wp30_web_connection.py'],PORT,360)
        else: d.skip('web_connection_regressions','Baseline mismatch')
        if ok: d.run('https_lifecycle_regressions',[sys.executable,'-u','-B',PORT/'run_wp31_https.py'],PORT,300)
        else: d.skip('https_lifecycle_regressions','Baseline mismatch')
        if ok: d.run('station_owner_regressions',[sys.executable,'-u','-B',PORT/'run_wp32_station.py'],PORT,120)
        else: d.skip('station_owner_regressions','Baseline mismatch')
        if ok: d.run('monitor_api_regressions',[sys.executable,'-u','-B',PORT/'run_wp33_monitor.py'],PORT,180)
        else: d.skip('monitor_api_regressions','Baseline mismatch')
        if ok: d.run('dashboard_regressions',[sys.executable,'-u','-B',PORT/'run_wp34_dashboard.py'],PORT,180)
        else: d.skip('dashboard_regressions','Baseline mismatch')
        if ok: d.run('browser_profile_regressions',[sys.executable,'-u','-B',PORT/'run_wp35_browser_profiles.py'],PORT,60)
        else: d.skip('browser_profile_regressions','Baseline mismatch')
        if ok: d.run('community_preview_regressions',[sys.executable,'-u','-B',PORT/'run_wp36_community_preview.py'],PORT,240)
        else: d.skip('community_preview_regressions','Baseline mismatch')
        if ok: d.run('local_enrollment_regressions',[sys.executable,'-u','-B',PORT/'run_wp37_enrollment.py'],PORT,300)
        else: d.skip('local_enrollment_regressions','Baseline mismatch')
        if ok: d.run('profile_temperature_regressions',[sys.executable,'-u','-B',PORT/'run_wp38_temperature.py'],PORT,180)
        else: d.skip('profile_temperature_regressions','Baseline mismatch')
        if ok: d.run('machine_settings_regressions',[sys.executable,'-u','-B',PORT/'run_wp39_settings.py'],PORT,360)
        else: d.skip('machine_settings_regressions','Baseline mismatch')
        if ok: d.run('persistence_owner_regressions',[sys.executable,'-u','-B',PORT/'run_wp40_persistence.py'],PORT,120)
        else: d.skip('persistence_owner_regressions','Baseline mismatch')
        if ok: d.run('calibration_evidence_regressions',[sys.executable,'-u','-B',PORT/'run_wp41_calibration.py'],PORT,120)
        else: d.skip('calibration_evidence_regressions','Baseline mismatch')
        if ok: d.run('delivery_calibration_regressions',[sys.executable,'-u','-B',PORT/'run_wp42_delivery.py'],PORT,120)
        else: d.skip('delivery_calibration_regressions','Baseline mismatch')
        if ok: d.run('pump_wizard_evidence_regressions',[sys.executable,'-u','-B',PORT/'run_wp43_wizard_evidence.py'],PORT,120)
        else: d.skip('pump_wizard_evidence_regressions','Baseline mismatch')
        if ok: d.run('pump_wizard_sequence_regressions',[sys.executable,'-u','-B',PORT/'run_wp44_wizard_sequence.py'],PORT,120)
        else: d.skip('pump_wizard_sequence_regressions','Baseline mismatch')
        if ok: d.run('resource_efficiency_regressions',[sys.executable,'-u','-B',PORT/'run_wp45_efficiency.py'],PORT,240)
        else: d.skip('resource_efficiency_regressions','Baseline mismatch')
        if ok: d.run('response_budget_regressions',[sys.executable,'-u','-B',PORT/'run_wp46_response_budget.py'],PORT,180)
        else: d.skip('response_budget_regressions','Baseline mismatch')
        if ok: d.run('wizard_service_regressions',[sys.executable,'-u','-B',PORT/'run_wp47_wizard_service.py'],PORT,180)
        else: d.skip('wizard_service_regressions','Baseline mismatch')
        if ok: d.run('wizard_capture_regressions',[sys.executable,'-u','-B',PORT/'run_wp48_wizard_capture.py'],PORT,180)
        else: d.skip('wizard_capture_regressions','Baseline mismatch')
        if ok: d.run('calibration_adaptive_regressions',[sys.executable,'-u','-B',PORT/'run_wp49_consolidated.py'],PORT,240)
        else: d.skip('calibration_adaptive_regressions','Baseline mismatch')
        if ok: d.run('adaptive_guide_regressions',[sys.executable,'-u','-B',PORT/'run_wp50_adaptive_guide.py'],PORT,240)
        else: d.skip('adaptive_guide_regressions','Baseline mismatch')
        if ok: d.run('runtime_provenance_efficiency_regressions',[sys.executable,'-u','-B',PORT/'run_wp51_runtime_efficiency.py'],PORT,910)
        else: d.skip('runtime_provenance_efficiency_regressions','Baseline mismatch')
        if ok: d.run('runtime_integration_regressions',[sys.executable,'-u','-B',PORT/'run_wp52_runtime_integration.py'],PORT,240)
        else: d.skip('runtime_integration_regressions','Baseline mismatch')
        if ok: d.run('passive_bench_composition',[sys.executable,'-B',HERE/'inspect_passive_bench.py','--root',PORT/'passive_bench'],HERE,30)
        else: d.skip('passive_bench_composition','Baseline mismatch')
        if ok: d.run('runtime_bench_dependencies',[sys.executable,'-B',HERE/'check_runtime_bench_dependencies.py'],HERE,30)
        else: d.skip('runtime_bench_dependencies','Baseline mismatch')
        if ok: d.run('runtime_bench_composition',[sys.executable,'-B',HERE/'inspect_runtime_bench.py','--root',PORT/'runtime_bench'],HERE,30)
        else: d.skip('runtime_bench_composition','Baseline mismatch')
        if ok: d.run('runtime_bench_regressions',[sys.executable,'-u','-B',PORT/'run_wp54_runtime_bench.py'],PORT,690)
        else: d.skip('runtime_bench_regressions','Baseline mismatch')
        if a.release_bundle is not None:
            if ok: d.run('runtime_packager_regressions',[sys.executable,'-B',DEV.parent/'.github/scripts/test_package_runtime_bench.py','--root',PORT/'runtime_bench','--inspector',HERE/'inspect_runtime_bench.py'],HERE,90)
            else: d.skip('runtime_packager_regressions','Baseline mismatch')
        d.run('partition_budget_regressions',[sys.executable,'-u','-B',HERE/'test_partition_budget.py'],HERE,60)
        with tempfile.TemporaryDirectory(prefix='gaggia-diagnostics-') as tmp:
            tmp=Path(tmp); exe=tmp/'scenarios'
            built=d.run('scenario_compile',['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',HERE/'test_scenarios.cpp','-o',exe],HERE,120)
            if built: d.run('scenario_run',[exe],HERE,120)
            else: d.skip('scenario_run','Scenario compile failed')
            if a.target and all(step['status']=='PASS' for step in d.steps):
                # Fail closed before spending runner minutes on SDK downloads
                # and builds if any mandatory host/preflight evidence failed.
                # The successful 71-stage path is unchanged.
                # Separate isolated environment. No serial device, upload target,
                # release credentials or production platformio.ini involved.
                env=os.environ.copy(); env['PLATFORMIO_CORE_DIR']=str(tmp/'pio-core'); env['PLATFORMIO_SETTING_ENABLE_TELEMETRY']='no'; env['PIP_DISABLE_PIP_VERSION_CHECK']='1'
                venv=tmp/'venv'; py=venv/'bin/python'; pio=venv/'bin/pio'
                ready=d.run('sdk_venv',[sys.executable,'-m','venv',venv],HERE,60,env)
                installed=ready and d.run('sdk_install',[py,'-m','pip','install','platformio==6.1.18'],HERE,360,env)
                if not ready: d.skip('sdk_install','Virtual environment failed')
                if installed:
                    d.run('sdk_version',[pio,'--version'],HERE,30,env)
                    d.run('sdk_python_packages',[py,'-m','pip','freeze'],HERE,30,env)
                    # Build in a disposable copy retaining original relative includes.
                    import shutil
                    staged=tmp/'esp32-dev'; shutil.copytree(DEV,staged,ignore=shutil.ignore_patterns('.pio','__pycache__','.git'))
                    probe=staged/'tools/esp32_port/sdk_probe'; e='esp32-wroom-sdk-probe'
                    nm=tmp/'pio-core/packages/toolchain-xtensa-esp32/bin/xtensa-esp32-elf-nm'
                    built=d.run('sdk_compile',[py,'-B',HERE/'compile_sdk_targets.py','--pio',pio,'--probe',probe,'--nm',nm,'--out',out],HERE,3000,env)
                    d.run('sdk_packages',[pio,'pkg','list','-d',probe,'-e',e],HERE,60,env)
                    outputs=[]
                    for ext in ('elf','bin'):
                        f=probe/PRIMARY_OUTPUT/('firmware.'+ext)
                        if f.is_file() and f.stat().st_size: outputs.append({'file':f.name,'bytes':f.stat().st_size,'sha256':sha(f)})
                    (out/'sdk-output-hashes.json').write_text(json.dumps(outputs,indent=2)+'\n')
                    d.record('sdk_outputs',built and len(outputs)==2,'Compile-only artifacts checked; binaries deliberately not included' if built and len(outputs)==2 else 'Primary build outputs missing or compilation failed; see sdk_compile.txt')
                    elf=probe/PRIMARY_OUTPUT/'firmware.elf'
                    if built and elf.is_file():
                        sym_ok=d.run('sdk_link_symbols',[nm,'--defined-only',elf],HERE,30,env)
                        anchors={'gaggia_target_link_check','gaggia_shadow_link_check','gaggia_inputs_link_check','gaggia_session_link_check','gaggia_workers_link_check','gaggia_flow_link_check','gaggia_brew_link_check','gaggia_transaction_link_check','gaggia_profile_link_check','gaggia_thermal_link_check','gaggia_machine_link_check','gaggia_popup_link_check','gaggia_runtime_link_check','gaggia_tasks_link_check','gaggia_trace_link_check','gaggia_library_link_check','gaggia_storage_link_check','gaggia_selection_link_check','gaggia_native_json_link_check','gaggia_gen3_preview_link_check','gaggia_gen3_compatibility_link_check','gaggia_profile_editor_link_check','gaggia_profile_api_link_check','gaggia_web_session_link_check','gaggia_password_link_check','gaggia_http_frame_link_check','gaggia_web_connection_link_check','gaggia_tls_io_link_check','gaggia_https_listener_link_check','gaggia_station_owner_link_check','gaggia_local_enrollment_link_check','gaggia_calibration_link_check','gaggia_delivery_calibration_link_check','gaggia_pump_wizard_evidence_link_check','gaggia_wizard_sequence_link_check','gaggia_wizard_service_link_check','gaggia_wizard_review_link_check','gaggia_wizard_capture_link_check','gaggia_calibration_lifecycle_link_check','gaggia_adaptive_profile_preview_link_check','gaggia_wizard_ui_link_check','gaggia_adaptive_runtime_link_check','gaggia_wizard_runtime_link_check','gaggia_task_health_link_check','gaggia_peripheral_startup_compile_check','gaggia_peripheral_poll_compile_check'}
                        present={line.split()[-1] for line in (out/'sdk_link_symbols.txt').read_text().splitlines() if line.split()} if sym_ok else set()
                        missing=anchors-present
                        d.record('sdk_link_anchor',sym_ok and not missing,'Missing: '+', '.join(sorted(missing)) if missing else f'All {len(anchors)} target entry points retained in ELF; never executed')
                        d.run('sdk_partition_budget',[sys.executable,'-B',HERE/'inspect_partition_budget.py','--csv',probe/'partitions_gaggia_4mb.csv','--partitions',elf.with_name('partitions.bin'),'--firmware',elf.with_name('firmware.bin'),'--compile-log',out/'sdk_compile.txt','--elf',elf,'--nm',nm,'--out',out/'sdk-partition-budget.json'],HERE,90,env)
                        objdump=nm.with_name('xtensa-esp32-elf-objdump')
                        d.run('sdk_isr_inventory',[sys.executable,'-B',HERE/'inspect_isr_elf.py',objdump,elf,'--require-project-iram','--evidence-dir',out],HERE,120,env)
                    else:
                        d.skip('sdk_partition_budget','No successful target build')
                        d.skip('sdk_isr_inventory','No successful target build')
                        d.skip('sdk_link_symbols','No successful target build')
                        d.skip('sdk_link_anchor','No successful target build')
                    bench=staged/'tools/esp32_port/passive_bench'; passive_env='esp32-wroom-passive-bench'
                    passive_built=d.run('sdk_passive_compile',[pio,'run','-d',bench,'-e',passive_env],HERE,600,env)
                    if passive_built:
                        passive_elf=bench/'.pio/build'/passive_env/'firmware.elf'
                        d.run('sdk_passive_symbols',[sys.executable,'-B',HERE/'inspect_passive_bench.py','--root',bench,'--elf',passive_elf,'--bin',passive_elf.with_name('firmware.bin'),'--nm',nm,'--out',out/'sdk-passive-bench.json'],HERE,60,env)
                    else: d.skip('sdk_passive_symbols','No successful standalone bench build')
                    runtime=staged/'tools/esp32_port/runtime_bench'; runtime_env='esp32-wroom-runtime-bench'
                    runtime_built=d.run('sdk_runtime_compile',[pio,'run','-d',runtime,'-e',runtime_env],HERE,600,env)
                    if runtime_built:
                        runtime_elf=runtime/'.pio/build'/runtime_env/'firmware.elf'
                        d.run('sdk_runtime_symbols',[sys.executable,'-B',HERE/'inspect_runtime_bench.py','--root',runtime,'--elf',runtime_elf,'--bin',runtime_elf.with_name('firmware.bin'),'--nm',nm,'--out',out/'sdk-runtime-bench.json'],HERE,60,env)
                    else: d.skip('sdk_runtime_symbols','No successful runtime bench build')
                    if a.release_bundle is not None:
                        # Package the exact inspected runtime build, never a second compilation.
                        # Every preceding diagnostic (including supplementary ones) must pass.
                        if all(step['status']=='PASS' for step in d.steps):
                            dump=out/'sdk_runtime_envdump.txt'
                            dumped=d.run('sdk_runtime_envdump',[pio,'run','-d',runtime,'-e',runtime_env,'-t','envdump'],HERE,120,env)
                            if dumped:
                                d.run('sdk_runtime_package',[py,'-B',DEV.parent/'.github/scripts/package_inspected_runtime.py','--root',runtime,'--inspector',HERE/'inspect_runtime_bench.py','--envdump',dump,'--core',tmp/'pio-core','--report',out/'sdk-runtime-bench.json','--out',a.release_bundle],HERE,120,env)
                            else: d.skip('sdk_runtime_package','Resolved environment unavailable')
                        else:
                            d.skip('sdk_runtime_envdump','Earlier mandatory diagnostic failed')
                            d.skip('sdk_runtime_package','Earlier mandatory diagnostic failed')
                    if a.web_candidate is not None and all(step['status']=='PASS' for step in d.steps):
                        from build_isolated_web import build as build_web
                        build_web(staged/'tools/esp32_port',pio,tmp/'pio-core',nm,a.web_candidate,out,env)
                else:
                    for n in ('sdk_version','sdk_python_packages','sdk_compile','sdk_packages','sdk_outputs','sdk_link_symbols','sdk_link_anchor','sdk_isr_inventory','sdk_partition_budget','sdk_passive_compile','sdk_passive_symbols','sdk_runtime_compile','sdk_runtime_symbols'): d.skip(n,'PlatformIO setup failed')
            else:
                reason='Earlier host/preflight diagnostic failed; SDK intentionally not installed' if a.target else 'Host-only mode requested; no SDK installed'
                for name in ('sdk_compile','sdk_passive_compile','sdk_passive_symbols','sdk_runtime_compile','sdk_runtime_symbols'):
                    d.skip(name,reason)
                if a.target:
                    for name in ('sdk_venv','sdk_install','sdk_version','sdk_python_packages','sdk_packages','sdk_outputs','sdk_link_symbols','sdk_link_anchor','sdk_isr_inventory','sdk_partition_budget'):
                        d.skip(name,reason)
                    if a.release_bundle is not None:
                        d.skip('sdk_runtime_envdump',reason)
                        d.skip('sdk_runtime_package',reason)
    except Exception:
        (out/'runner-error.txt').write_text(traceback.format_exc())
        d.record('runner_error',False,'See runner-error.txt')
    ok=d.finish(a.target,a.release_bundle is not None)
    with zipfile.ZipFile(archive,'x',compression=zipfile.ZIP_DEFLATED) as z:
        for f in sorted(out.iterdir()):
            if f.is_file(): z.write(f,f.name)
    print(f'Diagnostic archive: {archive}',flush=True)
    return 0 if ok else 1

if __name__=='__main__': sys.exit(main())
