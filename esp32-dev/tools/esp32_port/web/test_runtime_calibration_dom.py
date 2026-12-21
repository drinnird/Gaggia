from playwright.sync_api import sync_playwright, expect
import shutil
from build_browser_preview import build
with sync_playwright() as p:
 b=p.chromium.launch(executable_path=shutil.which('chromium') or shutil.which('google-chrome'),headless=True,args=['--no-sandbox','--disable-dev-shm-usage'])
 page=b.new_page(accept_downloads=True,viewport={'width':1320,'height':900},offline=True);page.set_default_timeout(15000);errors=[];page.on('pageerror',lambda e:errors.append(str(e)));page.on('console',lambda m:errors.append(m.text) if m.type=='error' and 'Content Security Policy' in m.text else None)
 html=build();page.evaluate("() => {const timer=window.setTimeout.bind(window);window.setTimeout=(fn,ms,...args)=>timer(fn,ms===1000?25:ms,...args);}");page.set_content(html)
 page.locator('#password').fill('demo');page.get_by_role('button',name='Sign in',exact=True).click();page.locator('#controlPanel').click();page.locator('#calibration').click();expect(page.locator('#rcPressure')).to_be_enabled(timeout=20000);expect(page.locator('.nativeCalGrid')).to_be_hidden()
 expect(page.locator('.calMode')).to_have_count(2);expect(page.locator('#calModeAvailability')).to_contain_text('Unavailable');assert page.locator('.calPumpHome button:disabled').count()==4;assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
 
 def start(kind):page.locator('#rc'+kind).click();expect(page.locator('#rcWizard')).to_be_visible()
 def refs(values):
  for i,v in enumerate(values):
   page.locator('#rcReference').fill(str(v));page.locator('#rcConfirmReference').check();page.locator('#rcCapture').click();expect(page.locator('#rcReferences > div')).to_have_count(i+1,timeout=20000)
   if i!=len(values)-1:expect(page.locator('#rcReference')).to_have_value('')
   expect(page.locator('#rcCapture')).to_be_disabled()
 def review_save():
  expect(page.locator('#rcFit')).to_be_enabled(timeout=20000);page.locator('#rcFit').click();expect(page.locator('#rcSave')).to_be_visible();expect(page.locator('#rcSave')).to_be_disabled();page.locator('#rcApprove').check();expect(page.locator('#rcSave')).to_be_enabled();page.locator('#rcSave').click();expect(page.locator('#rcStatus')).to_contain_text('Verified storage receipt',timeout=20000);expect(page.locator('#rcPressure')).to_be_disabled();expect(page.locator('#rcExport')).to_be_visible()
 def restart():page.locator('#simCalRestart').click();page.locator('#rcRefresh').click();expect(page.locator('#rcPressure')).to_be_enabled(timeout=20000)
 print('pressure',flush=True);start('Pressure');refs([0,5,10]);review_save();
 with page.expect_download() as report:page.locator('#rcExport').click()
 import json
 assert json.loads(report.value.path().read_text())['source']=='simulation'
 restart()
 print('temperature reject',flush=True);start('Temperature');refs([25,65,95]);page.locator('#rcFit').click();expect(page.locator('#rcResult')).to_contain_text('Candidate rejected');expect(page.locator('#rcSave')).to_be_hidden();page.once('dialog',lambda d:d.accept());page.locator('#rcCancel').click();expect(page.locator('#rcTemperature')).to_be_enabled();print('temperature accept',flush=True);start('Temperature');refs([25,60,95]);review_save();restart()
 print('pump',flush=True);start('Pump')
 for i,v in enumerate([5,8,11,6,9,12]):
  print('run',i+1,flush=True);page.locator('#rcPumpBegin').click();expect(page.locator('#rcPumpFinish')).to_be_enabled();page.locator('#rcPumpFinish').click();expect(page.locator('#rcPumpMeasure')).to_be_visible();page.locator('#rcVolume').fill(str(v));page.locator('#rcConfirmVolume').check();expect(page.locator('#rcAdd')).to_be_enabled(timeout=20000);page.locator('#rcAdd').click();expect(page.locator('#rcReferences > div')).to_have_count(i+1,timeout=20000)
 review_save();page.set_viewport_size({'width':390,'height':844});assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1');assert not errors,errors;b.close()
print('PASS: native wizard interface with simulated responses: all three capture/fit/save workflows, rejected middle reference, explicit approval, simulated restart, responsive layout, no script/CSP errors.')
