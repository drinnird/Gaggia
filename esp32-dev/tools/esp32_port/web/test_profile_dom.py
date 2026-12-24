#!/usr/bin/env python3
"""Optional local real-Chromium DOM regression, synthetic API; no socket/radio.
Requires Playwright and a local Chromium executable. Never loads an external URL.
The exact generated script/style run under the asset's hash-based CSP (meta form).
"""
import json, os, pathlib, re, shutil
from playwright.sync_api import sync_playwright, expect
HERE=pathlib.Path(__file__).resolve().parent
asset=(HERE.parent/'target/DashboardAsset.h').read_text()
html=asset.split('R"GAGGIAHTML(',1)[1].split(')GAGGIAHTML"',1)[0]
# This fixture exercises the retained historical wizard API, not live delivery capture.
html=html.replace('class="nativeCalCard legacyManualPump" hidden','class="nativeCalCard legacyManualPump" open',1).replace('data-delivery-capture="enabled"','data-delivery-capture="disabled"',1).replace('data-runtime-calibration="enabled"','data-runtime-calibration="disabled"',1)
csp=re.search(r'inline constexpr char DashboardCsp\[\]="([^"]+)";',asset)[1]
# Meta supports the script/style hashes; frame-ancestors is a header-only rule.
html=html.replace('<head>','<head><meta http-equiv="Content-Security-Policy" content="'+csp.replace("; frame-ancestors 'none'",'')+'">',1)
MOCK=r'''() => {
const timer=window.setTimeout.bind(window);window.setTimeout=(fn,ms,...args)=>timer(fn,ms===1000?30:ms,...args);
const S=window.fixture={gen:0,next:1,records:[],favorites:[0,0,0,0,0],calls:[],pending:null,ticket:0,busy:0,max:0,selectionState:'busy',lost:false,settingRev:1,settingDeci:930,settingPending:null,settingTicket:0,settingBusy:true,calibration:{schema:1,available:false}};window.confirm=()=>true;
const reply=(code,body)=>new Response(code===204?null:JSON.stringify(body),{status:code,headers:{'Content-Type':'application/json'}});
window.fetch=async(path,o)=>{const method=o.method||'GET',headers=o.headers||{};S.calls.push({path,method,body:o.body===undefined?null:typeof o.body==='string'?o.body:'[password]'});S.max=Math.max(S.max,++S.busy);try{
 const probe=window.priorityProbe;if(probe){probe.order.push({path,method,at:performance.now()});if(path==='/api/v1/runtime'&&!probe.held){probe.held=true;await new Promise((resolve,reject)=>{probe.release=resolve;o.signal.addEventListener('abort',()=>reject(Error('cancelled')),{once:true});});}}
 await new Promise((resolve,reject)=>{if(o.signal.aborted)return reject(Error('cancelled'));o.signal.addEventListener('abort',()=>reject(Error('cancelled')),{once:true});timer(resolve,5)});
 if(!path.startsWith('/api/v1/')||o.credentials!=='omit'||o.cache!=='no-store'||o.redirect!=='error')throw Error('unsafe request');
 if(path.endsWith('/login'))return reply(201,{session:'a'.repeat(64),csrf:'b'.repeat(64)});
 if(headers.Authorization!=='Bearer '+'a'.repeat(64))return reply(401,{});
 if(method!=='GET'&&headers['X-CSRF-Token']!=='b'.repeat(64))return reply(403,{});
 const a=path.split('/').slice(3);const [kind,g,id,rev]=a;
 if(kind==='draft'||kind==='draft-save'){
   S.ramRev??=0;S.ramRecipe??=null;const state=()=>({revision:S.ramRev,present:S.ramRecipe!==null,persistent:false});
   if(kind==='draft'&&method==='GET'&&a.length===1)return reply(200,state());
   if(Number(g)!==S.ramRev)return reply(409,{});
   if(kind==='draft-save'&&method==='POST'){if(!S.ramRecipe||Number(id)!==S.gen||S.records.length>=8)return reply(409,{});const r={id:S.next++,revision:1,recipe:structuredClone(S.ramRecipe)};S.records.push(r);S.gen++;return reply(201,{generation:S.gen,id:r.id,revision:1,durable:false})}
   if(method==='PUT'){S.ramRecipe=JSON.parse(o.body);S.ramRev++;return reply(200,state())}
   if(!S.ramRecipe)return reply(404,{});
   if(method==='GET')return reply(200,S.ramRecipe);
   if(method==='DELETE'){S.ramRecipe=null;S.ramRev++;return reply(200,state())}
   return reply(405,{})
 }
 if(kind==='logout')return reply(204,null);
 // Current dashboard auxiliary read APIs, explicitly synthetic.
 if(kind==='clock'&&method==='GET')return reply(200,{state:'unavailable',utc_seconds:0,sync_age_seconds:0,display_zone:0,hour12:0,shot_timer:1});
 if(kind==='stop-preferences'&&method==='GET')return reply(200,{revision:1,weight_g:36,volume_ml:50,seconds:30,pending:false,save_failed:false});
 if(kind==='display-preferences'&&method==='GET')return reply(200,{revision:1,zone:0,hour12:0,brightness:100,sleep_minutes:0,fahrenheit:0,return_home:0,shot_timer:1,pending:false,save_failed:false});
 if(kind==='thermal-preferences'&&method==='GET')return reply(200,{revision:1,steam_c:140,brew_delta:1,durable:false});
 if(kind==='settings'){
   if(method==='GET'&&a.length===1)return reply(200,{revision:S.settingRev,brew_temperature_deci_c:S.settingDeci});
   if(method==='PUT'&&Number(g)===S.settingRev&&!S.settingPending){S.settingPending={ticket:++S.settingTicket,deci:Number(o.body)};return reply(202,{ticket:S.settingTicket,state:'pending'})}
   if(method==='GET'&&g==='receipt'&&S.settingPending&&Number(id)===S.settingPending.ticket){const x=S.settingPending;S.settingPending=null;if(!S.settingBusy&&x.deci!==S.settingDeci){S.settingDeci=x.deci;S.settingRev++}return reply(200,{ticket:x.ticket,state:S.settingBusy?'busy':'applied',revision:S.settingRev,brew_temperature_deci_c:S.settingDeci})}
   return reply(409,{})
 }
 if(kind==='calibration'){
   if(method==='GET'&&a.length===1)return reply(200,S.calibration);
   if(method==='POST'&&g==='measurement'&&S.calibration.can_measure){const m=JSON.parse(o.body);if(m[0]!==S.calibration.session||m[1]!==S.calibration.ticket)return reply(409,{});S.calibration.can_measure=false;return reply(202,{accepted:true})}
   return reply(409,{})
 }
 if(kind==='community'&&g==='preview'){if(headers['Content-Type']!=='application/json')return reply(415,{});if(o.body.includes('duplicate'))return reply(400,{});return reply(200,{schema:1,executable:false,screening:'unsupported',profile_gaps:1,issues:0,phase_count:2,active_phases:1,temperature_token:'9.3e1',phases:[{type:'FLOW',skip:true,curve:'LINEAR',start_token:'0',end_token:'2.000',gaps:256,issues:8},{type:'MANUAL',skip:null,curve:null,start_token:null,end_token:null,gaps:32,issues:1}]})}

 if(S.interfaceOnly&&kind==='commissioning')return reply(200,{interface_only:true,quick_pump_recommended:true});
 if(S.interfaceOnly&&kind==='wifi'&&g==='status')return reply(200,{mode:'station',ip:'192.168.1.174',ssid_hex:'54657374',rssi:-42,save_state:0,save_status:'stored'});
 if(S.interfaceOnly&&kind==='wifi'&&g==='scan'){if(method==='POST'){S.scanRequested=true;return reply(202,{scanning:true})}return reply(200,{scanning:false,failed:false,networks:S.scanRequested?[{ssid_hex:'54657374',rssi:-42,supported:true}]:[]})}
 if(kind==='runtime')return reply(200,{schema:1,launch:2,initialized:31,failed:0,exited:0,enrollment:3,enrollment_failure:0,network_allowed:true,listener_active:true,physical_authority:false,profile_storage:3,settings_storage:2});
 if(kind==='telemetry')return reply(200,S.activeSelection?{schema:1,fresh:true,...S.activeSelection}:{schema:1,fresh:false});
 if(kind==='shot')return reply(200,{schema:1,shot_id:'0',first_ordinal:'0',count:0});
 if(kind==='catalog'&&a.length===1)return reply(200,{generation:S.gen});
 if(kind==='selection'){if(!S.pending||Number(g)!==S.pending.ticket)return reply(404,{});if(S.pending.poll++===0)return reply(200,{ticket:S.pending.ticket,state:'pending'});const p=S.pending;S.pending=null;if(S.selectionState==='applied')S.activeSelection={selected_id:p.id,selected_revision:p.revision,selected_name:p.id===0?'Temporary profile':S.records.find(r=>r.id===p.id)?.recipe.name||''};return reply(200,{ticket:p.ticket,id:p.id,revision:p.revision,state:S.selectionState})}
 if(Number(g)!==S.gen)return reply(409,{});
 if(kind==='catalog')return reply(200,{generation:S.gen,offset:Number(id),total:S.records.length,favorites:S.favorites,entries:S.records.slice(Number(id),Number(id)+4).map(r=>({id:r.id,revision:r.revision,name:r.recipe.name,phases:r.recipe.phases.length}))});
 if(kind==='favorites'){const slot=Number(id),r=Number(rev);if(r&& !S.records.some(x=>x.id===r))return reply(404,{});if(S.favorites[slot]!==r){if(r)S.favorites=S.favorites.map(x=>x===r?0:x);S.favorites[slot]=r;S.gen++}return reply(200,{generation:S.gen,id:0,revision:0})}
 if(kind==='profiles'&&method==='POST'&&a.length===2){if(headers['Content-Type']!=='application/json')return reply(415,{});if(o.body.includes('"name":"duplicate","name":'))return reply(400,{});const recipe=JSON.parse(o.body),r={id:S.next++,revision:1,recipe};S.records.push(r);S.gen++;if(S.lost){S.lost=false;throw Error('simulated lost write response')}return reply(201,{generation:S.gen,id:r.id,revision:1})}
 const r=S.records.find(x=>x.id===Number(id));if(!r||r.revision!==Number(rev))return reply(409,{});
 if(kind==='select'){if(S.pending)return reply(409,{});S.pending={ticket:++S.ticket,id:r.id,revision:r.revision,poll:0};return reply(202,{ticket:S.ticket,state:'pending'})}
 if(kind==='profiles'&&method==='GET')return reply(200,r.recipe);
 if(kind==='profiles'&&method==='PUT'){if(headers['Content-Type']!=='application/json')return reply(415,{});r.recipe=JSON.parse(o.body);r.revision++;S.gen++;return reply(200,{generation:S.gen,id:r.id,revision:r.revision})}
 if(kind==='profiles'&&method==='DELETE'){S.records=S.records.filter(x=>x!==r);S.favorites=S.favorites.map(x=>x===r.id?0:x);S.gen++;return reply(200,{generation:S.gen,id:0,revision:0})}return reply(404,{});
 }finally{S.busy--}};
}'''
with sync_playwright() as p:
    exe=os.environ.get('CHROMIUM_PATH') or shutil.which('chromium') or shutil.which('google-chrome')
    browser=p.chromium.launch(executable_path=exe,headless=True,args=['--no-sandbox','--disable-dev-shm-usage'])
    page=browser.new_page(accept_downloads=True,viewport={'width':1050,'height':850});errors=[];page.on('pageerror',lambda e:errors.append(str(e)))
    page.evaluate(MOCK);page.set_content(html);page.get_by_label('Owner password').fill('synthetic-only');page.get_by_role('button',name='Sign in',exact=True).click();page.get_by_role('button',name='Profiles',exact=True).click()
    def ready(count):expect(page.locator('#catalogState')).to_contain_text(f'{count} of 8 custom profiles saved',timeout=10000)
    def click(name):
        if name in ('New profile','Edit','Use profile','Export profile','Delete','Refresh','Import profile','Sync online profiles','Adaptive template'): page.locator('[data-profile-pane="library"]').click()
        elif name in ('Sync online profiles','Open online profile','Inspect factory source','Unload profile','Re-inspect source edits','Import profile','Adaptive template'): page.locator('[data-profile-pane="editor"]').click()
        elif name in ('Check availability','Load for next shot','Open RAM draft','Save loaded profile','Clear temporary profile'): page.locator('[data-profile-pane="editor"]').click()
        elif name in ('Discard draft','Save profile','Save as copy','Export profile draft','Open full phase editor'): page.locator('[data-profile-pane="editor"]').click()
        page.get_by_role('button',name=name,exact=True).click()
    ready(0)
    # Exercise the optional public catalog UI using deterministic public HTTPS fixtures.
    page.evaluate(r"""() => {const f=window.fetch, raw='{"name":"<script>","waterTemperature":9.3e1,"phases":[{"type":"FLOW","skip":true,"target":{"end":2.000,"curve":"LINEAR"}},{"type":"MANUAL"}]}', sha='a'.repeat(40), size=new TextEncoder().encode(raw).length;window.publicCalls=[];window.fetch=async(url,o)=>{if(!url.startsWith('https://'))return f(url,o);publicCalls.push({url,credentials:o.credentials,headers:o.headers,redirect:o.redirect});const result=url.endsWith('/contents/profiles?ref=community')?[{type:'file',name:'Coffee.json',path:'profiles/Coffee.json',sha,size},{type:'file',name:'Pump test.json',path:'profiles/Pump test.json',sha,size}]:{sha,size,encoding:'base64',content:btoa(raw)};return new Response(JSON.stringify(result))};document.getElementById('onlineCommunity').hidden=false;}""")
    click('Sync online profiles');expect(page.locator('#onlineCommunityStatus')).to_contain_text('1 online profiles');expect(page.locator('[data-profile-pane="favorites"]')).to_be_visible();expect(page.locator('#manageFavorites')).to_be_hidden();page.locator('#onlineRecipes').get_by_role('button',name='Open in editor').click();expect(page.locator('#communityStatus')).to_contain_text('Inspected Coffee.json');assert page.evaluate('publicCalls.length')==2;assert page.evaluate('publicCalls.every(x=>x.credentials==="omit"&&x.redirect==="error"&&Object.keys(x.headers).length===1)');assert page.evaluate('fixture.records.length')==0;click('Unload profile')
    ready(0);click('Check availability');expect(page.locator('#ramDraftStatus')).to_contain_text('No RAM draft');click('New profile');page.get_by_label('Profile name',exact=True).fill('Volatile profile');page.get_by_label('End target (bar)',exact=True).fill('7');page.get_by_label('Phase duration (s)',exact=True).fill('20');click('Load for next shot');expect(page.locator('#ramDraftStatus')).to_contain_text('Uploaded enabled native stages');assert page.evaluate('fixture.records.length')==0;click('Discard draft');click('Open RAM draft');expect(page.get_by_label('Profile name',exact=True)).to_have_value('Volatile profile');page.evaluate('fixture.ramRev++');click('Clear temporary profile');expect(page.locator('#ramDraftStatus')).to_contain_text('RAM revision or catalog changed');assert page.evaluate('fixture.ramRecipe.name')=='Volatile profile';click('Check availability');expect(page.locator('#ramDraftStatus')).to_contain_text('RAM draft available');click('Clear temporary profile');expect(page.locator('#ramDraftStatus')).to_contain_text('No RAM draft');click('Discard draft');assert page.evaluate('fixture.ticket')==0
    ready(0);page.locator('[data-profile-pane="editor"]').click();community=page.locator('#communityFile');raw_community='{"name":"<script>","waterTemperature":9.3e1,"phases":[{"type":"FLOW","skip":true,"target":{"end":2.000,"curve":"LINEAR"}},{"type":"MANUAL"}]}'
    community.set_input_files({'name':'bad.json','mimeType':'application/json','buffer':b'\xff'});expect(page.locator('#communityStatus')).to_contain_text('File not inspected')
    community.set_input_files({'name':'oversize.json','mimeType':'application/json','buffer':b'x'*16385});expect(page.locator('#communityStatus')).to_contain_text('16,384 bytes')
    community.set_input_files({'name':'community.json','mimeType':'application/json','buffer':raw_community.encode()});expect(page.locator('#communityReport')).to_contain_text('Volume-based ramp');expect(page.locator('#communityReport')).to_contain_text('2.000');expect(page.locator('#communityReport')).to_contain_text('Manual phase');expect(page.locator('#communityStatus')).to_contain_text('nothing saved');assert page.evaluate('fixture.calls.filter(x=>x.path.endsWith("/community/preview")).at(-1).body')==raw_community;assert page.evaluate('fixture.gen')==0
    # Unsupported recipes remain read-only, with no manual conversion or export actions.
    expect(page.locator('#communityReport').get_by_label('Stage temperature (°C)',exact=True).first).to_be_disabled()
    for label in ('Convert to native editor','Re-inspect source edits','Export original community JSON','Export screened community JSON'):
        expect(page.get_by_role('button',name=label,exact=True)).to_have_count(0)
    assert page.evaluate('fixture.gen')==0 and page.evaluate('fixture.ticket')==0
    click('Unload profile');page.locator('[data-profile-pane="editor"]').click()
    community.set_input_files({'name':'duplicate.json','mimeType':'application/json','buffer':raw_community.replace('"name":','"name":"duplicate","name":').encode()});expect(page.locator('#communityStatus')).to_contain_text('Preview unavailable');expect(page.locator('#communityReport').get_by_role('button',name='Unload profile')).to_be_visible();assert page.evaluate('fixture.gen')==0
    click('New profile');page.get_by_label('Profile name',exact=True).fill('Café <script>');page.get_by_label('Enable Brew temperature (°C)',exact=True).check();page.get_by_label('Brew temperature (°C)',exact=True).fill('92.5');page.get_by_text('Advanced phase settings',exact=True).click();page.get_by_label('Enable Phase temperature (°C)',exact=True).check();page.get_by_label('Phase temperature (°C)',exact=True).fill('96.25');page.get_by_label('End target (bar)',exact=True).fill('9');page.get_by_label('Phase duration (s)',exact=True).fill('30');click('Duplicate');expect(page.locator('.phaseNav button')).to_have_count(2);expect(page.locator('#draftFields .profilePhase')).to_have_count(1);page.get_by_label('End target (bar)',exact=True).last.fill('7');page.get_by_label('Phase temperature (°C)',exact=True).last.fill('88.125');page.get_by_role('button',name='Move up',exact=True).last.click();expect(page.get_by_label('End target (bar)',exact=True).first).to_have_value('7');expect(page.get_by_label('Phase temperature (°C)',exact=True).first).to_have_value('88.125');page.get_by_role('button',name='Remove',exact=True).first.click();expect(page.get_by_label('End target (bar)',exact=True)).to_have_value('9');click('Save profile');ready(1);expect(page.locator('#profileStatus')).to_contain_text('Profile saved in memory');assert page.evaluate('fixture.records[0].recipe.name')=='Café <script>';assert page.evaluate('fixture.records[0].recipe.temperature_c')==92.5;assert page.evaluate('fixture.records[0].recipe.phase_temperatures_c')==[96.25]
    click('Edit');expect(page.get_by_label('Brew temperature (°C)',exact=True)).to_have_value('92.5');expect(page.get_by_label('Phase temperature (°C)',exact=True)).to_have_value('96.25');page.get_by_label('Profile name',exact=True).fill('Revised');
    if page.locator('#backDashboard').is_visible(): page.locator('#backDashboard').click()
    click('Live extraction');click('Profiles');ready(1);expect(page.get_by_label('Profile name',exact=True)).to_have_value('Revised');click('Save profile');ready(1);expect(page.locator('#recipes')).to_contain_text('revision 2')
    page.locator('[data-profile-pane="favorites"]').click();page.get_by_label('Favorite 1',exact=True).select_option('1');expect(page.locator('#profileStatus')).to_contain_text('Favorite updated');ready(1);assert page.evaluate('fixture.favorites[0]')==1
    click('Use profile');expect(page.locator('#selectionStatus')).to_contain_text('rejected',timeout=10000);assert page.evaluate('fixture.ticket')==1
    page.evaluate("fixture.selectionState='applied'");click('Use profile');expect(page.locator('#recipes .profileSelected')).to_contain_text('Selected',timeout=10000);expect(page.locator('#extractionTitle')).to_have_text('Extraction visualization - Revised');assert page.evaluate('fixture.ticket')==2
    before=page.evaluate('fixture.ticket');page.evaluate("Array.from(document.querySelectorAll('#recipes button')).find(b=>b.textContent==='Selected').click();Object.defineProperty(document,'hidden',{configurable:true,value:true});document.dispatchEvent(new Event('visibilitychange'))");expect(page.locator('#selectionStatus')).to_have_text('Selection was not submitted.');page.wait_for_timeout(100);assert page.evaluate('fixture.ticket')==before;page.evaluate("Object.defineProperty(document,'hidden',{configurable:true,value:false});document.dispatchEvent(new Event('visibilitychange'))")
    with page.expect_download() as event:click('Export profile')
    download=event.value;exported=json.loads(pathlib.Path(download.path()).read_text());assert exported['name']=='Revised' and exported['temperature_c']==92.5 and exported['phase_temperatures_c']==[96.25]
    click('Import profile');file=page.locator('#draftFields input[type=file]');file.set_input_files({'name':'bad.json','mimeType':'application/json','buffer':b'\xff'});expect(page.locator('#profileStatus')).to_contain_text('File not loaded');file.set_input_files({'name':'oversize.json','mimeType':'application/json','buffer':b'x'*16385});expect(page.locator('#profileStatus')).to_contain_text('16,384 bytes');raw=json.dumps(page.evaluate('fixture.records[0].recipe'),ensure_ascii=False,separators=(',',':')).replace('"name":','"name":"duplicate","name":');page.locator('#draftFields textarea').fill(raw);click('Save profile');expect(page.locator('#profileStatus')).to_contain_text('Device rejected');ready(1);assert page.evaluate('fixture.calls.filter(x=>x.method==="POST"&&x.path.startsWith("/api/v1/profiles/")).at(-1).body')==raw
    raw=raw.replace('"name":"duplicate",','');file.set_input_files({'name':'native.json','mimeType':'application/json','buffer':raw.encode('utf-8')});expect(page.locator('#profileStatus')).to_contain_text('Native file loaded');expect(page.locator('#draftFields textarea')).to_have_value(raw);page.evaluate('fixture.lost=true');click('Save profile');expect(page.locator('#profileStatus')).to_contain_text('Write outcome not confirmed',timeout=10000);ready(2);assert page.evaluate('fixture.records.length')==2
    # A stale draft remains stale; refreshing does not silently rebase or resubmit.
    expect(page.locator('#saveProfile')).to_be_disabled();click('Save as copy');ready(3);page.locator('[data-profile-pane="library"]').click();page.get_by_role('button',name='Delete',exact=True).last.click();ready(2);page.locator('[data-profile-pane="library"]').click();page.get_by_role('button',name='Delete',exact=True).last.click();ready(1)
    # An action queued and then hidden before dispatch is cancelled, not replayed.
    click('New profile');page.get_by_label('Profile name',exact=True).fill('Hidden draft');page.get_by_label('End target (bar)',exact=True).fill('8');page.get_by_label('Phase duration (s)',exact=True).fill('25');count=page.evaluate('fixture.calls.filter(x=>x.method!=="GET").length');page.evaluate("document.getElementById('saveProfile').click();Object.defineProperty(document,'hidden',{configurable:true,value:true});document.dispatchEvent(new Event('visibilitychange'))");expect(page.locator('#profileStatus')).to_contain_text('Unsent request cancelled');page.wait_for_timeout(100);assert page.evaluate('fixture.calls.filter(x=>x.method!=="GET").length')==count;page.evaluate("Object.defineProperty(document,'hidden',{configurable:true,value:false});document.dispatchEvent(new Event('visibilitychange'))")
    # Adaptive templates share the chart and one-phase workspace; preserve exact native v3 validation.
    count=page.evaluate('fixture.calls.filter(x=>x.method!=="GET").length');click('Adaptive template');expect(page.locator('#draftFields')).to_contain_text('observation-only');expect(page.locator('.profileStudio svg')).to_be_visible();expect(page.locator('.profilePhase')).to_have_count(1)
    def phase(i):
        page.locator('.phaseNav button').nth(i).click();expect(page.locator('.profilePhase')).to_have_attribute('data-selected-phase',str(i));expect(page.locator(f'[data-stage-band="{i}"]')).to_have_attribute('aria-pressed','true')
    if os.environ.get('GAGGIA_GUIDE_SCREENSHOT'):page.locator('#draftFields').screenshot(path=os.environ['GAGGIA_GUIDE_SCREENSHOT'])
    page.get_by_label('Profile name',exact=True).fill('Guided adaptive');phase(1);expect(page.get_by_label('Learning window (s)',exact=True)).to_be_visible();expect(page.get_by_label('Minimum learned flow (mL/s)',exact=True)).to_have_count(0);page.get_by_label('Transition time (s)',exact=True).fill('6');expect(page.locator('.phaseValidation')).to_contain_text('not ready');click('Save profile');expect(page.locator('#profileStatus')).to_contain_text('Adaptive profile requires');assert page.evaluate('fixture.calls.filter(x=>x.method!=="GET").length')==count
    page.get_by_label('Transition time (s)',exact=True).fill('4.125');phase(0);page.get_by_label('Phase duration (s)',exact=True).fill('0');phase(2);expect(page.get_by_label('Minimum learned flow (mL/s)',exact=True)).to_be_visible();expect(page.get_by_label('Learning window (s)',exact=True)).to_have_count(0);page.get_by_label('End target (mL/s)',exact=True).fill('1.75');phase(1);expect(page.get_by_label('Transition time (s)',exact=True)).to_have_value('4.125');expect(page.locator('.phaseValidation')).to_be_empty();assert page.evaluate('fixture.calls.filter(x=>x.method!=="GET").length')==count
    click('Save profile');ready(2);r=page.evaluate('fixture.records.at(-1).recipe');assert r['format']=='gaggia-native-v3' and r['phases'][0]['stop'][0]==0 and r['phases'][1]['target'][4]==4125 and r['phases'][2]['target'][1]==1.75 and r['stop']==[-1,36,-1]
    page.get_by_role('button',name='Edit',exact=True).last.click();expect(page.get_by_label('Profile name',exact=True)).to_have_value('Guided adaptive');expect(page.locator('.profileStudio svg')).to_be_visible();phase(2);expect(page.get_by_label('End target (mL/s)',exact=True)).to_have_value('1.75');click('Discard draft');page.locator('[data-profile-pane="library"]').click();page.get_by_role('button',name='Delete',exact=True).last.click();ready(1)
    # Integrated graph edits and stage switches, including saved native body.
    click('New profile');page.get_by_label('Profile name',exact=True).fill('Studio stage test');page.get_by_label('End target (bar)',exact=True).fill('4');page.get_by_label('Phase duration (s)',exact=True).fill('10')
    graph=page.locator('.profileStudio svg');page.get_by_text('Enable or skip stages',exact=True).click();page.get_by_text('+ Add phase',exact=True).click();expect(graph.locator('[data-stage-band]')).to_have_count(1);expect(page.get_by_label('Enable stage 1',exact=True)).to_be_disabled()
    for stage,mode,target,seconds,ramp in [('0','flow','2','5',''),('1','pressure','1','4',''),('2','pressure','3','7','2')]:
        page.get_by_label('Stage type',exact=True).select_option(stage);page.get_by_label('Stage control',exact=True).select_option(mode);page.get_by_label('Stage target',exact=True).fill(target);page.get_by_label('Duration (s)',exact=True).fill(seconds);page.get_by_label('Ramp duration (s)',exact=True).fill(ramp);page.get_by_label('Insert stage',exact=True).select_option('0');click('Add named stage')
    expect(graph.locator('[data-stage-band]')).to_have_count(4);expect(page.locator('.studioSwitches')).to_contain_text('Preinfusion');expect(page.locator('.studioSwitches')).to_contain_text('Soak / bloom')
    handle=graph.locator('[data-phase="2"][data-studio-handle="target"]');handle.scroll_into_view_if_needed();box=handle.bounding_box();assert box;page.mouse.move(box['x']+box['width']/2,box['y']+box['height']/2);page.mouse.down();page.mouse.move(box['x']+box['width']/2,box['y']+box['height']/2-14,steps=4);page.mouse.up();assert float(page.get_by_label('End target (mL/s)',exact=True).input_value())>2
    handle=graph.locator('[data-phase="0"][data-studio-handle="ramp"]');handle.focus();handle.press('ArrowRight');expect(page.get_by_label('Transition time (s)',exact=True).first).to_have_value('2.1')
    page.locator('.profileWorkspace details').filter(has_text='Enable or skip stages').evaluate('(e)=>e.open=true');page.get_by_label('Enable stage 3',exact=True).uncheck();expect(graph.locator('[data-stage-band]')).to_have_count(3);expect(graph.locator('[data-phase="2"]')).to_have_count(0);page.locator('.profileWorkspace details').filter(has_text='Enable or skip stages').evaluate('(e)=>e.open=true');page.get_by_label('Enable stage 3',exact=True).check();expect(graph.locator('[data-stage-band]')).to_have_count(4);page.locator('.phaseNav button').nth(2).click();assert float(page.get_by_label('End target (mL/s)',exact=True).input_value())>2
    page.locator('.profileWorkspace details').filter(has_text='Enable or skip stages').evaluate('(e)=>e.open=true');page.get_by_label('Enable stage 3',exact=True).uncheck();click('Undo profile edit');expect(graph.locator('[data-stage-band]')).to_have_count(4);page.locator('.profileWorkspace details').filter(has_text='Enable or skip stages').evaluate('(e)=>e.open=true');page.get_by_label('Enable stage 3',exact=True).uncheck();click('Save profile');ready(2);recipe=page.evaluate('fixture.records.at(-1).recipe');assert len(recipe['phases'])==3 and all(p['predictive'][0] for p in recipe['phases']);assert recipe['phases'][0]['target'][4]==2100;assert 'editorName' not in str(recipe);page.locator('[data-profile-pane="library"]').click();page.get_by_role('button',name='Delete',exact=True).last.click();ready(1)
    print('Profile Studio DOM: named stage insertion, actual pointer drag, keyboard ramp edit, toggles remove all handles and restore values, filtered save passed.')
    # Simulate a local HMI edit while a separate browser draft is dirty.
    page.get_by_role('button',name='Edit',exact=True).first.click();page.get_by_label('Profile name',exact=True).fill('Unsent local draft');count=page.evaluate('fixture.calls.filter(x=>x.method!=="GET").length');revision=page.evaluate('fixture.records[0].revision+1');page.evaluate('fixture.records[0].revision++;fixture.gen++');expect(page.locator('#recipes')).to_contain_text(f'revision {revision}',timeout=12000);expect(page.get_by_label('Profile name',exact=True)).to_have_value('Unsent local draft');expect(page.locator('#saveProfile')).to_be_disabled();expect(page.locator('#draftIdentity')).to_contain_text('Catalog changed');assert page.evaluate('fixture.calls.filter(x=>x.method!=="GET").length')==count;click('Discard draft')
    page.locator('#controlPanel').click();click('Machine settings');expect(page.locator('#currentDefault')).to_contain_text('93.0');expect(page.locator('#runtimeStatus')).to_contain_text('Physical output authority: disabled');expect(page.locator('#runtimeStatus')).to_contain_text('Profile storage: RAM differs');page.locator('#brewDefault').fill('94.5');page.locator('#applySettings').click();expect(page.locator('#settingsStatus')).to_contain_text('rejected: busy');assert page.evaluate('fixture.settingDeci')==930
    # Queue a mutation while a background read is deliberately held open.
    # It must occupy the very next serialized slot, without another poll.
    page.evaluate("""() => {fixture.settingBusy=false;window.priorityProbe={order:[],held:false,release:null};}""")
    for _ in range(120):
        if page.evaluate('Boolean(priorityProbe.held && priorityProbe.release)'):break
        page.wait_for_timeout(100)
    assert page.evaluate('Boolean(priorityProbe.held && priorityProbe.release)'), 'No held background read'
    page.locator('#brewDefault').fill('94.5');page.locator('#applySettings').click();assert page.evaluate("!priorityProbe.order.some(x=>x.method==='PUT')")
    page.evaluate('priorityProbe.releaseAt=performance.now();priorityProbe.release()');expect(page.locator('#settingsStatus')).to_have_text('Controller accepted the setting in RAM. Check storage status below for durable confirmation.');expect(page.locator('#currentDefault')).to_contain_text('94.5');assert page.evaluate('fixture.settingRev')==2
    assert page.evaluate("""(()=>{const p=priorityProbe,i=p.order.findIndex(x=>x.path==='/api/v1/runtime');const next=p.order[i+1];return next?.path.startsWith('/api/v1/settings/')&&next.method==='PUT'&&next.at-p.releaseAt<1000;})()""")
    print('PASS: user mutation takes the next slot after a held background read.')
    
    if page.locator('#backDashboard').is_visible(): page.locator('#backDashboard').click()
    click('Live extraction');page.locator('#controlPanel').click();click('Machine settings');expect(page.locator('#currentDefault')).to_contain_text('94.5');
    expect(page.locator('#legacySettings [data-legacy]')).to_have_count(6)
    for removed in ('powerLineFrequency','pumpFlowAtZero','scalesF1','scalesF2','mainDivider','brewDivider','ledState','ledDisco','ledR','ledG','ledB','hpwr','warmupState'):
        expect(page.locator('#legacy-'+removed)).to_have_count(0)
    expect(page.locator('#legacy-steamSetPoint')).to_be_disabled();expect(page.locator('#legacyPreviewActions')).to_be_hidden();expect(page.locator('#legacyMode')).to_contain_text('Reference only')
    # Actual calibration browser path with a synthetic controller-owned ticket.
    page.locator('#controlPanel').click();click('Calibration');expect(page.locator('#wizardStatus')).to_contain_text('No locally authorized');expect(page.locator('#wizardEntry')).to_be_hidden()
    page.evaluate("fixture.calibration={schema:1,available:true,session:'1',ticket:'3',state:6,kind:2,index:2,total:3,revision:1,can_measure:true,review_accepted:false,verification:[{ticket:'3',legacy_ml:123.5,candidate_ml:112.4,legacy_g:123.28,candidate_g:112.2,actual_ml:null,actual_g:null,legacy_error_percent:null,candidate_error_percent:null,uncertainty_ml:null,accepted:false}]}")
    expect(page.locator('#wizardEntry')).to_be_visible();expect(page.locator('#wizardStatus')).to_contain_text('stage 3 / 3');expect(page.locator('#wizardReports')).to_contain_text('123.28 g');expect(page.locator('#wizardReports')).to_contain_text('awaiting measurement')
    for name,value in [('wizardGross','121.8'),('wizardTare','10'),('wizardResolution','0.1'),('wizardTemp','20'),('wizardTempUncertainty','1'),('wizardInstrument','0.2')]:page.locator('#'+name).fill(value)
    click('Submit measurement');expect(page.locator('#wizardEntry')).to_be_hidden();assert page.evaluate('fixture.calls.filter(x=>x.path.endsWith("/calibration/measurement")).length')==1
    assert page.evaluate('JSON.parse(fixture.calls.filter(x=>x.path.endsWith("/calibration/measurement")).at(-1).body)')==['1','3',0,0,121.8,10,.1,20,1,.2]
    page.evaluate("Object.assign(fixture.calibration.verification[0],{actual_ml:111.8,actual_g:111.6,legacy_error_percent:10.47,candidate_error_percent:.54,uncertainty_ml:.2,accepted:true})")
    expect(page.locator('#wizardReports')).to_contain_text('factory error 10.47%');expect(page.locator('#wizardReports')).to_contain_text('comparison error 0.54%');expect(page.locator('#wizardReports')).to_contain_text('111.60 g');expect(page.locator('#wizardReports')).to_contain_text('uncertainty ±0.20 mL')
    page.evaluate('fixture.calibration.verification[0].candidate_error_percent=null');expect(page.locator('#wizardStatus')).to_contain_text('Calibration status unavailable');expect(page.locator('#wizardReports')).to_be_empty();expect(page.locator('#wizardEntry')).to_be_hidden();assert page.evaluate('fixture.calls.filter(x=>x.path.endsWith("/calibration/measurement")).length')==1
    assert page.evaluate('fixture.max')==1;assert not errors,errors;click('Sign out');expect(page.locator('#login')).to_be_visible()
    # A separate locked operational composition: the real browser controls are
    # tested with a deterministic API; no machine, RF, or Internet access.
    page=browser.new_page(viewport={'width':1050,'height':850});errors=[];page.on('pageerror',lambda e:errors.append(str(e)))
    page.evaluate(MOCK);page.evaluate('fixture.interfaceOnly=true');page.set_content(html)
    page.get_by_label('Owner password').fill('synthetic-only');page.get_by_role('button',name='Sign in',exact=True).click()
    expect(page.locator('#commissioningNotice')).to_contain_text('session-only (RAM)')
    page.get_by_role('button',name='Profiles',exact=True).click();ready(0)
    expect(page.locator('#manageFavorites')).to_be_hidden();expect(page.locator('[data-profile-pane="favorites"]')).to_be_visible()
    page.locator('[data-profile-filter="online"]').click();page.locator('[data-profile-pane="favorites"]').click();expect(page.locator('#manageFavorites')).to_be_visible();expect(page.get_by_label('Favorite 1',exact=True)).to_be_visible();expect(page.locator('#profilePaneLibrary')).to_be_hidden();expect(page.locator('#profilePaneEditor')).to_be_hidden();expect(page.locator('[data-profile-pane="favorites"]')).to_have_attribute('aria-pressed','true');page.locator('[data-profile-pane="library"]').click();expect(page.locator('#profileFilter')).to_have_value('online')
    page.locator('[data-profile-filter="all"]').click()
    page.get_by_role('button',name='New profile',exact=True).click();page.get_by_label('Profile name',exact=True).fill('Locked draft');page.get_by_label('End target (bar)',exact=True).fill('7');page.get_by_label('Phase duration (s)',exact=True).fill('20');page.get_by_role('button',name='Save profile',exact=True).click();ready(1)
    expect(page.locator('#profileStatus')).to_contain_text('RAM');expect(page.get_by_role('button',name='Use profile',exact=True)).to_be_disabled()
    page.locator('[data-profile-pane="favorites"]').click();page.get_by_label('Favorite 1',exact=True).select_option('1');expect(page.locator('#profileStatus')).to_contain_text('session only');ready(1)
    page.locator('#controlPanel').click();page.get_by_role('button',name='Network',exact=True).click();page.locator('#wifiOpen').click();page.get_by_role('button',name='Scan for networks',exact=True).click()
    expect(page.locator('#wifiStatus')).to_contain_text('Scan complete');expect(page.locator('.wifiRow')).to_contain_text('Test');expect(page.locator('#wifiProtectedSave')).to_be_hidden();expect(page.locator('#wifiProtectedForget')).to_be_hidden()
    assert page.evaluate('fixture.scanRequested');assert not errors,errors
    print('Locked operational browser fixture: dedicated favorites navigation from online filter, RAM save/favorite, disabled selection, and scan results passed.')
    browser.close()
print('Real Chromium DOM under embedded hash CSP, synthetic API: create/edit/revisit, v2 temperature fields, phase duplication/reordering/removal, favorites, pending/busy/applied selection, export, raw duplicate import, UTF-8 and size rejection, native file import, lost write, stale draft, explicit copy, delete, hidden queued cancellation, logout; community inspection, exact raw file, invalid UTF-8/oversize/duplicate rejection and no mutation; max one in-flight request. Guided adaptive draft validation and explicit save/reopen also passed. Calibration frozen/actual units, both errors, uncertainty, one measurement and malformed-report clearing also passed. No actual target network.')
