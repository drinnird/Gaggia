#!/usr/bin/env python3
"""Actual generated USB browser UI against the real C++ synthetic API.
No physical IO, ESP32, external website or mocked fitter. Host-only slots.
"""
import ast, base64, hashlib, pathlib, re, shutil, subprocess, tempfile
from playwright.sync_api import sync_playwright, expect
HERE=pathlib.Path(__file__).resolve().parent
asset=(HERE.parent/'target/PasswordlessDashboardAsset.h').read_text()
html=asset.split('R"GAGGIAHTML(',1)[1].split(')GAGGIAHTML"',1)[0]
csp=re.search(r'inline constexpr char DashboardCsp\[\]="([^"]+)";',asset)[1]
tree=ast.parse((HERE/'test_profile_dom.py').read_text())
mock=next(ast.literal_eval(n.value) for n in tree.body if isinstance(n,ast.Assign) and any(isinstance(t,ast.Name) and t.id=='MOCK' for t in n.targets))
script='('+mock+')();\n'+'''const otherFetch=window.fetch;window.fetch=async(path,o)=>{
 if(!path.startsWith('/api/v1/calibration/automated'))return otherFetch(path,o);
 if(o.headers.Authorization!=='Bearer '+'a'.repeat(64)||((o.method||'GET')!=='GET'&&o.headers['X-CSRF-Token']!=='b'.repeat(64)))throw Error('missing auth');
 const r=await window.pumpRoute(o.method||'GET',path.slice('/api/v1/calibration/automated'.length),o.body||'');return new Response(r[1],{status:r[0],headers:{'Content-Type':'application/json'}});
};'''
digest=base64.b64encode(hashlib.sha256(script.encode()).digest()).decode()
html=html.replace('<head>','<head><meta http-equiv="Content-Security-Policy" content="'+csp.replace("; frame-ancestors 'none'",'').replace('; style-src'," 'sha256-"+digest+"'; style-src",1).replace("connect-src 'self' https://api.github.com","connect-src 'none'")+'">',1).replace('<script>','<script>'+script+'</script><script>',1)
with tempfile.TemporaryDirectory() as tmp:
 exe=pathlib.Path(tmp)/'api';subprocess.run(['g++','-std=c++17','-O0','-Wall','-Wextra','-Werror',str(HERE.parent/'target/test_synthetic_pump_wizard.cpp'),'-o',str(exe)],check=True)
 worker=subprocess.Popen([str(exe),'--serve'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True,bufsize=1)
 try:
  def route(method,suffix,body):
   worker.stdin.write(method+'\n'+suffix+'\n'+body+'\n');worker.stdin.flush();status=int(worker.stdout.readline());return [status,worker.stdout.readline().strip()]
  with sync_playwright() as p:
   b=p.chromium.launch(executable_path=shutil.which('chromium') or shutil.which('google-chrome'),headless=True,args=['--no-sandbox','--disable-dev-shm-usage']);page=b.new_page(viewport={'width':1320,'height':900},offline=True);page.set_default_timeout(15000);errors=[];page.on('pageerror',lambda e:errors.append(str(e)));page.on('console',lambda m:errors.append(m.text) if m.type=='error' and 'Content Security Policy' in m.text else None)
   page.expose_function('pumpRoute',route);page.set_content(html);expect(page.locator('#controlPanel')).to_be_enabled();page.locator('#controlPanel').click();page.locator('#calibration').click();expect(page.locator('#autoCalQuick')).to_be_enabled();expect(page.locator('#autoCalAdvanced')).to_be_enabled()
   page.locator('#autoCalQuick').click();expect(page.locator('#autoCalReady')).to_have_text('Prime pump');page.locator('#autoCalReady').click();expect(page.locator('#autoCalReady')).to_have_text('Dispense water');page.locator('#autoCalReady').click();expect(page.locator('#autoCalMeasure')).to_be_visible(timeout=15000);page.locator('#autoCalUnit').select_option('0');page.locator('#autoCalFill').click();page.locator('#autoCalSubmit').click();expect(page.locator('#autoCalReady')).to_have_text('Verify volume');page.locator('#autoCalReady').click();expect(page.locator('#autoCalMeasure')).to_be_visible(timeout=15000);page.locator('#autoCalFill').click();page.locator('#autoCalSubmit').click();expect(page.locator('#autoCalSave')).to_be_visible();expect(page.locator('#autoCalReports')).to_contain_text('Previous model error');page.locator('#autoCalSave').click();expect(page.locator('#autoCalInstruction')).to_contain_text('Calibration saved');expect(page.locator('#calModeAvailability')).to_contain_text('Saved test calibration')
   expect(page.locator('#autoCalVerify')).to_be_enabled();expect(page.locator('#autoCalRestore')).to_be_enabled();page.locator('#autoCalVerify').click();expect(page.locator('#autoCalHeading')).to_have_text('Verify existing calibration');expect(page.locator('#autoCalReady')).to_have_text('Prime pump');page.locator('#autoCalReady').click();expect(page.locator('#autoCalReady')).to_have_text('Verify volume');page.locator('#autoCalReady').click();expect(page.locator('#autoCalMeasure')).to_be_visible(timeout=15000);page.locator('#autoCalFill').click();page.locator('#autoCalSubmit').click();expect(page.locator('#autoCalCancel')).to_have_text('Done');expect(page.locator('#autoCalSave')).to_be_hidden();expect(page.locator('#autoCalReports')).to_contain_text('Saved model error');page.locator('#autoCalCancel').click();expect(page.locator('#autoCalInstruction')).to_contain_text('Calibration unchanged');page.once('dialog',lambda d:d.dismiss());page.locator('#autoCalRestore').click();expect(page.locator('#calModeAvailability')).to_contain_text('Saved test calibration');page.once('dialog',lambda d:d.accept());page.locator('#autoCalRestore').click();expect(page.locator('#autoCalInstruction')).to_contain_text('Previous calibration restored');expect(page.locator('#calModeAvailability')).to_contain_text('Factory calibration');page.once('dialog',lambda d:d.accept());page.locator('#autoCalRestore').click();expect(page.locator('#calModeAvailability')).to_contain_text('Saved test calibration')

   page.locator('#autoCalAdvanced').click();expect(page.locator('#autoCalReady')).to_have_text('Prime pump');page.locator('#autoCalCancel').click();expect(page.locator('#autoCalInstruction')).to_contain_text('cancelled');worker.stdin.close();worker.wait(timeout=10);worker=subprocess.Popen([str(exe),'--serve'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True,bufsize=1)
   page.locator('#autoCalAdvanced').click();expect(page.locator('#autoCalReady')).to_have_text('Prime pump');page.locator('#autoCalReady').click()
   for i in range(12):
    expect(page.locator('#autoCalReady')).to_have_text('Dispense water' if i<9 else 'Verify volume');page.locator('#autoCalReady').click();expect(page.locator('#autoCalMeasure')).to_be_visible(timeout=15000);page.locator('#autoCalUnit').select_option('1');page.locator('#autoCalFill').click();page.locator('#autoCalSubmit').click()
   expect(page.locator('#autoCalSave')).to_be_visible();expect(page.locator('#autoCalReports .calVerifyCard')).to_have_count(3);page.locator('#autoCalSave').click();expect(page.locator('#autoCalInstruction')).to_contain_text('Calibration saved');page.set_viewport_size({'width':390,'height':844});assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1');assert not errors,errors;b.close()
 finally:
  worker.stdin.close();worker.wait(timeout=10)
print('PASS: generated USB dashboard with real C++ wizard API; Quick and complete Advanced sequences, weight/volume entry, read-only verification, rollback confirmation/cancellation, save, cancellation, mobile, no script/CSP errors.')
