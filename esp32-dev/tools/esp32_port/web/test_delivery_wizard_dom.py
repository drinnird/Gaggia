#!/usr/bin/env python3
"""Actual embedded dashboard, synthetic controller receipts only."""
import json
import pathlib
import re
import shutil
from playwright.sync_api import sync_playwright, expect
HERE=pathlib.Path(__file__).resolve().parent
asset=(HERE.parent/'target/DashboardAsset.h').read_text()
html=asset.split('R"GAGGIAHTML(',1)[1].split(')GAGGIAHTML"',1)[0]
# The manual delivery card is deliberately hidden on device dashboards.
# Exercise the retained evidence protocol only in this synthetic browser fixture.
# Disable the newer runtime panel here so its status refresh cannot hide the card.
assert 'class="nativeCalCard legacyManualPump" hidden' in html
assert 'data-delivery-capture="enabled"' in html
assert 'data-runtime-calibration="enabled"' in html
html=html.replace('class="nativeCalCard legacyManualPump" hidden','class="nativeCalCard legacyManualPump"',1)
html=html.replace('data-runtime-calibration="enabled"','data-runtime-calibration="disabled"',1)
csp=re.search(r'inline constexpr char DashboardCsp\[\]="([^"]+)";',asset)[1]
html=html.replace('<head>','<head><meta http-equiv="Content-Security-Policy" content="'+csp.replace("; frame-ancestors 'none'",'')+'">',1)
mock=r'''() => {
const S=window.wizardFixture={state:'empty',token:0,boot:'fedcba9876543210',calls:[]};
const timer=window.setTimeout.bind(window);window.setTimeout=(fn,ms,...args)=>timer(fn,ms===1000?20:ms,...args);
const reply=(code,body)=>new Response(JSON.stringify(body),{status:code});
const header=()=>{const t=1000000+200000*S.token;return {state:S.state,token:S.token,boot_id:S.boot,count:S.state==='complete'?2:0,shot_id:String(S.token),initial_us:String(t),end_us:String(t+100000),initial_activations:'10',edge_rate:100,reference_volume_required:true};};
window.fetch=async(path,o)=>{
 const method=o.method||'GET';S.calls.push([path,method]);
 if(path==='/api/v1/login')return reply(201,{session:'a'.repeat(64),csrf:'b'.repeat(64)});
 if(o.headers.Authorization!=='Bearer '+'a'.repeat(64))return reply(401,{});
 if(method==='POST'&&o.headers['X-CSRF-Token']!=='b'.repeat(64))return reply(403,{});
 if(path==='/api/v1/clock')return reply(200,{state:'unavailable',utc_seconds:0,sync_age_seconds:0,display_zone:0,hour12:0,shot_timer:1});
 if(path==='/api/v1/telemetry')return reply(200,{schema:1,fresh:false});
 if(path==='/api/v1/shot')return reply(200,{schema:1,shot_id:'0',first_ordinal:'0',count:0});
 const b='/api/v1/calibration/delivery-capture';
 if(path===b)return reply(200,header());
 if(path===b+'/start'&&method==='POST'){S.token++;S.state='recording';return reply(200,header());}
 if(path===b+'/finish'&&method==='POST'){S.state='complete';return reply(200,header());}
 if(path===b+'/page/'+S.token+'/0'){const t=Number(header().initial_us);return reply(200,{boot_id:S.boot,token:S.token,offset:0,next:2,windows:[0,1].map(j=>({count_us:String(t+50000*(j+1)),pressure_us:String(t+50000*(j+1)-1000),activations:String(12+2*j),edge_rate:100,pressure_bar:2+S.token}))});}
 return reply(404,{});
};}'''
exe=shutil.which('chromium') or shutil.which('google-chrome')
with sync_playwright() as p:
    browser=p.chromium.launch(executable_path=exe,headless=True,args=['--no-sandbox','--disable-dev-shm-usage'])
    page=browser.new_page(accept_downloads=True,offline=True);errors=[];page.on('pageerror',lambda e:errors.append(str(e)))
    page.evaluate(mock);page.set_content(html)
    page.get_by_label('Owner password').fill('synthetic-only');page.get_by_role('button',name='Sign in',exact=True).click()
    page.locator('#controlPanel').click();page.locator('#calibration').click();expect(page.locator('#wizardStatus')).to_contain_text('Use the guided delivery calibration above.')
    page.locator('.legacyManualPump > summary').click()
    expect(page.locator('#deliveryPrepareNext')).to_be_visible()
    page.locator('#deliveryPrepareNext').click()
    for i in range(6):
        page.locator('#deliveryBegin').click();expect(page.locator('#deliveryFinish')).to_be_enabled()
        page.locator('#deliveryFinish').click();expect(page.locator('#deliveryVolume')).to_be_enabled()
        page.locator('#deliveryVolume').fill(str(5+i));page.locator('#deliveryConfirm').check();page.locator('#deliveryExport').click()
        expect(page.locator('#deliveryProgress')).to_contain_text(f'{i+1} / 6');expect(page.locator('#deliveryStatus')).to_contain_text('Measured run added.')
    with page.expect_download() as event: page.locator('#deliveryBundle').click()
    doc=json.loads(pathlib.Path(event.value.path()).read_text());assert len(doc['captures'])==6
    assert [d['reference_ml'] for d in doc['captures']]==list(range(5,11))
    assert not page.evaluate('wizardFixture.calls.some(x=>x[0]==="/api/v1/calibration")')
    assert not errors,errors
    browser.close()
print('PASS: native embedded wizard DOM under hash CSP, six measured runs, bundle download, no historical wizard polling (synthetic API).')

# Reuse this existing mandatory browser stage for the native save workflow.
import subprocess,sys
subprocess.run([sys.executable,"-B",str(HERE/"test_runtime_calibration_dom.py")],check=True,timeout=90)
