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
mock=mock.replace('window.confirm=()=>true;', '')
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
  starts=[]
  def route(method,suffix,body):
   if method=='POST' and suffix=='/start':starts.append(body)
   worker.stdin.write(method+'\n'+suffix+'\n'+body+'\n');worker.stdin.flush();status=int(worker.stdout.readline());return [status,worker.stdout.readline().strip()]
  with sync_playwright() as p:
   b=p.chromium.launch(executable_path=shutil.which('chromium') or shutil.which('google-chrome'),headless=True,args=['--no-sandbox','--disable-dev-shm-usage']);page=b.new_page(viewport={'width':1320,'height':900},offline=True);page.set_default_timeout(15000);errors=[];page.on('pageerror',lambda e:errors.append(str(e)));page.on('console',lambda m:errors.append(m.text) if m.type=='error' and 'Content Security Policy' in m.text else None)
   page.expose_function('pumpRoute',route);page.set_content(html);expect(page.locator('#controlPanel')).to_be_enabled();page.locator('#controlPanel').click();page.locator('#calibration').click();expect(page.locator('#autoCalQuick')).to_be_enabled();expect(page.locator('#autoCalAdvanced')).to_be_enabled()
   # Observe the real rendered progress state even when the accelerated host
   # service moves through it between two Playwright polling intervals.
   page.evaluate('''()=>{window.dispenseObservations=[];const target=document.querySelector('#autoCalTarget');new MutationObserver(()=>{const progress=document.querySelector('#autoCalDispenseProgress');if(!progress.hidden)dispenseObservations.push([document.querySelector('#autoCalRate').textContent,document.querySelector('#autoCalAmount').textContent,progress.value])}).observe(target,{subtree:true,attributes:true,childList:true,characterData:true})}''')
   def visible_menu():
    expect(page.locator('#autoCalMenu')).to_be_visible();expect(page.locator('#autoPumpWizard')).to_be_hidden();expect(page.locator('#autoCalRestore')).to_be_hidden()
   def start(button):
    page.locator(button).click();expect(page.locator('#autoCalReady')).to_have_text('Prime pump');expect(page.locator('#autoCalReady')).to_be_visible();expect(page.locator('#autoCalMenu')).to_be_hidden();expect(page.locator('#runtimeCal')).to_be_hidden();expect(page.locator('#autoCalMethod')).to_be_hidden();expect(page.locator('#autoCalStateTitle')).to_have_text('Prime the pump')
   def prime(unit):
    page.evaluate('''()=>{window.primeObservations=[];const box=document.querySelector('#autoCalPrimeProgress');new MutationObserver(()=>{if(!box.hidden)primeObservations.push(document.querySelector('#autoCalInstruction').textContent)}).observe(box,{subtree:true,attributes:true,childList:true,characterData:true})}''');page.locator('#autoCalReady').click();expect(page.locator('#autoCalMethod')).to_be_visible();expect(page.locator('#autoCalStateTitle')).to_have_text('Measurement method');expect(page.locator('#autoCalInstruction')).to_have_text('Priming complete');expect(page.locator('#autoCalReady')).to_be_hidden();expect(page.locator('#autoCalMethodNext')).to_be_disabled();assert page.evaluate('primeObservations.some(s=>s.includes("The wizard will continue automatically when priming is complete."))');page.locator('input[name=autoCalUnit][value="'+unit+'"]').check();expect(page.locator('#autoCalMethodNext')).to_be_enabled();page.locator('#autoCalMethodNext').click();expect(page.locator('#autoCalMethod')).to_be_hidden();expect(page.locator('#autoCalReady')).to_have_text('Dispense');expect(page.locator('#autoCalReady')).to_be_visible()
   def candidate():
    expect(page.locator('#autoCalCandidate')).to_be_visible();expect(page.locator('#autoCalCandidate')).to_contain_text('The new calibration will be applied for verification.');expect(page.locator('#autoCalReady')).to_be_hidden();page.locator('#autoCalCandidateNext').click();expect(page.locator('#autoCalCandidate')).to_be_hidden();expect(page.locator('#autoCalReady')).to_be_visible()
   def dispense(unit,volume,rate):
    expect(page.locator('#autoCalReady')).to_have_text('Dispense');expect(page.locator('#autoCalReady')).to_be_visible();expect(page.locator('#autoCalRate')).to_contain_text(rate+' flow');expect(page.locator('#autoCalAmount')).to_have_text(f'{volume*.9982067:.2f} g' if unit=='0' else f'{volume:.2f} mL');page.evaluate('dispenseObservations.length=0');page.locator('#autoCalReady').click();expect(page.locator('#autoCalMeasure')).to_be_visible(timeout=15000);assert page.evaluate('dispenseObservations.some(([label,amount,p])=>label.includes("Dispensing")&&amount.includes(" / ")&&p>=0&&p<=1)'),page.evaluate('dispenseObservations');expect(page.locator('#autoCalMethod')).to_be_hidden();expect(page.locator('#autoCalMeasureLabel')).to_have_text('Measured weight (g)' if unit=='0' else 'Measured volume (mL)');expect(page.locator('#autoCalSubmit')).to_have_text('Proceed');expect(page.locator('#autoCalSubmit')).to_be_disabled();page.locator('#autoCalFill').click();expect(page.locator('#autoCalSubmit')).to_be_enabled();page.locator('#autoCalSubmit').click()
   visible_menu();expect(page.locator('#autoCalQuick')).to_contain_text('Recommended for initial pump setup');expect(page.locator('#autoCalAdvanced')).to_contain_text('Optional multi-rate refinement');start('#autoCalQuick');assert starts==['quick'],starts
   # Contrast for both themes using rendered primary button colors, not token names.
   for theme in ('light','dark'):
    ratio=page.evaluate('''theme=>{document.documentElement.dataset.theme=theme;const s=getComputedStyle(document.querySelector('#autoCalReady'));const L=c=>{const a=c.match(/[0-9.]+/g).slice(0,3).map(v=>{const x=Number(v)/255;return x<=.04045?x/12.92:((x+.055)/1.055)**2.4});return .2126*a[0]+.7152*a[1]+.0722*a[2]};const a=L(s.color),b=L(s.backgroundColor);return (Math.max(a,b)+.05)/(Math.min(a,b)+.05)}''',theme);assert ratio>=4.5,(theme,ratio)
   expect(page.locator('#autoCalSteps [aria-current=step]')).to_have_text('Prepare');prime('0');expect(page.locator('#autoCalSteps [aria-current=step]')).to_have_text('Calibrate');dispense('0',60,'Medium');candidate();expect(page.locator('#autoCalSteps [aria-current=step]')).to_have_text('Verify');dispense('0',30,'Medium');expect(page.locator('#autoCalSave')).to_be_visible();expect(page.locator('#autoCalCancel')).to_have_text('Cancel (and keep previous calibration)');expect(page.locator('#autoCalReports')).to_contain_text('Previous model error');expect(page.locator('#autoCalReports')).to_contain_text('Weight verification');expect(page.locator('#autoCalReports')).not_to_contain_text('mL');page.locator('#autoCalSave').click();expect(page.locator('#autoCalInstruction')).to_contain_text('Calibration saved');expect(page.locator('#autoCalDone')).to_be_visible();expect(page.locator('#autoCalRestore')).to_be_visible();expect(page.locator('#autoCalMenu')).to_be_hidden();expect(page.locator('#autoCalReports')).to_be_hidden();expect(page.locator('#autoCalSummary')).to_contain_text('Model error reduction')
   page.once('dialog',lambda d:d.dismiss());page.locator('#autoCalRestore').click();expect(page.locator('#autoCalInstruction')).to_contain_text('Calibration saved');page.once('dialog',lambda d:d.accept());page.locator('#autoCalRestore').click();visible_menu();expect(page.locator('#calModeAvailability')).to_contain_text('Previous calibration restored');expect(page.locator('#calModeAvailability')).to_contain_text('Baseline model · Quick calibration recommended')
   start('#autoCalVerify');expect(page.locator('#autoCalHeading')).to_have_text('Verify existing calibration');prime('1');dispense('1',30,'Medium');expect(page.locator('#autoCalCancel')).to_have_text('Done');expect(page.locator('#autoCalSave')).to_be_hidden();expect(page.locator('#autoCalReports')).to_contain_text('Saved model error');page.locator('#autoCalCancel').click();visible_menu();expect(page.locator('#calModeAvailability')).to_contain_text('Calibration unchanged')
   start('#autoCalAdvanced');assert starts[-1]=='advanced',starts;page.locator('#settings').click();expect(page.locator('#autoPumpWizard')).to_be_visible();page.locator('#autoCalCancel').click();visible_menu();expect(page.locator('#calModeAvailability')).to_contain_text('cancelled');worker.stdin.close();worker.wait(timeout=10);worker=subprocess.Popen([str(exe),'--serve'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True,bufsize=1)
   start('#autoCalAdvanced');prime('1')
   for i in range(9):
    expect(page.locator('#autoCalStage')).to_have_text(f'Measurement {i+1} of 9');expect(page.locator('#autoCalFlowProgress')).to_be_visible();expect(page.locator('#autoCalFlowProgress .autoCalFlowDots .done')).to_have_count(i);expect(page.locator('#autoCalFlowProgress .autoCalFlowGroup.current strong')).to_have_text(['Low','Medium','High'][i//3]);dispense('1',[20,40,60][i%3],['Low','Medium','High'][i//3])
   candidate();expect(page.locator('#autoCalFlowProgress')).to_be_hidden()
   for i,rate in enumerate(['Low','Medium','High']):
    expect(page.locator('#autoCalStage')).to_have_text(f'Verification {i+1} of 3');dispense('1',30,rate)
   expect(page.locator('#autoCalSave')).to_be_visible();expect(page.locator('#autoCalReports .calVerifyCard:not(.autoCalOverall)')).to_have_count(3);expect(page.locator('#autoCalReports .autoCalOverall')).to_contain_text('Model error reduction');page.locator('#autoCalSave').click();expect(page.locator('#autoCalInstruction')).to_contain_text('Calibration saved');page.set_viewport_size({'width':390,'height':844});assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1');page.locator('#autoCalDone').click();visible_menu();assert not errors,errors;b.close()
 finally:
  worker.stdin.close();worker.wait(timeout=10)
print('PASS: generated USB dashboard with real C++ wizard API; Quick and complete Advanced sequences, post-prime method selection, grouped volumes, provisional-candidate screen, weight/volume entry, read-only verification, rollback confirmation/cancellation, save, cancellation, mobile, no script/CSP errors.')
