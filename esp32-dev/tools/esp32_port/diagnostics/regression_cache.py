"""Exact-input reuse of passing host-only regression evidence on trusted CI.
No fallback keys; no SDK, security, packaging, or runtime group reuse.
"""
import hashlib, json, os, pathlib, platform, re, shutil, subprocess, sys

ALLOW = frozenset('''host_regressions legacy_behavior_regressions machine_integration runtime_display_regressions adaptive_pressure_regressions timing_placement_regressions task_launch_regressions live_display_regressions shot_trace_regressions profile_library_regressions profile_journal_regressions profile_selection_regressions native_json_regressions gen3_wire_preview_regressions compat_editor_regressions profile_temperature_regressions machine_settings_regressions persistence_owner_regressions calibration_evidence_regressions delivery_calibration_regressions pump_wizard_evidence_regressions pump_wizard_sequence_regressions resource_efficiency_regressions response_budget_regressions wizard_service_regressions wizard_capture_regressions calibration_adaptive_regressions adaptive_guide_regressions runtime_provenance_efficiency_regressions runtime_integration_regressions'''.split())
PORT='esp32-dev/tools/esp32_port/'
# The listed host groups do not use the isolated bench, its tests, or its runner.
# All other actual source bytes, including tests, shared headers, legacy sources,
# workflow code and build configuration, are inputs. No guessed include closure.
EXCLUDE_PREFIX=(PORT+'runtime_bench/',PORT+'runtime_bench_tests/')
EXCLUDE_EXACT={PORT+'run_wp54_runtime_bench.py',PORT+'diagnostics/inspect_runtime_bench.py',PORT+'diagnostics/check_runtime_bench_dependencies.py'} | {'.github/scripts/'+n for n in ('wp54-development-sha256.txt','package_runtime_bench.py','package_inspected_runtime.py','test_package_runtime_bench.py','verify_runtime_release.py','test_verify_runtime_release.py')} 

def sha(data): return hashlib.sha256(data).hexdigest()
def valid_origin(x):
    return isinstance(x,dict) and x.get('repository')=='drinnird/Gaggia' and x.get('branch')=='refs/heads/esp32-firmware' and all(isinstance(x.get(k),str) and re.fullmatch(p,x[k]) for k,p in [('commit','[0-9a-f]{40}'),('run','[0-9]{1,20}'),('attempt','[0-9]{1,10}')])
def origin():
    return dict(repository=os.getenv('GITHUB_REPOSITORY'),branch=os.getenv('GITHUB_REF'),commit=os.getenv('GITHUB_SHA'),run=os.getenv('GITHUB_RUN_ID'),attempt=os.getenv('GITHUB_RUN_ATTEMPT'))
def eligible():
    return os.getenv('GITHUB_ACTIONS')=='true' and os.getenv('GITHUB_EVENT_NAME') in ('push','workflow_dispatch') and valid_origin(origin()) and bool(os.getenv('ImageVersion'))
def source_key(root):
    h=hashlib.sha256()
    for p in sorted(root.rglob('*')):
        n=p.relative_to(root).as_posix()
        if '.git' in p.relative_to(root).parts or '__pycache__' in p.relative_to(root).parts or n in EXCLUDE_EXACT or n.startswith(EXCLUDE_PREFIX):continue
        if p.is_symlink():raise ValueError('Untracked input symlink: '+n)
        if p.is_file():h.update(json.dumps([n,sha(p.read_bytes())],separators=(',',':')).encode()+b'\n')
    return h.hexdigest()
def fingerprint(root):
    # Exact hosted-image revision, package inventory, compiler, Python and
    # relevant environment; no reuse on an unidentified runner.
    env={k:os.environ.get(k,'') for k in ('ImageOS','ImageVersion','RUNNER_OS','RUNNER_ARCH','PATH','LANG','LC_ALL','TZ','CC','CXX','CFLAGS','CXXFLAGS','CPPFLAGS','LDFLAGS','CPATH','CPLUS_INCLUDE_PATH','LIBRARY_PATH','LD_LIBRARY_PATH','ASAN_OPTIONS','UBSAN_OPTIONS','PYTHONPATH','PYTHONHOME')}
    commands=[['g++','-v'],['gcc','-v'],['git','--version'],['dpkg-query','-W'],[sys.executable,'-m','pip','freeze']]
    tools={c[0]:sha(subprocess.check_output(c,stderr=subprocess.STDOUT,timeout=30)) for c in commands}
    for name in ('g++','gcc','git'):
        tools[name+'-binary']=sha(pathlib.Path(shutil.which(name)).read_bytes())
    tools['python-binary']=sha(pathlib.Path(sys.executable).read_bytes())
    return sha(json.dumps(dict(version=1,source=source_key(root),env=env,tools=tools,python=sys.version,arch=platform.machine(),groups=sorted(ALLOW)),sort_keys=True).encode())

class Evidence:
    def __init__(self, root, directory, out, force=False):
        self.directory=directory;self.out=out;self.key=None;self.old={};self.new={};self.force=force
        if directory is None or not eligible():return
        try:self.key=fingerprint(root)
        except (OSError,ValueError,subprocess.SubprocessError):return
        expected=os.getenv('GAGGIA_CACHE_KEY')
        if expected and expected!='gaggia-host-regression-v1-'+self.key:
            self.key=None;return
        if force:return
        try:
            obj=json.loads((directory/'evidence.json').read_text())
            if obj['key']!=self.key or set(obj['records'])!=ALLOW:raise ValueError('wrong key/groups')
            for name,r in obj['records'].items():
                log=r['log'];o=r['origin']
                if not valid_origin(o) or r['status']!='PASS' or not isinstance(log,str) or sha(log.encode())!=r['log_sha256'] or not log.startswith('Command: ') or not isinstance(r['command'],list) or not all(isinstance(x,str) for x in r['command']):raise ValueError('invalid record')
            self.old=obj['records']
        except (OSError,ValueError,KeyError,TypeError,AttributeError):self.old={}
    def reuse(self,name,command):
        if name not in self.old:return None
        r=self.old[name]
        if r['command']!=[str(c) for c in command]:return None
        (self.out/(name+'.txt')).write_bytes(r['log'].encode())
        self.new[name]=r
        return dict(name=name,status='PASS',exit_code=0,seconds=0,log=name+'.txt',execution='REUSED_VERIFIED',cache_key=self.key,origin=r['origin'],log_sha256=r['log_sha256'])
    def capture(self,name,command,step):
        if self.key and name in ALLOW and step['status']=='PASS':
            try:log=(self.out/step['log']).read_bytes().decode('utf-8')
            except (OSError,UnicodeError):return
            self.new[name]=dict(status='PASS',command=[str(c) for c in command],origin=origin(),log=log,log_sha256=sha(log.encode()))
    def finish(self,steps,ok):
        reused=[dict(name=s['name'],origin=s['origin'],log_sha256=s['log_sha256']) for s in steps if s.get('execution')=='REUSED_VERIFIED']
        report=dict(schema=1,key=self.key,force_full=self.force,reused=reused,fresh_count=sum(s.get('execution')!='REUSED_VERIFIED' for s in steps))
        (self.out/'regression-cache-evidence.json').write_text(json.dumps(report,indent=2)+'\n')
        if ok and self.key and set(self.new)==ALLOW:
            try:
                self.directory.mkdir(parents=True,exist_ok=True)
                (self.directory/'evidence.json').write_text(json.dumps(dict(key=self.key,records=self.new),sort_keys=True)+'\n')
            except OSError as exc:print('Cache save unavailable; fresh verification remains valid:',exc)
        return report

if __name__=='__main__':
    if eligible():
        try:print(fingerprint(pathlib.Path(sys.argv[1]).resolve()))
        except (OSError,ValueError,subprocess.SubprocessError):pass
