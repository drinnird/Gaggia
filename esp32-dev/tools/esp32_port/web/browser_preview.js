// Browser-only simulator extension. Never include in DashboardAsset.h or firmware.
(()=>{
 const S=window.fixture, fixtureFetch=window.fetch;
 let signedIn=false, fresh=true, offline=false;
 S.settingBusy=false;S.selectionState='applied';S.stopPrefs={revision:0,weight_g:40,volume_ml:60,seconds:30};S.displayPrefs={revision:0,zone:0,hour12:1,brightness:80,sleep_minutes:5,fahrenheit:0,return_home:0,shot_timer:1};
 const reply=(status,body)=>new Response(status===204?null:JSON.stringify(body),{status,headers:{'Content-Type':'application/json'}});
 const points=Array.from({length:31},(_,i)=>({elapsed_us:i*1000000,gap_before:i===18,logical_heater_request:i%5===0?1:0,pressure_bar:i<5?i*.6:i<12?3+(i-5)*.85:i===30?0:9-(i-12)*.08,temperature_c:93+Math.sin(i/5)*.5,estimated_flow_ml_s:i<5?.4:i===30?0:1.9,estimated_weight_g:Math.max(0,(i-5)*1.424),estimated_water_ml:Math.max(0,(i-3)*1.8),logical_pump_pct:i===30?0:i<5?28:65,phase_index:i<5?0:i<12?1:2}));
 window.fetch=async(path,o={})=>{
  if(typeof path!=='string'||!path.startsWith('/api/v1/')||o.credentials!=='omit'||o.cache!=='no-store'||o.redirect!=='error')throw Error('Offline fixture only');
  if(o.signal?.aborted||offline)throw Error('Simulated disconnected state');
  const method=o.method||'GET', headers=o.headers||{};
  if(path==='/api/v1/login'&&method==='POST'){
   if(!(o.body instanceof Uint8Array)||new TextDecoder().decode(o.body)!=='demo')return reply(401,{});
   signedIn=true;
  }else if(!signedIn||headers.Authorization!=='Bearer '+'a'.repeat(64))return reply(401,{});
  if(method!=='GET'&&path!=='/api/v1/login'&&headers['X-CSRF-Token']!=='b'.repeat(64))return reply(403,{});
  if(path==='/api/v1/stop-preferences'){
   if(method==='GET')return reply(200,S.stopPrefs);
   if(method!=='PUT'||headers['Content-Type']!=='application/octet-stream')return reply(400,{});
   const m=/^(0|[1-9][0-9]*) (weight|volume|time) ([1-9][0-9]{0,2})$/.exec(o.body);if(!m)return reply(400,{});
   const keys={weight:'weight_g',volume:'volume_ml',time:'seconds'},key=keys[m[2]],v=Number(m[3]);if(v>(m[2]==='time'?120:200))return reply(400,{});
   if(Number(m[1])!==S.stopPrefs.revision)return reply(409,{});if(S.stopPrefs[key]!==v){S.stopPrefs[key]=v;S.stopPrefs.revision++;}return reply(200,S.stopPrefs);
  }
  if(path==='/api/v1/display-preferences'){
   if(method==='GET')return reply(200,S.displayPrefs);
   if(method!=='PUT'||headers['Content-Type']!=='application/octet-stream')return reply(400,{});
   const raw=o.body.split(' ');if(raw.length!==8||raw.some(x=>!/^(0|[1-9][0-9]*)$/.test(x)))return reply(400,{});const v=raw.map(Number),max=[4294967295,8,1,100,60,1,1,1];if(v.some((x,i)=>!Number.isSafeInteger(x)||x>max[i])||v[3]<10)return reply(400,{});
   if(v[0]!==S.displayPrefs.revision)return reply(409,{});const keys=Object.keys(S.displayPrefs),changed=keys.slice(1).some((k,i)=>S.displayPrefs[k]!==v[i+1]);keys.slice(1).forEach((k,i)=>S.displayPrefs[k]=v[i+1]);if(changed||!S.displayPrefs.revision)S.displayPrefs.revision++;return reply(200,S.displayPrefs);
  }
  if(path==='/api/v1/clock' &&method==='GET')return reply(200,{state:'synced',utc_seconds:Math.floor(Date.now()/1000),sync_age_seconds:0,display_zone:S.displayPrefs.zone,hour12:S.displayPrefs.hour12,shot_timer:S.displayPrefs.shot_timer});
  // Offline fixture only; do not claim device screening or actual compatibility.
  if(path==='/api/v1/community/preview'&&method==='POST'){
   try{const raw=o.body;communityWorkspace(raw);const doc=JSON.parse(raw),nodes=communityFields(raw),token=p=>nodes.get(JSON.stringify(p))?.token??null;
    if(!doc.phases.some(p=>p.skip!==true)||typeof doc.waterTemperature!=='number'||doc.waterTemperature<=0)return reply(400,{});
    const phases=doc.phases.map((p,i)=>{const base=['phases',i],curve=p.target?.curve??null;let gaps=0;if(p.type==='MANUAL')gaps|=1<<5;if(p.skip===true)gaps|=1<<6;if(p.waterTemperature>0)gaps|=1<<7;if(p.target?.volume>0)gaps|=1<<8;if(p.target&&curve!=='INSTANT'&&!(p.target.start>0))gaps|=1<<9;if(p.stopConditions?.weight>0)gaps|=1<<12;if(p.name)gaps|=1<<17;return {type:p.type,skip:p.skip??null,curve,start_token:token([...base,'target','start']),end_token:token([...base,'target','end']),gaps,issues:0}});
    const report={schema:1,executable:false,screening:'unsupported',profile_gaps:(1<<0)|(1<<18)|(1<<19),issues:0,phase_count:phases.length,active_phases:phases.filter(p=>p.skip!==true).length,temperature_token:token(['waterTemperature']),phases};checkCommunityReport(report);return reply(200,report);
   }catch(e){return reply(400,{})}
  }
  if(path==='/api/v1/telemetry'&&method==='GET')return reply(200,fresh?{schema:1,fresh:true,pressure_bar:8.8,temperature_c:93.1,estimated_flow_ml_s:1.9,estimated_weight_g:35.6,mode:'synthetic',fault:'none',shot_elapsed_us:30000000}:{schema:1,fresh:false});
  if(path==='/api/v1/shot'&&method==='GET')return reply(200,{schema:1,shot_id:'1',first_ordinal:'0',count:31,state:'complete',elapsed_us:30000000,missed_slots:1});
  const trace=/^\/api\/v1\/shot\/1\/(0|[1-9][0-9]*)$/.exec(path);
  if(trace&&method==='GET'){const first=Number(trace[1]);if(first>=31)return reply(409,{});const page=points.slice(first,first+16);return reply(200,{schema:1,shot_id:'1',first_ordinal:trace[1],next_ordinal:String(first+page.length),available_end:'31',points:page});}
  if(/^\/api\/v1\/profiles\/\d+$/.test(path)&&method==='POST'&&S.records.length>=8)return reply(409,{});
  if(S.calls.length>=200)S.calls.splice(0,S.calls.length-199);
  const result=await fixtureFetch(path,o);
  if(path==='/api/v1/logout'&&result.status===204)signedIn=false;
  return result;
 };
 const $=id=>document.getElementById(id);
 function show(){ $('simStatus').textContent=`Connection: ${offline?'failed':'available'} | Telemetry: ${fresh?'fresh':'missing'} | Controller fixture: ${S.settingBusy?'busy':'idle'} | Next create reply: ${S.lost?'lost':'normal'} | Calibration fixture: ${S.calibration.available?'loaded':'unavailable'}`; }
 $('simFresh').onclick=()=>{fresh=!fresh;show()};
 $('simBusy').onclick=()=>{S.settingBusy=!S.settingBusy;S.selectionState=S.settingBusy?'busy':'applied';show()};
 $('simOffline').onclick=()=>{offline=!offline;show()};
 $('simConflict').onclick=()=>{S.gen++;if(S.records.length)S.records[0].revision++;show()};
 $('simLost').onclick=()=>{S.lost=!S.lost;show()};
 $('simRevoke').onclick=()=>{signedIn=false;show()};
 $('simCal').onclick=()=>{S.calibration=S.calibration.available?{schema:1,available:false}:{schema:1,available:true,session:'1',ticket:'3',state:6,kind:2,index:2,total:3,revision:1,can_measure:true,review_accepted:false,verification:[{ticket:'3',legacy_ml:123.5,candidate_ml:112.4,legacy_g:123.28,candidate_g:112.2,actual_ml:null,actual_g:null,legacy_error_percent:null,candidate_error_percent:null,uncertainty_ml:null,accepted:false}]};show()};
 // Offline-only draft; no API or persistent storage.
 const fields=Array.from(document.querySelectorAll('#legacySettings [data-legacy]'));
 const defaults=fields.map(f=>f.value);let applied=defaults.slice();
 const draftStatus=$('legacyDraftStatus');const setDraft=values=>fields.forEach((f,i)=>{f.value=values[i]});
 const refreshDraft=()=>{draftStatus.textContent=fields.some((f,i)=>f.value!==applied[i])?'Unsaved preview edits · no device effect.':'Preview draft matches last applied browser-memory values · no device effect.';};
 $('legacySettings').disabled=false;$('legacyPreviewActions').hidden=false;
 $('legacyMode').textContent='OFFLINE PREVIEW ONLY · Edit original factory defaults. Applying updates browser memory only, never the ESP32. Refresh to reset.';
 fields.forEach(f=>f.addEventListener('input',refreshDraft));
 $('legacyApply').onclick=()=>{const invalid=fields.find(f=>!f.checkValidity());if(invalid){draftStatus.textContent='Invalid preview value: '+invalid.dataset.legacy+'. Nothing applied.';return;}applied=fields.map(f=>f.value);draftStatus.textContent='Preview draft applied in browser memory only. No controller update or flash write.';};
 $('legacyDiscard').onclick=()=>{setDraft(applied);refreshDraft()};
 $('legacyReset').onclick=()=>{setDraft(defaults);refreshDraft()};refreshDraft();
 show();
})();
