#!/usr/bin/env python3
"""Hosted browser -> loopback TLS -> native C++ regression; no device access."""
import http.client
import json
import os
import pathlib
import shutil
import socketserver
import ssl
import subprocess
import tempfile
import threading
from playwright.sync_api import sync_playwright, expect

HERE = pathlib.Path(__file__).resolve().parent
PASSWORD = 'My espresso passphrase 2026!'  # Host fixture only.

class Native:
    def __init__(self, exe, authority, storage):
        self.args = [str(exe), authority, str(storage)]
        self.lock = threading.Lock()
        self.start()
    def start(self):
        self.proc = subprocess.Popen(self.args, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    def _exchange(self, message):
        self.proc.stdin.write(message)
        self.proc.stdin.flush()
        line = self.proc.stdout.readline()
        assert line and line.strip().isdigit(), 'Native fixture stopped or invalid reply'
        size = int(line)
        assert 0 < size <= 1024 * 1024, f'Native fixture response exceeds 1 MiB: {size}'  # host-only transport, includes full identity dashboard
        reply = self.proc.stdout.read(size)
        assert len(reply) == size
        return reply
    def exchange(self, req):
        with self.lock:
            return self._exchange(str(len(req)).encode()+b'\n'+req)
    def local(self, command):
        with self.lock:
            return self._exchange(command+b'\n')
    def close(self):
        self.proc.stdin.close()
        # Close the read end before waiting: an abandoned reply must not
        # leave the child blocked writing to a full pipe.
        self.proc.stdout.close()
        try:
            assert self.proc.wait(timeout=20) == 0
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait(timeout=5)
            raise
    def reboot(self):
        with self.lock:
            self.close()
            self.start()

class Relay(socketserver.BaseRequestHandler):
    def handle(self):
        try:
            self.request.settimeout(10)
            with self.server.tls.wrap_socket(self.request, server_side=True) as conn:
                wire = bytearray()
                while b'\r\n\r\n' not in wire:
                    fragment = conn.recv(1024)
                    if not fragment: return
                    wire.extend(fragment)
                    if len(wire) >= 4096 and b'\r\n\r\n' not in wire: return
                head, _, body = wire.partition(b'\r\n\r\n')
                lengths = [x.partition(b':')[2].strip() for x in head.split(b'\r\n')[1:] if x.partition(b':')[0].lower() == b'content-length']
                length = int(lengths[0]) if len(lengths)==1 and lengths[0].isdigit() and len(lengths[0])<=6 else 0
                if length <= 16384:
                    while len(body) < length:
                        fragment = conn.recv(min(1024,length-len(body)))
                        if not fragment: return
                        body.extend(fragment)
                raw = bytes(head+b'\r\n\r\n'+body)
                reply = self.server.native.exchange(raw)
                conn.sendall(reply)
        except OSError:
            return
        except Exception as error:
            self.server.errors.append(repr(error))

class Server(socketserver.ThreadingTCPServer):
    daemon_threads = True

def run(exe, directory):
    cert=directory/'cert.pem'; key=directory/'key.pem'; store=directory/'storage'; store.mkdir()
    subprocess.run(['openssl','req','-x509','-newkey','ec','-pkeyopt','ec_paramgen_curve:P-256','-nodes','-days','1','-subj','/CN=localhost','-addext','subjectAltName=DNS:localhost,IP:127.0.0.1','-keyout',str(key),'-out',str(cert)],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    with Server(('127.0.0.1',0),Relay) as server:
        server.errors=[]; server.tls=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); server.tls.minimum_version=ssl.TLSVersion.TLSv1_2; server.tls.load_cert_chain(cert,key)
        authority=f'127.0.0.1:{server.server_address[1]}'; origin='https://'+authority
        server.native=Native(exe,authority,store)
        thread=threading.Thread(target=server.serve_forever,daemon=True); thread.start()
        try:
            client_context=ssl.create_default_context(cafile=str(cert))
            def request(method,path,body=None,headers=None):
                conn=http.client.HTTPSConnection('127.0.0.1',server.server_address[1],context=client_context,timeout=30)
                try:
                    conn.request(method,path,body=body,headers=headers or {})
                    r=conn.getresponse(); return r.status,r.read()
                finally: conn.close()
            # Exercise the complete identity response over the TLS relay,
            # independently of browser navigation or compression support.
            asset_source=(HERE.parent/'target/IsolatedDashboardAsset.h').read_bytes()
            expected_asset=asset_source.split(b'R"GAGGIAHTML(',1)[1].split(b')GAGGIAHTML"',1)[0]
            code,asset=request('GET','/',headers={'Accept-Encoding':'identity'})
            assert code==200 and asset==expected_asset, 'Incomplete or mismatched dashboard response'
            print(f'Native HTTPS identity dashboard: {len(asset)} bytes, exact asset verified.',flush=True)
            assert request('GET','/api/v1/catalog')[0]==401
            assert request('GET','/',headers={'Host':'other.local'})[0]==403
            assert request('POST','/api/v1/login',PASSWORD,{'Origin':'https://other.local','Content-Type':'application/octet-stream'})[0]==403
            with sync_playwright() as p:
                chrome=os.environ.get('CHROMIUM_PATH') or shutil.which('chromium') or shutil.which('google-chrome')
                browser=p.chromium.launch(executable_path=chrome,headless=True,args=['--no-sandbox','--disable-dev-shm-usage'])
                context=browser.new_context(ignore_https_errors=True)
                external=[]; errors=[]; responses=[]
                def route_request(route):
                    if route.request.url.startswith(origin+'/') and os.environ.get('GAGGIA_NATIVE_DIRECT')=='1': route.continue_()
                    else: external.append(route.request.url); route.abort()
                context.route('**/*',route_request)
                page=context.new_page(); page.on('pageerror',lambda e: errors.append(str(e))); page.on('response',lambda r: responses.append((r.url,r.status)))
                dialogs=[]; decline=[False]
                def dialog(d):
                    dialogs.append(d.message)
                    if decline[0]: d.dismiss()
                    else: d.accept()
                page.on('dialog',dialog)
                if os.environ.get('GAGGIA_NATIVE_DIRECT')=='1':
                    page.goto(origin+'/')
                else:
                    # The sandbox denies browser navigation to loopback, even
                    # with interception. Execute the exact asset via set_content
                    # and bridge fetch to a CA-verified Python HTTPS client.
                    def native_fetch(source,path,method,headers,body):
                        assert path.startswith('/api/v1/')
                        if method!='GET': headers['Origin']=origin
                        code,data=request(method,path,bytes(body) if body is not None else None,headers)
                        responses.append((origin+path,code))
                        return {'status':code,'body':data.decode('utf-8')}
                    page.expose_binding('nativeFetch',native_fetch)
                    page.evaluate("""() => {window.fetch=async(path,o)=>{let body=o.body===undefined?null:Array.from(typeof o.body==='string'?new TextEncoder().encode(o.body):o.body);const r=await nativeFetch(path,o.method||'GET',o.headers||{},body);return new Response(r.status===204?null:r.body,{status:r.status});}}""")
                    code,asset=request('GET','/');assert code==200
                    page.set_content(asset.decode('utf-8'))
                expect(page.get_by_role('heading',name='USB-ONLY SYNTHETIC WEB TEST')).to_be_visible()
                def click(name):
                    if name in ('New profile','Edit','Use profile','Export profile','Delete','Refresh','Import profile','Sync online profiles','Adaptive template'): page.locator('[data-profile-pane="library"]').click()
                    elif name in ('Sync online profiles','Open online profile','Inspect factory source','Unload profile','Re-inspect source edits','Import profile','Adaptive template'): page.locator('[data-profile-pane="editor"]').click()
                    elif name in ('Check availability','Load for next shot','Open RAM draft','Save loaded profile','Clear temporary profile'): page.locator('[data-profile-pane="editor"]').click()
                    elif name in ('Discard draft','Save profile','Save as copy','Export profile draft','Open full phase editor'): page.locator('[data-profile-pane="editor"]').click()
                    (page.locator('#recipes [data-profile-id]:not([data-profile-id^="21474836"])').get_by_role('button',name=name,exact=True) if name=='Export profile' else page.get_by_role('button',name=name,exact=True)).click()
                def login():
                    page.locator('#password').fill(PASSWORD);click('Sign in');expect(page.locator('#logout')).to_be_visible(timeout=45000)
                page.locator('#password').fill('wrong');click('Sign in');expect(page.locator('#status')).to_contain_text('Sign-in failed',timeout=45000)
                login();expect(page.locator('#pressure')).to_have_text('8.5',timeout=15000);expect(page.locator('#shot')).to_contain_text('samples',timeout=15000);expect(page.locator('#shotCursor')).to_be_enabled(timeout=15000);expect(page.locator('#traceValue0')).not_to_have_text('—');expect(page.locator('#traceValue4')).not_to_have_text('—');expect(page.locator('#traceValue6')).not_to_have_text('—');page.locator('#traceSeries4').check();page.locator('#live').click();click('Separate graphs');expect(page.locator('#charts')).to_be_visible();click('Combined');expect(page.locator('#traceSeries4')).to_be_checked()
                click('Profiles');expect(page.locator('#catalogState')).to_contain_text('0 of 8 custom profiles saved',timeout=15000);expect(page.locator('#catalogDurability')).to_contain_text('Profile storage:',timeout=15000);expect(page.locator('#catalogDurability')).not_to_have_text('Profile storage: not yet checked.',timeout=15000)
                page.locator('[data-profile-pane="editor"]').click();page.locator('#communityFile').set_input_files(str(HERE.parent/'profile_security/factory_sources/londinium.json'));expect(page.locator('#communityStatus')).to_contain_text('Inspected londinium.json',timeout=15000);expect(page.locator('#communityReport')).to_contain_text('Preview only');click('Unload profile')
                click('New profile');page.get_by_label('Profile name',exact=True).fill('Native integration');page.get_by_label('End target (bar)',exact=True).fill('9');page.get_by_label('Phase duration (s)',exact=True).fill('30');click('Save profile');expect(page.locator('#catalogState')).to_contain_text('1 of 8 custom profiles saved',timeout=15000)
                click('Check availability');expect(page.locator('#ramDraftStatus')).to_contain_text('No RAM draft',timeout=15000)
                click('Edit');expect(page.get_by_label('Profile name',exact=True)).to_have_value('Native integration',timeout=15000)
                page.get_by_label('Profile name',exact=True).fill('Temporary native test');click('Load for next shot');expect(page.locator('#ramDraftStatus')).to_contain_text('Uploaded enabled native stages',timeout=15000);expect(page.locator('#catalogState')).to_contain_text('1 of 8 custom profiles saved')
                click('Discard draft');click('Open RAM draft');expect(page.get_by_label('Profile name',exact=True)).to_have_value('Temporary native test',timeout=15000)
                click('Save loaded profile');expect(page.locator('#ramDraftStatus')).to_contain_text('Not a durable-storage receipt',timeout=15000);expect(page.locator('#catalogState')).to_contain_text('2 of 8 custom profiles saved',timeout=15000)
                page.locator('[data-profile-pane="library"]').click();page.get_by_role('button',name='Delete',exact=True).last.click();expect(page.locator('#catalogState')).to_contain_text('1 of 8 custom profiles saved',timeout=15000)
                click('Clear temporary profile');expect(page.locator('#ramDraftStatus')).to_contain_text('No RAM draft',timeout=15000);click('Discard draft')
                click('Edit');expect(page.get_by_label('Profile name',exact=True)).to_have_value('Native integration',timeout=15000);page.get_by_label('Profile name',exact=True).fill('Native integration edited');click('Save profile');expect(page.locator('#recipes')).to_contain_text('Native integration edited',timeout=15000)
                # Round-trip the native v2 phase editor through the real API.
                click('Edit');expect(page.get_by_label('Profile name',exact=True)).to_have_value('Native integration edited',timeout=15000)
                page.get_by_label('Enable Brew temperature (°C)',exact=True).check();page.get_by_label('Brew temperature (°C)',exact=True).fill('92.5')
                page.get_by_text('Advanced phase settings',exact=True).click();page.get_by_label('Enable Phase temperature (°C)',exact=True).check();page.get_by_label('Phase temperature (°C)',exact=True).fill('94')
                click('Duplicate');page.get_by_label('End target (bar)',exact=True).last.fill('7');page.get_by_label('Phase temperature (°C)',exact=True).last.fill('91')
                page.get_by_role('button',name='Move up',exact=True).last.click();click('Save profile')
                expect(page.locator('#recipes')).to_contain_text('2 phases',timeout=15000)
                with page.expect_download(timeout=15000) as event: click('Export profile')
                exported=json.loads(pathlib.Path(event.value.path()).read_text());assert exported['format']=='gaggia-native-v2' and exported['temperature_c']==92.5 and exported['phase_temperatures_c']==[91,94] and [q['target'][1] for q in exported['phases']]==[7,9]
                click('Import profile');exported['name']='Native round trip';raw=json.dumps(exported,separators=(',',':'))
                page.locator('#draftFields input[type=file]').set_input_files({'name':'native.json','mimeType':'application/json','buffer':raw.encode()})
                expect(page.locator('#profileStatus')).to_contain_text('Native file loaded');click('Save profile');expect(page.locator('#catalogState')).to_contain_text('2 of 8 custom profiles saved',timeout=15000)
                with page.expect_download(timeout=15000) as event: page.get_by_role('button',name='Export profile',exact=True).last.click()
                assert json.loads(pathlib.Path(event.value.path()).read_text())==exported
                page.locator('[data-profile-pane="library"]').click();page.get_by_role('button',name='Delete',exact=True).last.click();expect(page.locator('#catalogState')).to_contain_text('1 of 8 custom profiles saved',timeout=15000)
                click('Adaptive template');page.get_by_label('Profile name',exact=True).fill('Adaptive native test');click('Save profile');expect(page.locator('#catalogState')).to_contain_text('2 of 8 custom profiles saved',timeout=15000)
                with page.expect_download(timeout=15000) as event: page.get_by_role('button',name='Export profile',exact=True).last.click()
                adaptive=json.loads(pathlib.Path(event.value.path()).read_text());assert adaptive['format']=='gaggia-native-v3' and len(adaptive['phases'])==3 and len(adaptive['adaptive'])==8
                page.locator('[data-profile-pane="library"]').click();page.get_by_role('button',name='Delete',exact=True).last.click();expect(page.locator('#catalogState')).to_contain_text('1 of 8 custom profiles saved',timeout=15000)
                click('Edit');expect(page.get_by_label('Profile name',exact=True)).to_have_value('Native integration edited',timeout=15000);page.get_by_label('Profile name',exact=True).fill('Unsaved change')
                before_dialogs=len(dialogs)
                decline[0]=True
                try: click('Sign out')
                finally: decline[0]=False
                assert len(dialogs)==before_dialogs+1, 'Expected a fresh unsaved-work confirmation'
                assert dialogs[-1]=='Sign out and discard unsaved profile drafts or measured calibration runs? Export first to keep them.', dialogs[-1]
                expect(page.get_by_label('Profile name',exact=True)).to_have_value('Unsaved change');expect(page.locator('#logout')).to_be_visible();click('Discard draft')
                click('Use profile');expect(page.locator('#recipes .profileSelected')).to_contain_text('Selected',timeout=15000)
                page.locator('[data-profile-pane="favorites"]').click();page.get_by_label('Favorite 1',exact=True).select_option('1');expect(page.locator('#profileStatus')).to_contain_text('Favorite updated',timeout=15000);expect(page.get_by_label('Favorite 1',exact=True)).to_have_value('1',timeout=15000);expect(page.locator('#communityFile')).to_be_enabled()
                page.locator('[data-profile-pane="editor"]').click();page.locator('#communityFile').set_input_files({'name':'community.json','mimeType':'application/json','buffer':b'{"name":"Example","waterTemperature":93,"phases":[{"type":"PRESSURE","target":{"start":0,"end":9,"curve":"INSTANT"},"stopConditions":{"time":30000}}]}'})
                # Compatible imports now open directly in the native phase
                # editor. The incompatible Londinium fixture above still
                # checks screening and the read-only fallback.
                expect(page.locator('#profileStatus')).to_contain_text('Review the profile before use or saving.',timeout=15000)
                expect(page.locator('#editor')).to_be_visible();expect(page.locator('#sourceReviewCard')).to_be_hidden()
                expect(page.get_by_label('Profile name',exact=True)).to_have_value('Example');expect(page.locator('.phaseNav button')).to_have_count(1)
                expect(page.get_by_label('End target (bar)',exact=True)).to_have_value('9')
                expect(page.locator('#catalogState')).to_contain_text('1 of 8 custom profiles saved');click('Discard draft')
                page.locator('#controlPanel').click();click('Machine settings');expect(page.locator('#currentDefault')).to_contain_text('93.0',timeout=15000);page.locator('#brewDefault').fill('94.5');page.locator('#applySettings').click();expect(page.locator('#currentDefault')).to_contain_text('94.5',timeout=15000)
                page.locator('#controlPanel').click();click('Calibration');expect(page.locator('#wizardEntry')).to_be_hidden();expect(page.locator('#wizardStatus')).to_have_text('No locally authorized calibration session.',timeout=15000)
                assert server.native.local(b'S')==b'saved';assert any(store.iterdir())
                
                if page.locator('#backDashboard').is_visible(): page.locator('#backDashboard').click()
                click('Live extraction');assert server.native.local(b'R')==b'revoked';expect(page.locator('#login')).to_be_visible(timeout=15000)
                server.native.reboot();login();click('Profiles');expect(page.locator('#recipes')).to_contain_text('Native integration',timeout=15000);page.locator('[data-profile-pane="favorites"]').click();expect(page.get_by_label('Favorite 1',exact=True)).to_have_value('1',timeout=15000)
                page.locator('#controlPanel').click();click('Machine settings');expect(page.locator('#currentDefault')).to_contain_text('94.5',timeout=15000)
                expect(page.locator('#live')).to_be_hidden();expect(page.locator('#backDashboard')).to_be_visible()
                page.locator('#backDashboard').click();expect(page.locator('#catalog')).to_be_visible(timeout=15000)
                click('Profiles');click('Delete');expect(page.locator('#catalogState')).to_contain_text('0 of 8 custom profiles saved',timeout=15000)
                click('Sign out');expect(page.locator('#login')).to_be_visible(timeout=15000)
                # The faster scheduler must not hit the native per-service
                # admission limits during conversion fallback or RAM draft edits.
                community=[(url.rsplit('/',1)[-1],code) for url,code in responses if '/api/v1/community/' in url]
                assert ('convert',422) in community and ('preview',200) in community and ('convert',200) in community, community
                assert not any(code==429 for url,code in responses if '/api/v1/community/' in url or '/api/v1/draft' in url), responses
                assert not external,external;assert not errors,errors
                assert any('/api/v1/shot/1/' in url and code==200 for url,code in responses), 'No native trace page rendered'
                browser.close()
            code,raw=request('POST','/api/v1/login',PASSWORD,{'Origin':origin,'Content-Type':'application/octet-stream'});assert code==201
            creds=json.loads(raw); h={'Origin':origin,'Authorization':'Bearer '+creds['session'],'X-CSRF-Token':creds['csrf'],'Content-Type':'application/json'}
            assert request('GET','/api/v1/runtime',headers=h)[0]==200
            assert request('PUT','/api/v1/settings/1','950',{**h,'X-CSRF-Token':'0'*64})[0]==403
            assert request('POST','/api/v1/start','{}',h)[0]==404
            assert request('GET','/api/v1/calibration',headers=h)==(200,b'{"schema":1,"available":false}')
            import time
            raw=json.dumps(exported,separators=(',',':'))
            state=json.loads(request('GET','/api/v1/draft',headers=h)[1]);assert state=={'revision':0,'present':False,'persistent':False}
            assert request('PUT','/api/v1/draft/0',raw,h)[0]==200
            time.sleep(1.05)
            gen=json.loads(request('GET','/api/v1/catalog',headers=h)[1])['generation']
            code,receipt=request('POST',f'/api/v1/draft-save/1/{gen}',headers=h);assert code==201
            receipt=json.loads(receipt);assert receipt['durable'] is False
            assert server.native.local(b'S')==b'saved'
            server.native.reboot()
            code,raw_login=request('POST','/api/v1/login',PASSWORD,{'Origin':origin,'Content-Type':'application/octet-stream'});assert code==201
            creds=json.loads(raw_login);h={'Origin':origin,'Authorization':'Bearer '+creds['session'],'X-CSRF-Token':creds['csrf'],'Content-Type':'application/json'}
            assert json.loads(request('GET','/api/v1/draft',headers=h)[1])=={'revision':0,'present':False,'persistent':False}
            code,persisted=request('GET',f"/api/v1/profiles/{receipt['generation']}/{receipt['id']}/{receipt['revision']}",headers=h);assert code==200 and json.loads(persisted)==exported
            assert request('POST','/api/v1/logout',headers=h)[0]==204
            assert request('GET','/api/v1/catalog',headers=h)[0]==401
            assert not server.errors,server.errors
        finally:
            import sys
            failed = sys.exc_info()[0] is not None
            if failed and server.errors:
                print(f'Native TLS relay errors: {server.errors}', file=sys.stderr, flush=True)
            server.shutdown();thread.join(timeout=5)
            try:
                server.native.close()
            except Exception:
                if not failed: raise

if __name__=='__main__':
    with tempfile.TemporaryDirectory(prefix='gaggia-native-web-') as tmp:
        root=pathlib.Path(tmp);exe=root/'native-web'
        subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-DGAGGIA_ISOLATED_WEB_USB=1','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'native_web_fixture.cpp'),'-lcrypto','-o',str(exe)],check=True,timeout=120)
        run(exe,root)
    print('PASS: real Chromium + loopback HTTPS + native C++ authentication, telemetry and trace, profile creation/edit/deletion, v2 phase reorder and JSON round-trip, v3 adaptive export, unsaved draft logout guard, community inspection, selection/favorite, settings, calibration unavailable, local POSIX persistence/reboot, revocation, CSRF and remote-start rejection. RAM upload/readback/copy/discard, factory reference screening and journaled RAM copy surviving reboot while volatile draft is lost. Host-only; no ESP32 or physical authority.')
