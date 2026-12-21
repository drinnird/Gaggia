// Browser-only simulator extension. Never include in DashboardAsset.h or firmware.
(()=>{
 const S=window.fixture, fixtureFetch=window.fetch;
 let signedIn=false, fresh=true, offline=false;
 S.settingBusy=false;S.selectionState='applied';S.stopPrefs={revision:0,weight_g:40,volume_ml:60,seconds:30};S.displayPrefs={revision:0,zone:0,hour12:1,brightness:80,sleep_minutes:5,fahrenheit:0,return_home:0,shot_timer:1};
 const reply=(status,body)=>new Response(status===204?null:JSON.stringify(body),{status,headers:{'Content-Type':'application/json'}});
 S.thermal={revision:1,steam_c:130,brew_delta:1,durable:false};let thermalTicket=0,thermalPending=null,brewRev=1,brewChoice=null,brewPrefill=0;
 const points=Array.from({length:31},(_,i)=>({elapsed_us:i*1000000,gap_before:i===18,logical_heater_request:i%5===0?1:0,pressure_bar:i<5?i*.6:i<12?3+(i-5)*.85:i===30?0:9-(i-12)*.08,temperature_c:93+Math.sin(i/5)*.5,estimated_flow_ml_s:i<5?.4:i===30?0:1.9,estimated_weight_g:Math.max(0,(i-5)*1.424),estimated_water_ml:Math.max(0,(i-3)*1.8),logical_pump_pct:i===30?0:i<5?28:65,phase_index:i<5?0:i<12?1:2}));
 // Deterministic demo repository. No public HTTP request leaves this file.
 const demoSource=JSON.stringify({name:'Demo online gentle extraction',waterTemperature:93,phases:[{name:'Preinfusion',type:'PRESSURE',target:{start:3,end:3,curve:'INSTANT',time:0},stopConditions:{time:6000}},{name:'Decline',type:'PRESSURE',target:{start:8,end:5,curve:'LINEAR',time:24000},stopConditions:{time:24000}}]});const demoSha='a'.repeat(40),demoName='Demo online gentle extraction.json';
 const nativeExample={format:'gaggia-native-v1',name:'Demo online gentle extraction',stop:[-1,-1,-1],phases:[{predictive:[true,false,false,false,0,0,0],target:[3,3,-1,4,0],stop:[6000,-1,-1,-1,-1,-1,-1]},{predictive:[true,true,false,false,0,0,0],target:[8,5,-1,3,24000],stop:[24000,-1,-1,-1,-1,-1,-1]}]};
 let pumpState='empty',pumpToken=0;const pumpBase='/api/v1/calibration/delivery-capture',pumpBoot='fedcba9876543210';const pumpHeader=()=>{const t=1000000+200000*pumpToken;return {state:pumpState,token:pumpToken,boot_id:rcBoot,count:pumpState==='complete'?2:0,shot_id:String(pumpToken),initial_us:String(t),end_us:String(t+100000),initial_activations:'10',edge_rate:100,reference_volume_required:true}};
 // Native calibration simulation. Acceptance is derived from entered values
 // against synthetic data only; no hardware or qualification claim.
 let rcBoot=pumpBoot,rcRev=1,rcKind='none',rcState='idle',rcRefs=[],rcResult={status:0,errors:[]},rcAccepted=false,rcPending=false;
 const rcBase='/api/v1/calibration/runtime';
 const rcSnapshot=()=>({boot_id:rcBoot,revision:rcRev,enabled:true,pressure:true,temperature:true,pump:true,kind:rcKind,state:rcState,ready:!S.settingBusy,pending:rcPending,accepted:rcAccepted,count:rcRefs.length,references:rcRefs,result:rcResult,applied:false});
 const rcDemo={pressure:[0,5,10],temperature:[25,60,95],pump:[5,8,11,6,9,12]};
 function resetCalibration(){rcRev=1;rcKind='none';rcState='idle';rcRefs=[];rcAccepted=rcPending=false;rcResult={status:0,errors:[]};pumpState='empty';}
 window.fetch=async(path,o={})=>{
  if(typeof path==='string'&&path.startsWith('https://api.github.com/repos/Zer0-bit/gaggiuino/')){if(!signedIn||offline||o.signal?.aborted||o.credentials!=='omit'||o.redirect!=='error'||Object.keys(o.headers||{}).join()!=='Accept')throw Error('Offline catalog request refused');if(path.endsWith('/contents/profiles?ref=community'))return reply(200,[{type:'file',name:demoName,path:'profiles/'+demoName,size:demoSource.length,sha:demoSha}]);if(path.endsWith('/git/blobs/'+demoSha))return reply(200,{sha:demoSha,size:demoSource.length,encoding:'base64',content:btoa(demoSource)});return reply(404,{})}
  if(typeof path!=='string'||!path.startsWith('/api/v1/')||o.credentials!=='omit'||o.cache!=='no-store'||o.redirect!=='error')throw Error('Offline fixture only');
  if(o.signal?.aborted||offline)throw Error('Simulated disconnected state');
  const method=o.method||'GET', headers=o.headers||{};
  if(path==='/api/v1/login'&&method==='POST'){
   if(!(o.body instanceof Uint8Array)||new TextDecoder().decode(o.body)!=='demo')return reply(401,{});
   signedIn=true;
  }else if(!signedIn||headers.Authorization!=='Bearer '+'a'.repeat(64))return reply(401,{});
  if(method!=='GET'&&path!=='/api/v1/login'&&headers['X-CSRF-Token']!=='b'.repeat(64))return reply(403,{});
  if(path==='/api/v1/community/convert'&&method==='POST')return o.body===demoSource?reply(200,nativeExample):reply(422,{});
  if(path.startsWith('/api/v1/draft-select/')&&method==='POST'){if(S.pending||!S.ramRecipe||Number(path.split('/').at(-1))!==S.ramRev)return reply(409,{});S.pending={ticket:++S.ticket,id:0,revision:S.ramRev,poll:0};return reply(202,{ticket:S.ticket,state:'pending'})}
  if(path===rcBase&&method==='GET'){
   if(rcPending){rcPending=false;rcState=rcState==='saving'?'saved':'references';rcRev++;}
   return reply(200,rcSnapshot());
  }
  if(path.startsWith(rcBase+'/')&&method==='POST'){
   const [boot,rev,...args]=String(o.body||'').split(' '),action=path.slice(rcBase.length+1);
   if(headers['Content-Type']!=='application/octet-stream'||boot!==rcBoot||Number(rev)!==rcRev||rcPending||rcState==='saved'||(S.settingBusy&&action!=='cancel'))return reply(409,{});
   if(action==='start'&&['pressure','temperature','pump'].includes(args[0])){rcKind=args[0];rcRefs=[];rcAccepted=false;rcResult={status:0,errors:[]};rcState='references';pumpState='empty';}
   else if(action==='cancel'){const prev=rcRev;resetCalibration();rcRev=prev;}
   else if(action==='point'&&['pressure','temperature'].includes(rcKind)&&rcRefs.length<3){const v=Number(args[0]);if(!args[0]||!Number.isFinite(v)||(rcRefs.length&&v<=rcRefs.at(-1).reference))return reply(409,{});const expected=rcDemo[rcKind][rcRefs.length];rcRefs.push({reference:v,samples:16,mean_code:rcKind==='pressure'?175+110*expected:expected*4-3});rcPending=true;rcState='queued';}
   else if(action==='add'&&rcKind==='pump'&&rcRefs.length<6&&pumpState==='complete'&&Number(args[0])===pumpToken&&Number(args[1])>0){rcRefs.push({reference:Number(args[1]),shot_id:String(pumpToken)});pumpState='empty';rcState='references';}
   else if(action==='fit'&&rcDemo[rcKind]&&rcRefs.length===rcDemo[rcKind].length){const errors=rcRefs.map((x,i)=>rcDemo[rcKind][i]-x.reference);rcAccepted=errors.every(e=>Math.abs(e)<.2);rcResult={status:rcAccepted?(rcKind==='pump'?5:6):4,errors,...(rcKind==='pressure'?{slope:110,zero:175,offset:0}:rcKind==='temperature'?{slope:4,zero:0,offset:.75}:{candidate:.285,before:1.4,after:Math.sqrt(errors.slice(3).reduce((a,v)=>a+v*v,0)/3)})};rcState=rcAccepted?'accepted':'rejected';}
   else if(action==='save'&&rcAccepted){rcPending=true;rcState='saving';}
   else return reply(409,{});
   rcRev++;return reply(200,rcSnapshot());
  }
  if(path===pumpBase&&method==='GET')return reply(200,pumpHeader());
  if(path===pumpBase+'/start'&&method==='POST'){if(S.settingBusy||pumpState==='recording')return reply(409,{});pumpToken++;pumpState='recording';return reply(200,pumpHeader())}
  if(path===pumpBase+'/finish'&&method==='POST'){if(pumpState!=='recording')return reply(409,{});pumpState='complete';return reply(200,pumpHeader())}
  if(path===pumpBase+'/cancel'&&method==='POST'){pumpState='empty';return reply(200,pumpHeader())}
  if(path===pumpBase+'/page/'+pumpToken+'/0'&&method==='GET'&&pumpState==='complete'){const t=Number(pumpHeader().initial_us);return reply(200,{boot_id:rcBoot,token:pumpToken,offset:0,next:2,windows:[0,1].map(j=>({count_us:String(t+50000*(j+1)),pressure_us:String(t+50000*(j+1)-1000),activations:String(12+2*j),edge_rate:100,pressure_bar:2+pumpToken}))})}
  // Simulated controller preferences, never included in device assets.
  if(path==='/api/v1/thermal-preferences'){
   if(method==='GET')return reply(200,S.thermal);
   const m=/^([1-9][0-9]*) (1[1-3][0-9]|140) ([01])$/.exec(o.body||'');if(method!=='PUT'||!m||headers['Content-Type']!=='application/octet-stream'||Number(m[1])!==S.thermal.revision||thermalPending)return reply(409,{});
   thermalPending={ticket:++thermalTicket,steam_c:Number(m[2]),brew_delta:Number(m[3])};return reply(202,{ticket:thermalTicket,state:'pending'});
  }
  if(path==='/api/v1/thermal-preferences/receipt/'+thermalTicket&&method==='GET'&&thermalPending){const x=thermalPending;thermalPending=null;if(!S.settingBusy){if(S.thermal.steam_c!==x.steam_c||S.thermal.brew_delta!==x.brew_delta)S.thermal.revision++;S.thermal.steam_c=x.steam_c;S.thermal.brew_delta=x.brew_delta;}return reply(200,{...S.thermal,ticket:x.ticket,state:S.settingBusy?'busy':'applied'});}
  if(path==='/api/v1/brewing-preferences'){
   const selected=S.records.find(r=>r.id===brewChoice)||S.records[0];if(!selected)return reply(409,{});
   if(method==='GET')return reply(200,{revision:brewRev,generation:S.gen,id:selected.id,recipe_revision:selected.revision,prefill:brewPrefill,pending:false,applied:true,durable:false,fallback:false,startup_valid:true});
   const m=/^([1-9][0-9]*) ([0-9]+) ([1-9][0-9]*) ([1-9][0-9]*) ([01])$/.exec(o.body||'');if(method!=='PUT'||!m||headers['Content-Type']!=='application/octet-stream'||Number(m[1])!==brewRev||Number(m[2])!==S.gen||!S.records.some(r=>r.id===Number(m[3])&&r.revision===Number(m[4]))||S.settingBusy)return reply(409,{});brewChoice=Number(m[3]);brewPrefill=Number(m[5]);brewRev++;return reply(202,{});
  }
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
    const report={schema:1,executable:false,screening:raw===demoSource?'within_preview_envelope':'unsupported',profile_gaps:raw===demoSource?0:(1<<0)|(1<<18)|(1<<19),issues:0,phase_count:phases.length,active_phases:phases.filter(p=>p.skip!==true).length,temperature_token:token(['waterTemperature']),phases};checkCommunityReport(report);return reply(200,report);
   }catch(e){return reply(400,{})}
  }
  if(path==='/api/v1/telemetry'&&method==='GET')return reply(200,fresh?{schema:1,fresh:true,pressure_bar:8.8,temperature_c:93.1,estimated_flow_ml_s:1.9,estimated_weight_g:35.6,mode:'synthetic',fault:'none',shot_elapsed_us:30000000,...(S.activeSelection||{}),idle_target_c:S.settingDeci/10}:{schema:1,fresh:false});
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
 $('simProfiles').onclick=()=>{if(S.records.length){$('simStatus').textContent='Examples are available only when the demo library is empty. Existing demo drafts and recipes were not changed.';return;}const phase=(pressure,end,time,start=-1,ramp=0,limit=-1)=>({predictive:[pressure,true,false,false,0,0,0],target:[start,end,limit,ramp?3:4,ramp],stop:[time,-1,-1,-1,-1,-1,-1]});const examples=[{format:'gaggia-native-v1',name:'Demo · Classic 9 bar',stop:[-1,-1,-1],phases:[phase(true,3,6000),phase(true,9,24000,3,2000)]},{format:'gaggia-native-v1',name:'Demo · Gentle decline',stop:[-1,-1,-1],phases:[phase(true,2,8000),phase(true,8,8000,2,3000),phase(true,5,16000,8,16000)]},{format:'gaggia-native-v1',name:'Demo · Flow controlled',stop:[-1,-1,-1],phases:[phase(false,2,6000,-1,0,4),phase(false,1.8,24000,-1,0,9)]}];for(const recipe of examples)S.records.push({id:S.next++,revision:1,recipe});S.favorites[0]=S.records[0].id;S.gen++;$('simStatus').textContent='Three simulated recipes loaded. Open Profile library and refresh if needed. Not validated machine profiles.';};
 $('simCalRestart').onclick=()=>{rcBoot=(BigInt('0x'+rcBoot)+1n).toString(16).padStart(16,'0');resetCalibration();$('simStatus').textContent='Simulated restart. Calibration workflow reset; no real storage or restart.';};
 $('simCal').onclick=()=>{S.calibration=S.calibration.available?{schema:1,available:false}:{schema:1,available:true,session:'1',ticket:'3',state:6,kind:2,index:2,total:3,revision:1,can_measure:true,review_accepted:false,verification:[{ticket:'3',legacy_ml:26.0,candidate_ml:30.0,legacy_g:25.95,candidate_g:29.95,target_ml:30,previous_revision:1,actual_ml:null,actual_g:null,legacy_error_percent:null,candidate_error_percent:null,uncertainty_ml:null,accepted:false}]};show()};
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
