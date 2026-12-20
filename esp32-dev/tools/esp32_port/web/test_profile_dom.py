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
html=html.replace('data-delivery-capture="enabled"','data-delivery-capture="disabled"',1)
csp=re.search(r'inline constexpr char DashboardCsp\[\]="([^"]+)";',asset)[1]
# Meta supports the script/style hashes; frame-ancestors is a header-only rule.
html=html.replace('<head>','<head><meta http-equiv="Content-Security-Policy" content="'+csp.replace("; frame-ancestors 'none'",'')+'">',1)
MOCK=r'''() => {
const timer=window.setTimeout.bind(window);window.setTimeout=(fn,ms,...args)=>timer(fn,ms===1000?30:ms,...args);
const S=window.fixture={gen:0,next:1,records:[],favorites:[0,0,0,0,0],calls:[],pending:null,ticket:0,busy:0,max:0,selectionState:'busy',lost:false,settingRev:1,settingDeci:930,settingPending:null,settingTicket:0,settingBusy:true,calibration:{schema:1,available:false}};window.confirm=()=>true;
const reply=(code,body)=>new Response(code===204?null:JSON.stringify(body),{status:code,headers:{'Content-Type':'application/json'}});
window.fetch=async(path,o)=>{const method=o.method||'GET',headers=o.headers||{};S.calls.push({path,method,body:o.body===undefined?null:typeof o.body==='string'?o.body:'[password]'});S.max=Math.max(S.max,++S.busy);try{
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

 if(kind==='runtime')return reply(200,{schema:1,launch:2,initialized:31,failed:0,exited:0,enrollment:3,enrollment_failure:0,network_allowed:true,listener_active:true,physical_authority:false,profile_storage:3,settings_storage:2});
 if(kind==='telemetry')return reply(200,{schema:1,fresh:false});
 if(kind==='shot')return reply(200,{schema:1,shot_id:'0',first_ordinal:'0',count:0});
 if(kind==='catalog'&&a.length===1)return reply(200,{generation:S.gen});
 if(kind==='selection'){if(!S.pending||Number(g)!==S.pending.ticket)return reply(404,{});if(S.pending.poll++===0)return reply(200,{ticket:S.pending.ticket,state:'pending'});const p=S.pending;S.pending=null;return reply(200,{ticket:p.ticket,id:p.id,revision:p.revision,state:S.selectionState})}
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
    page.evaluate(MOCK);page.set_content(html);page.get_by_label('Owner password').fill('synthetic-only');page.get_by_role('button',name='Sign in',exact=True).click();page.get_by_role('button',name='Profile library').click()
    def ready(count):expect(page.locator('#catalogState')).to_contain_text(f'{count} / 8 resident profiles',timeout=10000)
    def click(name):page.get_by_role('button',name=name,exact=True).click()
    ready(0)
    # Exercise the optional public catalog UI using deterministic public HTTPS fixtures.
    page.evaluate(r"""() => {const f=window.fetch, raw='{"name":"<script>","waterTemperature":9.3e1,"phases":[{"type":"FLOW","skip":true,"target":{"end":2.000,"curve":"LINEAR"}},{"type":"MANUAL"}]}', sha='a'.repeat(40), size=new TextEncoder().encode(raw).length;window.publicCalls=[];window.fetch=async(url,o)=>{if(!url.startsWith('https://'))return f(url,o);publicCalls.push({url,credentials:o.credentials,headers:o.headers,redirect:o.redirect});const result=url.endsWith('/contents/profiles?ref=community')?[{type:'file',name:'Coffee.json',path:'profiles/Coffee.json',sha,size},{type:'file',name:'Pump test.json',path:'profiles/Pump test.json',sha,size}]:{sha,size,encoding:'base64',content:btoa(raw)};return new Response(JSON.stringify(result))};document.getElementById('onlineCommunity').hidden=false;}""")
    click('Fetch community catalog');expect(page.locator('#onlineCommunityStatus')).to_contain_text('1 source files listed');page.locator('#communityChoice').select_option('Coffee.json');click('Inspect selected online recipe');expect(page.locator('#communityStatus')).to_contain_text('Inspected Coffee.json');assert page.evaluate('publicCalls.length')==2;assert page.evaluate('publicCalls.every(x=>x.credentials==="omit"&&x.redirect==="error"&&Object.keys(x.headers).length===1)');assert page.evaluate('fixture.records.length')==0;click('Discard community source')
    ready(0);click('Check RAM draft');expect(page.locator('#ramDraftStatus')).to_contain_text('No RAM draft');click('New native profile');page.get_by_label('Profile name',exact=True).fill('Volatile profile');page.get_by_label('End target (bar)',exact=True).fill('7');page.get_by_label('Phase time (ms; -1 disables, 0 is immediate)',exact=True).fill('20000');click('Keep editor draft in RAM');expect(page.locator('#ramDraftStatus')).to_contain_text('Uploaded enabled native stages');assert page.evaluate('fixture.records.length')==0;click('Discard draft');click('Open RAM draft');expect(page.get_by_label('Profile name',exact=True)).to_have_value('Volatile profile');page.evaluate('fixture.ramRev++');click('Discard machine RAM draft');expect(page.locator('#ramDraftStatus')).to_contain_text('RAM revision or catalog changed');assert page.evaluate('fixture.ramRecipe.name')=='Volatile profile';click('Check RAM draft');expect(page.locator('#ramDraftStatus')).to_contain_text('RAM draft available');click('Discard machine RAM draft');expect(page.locator('#ramDraftStatus')).to_contain_text('No RAM draft');click('Discard draft');assert page.evaluate('fixture.ticket')==0
    ready(0);community=page.locator('#communityFile');raw_community='{"name":"<script>","waterTemperature":9.3e1,"phases":[{"type":"FLOW","skip":true,"target":{"end":2.000,"curve":"LINEAR"}},{"type":"MANUAL"}]}'
    community.set_input_files({'name':'bad.json','mimeType':'application/json','buffer':b'\xff'});expect(page.locator('#communityStatus')).to_contain_text('File not inspected')
    community.set_input_files({'name':'oversize.json','mimeType':'application/json','buffer':b'x'*16385});expect(page.locator('#communityStatus')).to_contain_text('16,384 bytes')
    community.set_input_files({'name':'community.json','mimeType':'application/json','buffer':raw_community.encode()});expect(page.locator('#communityReport')).to_contain_text('Volume-based ramp');expect(page.locator('#communityReport')).to_contain_text('2.000');expect(page.locator('#communityReport')).to_contain_text('Manual phase');expect(page.locator('#communityStatus')).to_contain_text('nothing saved');assert page.evaluate('fixture.calls.filter(x=>x.path.endsWith("/community/preview")).at(-1).body')==raw_community;assert page.evaluate('fixture.gen')==0
    # Exact source fields and explicit re-inspection; no native save/selection.
    page.locator('#communityReport details').nth(2).evaluate('(e)=>e.open=true')
    page.locator('#communityReport').get_by_label('Stage name',exact=True).first.fill('Fill & soak')
    page.locator('#communityReport').get_by_label('Stage temperature (°C)',exact=True).first.fill('94.25')
    page.locator('#communityReport').get_by_label('Transition volume (mL; unsupported runtime)',exact=True).first.fill('1e1')
    expect(page.get_by_role('button',name='Export screened community JSON')).to_be_disabled()
    click('Re-inspect source edits');expect(page.locator('#communityStatus')).to_contain_text('Inspected Edited source')
    edited=page.evaluate('fixture.calls.filter(x=>x.path.endsWith("/community/preview")).at(-1).body');assert '9.3e1' in edited and '2.000' in edited and '1e1' in edited
    assert json.loads(edited)['phases'][0]['name']=='Fill & soak' and json.loads(edited)['phases'][0]['waterTemperature']==94.25
    with page.expect_download() as original_event:click('Export original community JSON')
    assert pathlib.Path(original_event.value.path()).read_text()==raw_community
    with page.expect_download() as edited_event:click('Export screened community JSON')
    assert pathlib.Path(edited_event.value.path()).read_text()==edited
    assert page.evaluate('fixture.gen')==0 and page.evaluate('fixture.ticket')==0
    community.set_input_files({'name':'duplicate.json','mimeType':'application/json','buffer':raw_community.replace('"name":','"name":"duplicate","name":').encode()});expect(page.locator('#communityStatus')).to_contain_text('Preview unavailable');expect(page.locator('#communityReport')).to_be_empty();assert page.evaluate('fixture.gen')==0
    click('New native profile');page.get_by_label('Profile name',exact=True).fill('Café <script>');page.get_by_label('Profile temperature (°C; -1 machine default)',exact=True).fill('92.5');page.get_by_label('Phase temperature (°C; -1 inherits)',exact=True).fill('96.25');page.get_by_label('End target (bar)',exact=True).fill('9');page.get_by_label('Phase time (ms; -1 disables, 0 is immediate)',exact=True).fill('30000');click('Duplicate');expect(page.locator('#draftFields fieldset')).to_have_count(3);page.get_by_label('End target (bar)',exact=True).last.fill('7');page.get_by_label('Phase temperature (°C; -1 inherits)',exact=True).last.fill('88.125');page.get_by_role('button',name='Move up',exact=True).last.click();expect(page.get_by_label('End target (bar)',exact=True).first).to_have_value('7');expect(page.get_by_label('Phase temperature (°C; -1 inherits)',exact=True).first).to_have_value('88.125');page.get_by_role('button',name='Remove',exact=True).first.click();expect(page.get_by_label('End target (bar)',exact=True)).to_have_value('9');click('Save draft');ready(1);expect(page.locator('#profileStatus')).to_contain_text('Not selected');assert page.evaluate('fixture.records[0].recipe.name')=='Café <script>';assert page.evaluate('fixture.records[0].recipe.temperature_c')==92.5;assert page.evaluate('fixture.records[0].recipe.phase_temperatures_c')==[96.25]
    click('Open / edit');expect(page.get_by_label('Profile temperature (°C; -1 machine default)',exact=True)).to_have_value('92.5');expect(page.get_by_label('Phase temperature (°C; -1 inherits)',exact=True)).to_have_value('96.25');page.get_by_label('Profile name',exact=True).fill('Revised');click('Live extraction');click('Profile library');ready(1);expect(page.get_by_label('Profile name',exact=True)).to_have_value('Revised');click('Save draft');ready(1);expect(page.locator('#recipes')).to_contain_text('revision 2')
    page.get_by_label('Favorite 1',exact=True).select_option('1');page.get_by_role('button',name='Apply slot',exact=True).first.click();expect(page.locator('#profileStatus')).to_contain_text('Favorite slot updated');ready(1);assert page.evaluate('fixture.favorites[0]')==1
    click('Select saved revision');expect(page.locator('#selectionStatus')).to_contain_text('rejected',timeout=10000);assert page.evaluate('fixture.ticket')==1
    page.evaluate("fixture.selectionState='applied'");click('Select saved revision');expect(page.locator('#selectionStatus')).to_contain_text('Controller accepted profile 1 revision 2',timeout=10000);assert page.evaluate('fixture.ticket')==2
    before=page.evaluate('fixture.ticket');page.evaluate("Array.from(document.querySelectorAll('#recipes button')).find(b=>b.textContent==='Select saved revision').click();Object.defineProperty(document,'hidden',{configurable:true,value:true});document.dispatchEvent(new Event('visibilitychange'))");expect(page.locator('#selectionStatus')).to_have_text('Selection was not submitted.');page.wait_for_timeout(100);assert page.evaluate('fixture.ticket')==before;page.evaluate("Object.defineProperty(document,'hidden',{configurable:true,value:false});document.dispatchEvent(new Event('visibilitychange'))")
    with page.expect_download() as event:click('Export saved JSON')
    download=event.value;exported=json.loads(pathlib.Path(download.path()).read_text());assert exported['name']=='Revised' and exported['temperature_c']==92.5 and exported['phase_temperatures_c']==[96.25]
    click('Import native JSON');file=page.locator('#draftFields input[type=file]');file.set_input_files({'name':'bad.json','mimeType':'application/json','buffer':b'\xff'});expect(page.locator('#profileStatus')).to_contain_text('File not loaded');file.set_input_files({'name':'oversize.json','mimeType':'application/json','buffer':b'x'*16385});expect(page.locator('#profileStatus')).to_contain_text('16,384 bytes');raw=json.dumps(page.evaluate('fixture.records[0].recipe'),ensure_ascii=False,separators=(',',':')).replace('"name":','"name":"duplicate","name":');page.locator('#draftFields textarea').fill(raw);click('Save draft');expect(page.locator('#profileStatus')).to_contain_text('Device rejected');ready(1);assert page.evaluate('fixture.calls.filter(x=>x.method==="POST"&&x.path.startsWith("/api/v1/profiles/")).at(-1).body')==raw
    raw=raw.replace('"name":"duplicate",','');file.set_input_files({'name':'native.json','mimeType':'application/json','buffer':raw.encode('utf-8')});expect(page.locator('#profileStatus')).to_contain_text('Native file loaded');expect(page.locator('#draftFields textarea')).to_have_value(raw);page.evaluate('fixture.lost=true');click('Save draft');expect(page.locator('#profileStatus')).to_contain_text('Write outcome not confirmed',timeout=10000);ready(2);assert page.evaluate('fixture.records.length')==2
    # A stale draft remains stale; refreshing does not silently rebase or resubmit.
    expect(page.locator('#saveProfile')).to_be_disabled();click('Save as new copy');ready(3);page.get_by_role('button',name='Delete',exact=True).last.click();ready(2);page.get_by_role('button',name='Delete',exact=True).last.click();ready(1)
    # An action queued and then hidden before dispatch is cancelled, not replayed.
    click('New native profile');page.get_by_label('Profile name',exact=True).fill('Hidden draft');page.get_by_label('End target (bar)',exact=True).fill('8');page.get_by_label('Phase time (ms; -1 disables, 0 is immediate)',exact=True).fill('25000');count=page.evaluate('fixture.calls.filter(x=>x.method!=="GET").length');page.evaluate("document.getElementById('saveProfile').click();Object.defineProperty(document,'hidden',{configurable:true,value:true});document.dispatchEvent(new Event('visibilitychange'))");expect(page.locator('#profileStatus')).to_contain_text('Unsent request cancelled');page.wait_for_timeout(100);assert page.evaluate('fixture.calls.filter(x=>x.method!=="GET").length')==count;page.evaluate("Object.defineProperty(document,'hidden',{configurable:true,value:false});document.dispatchEvent(new Event('visibilitychange'))")
    # Guided builder stays local until explicit save; existing advanced editor opens canonical v3.
    count=page.evaluate('fixture.calls.filter(x=>x.method!=="GET").length');click('New automatic adaptive profile');expect(page.locator('#draftFields')).to_contain_text('observation-only');expect(page.get_by_label('Planned pressure trajectory and conventional flow fallback; not measured data')).to_be_visible();
    if os.environ.get('GAGGIA_GUIDE_SCREENSHOT'):page.locator('#draftFields').screenshot(path=os.environ['GAGGIA_GUIDE_SCREENSHOT'])
    page.get_by_label('Profile name',exact=True).fill('Guided adaptive');page.get_by_label('Ramp duration (s)',exact=True).fill('6');expect(page.locator('#draftFields [role=status]')).to_contain_text('not ready');click('Save draft');expect(page.locator('#profileStatus')).to_contain_text('Adaptive profile requires');assert page.evaluate('fixture.calls.filter(x=>x.method!=="GET").length')==count
    page.get_by_label('Ramp duration (s)',exact=True).fill('4.125');page.get_by_label('Preinfusion duration (s; 0 skips)',exact=True).fill('0');page.get_by_label('Fallback flow (mL/s)',exact=True).fill('1.75');expect(page.locator('#draftFields [role=status]')).to_contain_text('4.125 s');assert page.evaluate('fixture.calls.filter(x=>x.method!=="GET").length')==count
    click('Save draft');ready(2);r=page.evaluate('fixture.records.at(-1).recipe');assert r['format']=='gaggia-native-v3' and r['phases'][0]['stop'][0]==0 and r['phases'][1]['target'][4]==4125 and r['phases'][2]['target'][1]==1.75 and r['stop']==[-1,36,-1]
    page.get_by_role('button',name='Open / edit',exact=True).last.click();expect(page.get_by_label('Profile name',exact=True)).to_have_value('Guided adaptive');expect(page.locator('#draftFields')).to_contain_text('Automatic adaptive profile');click('Open full phase editor');expect(page.locator('#draftFields')).to_contain_text('Adaptive pressure / flow (preview only)');click('Discard draft');page.get_by_role('button',name='Delete',exact=True).last.click();ready(1)
    # Integrated graph edits and stage switches, including saved native body.
    click('New native profile');page.get_by_label('Profile name',exact=True).fill('Studio stage test');page.get_by_label('End target (bar)',exact=True).fill('4');page.get_by_label('Phase time (ms; -1 disables, 0 is immediate)',exact=True).fill('10000')
    graph=page.locator('.profileStudio svg');expect(graph.locator('[data-stage-band]')).to_have_count(1);expect(page.get_by_label('Enable stage 1',exact=True)).to_be_disabled()
    for stage,mode,target,seconds,ramp in [('0','flow','2','5',''),('1','pressure','1','4',''),('2','pressure','3','7','2')]:
        page.get_by_label('Stage type',exact=True).select_option(stage);page.get_by_label('Stage control',exact=True).select_option(mode);page.get_by_label('Stage target',exact=True).fill(target);page.get_by_label('Stage duration (s)',exact=True).fill(seconds);page.get_by_label('Stage ramp (s; ramp, transition, decline)',exact=True).fill(ramp);page.get_by_label('Insert stage',exact=True).select_option('0');click('Add named stage')
    expect(graph.locator('[data-stage-band]')).to_have_count(4);expect(page.locator('.studioSwitches')).to_contain_text('Preinfusion');expect(page.locator('.studioSwitches')).to_contain_text('Soak / bloom')
    handle=graph.locator('[data-phase="2"][data-studio-handle="target"]');handle.scroll_into_view_if_needed();box=handle.bounding_box();assert box;page.mouse.move(box['x']+box['width']/2,box['y']+box['height']/2);page.mouse.down();page.mouse.move(box['x']+box['width']/2,box['y']+box['height']/2-14,steps=4);page.mouse.up();assert float(page.get_by_label('End target (mL/s)',exact=True).input_value())>2
    handle=graph.locator('[data-phase="0"][data-studio-handle="ramp"]');handle.focus();handle.press('ArrowRight');expect(page.get_by_label('Transition time (ms)',exact=True).first).to_have_value('2100')
    page.get_by_label('Enable stage 3',exact=True).uncheck();expect(graph.locator('[data-stage-band]')).to_have_count(3);expect(graph.locator('[data-phase="2"]')).to_have_count(0);page.get_by_label('Enable stage 3',exact=True).check();expect(graph.locator('[data-stage-band]')).to_have_count(4);assert float(page.get_by_label('End target (mL/s)',exact=True).input_value())>2
    page.get_by_label('Enable stage 3',exact=True).uncheck();click('Undo profile edit');expect(graph.locator('[data-stage-band]')).to_have_count(4);page.get_by_label('Enable stage 3',exact=True).uncheck();click('Save draft');ready(2);recipe=page.evaluate('fixture.records.at(-1).recipe');assert len(recipe['phases'])==3 and all(p['predictive'][0] for p in recipe['phases']);assert recipe['phases'][0]['target'][4]==2100;assert 'editorName' not in str(recipe);page.get_by_role('button',name='Delete',exact=True).last.click();ready(1)
    print('Profile Studio DOM: named stage insertion, actual pointer drag, keyboard ramp edit, toggles remove all handles and restore values, filtered save passed.')
    # Simulate a local HMI edit while a separate browser draft is dirty.
    page.get_by_role('button',name='Open / edit',exact=True).first.click();page.get_by_label('Profile name',exact=True).fill('Unsent local draft');count=page.evaluate('fixture.calls.filter(x=>x.method!=="GET").length');revision=page.evaluate('fixture.records[0].revision+1');page.evaluate('fixture.records[0].revision++;fixture.gen++');expect(page.locator('#recipes')).to_contain_text(f'revision {revision}',timeout=12000);expect(page.get_by_label('Profile name',exact=True)).to_have_value('Unsent local draft');expect(page.locator('#saveProfile')).to_be_disabled();expect(page.locator('#draftIdentity')).to_contain_text('catalog changed');assert page.evaluate('fixture.calls.filter(x=>x.method!=="GET").length')==count;click('Discard draft')
    click('Machine settings');expect(page.locator('#currentDefault')).to_contain_text('93.0');expect(page.locator('#runtimeStatus')).to_contain_text('Physical output authority: disabled');expect(page.locator('#runtimeStatus')).to_contain_text('Profile storage: RAM differs');page.locator('#brewDefault').fill('94.5');page.locator('#applySettings').click();expect(page.locator('#settingsStatus')).to_contain_text('rejected: busy');assert page.evaluate('fixture.settingDeci')==930
    page.evaluate('fixture.settingBusy=false');page.locator('#brewDefault').fill('94.5');page.locator('#applySettings').click();expect(page.locator('#settingsStatus')).to_have_text('Controller accepted the setting in RAM. Check storage status below for durable confirmation.');expect(page.locator('#currentDefault')).to_contain_text('94.5');assert page.evaluate('fixture.settingRev')==2
    click('Live extraction');click('Machine settings');expect(page.locator('#currentDefault')).to_contain_text('94.5');
    expect(page.locator('#legacySettings [data-legacy]')).to_have_count(6)
    for removed in ('powerLineFrequency','pumpFlowAtZero','scalesF1','scalesF2','mainDivider','brewDivider','ledState','ledDisco','ledR','ledG','ledB','hpwr','warmupState'):
        expect(page.locator('#legacy-'+removed)).to_have_count(0)
    expect(page.locator('#legacy-steamSetPoint')).to_be_disabled();expect(page.locator('#legacyPreviewActions')).to_be_hidden();expect(page.locator('#legacyMode')).to_contain_text('Reference only')
    # Actual calibration browser path with a synthetic controller-owned ticket.
    click('Calibration');expect(page.locator('#wizardStatus')).to_contain_text('No locally authorized');expect(page.locator('#wizardEntry')).to_be_hidden()
    page.evaluate("fixture.calibration={schema:1,available:true,session:'1',ticket:'3',state:6,kind:2,index:2,total:3,revision:1,can_measure:true,review_accepted:false,verification:[{ticket:'3',legacy_ml:123.5,candidate_ml:112.4,legacy_g:123.28,candidate_g:112.2,actual_ml:null,actual_g:null,legacy_error_percent:null,candidate_error_percent:null,uncertainty_ml:null,accepted:false}]}")
    expect(page.locator('#wizardEntry')).to_be_visible();expect(page.locator('#wizardStatus')).to_contain_text('stage 3 / 3');expect(page.locator('#wizardReports')).to_contain_text('123.28 g');expect(page.locator('#wizardReports')).to_contain_text('awaiting measurement')
    for name,value in [('wizardGross','121.8'),('wizardTare','10'),('wizardResolution','0.1'),('wizardTemp','20'),('wizardTempUncertainty','1'),('wizardInstrument','0.2')]:page.locator('#'+name).fill(value)
    click('Submit measurement');expect(page.locator('#wizardEntry')).to_be_hidden();assert page.evaluate('fixture.calls.filter(x=>x.path.endsWith("/calibration/measurement")).length')==1
    assert page.evaluate('JSON.parse(fixture.calls.filter(x=>x.path.endsWith("/calibration/measurement")).at(-1).body)')==['1','3',0,0,121.8,10,.1,20,1,.2]
    page.evaluate("Object.assign(fixture.calibration.verification[0],{actual_ml:111.8,actual_g:111.6,legacy_error_percent:10.47,candidate_error_percent:.54,uncertainty_ml:.2,accepted:true})")
    expect(page.locator('#wizardReports')).to_contain_text('factory error 10.47%');expect(page.locator('#wizardReports')).to_contain_text('comparison error 0.54%');expect(page.locator('#wizardReports')).to_contain_text('111.60 g');expect(page.locator('#wizardReports')).to_contain_text('uncertainty ±0.20 mL')
    page.evaluate('fixture.calibration.verification[0].candidate_error_percent=null');expect(page.locator('#wizardStatus')).to_contain_text('Calibration status unavailable');expect(page.locator('#wizardReports')).to_be_empty();expect(page.locator('#wizardEntry')).to_be_hidden();assert page.evaluate('fixture.calls.filter(x=>x.path.endsWith("/calibration/measurement")).length')==1
    assert page.evaluate('fixture.max')==1;assert not errors,errors;click('Sign out');expect(page.locator('#login')).to_be_visible();browser.close()
print('Real Chromium DOM under embedded hash CSP, synthetic API: create/edit/revisit, v2 temperature fields, phase duplication/reordering/removal, favorites, pending/busy/applied selection, export, raw duplicate import, UTF-8 and size rejection, native file import, lost write, stale draft, explicit copy, delete, hidden queued cancellation, logout; community inspection, exact raw file, invalid UTF-8/oversize/duplicate rejection and no mutation; max one in-flight request. Guided adaptive draft validation and explicit save/reopen also passed. Calibration frozen/actual units, both errors, uncertainty, one measurement and malformed-report clearing also passed. No actual target network.')
