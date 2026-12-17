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
csp=re.search(r'inline constexpr char DashboardCsp\[\]="([^"]+)";',asset)[1]
# Meta supports the script/style hashes; frame-ancestors is a header-only rule.
html=html.replace('<head>','<head><meta http-equiv="Content-Security-Policy" content="'+csp.replace("; frame-ancestors 'none'",'')+'">',1)
MOCK=r'''() => {
const timer=window.setTimeout.bind(window);window.setTimeout=(fn,ms,...args)=>timer(fn,ms===1000?30:ms,...args);
const S=window.fixture={gen:0,next:1,records:[],favorites:[0,0,0,0,0],calls:[],pending:null,ticket:0,busy:0,max:0,selectionState:'busy',lost:false,settingRev:1,settingDeci:930,settingPending:null,settingTicket:0,settingBusy:true};window.confirm=()=>true;
const reply=(code,body)=>new Response(code===204?null:JSON.stringify(body),{status:code,headers:{'Content-Type':'application/json'}});
window.fetch=async(path,o)=>{const method=o.method||'GET',headers=o.headers||{};S.calls.push({path,method,body:o.body===undefined?null:typeof o.body==='string'?o.body:'[password]'});S.max=Math.max(S.max,++S.busy);try{
 await new Promise((resolve,reject)=>{if(o.signal.aborted)return reject(Error('cancelled'));o.signal.addEventListener('abort',()=>reject(Error('cancelled')),{once:true});timer(resolve,5)});
 if(!path.startsWith('/api/v1/')||o.credentials!=='omit'||o.cache!=='no-store'||o.redirect!=='error')throw Error('unsafe request');
 if(path.endsWith('/login'))return reply(201,{session:'a'.repeat(64),csrf:'b'.repeat(64)});
 if(headers.Authorization!=='Bearer '+'a'.repeat(64))return reply(401,{});
 if(method!=='GET'&&headers['X-CSRF-Token']!=='b'.repeat(64))return reply(403,{});
 const a=path.split('/').slice(3);const [kind,g,id,rev]=a;
 if(kind==='logout')return reply(204,null);
 if(kind==='settings'){
   if(method==='GET'&&a.length===1)return reply(200,{revision:S.settingRev,brew_temperature_deci_c:S.settingDeci});
   if(method==='PUT'&&Number(g)===S.settingRev&&!S.settingPending){S.settingPending={ticket:++S.settingTicket,deci:Number(o.body)};return reply(202,{ticket:S.settingTicket,state:'pending'})}
   if(method==='GET'&&g==='receipt'&&S.settingPending&&Number(id)===S.settingPending.ticket){const x=S.settingPending;S.settingPending=null;if(!S.settingBusy&&x.deci!==S.settingDeci){S.settingDeci=x.deci;S.settingRev++}return reply(200,{ticket:x.ticket,state:S.settingBusy?'busy':'applied',revision:S.settingRev,brew_temperature_deci_c:S.settingDeci})}
   return reply(409,{})
 }
 if(kind==='community'&&g==='preview'){if(headers['Content-Type']!=='application/json')return reply(415,{});if(o.body.includes('duplicate'))return reply(400,{});return reply(200,{schema:1,executable:false,screening:'unsupported',profile_gaps:1,issues:0,phase_count:2,active_phases:1,temperature_token:'9.3e1',phases:[{type:'FLOW',skip:true,curve:'LINEAR',start_token:'0',end_token:'2.000',gaps:256,issues:8},{type:'MANUAL',skip:null,curve:null,start_token:null,end_token:null,gaps:32,issues:1}]})}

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
    ready(0);community=page.locator('#communityFile');raw_community='{"name":"<script>","waterTemperature":9.3e1,"phases":[{"type":"FLOW","skip":true,"target":{"end":2.000,"curve":"LINEAR"}},{"type":"MANUAL"}]}'
    community.set_input_files({'name':'bad.json','mimeType':'application/json','buffer':b'\xff'});expect(page.locator('#communityStatus')).to_contain_text('File not inspected')
    community.set_input_files({'name':'oversize.json','mimeType':'application/json','buffer':b'x'*16385});expect(page.locator('#communityStatus')).to_contain_text('16,384 bytes')
    community.set_input_files({'name':'community.json','mimeType':'application/json','buffer':raw_community.encode()});expect(page.locator('#communityReport')).to_contain_text('Volume-based ramp');expect(page.locator('#communityReport')).to_contain_text('2.000');expect(page.locator('#communityReport')).to_contain_text('Manual phase');expect(page.locator('#communityStatus')).to_contain_text('nothing saved');assert page.evaluate('fixture.calls.filter(x=>x.path.endsWith("/community/preview")).at(-1).body')==raw_community;assert page.evaluate('fixture.gen')==0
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
    click('Machine settings');expect(page.locator('#currentDefault')).to_contain_text('93.0');page.locator('#brewDefault').fill('94.5');click('Apply when idle');expect(page.locator('#settingsStatus')).to_contain_text('rejected: busy');assert page.evaluate('fixture.settingDeci')==930
    page.evaluate('fixture.settingBusy=false');page.locator('#brewDefault').fill('94.5');click('Apply when idle');expect(page.locator('#settingsStatus')).to_contain_text('RAM-only');expect(page.locator('#currentDefault')).to_contain_text('94.5');assert page.evaluate('fixture.settingRev')==2
    click('Live extraction');click('Machine settings');expect(page.locator('#currentDefault')).to_contain_text('94.5');
    assert page.evaluate('fixture.max')==1;assert not errors,errors;click('Sign out');expect(page.locator('#login')).to_be_visible();browser.close()
print('Real Chromium DOM under embedded hash CSP, synthetic API: create/edit/revisit, v2 temperature fields, phase duplication/reordering/removal, favorites, pending/busy/applied selection, export, raw duplicate import, UTF-8 and size rejection, native file import, lost write, stale draft, explicit copy, delete, hidden queued cancellation, logout; community inspection, exact raw file, invalid UTF-8/oversize/duplicate rejection and no mutation; max one in-flight request. No actual target network.')
