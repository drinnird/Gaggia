'use strict';
// Browser-only native profile workspace. Device remains the authority on
// recipe limits, revisions, permissions and controller selection.
const uint32=v=>Number.isInteger(v)&&v>=0&&v<=4294967295;
const positiveId=v=>uint32(v)&&v!==0;
const utf8len=v=>new TextEncoder().encode(v).length;
const nativeName=v=>typeof v==='string'&&utf8len(v)>0&&utf8len(v)<=96&&/[^ ]/.test(v)&&!/[\u0000-\u001f\u007f-\u009f\u2028\u2029\u202a-\u202e\u2066-\u2069]/u.test(v)&&!Array.from(v).some(c=>c.length===1&&c.charCodeAt(0)>=0xd800&&c.charCodeAt(0)<=0xdfff);
const exactKeys=(v,keys)=>v!==null&&typeof v==='object'&&!Array.isArray(v)&&Object.keys(v).length===keys.length&&keys.every(k=>Object.hasOwn(v,k));
const list=(v,n)=>Array.isArray(v)&&v.length===n;
const numeric=v=>typeof v==='number'&&Number.isFinite(v)&&(v===-1||v>=0);
const whole=v=>numeric(v)&&Number.isSafeInteger(v);
const curves=['Ease in/out','Ease in','Ease out','Linear','Instant'];
const globals=['Time (ms; -1 disables)','Estimated weight (g; -1 disables)','Water (mL; -1 disables)'];
const stops=['Phase time (ms; -1 disables, 0 is immediate)','Pressure above (bar)','Pressure below (bar)','Flow above (mL/s)','Flow below (mL/s)','Estimated weight (g)','Phase water (mL)'];
const flags=['Pressure mode (unchecked = flow)','Preinfusion finished','Soak enabled','Reduce rising flow'];
const metadata=['Legacy preinfusion target','Legacy multi-flow start','Legacy transition-flow start'];
function checkNative(v){
  const v3=v&&v.format==='gaggia-native-v3',v2=v3||v&&v.format==='gaggia-native-v2',keys=['format','name','stop','phases'];if(v2)keys.push('temperature_c','phase_temperatures_c');if(v3)keys.push('adaptive');
  if(!exactKeys(v,keys)||(!v2&&v.format!=='gaggia-native-v1')||!nativeName(v.name)||!list(v.stop,3)||!whole(v.stop[0])||!v.stop.slice(1).every(numeric)||!Array.isArray(v.phases)||v.phases.length<1||v.phases.length>16)throw Error('Invalid native profile structure or name.');
  for(const p of v.phases){if(!exactKeys(p,['predictive','target','stop'])||!list(p.predictive,7)||!p.predictive.slice(0,4).every(x=>typeof x==='boolean')||!p.predictive.slice(4).every(x=>numeric(x)&&x>=0)||!list(p.target,5)||!p.target.slice(0,3).every(numeric)||!Number.isInteger(p.target[3])||p.target[3]<0||p.target[3]>4||!whole(p.target[4])||p.target[4]<0||!list(p.stop,7)||!whole(p.stop[0])||!p.stop.slice(1).every(numeric))throw Error('Invalid native phase structure.');}
  if(v2){const temp=t=>numeric(t)&&(t===-1||t>10);if(!temp(v.temperature_c)||!list(v.phase_temperatures_c,v.phases.length)||!v.phase_temperatures_c.every(temp)||(!v3&&v.temperature_c===-1&&v.phase_temperatures_c.every(t=>t===-1)))throw Error('Invalid native temperature overrides.');}
  if(v3){const a=v.adaptive;if(!list(a,8)||!a.slice(0,4).every(whole)||!a.slice(4).every(x=>numeric(x)&&x>0)||a[0]<0||a[0]+1>=v.phases.length||a[1]<3||a[1]>16||a[2]<1||a[2]>65535||a[3]<1||a[2]*(a[1]-1)>a[3]||a[4]>a[5])throw Error('Invalid adaptive observation parameters.');const learn=v.phases[a[0]],flow=v.phases[a[0]+1];if(!learn.predictive[0]||!learn.predictive[1]||learn.predictive[2]||learn.target[1]<=0||learn.stop[0]<a[3]||learn.target[4]>learn.stop[0]-a[3]||flow.predictive[0]||flow.target[1]<a[4]||flow.target[1]>a[5]||flow.target[2]<=0)throw Error('Adaptive profile requires a finished-preinfusion pressure phase with stable timed window, followed by a restricted conventional flow fallback.');}
  return v;
}
function nativeImport(text){
  // Do NOT stringify parsed input: duplicate fields, exact decimal tokens,
  // unknown keys and other invalid input must not be silently normalized.
  if(typeof text!=='string'||!text.length||utf8len(text)>16384)throw Error('Native JSON must be 1–16,384 UTF-8 bytes.');
  checkNative(JSON.parse(text));return text;
}
function freshPhase(){return {temperature:'-1',predictive:[true,false,false,false,'0','0','0'],target:['-1','','-1',4,'0'],stop:['','-1','-1','-1','-1','-1','-1']}}
function freshDraft(generation){return {generation,id:0,revision:0,mode:'fields',name:'',temperature:'-1',stop:['-1','-1','-1'],phases:[freshPhase()]}}
// Example template is a local draft, not a qualified setpoint or a command.
// Reuse the existing phase/schema serializer; no second profile representation.
function freshAdaptiveDraft(generation){
  const d=freshDraft(generation),pre=freshPhase(),learn=freshPhase(),flow=freshPhase();
  d.name='Adaptive espresso (example)';d.stop[1]='36';d.guided=true;
  pre.target[1]='2';pre.stop[0]='5000';
  learn.predictive[1]=true;learn.target=['-1','9','-1',3,'5000'];learn.stop[0]='7000';
  flow.predictive[0]=false;flow.predictive[1]=true;flow.target=['-1','2','9',3,'1000'];flow.stop[0]='-1';
  d.phases=[pre,learn,flow];d.adaptive=['1','5','200','2000','0.8','3.5','0.5','1'];return d;
}
// Seconds are a presentation unit only. Reject sub-ms precision rather than
// silently round the recipe. The native representation remains integer ms.
function secondsToMs(s){
  if(typeof s!=='string'||!/^\d{1,7}(\.\d{1,3})?$/.test(s))return '';
  const [whole,fraction='']=s.split('.');const ms=Number(whole)*1000+Number(fraction.padEnd(3,'0'));
  return Number.isSafeInteger(ms)&&ms<=2147483647?String(ms):'';
}
// Reopen only recipes whose hidden fields exactly match the guide's model.
// Any extra stop, per-phase temperature or advanced legacy metadata stays in
// the complete phase editor. No normalization or silent recipe conversion.
function guidedShape(r){
  if(r.format!=='gaggia-native-v3'||r.adaptive[0]!==1||r.phases.length!==3||r.stop[0]!==-1||r.stop[2]!==-1||r.phase_temperatures_c.some(t=>t!==-1))return false;
  const [pre,learn,flow]=r.phases;
  const meta=(p,pressure,finished)=>p.predictive[0]===pressure&&p.predictive[1]===finished&&!p.predictive[2]&&!p.predictive[3]&&p.predictive.slice(4).every(v=>v===0);
  const plain=p=>p.target[0]===-1&&p.stop.slice(1).every(v=>v===-1);
  return meta(pre,true,false)&&meta(learn,true,true)&&meta(flow,false,true)&&r.phases.every(plain)&&pre.target[2]===-1&&pre.target[3]===4&&pre.target[4]===0&&learn.target[2]===-1&&learn.target[3]===3&&flow.target[3]===3&&flow.target[4]===1000&&flow.stop[0]===-1;
}
function guidedPlan(d){
  const r=JSON.parse(draftBody(d));if(!guidedShape(r))throw Error('Use the full phase editor for this recipe.');
  const [pre,learn,flow]=r.phases;if(!pre.predictive[0]||pre.stop[0]<0||pre.target[1]<=0||learn.target[4]<=0||flow.target[1]<=0)throw Error('Enter a positive preinfusion pressure, ramp duration and fallback flow.');
  return {pre:pre.target[1],preMs:pre.stop[0],pressure:learn.target[1],rampMs:learn.target[4],learnMs:learn.stop[0],windowMs:r.adaptive[3],fallback:flow.target[1],limit:flow.target[2],low:r.adaptive[4],high:r.adaptive[5],weight:r.stop[1]};
}
function loadedDraft(recipe,identity){checkNative(recipe);return {...identity,mode:'fields',name:recipe.name,guided:guidedShape(recipe),adaptive:recipe.adaptive?.map(String)??null,temperature:String(recipe.temperature_c??-1),stop:recipe.stop.map(String),phases:recipe.phases.map((p,i)=>({temperature:String(recipe.phase_temperatures_c?.[i]??-1),predictive:p.predictive.map((v,i)=>i<4?v:String(v)),target:p.target.map((v,i)=>i===3?v:String(v)),stop:p.stop.map(String)}))}}
function inputNumber(v,integer=false){
  if(typeof v!=='string'||!(/^-?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?$/.test(v))||v.length>63||(v[0]==='-'&&v!=='-1'&&v!=='-0')||(integer&&!/^-?(0|[1-9][0-9]*)$/.test(v)))throw Error('Enter valid numbers in every field (use -1 only where supported).');
  const n=Number(v);if(!numeric(n)||(integer&&!whole(n))||(n===0&&/[1-9]/.test(v.split(/[eE]/)[0])))throw Error('Invalid or unrepresentable number.');return n;
}
function draftBody(d){
  if(d.mode==='raw')return nativeImport(d.raw);
  const token=(v,integer=false)=>{inputNumber(v,integer);return v};
  // Do not round a typed decimal through JavaScript before the native parser.
  const arr=t=>'['+t.join(',')+']',phase=p=>'{"predictive":'+arr(p.predictive.map((v,i)=>i<4?JSON.stringify(v):token(v)))+',"target":'+arr(p.target.map((v,i)=>i===3?JSON.stringify(v):token(v,i===4)))+',"stop":'+arr(p.stop.map((v,i)=>token(v,i===0)))+'}';
  const base=token(d.temperature),phaseTemps=d.phases.map(p=>token(p.temperature));const v3=!!d.adaptive,v2=v3||base!=='-1'||phaseTemps.some(t=>t!=='-1');
  const body='{"format":"gaggia-native-v'+(v3?'3':v2?'2':'1')+'","name":'+JSON.stringify(d.name)+',"stop":'+arr(d.stop.map((v,i)=>token(v,i===0)))+',"phases":'+arr(d.phases.map(phase))+(v2?',"temperature_c":'+base+',"phase_temperatures_c":'+arr(phaseTemps):'')+(v3?',"adaptive":'+arr(d.adaptive.map((v,i)=>token(v,i<4))):'')+'}';
  checkNative(JSON.parse(body));if(utf8len(body)>16384)throw Error('Native profile too large.');return body;
}
class CatalogCache {
  constructor(){this.reset()}
  reset(){this.generation=null;this.entries=[];this.favorites=null;this.total=null;this.complete=false}
  next(){if(this.complete)return null;return this.generation===null?'/api/v1/catalog':'/api/v1/catalog/'+this.generation+'/'+this.entries.length}
  accept(d){
    if(this.generation===null){if(!d||!uint32(d.generation))throw Error('Invalid catalog generation');this.generation=d.generation;return}
    if(this.complete||!d||d.generation!==this.generation||d.offset!==this.entries.length||!uint32(d.total)||d.total>8||!Array.isArray(d.entries)||d.entries.length>4||d.offset+d.entries.length>d.total||(!d.entries.length&&d.offset<d.total)||!list(d.favorites,5)||!d.favorites.every(uint32)||(this.total!==null&&d.total!==this.total)||(this.favorites&&d.favorites.some((v,i)=>v!==this.favorites[i])))throw Error('Invalid catalog page');
    const copy=this.entries.slice(),ids=new Set(copy.map(r=>r.id));for(const r of d.entries){if(!r||!positiveId(r.id)||!positiveId(r.revision)||!nativeName(r.name)||!Number.isInteger(r.phases)||r.phases<1||r.phases>16||ids.has(r.id))throw Error('Invalid catalog entry');ids.add(r.id);copy.push({id:r.id,revision:r.revision,name:r.name,phases:r.phases})}
    const complete=copy.length===d.total;const favoriteIds=d.favorites.filter(Boolean);if(new Set(favoriteIds).size!==favoriteIds.length||(complete&&favoriteIds.some(id=>!ids.has(id))))throw Error('Invalid favorites');
    this.entries=copy;this.total=d.total;this.favorites=d.favorites.slice();this.complete=complete;
  }
  observeGeneration(d){if(!this.complete||!d||!uint32(d.generation))throw Error('Invalid catalog generation check');if(d.generation===this.generation)return false;this.reset();this.accept(d);return true}
  identity(id){if(!this.complete)throw Error('Refresh the catalog first.');const r=this.entries.find(r=>r.id===id);if(!r)throw Error('Profile no longer in catalog.');return {generation:this.generation,id:r.id,revision:r.revision}}
}
function profilePath(i){if(!i||!uint32(i.generation)||!positiveId(i.id)||!positiveId(i.revision))throw Error('Invalid profile identity');return '/api/v1/profiles/'+i.generation+'/'+i.id+'/'+i.revision}
function recipeCommand(cache,d,copy=false){
  if(!cache.complete)throw Error('Refresh the catalog first.');const body=draftBody(d);
  if(copy)return {method:'POST',path:'/api/v1/profiles/'+cache.generation,expected:201,body,generation:cache.generation,id:0,revision:0};
  if(d.generation!==cache.generation)throw Error('Draft is based on an older catalog. Reload it or explicitly save a new copy.');
  if(!d.id)return {method:'POST',path:'/api/v1/profiles/'+d.generation,expected:201,body,generation:d.generation,id:0,revision:0};
  const i=cache.identity(d.id);if(i.revision!==d.revision)throw Error('Saved revision changed.');return {method:'PUT',path:profilePath(i),expected:200,body,...i};
}
function checkSaveReceipt(command,d){if(!d||!uint32(d.generation)||d.generation!==command.generation+1||!positiveId(d.id)||!positiveId(d.revision)||(command.id?(d.id!==command.id||d.revision!==command.revision+1):d.revision!==1))throw Error('Unconfirmed save receipt');return d}
function checkSelectionReceipt(p,d){if(!d||d.ticket!==p.ticket||!['pending','applied','busy','invalid'].includes(d.state)||(d.state!=='pending'&&(d.id!==p.id||d.revision!==p.revision)))throw Error('Unconfirmed selection receipt');return d.state}
// Schema 1 bit mapping matches Gen3Gap; no compatibility report authorizes execution.
const communityGaps=['Profile temperature mapping unqualified','Dose/yield/ratio metadata','More than 16 native phases','Name exceeds native capacity','Global manual transition','Manual phase','Skipped phase','Phase temperature mapping unqualified','Volume-based ramp','Dynamic ramp start','Missing ramp duration','No positive phase stop','Weight semantics','Volume semantics','Zero/missing stop semantics','Time representation','Float representation','Phase name metadata','Predictive metadata mapping','Global stop semantics','Ramp curve semantics','Restriction semantics','Stop comparison semantics'];
const previewMask=v=>Number.isInteger(v)&&v>=0&&v<2**communityGaps.length;
const previewIssues=v=>Number.isInteger(v)&&v>=0&&v<512;
const token=v=>v===null||(typeof v==='string'&&v.length>0&&v.length<=64&&/^-?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?$/.test(v));
function checkCommunityReport(d){
  if(!exactKeys(d,['schema','executable','screening','profile_gaps','issues','phase_count','active_phases','temperature_token','phases'])||d.schema!==1||d.executable!==false||!['within_preview_envelope','outside_preview_envelope','unsupported'].includes(d.screening)||!previewMask(d.profile_gaps)||!previewIssues(d.issues)||!Number.isInteger(d.phase_count)||d.phase_count<1||d.phase_count>32||!list(d.phases,d.phase_count)||!token(d.temperature_token)||d.temperature_token===null)throw Error('Invalid community preview response');
  for(const p of d.phases){if(!exactKeys(p,['type','skip','curve','start_token','end_token','gaps','issues'])||!['FLOW','PRESSURE','MANUAL'].includes(p.type)||![null,true,false].includes(p.skip)||![null,'INSTANT','LINEAR','EASE_IN','EASE_OUT','EASE_IN_OUT'].includes(p.curve)||!token(p.start_token)||!token(p.end_token)||!previewMask(p.gaps)||!previewIssues(p.issues)||(p.curve===null&&(p.type!=='MANUAL'||p.start_token!==null||p.end_token!==null))||(p.curve!==null&&p.end_token===null))throw Error('Invalid community phase report');}
  if(d.active_phases!==d.phases.filter(p=>p.skip!==true).length||d.active_phases<1)throw Error('Invalid community phase count');return d;
}
function communityReportLines(d){checkCommunityReport(d);const gaps=mask=>communityGaps.filter((_,i)=>mask&(1<<i));return [d.screening==='within_preview_envelope'?'Within provisional screening envelope (not execution approval)':d.screening==='outside_preview_envelope'?'Outside provisional screening envelope':'Contains unsupported execution features','Profile temperature: '+d.temperature_token+' °C (source token)',d.active_phases+' active / '+d.phase_count+' source phases','Profile-level gaps: '+(gaps(d.profile_gaps).join('; ')||'None reported'),...d.phases.map((p,i)=>'Phase '+(i+1)+' · '+p.type+(p.skip===true?' · skipped':'')+' · '+(p.curve||'no target')+' · start '+(p.start_token??'missing')+' → end '+(p.end_token??'missing')+' · '+(gaps(p.gaps).join('; ')||'No specific gap reported')),'Preview only. No conversion, saving, selection or execution.'];}
function communityRequest(raw){if(typeof raw!=='string'||!raw.length||utf8len(raw)>16384)throw Error('File must contain 1–16,384 UTF-8 bytes.');return {method:'POST',path:'/api/v1/community/preview',expected:200,body:raw,write:true};}
// DOM owns no transport. Each explicit action goes to the dashboard's single
// paced request slot. All displayed profile names are text, never markup.
function profilePanel($,enqueue){
  const cache=new CatalogCache();let draft=null,pending=null,locked=false,dirty=false,readFileEpoch=0,communityEpoch=0,nextCatalogCheck=0;
  const notice=s=>{$('profileStatus').textContent=s};
  const el=(tag,text)=>{const e=document.createElement(tag);if(text!==undefined)e.textContent=text;return e};
  function button(text,fn){const b=el('button',text);b.type='button';b.addEventListener('click',()=>{try{fn()}catch(e){notice(e.message)}});return b}
  function field(parent,label,value,change,kind='text',options=[],markDirty=true){const l=el('label',label),input=el(kind==='select'?'select':'input');input.setAttribute('aria-label',label);if(kind==='select'){for(const [v,t] of options){const o=el('option',t);o.value=String(v);input.append(o)}input.value=String(value)}else{input.type=kind;if(kind==='checkbox')input.checked=value;else{input.value=value;input.inputMode=kind==='text'&&label!=='Profile name'?'decimal':'text'}}input.addEventListener(kind==='select'||kind==='checkbox'?'change':'input',()=>{change(kind==='checkbox'?input.checked:input.value);if(markDirty)dirty=true});l.append(input);parent.append(l);return input}
  function setLock(value){locked=value;$('profileControls').disabled=value;updateButtons()}
  function updateButtons(){const ready=cache.complete;for(const id of ['newProfile','newAdaptive','importProfile'])$(id).disabled=locked||!ready||cache.total>=8;$('saveProfile').disabled=locked||!ready||!draft||draft.generation!==cache.generation||(draft.id===0&&cache.total>=8);$('copyProfile').disabled=locked||!ready||!draft||cache.total>=8;$('discardProfile').disabled=locked||!draft;$('exportDraft').disabled=locked||!draft||draft.mode!=='fields';$('catalogState').textContent=ready?cache.total+' / 8 resident profiles · catalog generation '+cache.generation:'Catalog not ready';$('draftIdentity').textContent=draft?(draft.id?'Saved identity '+draft.id+' · base revision '+draft.revision:'New profile draft')+(draft.generation!==cache.generation?' · catalog changed; reload or save a new copy':''):''}
  function replaceDraft(next,force=false){if(!force&&dirty&&!window.confirm('Discard the unsaved browser draft?'))return false;++readFileEpoch;draft=next;dirty=false;renderDraft();return true}
  function renderDraft(){const root=$('draftFields');root.replaceChildren();$('editor').hidden=!draft;if(!draft){updateButtons();return}if(draft.mode==='raw'){
      const l=el('label','Native JSON (submitted unchanged; server validates exact fields and tokens)'),t=el('textarea');t.rows=12;t.spellcheck=false;t.value=draft.raw;t.addEventListener('input',()=>{++readFileEpoch;draft.raw=t.value;dirty=true});l.append(t);root.append(l);
      const file=el('input');file.type='file';file.accept='.json,application/json';file.addEventListener('change',async()=>{const f=file.files[0],stamp=++readFileEpoch,original=draft;if(!f)return;try{if(f.size>16384||!f.size)throw Error('File must be 1–16,384 bytes.');const raw=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(await f.arrayBuffer());if(stamp!==readFileEpoch||draft!==original||locked)return;nativeImport(raw);draft.raw=raw;t.value=raw;dirty=true;notice('Native file loaded into a local draft. Nothing saved yet.')}catch(e){if(stamp===readFileEpoch)notice('File not loaded: '+e.message)}finally{file.value=''}});root.append(file);
    }else if(draft.guided){
      renderGuided(root);
    }else{
      field(root,'Profile name',draft.name,v=>draft.name=v);field(root,'Profile temperature (°C; -1 machine default)',draft.temperature,v=>draft.temperature=v);root.append(el('small','Phase temperature overrides apply during that phase; -1 inherits the profile temperature. The machine validates its configured bounds.'));const g=el('fieldset');g.append(el('legend','Global stop conditions'));g.className='editGrid';globals.forEach((label,i)=>field(g,label,draft.stop[i],v=>draft.stop[i]=v));root.append(g);
      const adaptive=el('details');adaptive.append(el('summary','Adaptive pressure / flow (preview only)'));field(adaptive,'Store adaptive learning policy',!!draft.adaptive,v=>{draft.adaptive=v?['0','5','100','1000','','','','']:null;renderDraft()},'checkbox');adaptive.append(el('small','Conventional flow fallback executes; learned control is not enabled. Disable the policy before changing phase order, then explicitly reconfigure it.'));if(draft.adaptive){['Learning phase (zero-based)','Minimum samples (3–16)','Sample spacing (ms)','End window (ms)','Minimum flow (mL/s)','Maximum flow (mL/s)','Maximum sample spread (mL/s)','Slew (mL/s per second)'].forEach((label,i)=>field(adaptive,label,draft.adaptive[i],v=>draft.adaptive[i]=v));}root.append(adaptive);
      draft.phases.forEach((p,i)=>{const section=el('fieldset');section.append(el('legend','Phase '+(i+1)));const controls=el('div');controls.className='actions';for(const [text,fn,disabled] of [['Move up',()=>{[draft.phases[i-1],draft.phases[i]]=[p,draft.phases[i-1]]},i===0],['Move down',()=>{[draft.phases[i+1],draft.phases[i]]=[p,draft.phases[i+1]]},i===draft.phases.length-1],['Duplicate',()=>draft.phases.splice(i+1,0,JSON.parse(JSON.stringify(p))),draft.phases.length===16],['Remove',()=>draft.phases.splice(i,1),draft.phases.length===1]]){const b=button(text,()=>{fn();dirty=true;renderDraft()});b.disabled=disabled||!!draft.adaptive;controls.append(b)}section.append(controls);
        const grid=el('div');grid.className='editGrid';field(grid,'Phase temperature (°C; -1 inherits)',p.temperature,v=>p.temperature=v);const mode=field(grid,'Regulation mode',p.predictive[0]?'pressure':'flow',v=>{p.predictive[0]=v==='pressure';renderDraft()},'select',[['pressure','Pressure (bar)'],['flow','Flow (mL/s)']]);void mode;
        const unit=p.predictive[0]?'bar':'mL/s',opposite=p.predictive[0]?'mL/s':'bar';['Start target ('+unit+'; -1 auto)','End target ('+unit+')','Opposite restriction ('+opposite+'; -1 off)'].forEach((label,k)=>field(grid,label,p.target[k],v=>p.target[k]=v));field(grid,'Curve',p.target[3],v=>p.target[3]=Number(v),'select',curves.map((s,k)=>[k,s]));field(grid,'Transition time (ms)',p.target[4],v=>p.target[4]=v);section.append(grid);
        const sg=el('div');sg.className='editGrid';section.append(el('h3','Phase stop conditions (other than time, -1 disables)'));stops.forEach((label,k)=>field(sg,label,p.stop[k],v=>p.stop[k]=v));section.append(sg);
        const details=el('details');details.append(el('summary','Advanced legacy predictive metadata'));const pg=el('div');pg.className='editGrid';flags.slice(1).forEach((label,k)=>field(pg,label,p.predictive[k+1],v=>p.predictive[k+1]=v,'checkbox'));metadata.forEach((label,k)=>field(pg,label,p.predictive[k+4],v=>p.predictive[k+4]=v));details.append(pg);section.append(details);root.append(section);
      });const add=button('Add phase',()=>{draft.phases.push(freshPhase());dirty=true;renderDraft()});add.disabled=draft.phases.length===16||!!draft.adaptive;root.append(add);
    }updateButtons()}
  function renderGuided(root){
    root.append(el('h3','Automatic adaptive profile'),el('p','Illustrative starting recipe, not a validated machine configuration. Review all targets before saving. Learning is observation-only; the conventional fallback is what runs.'));
    const [pre,learn,flow]=draft.phases,a=draft.adaptive;
    const graph=el('canvas');graph.width=640;graph.height=228;graph.className='adaptiveGraph';graph.setAttribute('role','img');graph.setAttribute('aria-label','Planned pressure trajectory and conventional flow fallback; not measured data');
    const summary=el('p');summary.setAttribute('role','status');
    function refreshPlan(){
      const ctx=graph.getContext('2d');ctx.clearRect(0,0,640,228);let p;
      try{p=guidedPlan(draft)}catch(e){summary.textContent=e.message+' The draft is not ready.';return}
      // Categorical stage widths; extraction ends according to configured stops.
      // No invented learned target or estimated pressure during flow regulation.
      ctx.font='14px sans-serif';ctx.fillStyle='#8b929a';ctx.fillText('Planned pressure (bar)',12,19);ctx.fillText('Flow policy (mL/s)',12,132);
      const scale=Math.max(p.pre,p.pressure,p.limit),py=v=>104-65*(v/scale);
      ctx.strokeStyle='#4289c7';ctx.lineWidth=3;ctx.beginPath();ctx.moveTo(16,py(p.pre));ctx.lineTo(170,py(p.pre));ctx.lineTo(320,py(p.pressure));ctx.lineTo(385,py(p.pressure));ctx.stroke();
      ctx.setLineDash([5,5]);ctx.beginPath();ctx.moveTo(385,py(p.limit));ctx.lineTo(622,py(p.limit));ctx.stroke();ctx.setLineDash([]);
      const fy=v=>201-56*(v/Math.max(p.high,p.fallback));ctx.fillStyle='rgba(51,160,100,.18)';ctx.fillRect(385,fy(p.high),237,fy(p.low)-fy(p.high));ctx.strokeStyle='#33a064';ctx.beginPath();ctx.moveTo(385,fy(p.fallback));ctx.lineTo(622,fy(p.fallback));ctx.stroke();
      ctx.fillStyle='#8b929a';ctx.font='12px sans-serif';ctx.fillText('Preinfusion',16,221);ctx.fillText('Ramp + learn',190,221);ctx.fillText('Fallback / learning range',390,221);
      summary.textContent=`${p.preMs/1000} s at ${p.pre} bar; ramp to ${p.pressure} bar in ${p.rampMs/1000} s, learn at end (${p.windowMs/1000} s window); fallback ${p.fallback} mL/s, pressure restriction ${p.limit} bar. ${p.weight>0?'Estimated yield stop '+p.weight+' g.':'No estimated-yield stop.'} Graph shows stage order, not elapsed-time scale or measured values.`;
    }
    const group=(title)=>{const g=el('fieldset');g.append(el('legend',title));g.className='editGrid';root.append(g);return g};
    const val=(g,label,obj,key)=>field(g,label,obj[key],v=>{obj[key]=v;refreshPlan()});
    const secs=(g,label,obj,key)=>field(g,label,obj[key]===''?'':String(Number(obj[key])/1000),v=>{obj[key]=secondsToMs(v);refreshPlan()});
    let g=group('Recipe');val(g,'Profile name',draft,'name');val(g,'Profile temperature (°C; -1 machine default)',draft,'temperature');val(g,'Estimated beverage weight stop (g; -1 disables)',draft.stop,1);
    g=group('1 · Preinfusion');val(g,'Preinfusion pressure (bar)',pre.target,1);secs(g,'Preinfusion duration (s; 0 skips)',pre.stop,0);
    g=group('2 · Pressure ramp and learning');val(g,'Learning pressure (bar)',learn.target,1);secs(g,'Ramp duration (s)',learn.target,4);secs(g,'Total learning phase duration (s)',learn.stop,0);
    g=group('3 · Adaptive flow / conventional fallback');val(g,'Minimum learned flow (mL/s)',a,4);val(g,'Maximum learned flow (mL/s)',a,5);val(g,'Fallback flow (mL/s)',flow.target,1);val(g,'Pressure restriction (bar)',flow.target,2);
    const advanced=el('details');advanced.append(el('summary','Advanced learning parameters'));secs(advanced,'End-of-ramp learning window (s)',a,3);val(advanced,'Minimum samples (3–16)',a,1);val(advanced,'Sample spacing (ms)',a,2);val(advanced,'Maximum sample spread (mL/s)',a,6);val(advanced,'Slew (mL/s per second)',a,7);root.append(advanced,graph,summary);
    root.append(button('Open full phase editor',()=>{delete draft.guided;renderDraft()}));refreshPlan();
  }
  function catalogRender(){const list=$('recipes'),favs=$('favorites');list.replaceChildren();favs.replaceChildren();if(cache.complete){if(!cache.entries.length)list.append(el('li','No saved profiles.'));for(const r of cache.entries){const li=el('li'),name=el('b',r.name),actions=el('div');actions.className='actions';li.append(name,el('small',r.phases+' phases · ID '+r.id+' · revision '+r.revision));actions.append(button('Open / edit',()=>{const identity=cache.identity(r.id);if(dirty&&!window.confirm('Discard unsaved browser draft and open the saved profile?'))return;enqueue({path:profilePath(identity),expected:200,done:d=>{replaceDraft(loadedDraft(d,identity),true);notice('Saved profile loaded. Edits stay local until saved.')}})}),button('Select saved revision',()=>select(r.id)),button('Export saved JSON',()=>{const identity=cache.identity(r.id);enqueue({path:profilePath(identity),expected:200,done:d=>{checkNative(d);download(JSON.stringify(d));notice('Saved native JSON exported on this browser.')}})}),button('Delete',()=>{const identity=cache.identity(r.id);if(!window.confirm('Delete saved profile '+r.name+' (ID '+r.id+')? This does not unload an already selected program.'))return;mutation({method:'DELETE',path:profilePath(identity),expected:200},d=>{checkGeneration(d,identity.generation,false);notice('Profile deleted from resident library; existing selected program is not unloaded.');refresh()})}));li.append(actions);list.append(li)}for(let slot=0;slot<5;slot++){const row=el('div');row.className='actions';let id=cache.favorites[slot];field(row,'Favorite '+(slot+1),id,v=>id=Number(v),'select',[[0,'None'],...cache.entries.map(r=>[r.id,r.name])],false);row.append(button('Apply slot',()=>{const generation=cache.generation;mutation({method:'PUT',path:'/api/v1/favorites/'+generation+'/'+slot+'/'+id,expected:200},d=>{checkGeneration(d,generation,true);notice('Favorite slot updated in resident library.');refresh()})}));favs.append(row)}}updateButtons()}
  function checkGeneration(d,g,allowSame){if(!d||!uint32(d.generation)||(d.generation!==g+1&&!(allowSame&&d.generation===g)))throw Error('Unconfirmed library receipt')}
  function refresh(){cache.reset();nextCatalogCheck=0;catalogRender()}
  function failure(err,write){if(write){refresh();notice(err.status===409?'Catalog conflict or busy; no automatic retry. Draft preserved.':err.status===400?'Device rejected the profile. Draft preserved; check native values.':err.status===429?'Device rate limit. No automatic retry.':err.status===403?'Write not authorized. No automatic retry.':'Write outcome not confirmed. Refresh and inspect the library before repeating.')}else{if(err.status===409)refresh();notice(err.status===409?'Catalog changed; refresh before editing. Draft preserved.':'Read failed. No changes made by this read.')}}
  function mutation(command,done){enqueue({...command,write:true,done,fail:e=>failure(e,true)})}
  function save(copy){if(!draft)throw Error('No draft');if(draft.guided)guidedPlan(draft);const command=recipeCommand(cache,draft,copy);mutation(command,d=>{checkSaveReceipt(command,d);replaceDraft(null,true);notice('Saved ID '+d.id+' revision '+d.revision+' in resident memory. Reopen for canonical values. Not a durable-storage receipt. Not selected.');refresh()})}
  function select(id){
    if(pending)throw Error('A selection receipt is still pending.');const i=cache.identity(id);
    enqueue({method:'POST',path:'/api/v1/select/'+i.generation+'/'+i.id+'/'+i.revision,expected:202,write:true,done:d=>{if(!d||!positiveId(d.ticket)||d.state!=='pending')throw Error('Unconfirmed selection submission');pending={...i,ticket:d.ticket,attempts:0};$('selectionStatus').textContent='Selection queued; waiting for controller receipt. No brew start.'},fail:e=>{failure(e,true);$('selectionStatus').textContent=e.status===409||e.status===403||e.status===429?'Selection request rejected; no automatic retry.':'Selection outcome not confirmed; no automatic retry.'},cancel:()=>{$('selectionStatus').textContent='Selection was not submitted.'}});
    $('selectionStatus').textContent='Selection request waiting to be sent. Not selected yet.';
  }
  function receiptJob(){if(!pending)return null;const p=pending;return {path:'/api/v1/selection/'+p.ticket,expected:200,done:d=>{const state=checkSelectionReceipt(p,d);if(state==='pending'){if(++p.attempts>=10){pending=null;$('selectionStatus').textContent='Selection outcome unconfirmed. No automatic resubmission.'}return}pending=null;$('selectionStatus').textContent=state==='applied'?'Controller accepted profile '+p.id+' revision '+p.revision+' for selection. Physical switches still control brewing.':state==='busy'?'Controller busy or switches held; selection rejected. No automatic retry.':'Controller rejected selection. No automatic retry.'},fail:e=>{if(e.status===404||++p.attempts>=10){pending=null;$('selectionStatus').textContent='Selection outcome unconfirmed. No automatic resubmission.'}}}}
  function download(text){const url=URL.createObjectURL(new Blob([text],{type:'application/json'}));const a=el('a');a.href=url;a.download='gaggia-native-profile.json';document.body.append(a);a.click();a.remove();setTimeout(()=>URL.revokeObjectURL(url),1000)}
  const communityStatus=s=>{$('communityStatus').textContent=s};
  $('communityFile').addEventListener('change',async()=>{
    const input=$('communityFile'),f=input.files[0],stamp=++communityEpoch;input.value='';$('communityReport').replaceChildren();if(!f)return;
    try{if(!f.size||f.size>16384)throw Error('File must be 1–16,384 bytes.');const raw=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(await f.arrayBuffer());if(stamp!==communityEpoch||locked)return;
      enqueue({...communityRequest(raw),done:d=>{const lines=communityReportLines(d);$('communityReport').replaceChildren(...lines.map(line=>el('p',line)));communityStatus('Inspected '+f.name+'; nothing saved.')},fail:e=>communityStatus('Preview unavailable: '+e.message+'. No file saved or selected. No automatic retry.'),cancel:()=>communityStatus('Preview not submitted.')});communityStatus('Preview queued. Nothing will be saved.');
    }catch(e){if(stamp===communityEpoch)communityStatus('File not inspected: '+e.message)}
  });
  $('newProfile').addEventListener('click',()=>{if(cache.complete)replaceDraft(freshDraft(cache.generation))});$('newAdaptive').addEventListener('click',()=>{if(cache.complete)replaceDraft(freshAdaptiveDraft(cache.generation))});$('importProfile').addEventListener('click',()=>{if(cache.complete)replaceDraft({generation:cache.generation,id:0,revision:0,mode:'raw',raw:''})});$('saveProfile').addEventListener('click',()=>{try{save(false)}catch(e){notice(e.message)}});$('copyProfile').addEventListener('click',()=>{try{if(window.confirm('Create a separate native profile using the current catalog generation?'))save(true)}catch(e){notice(e.message)}});$('discardProfile').addEventListener('click',()=>replaceDraft(null));$('exportDraft').addEventListener('click',()=>{try{if(draft.guided)guidedPlan(draft);download(draftBody(draft));notice('Local draft exported; device validation not performed.')}catch(e){notice(e.message)}});
  updateButtons();return {setLock,refresh,hasUnsavedDraft(){return !!draft&&dirty},cancelCommunityRead(){++communityEpoch},clear(){++communityEpoch;$('communityFile').value='';$('communityReport').replaceChildren();communityStatus('');pending=null;replaceDraft(null,true);refresh();notice('');$('selectionStatus').textContent=''},catalogJob(){const path=cache.next();if(path)return {path,expected:200,done:d=>{cache.accept(d);catalogRender();if(cache.complete)nextCatalogCheck=performance.now()+5000},fail:e=>{refresh();failure(e,false)}};
      if(performance.now()<nextCatalogCheck)return null;
      return {path:'/api/v1/catalog',expected:200,done:d=>{nextCatalogCheck=performance.now()+5000;if(cache.observeGeneration(d)){catalogRender();notice('Catalog changed on the machine or another client. Draft preserved; reload before saving or explicitly create a copy.')}},fail:e=>{refresh();failure(e,false)}}},receiptJob,notice,failure};
}
if(typeof module!=='undefined')module.exports={CatalogCache,checkNative,nativeImport,freshDraft,freshAdaptiveDraft,secondsToMs,guidedShape,guidedPlan,loadedDraft,draftBody,profilePath,recipeCommand,checkSaveReceipt,checkSelectionReceipt,checkCommunityReport,communityReportLines,communityRequest};
