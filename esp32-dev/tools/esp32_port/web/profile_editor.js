'use strict';
// Browser-only native profile workspace. Device remains the authority on
// recipe limits, revisions, permissions and controller selection.
const uint32=v=>Number.isInteger(v)&&v>=0&&v<=4294967295;
const positiveId=v=>uint32(v)&&v!==0;
const factoryId=v=>uint32(v)&&v>2147483648&&v<=2147483653;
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
  if(d.phases.some(p=>p.editorOff)){if(d.adaptive)throw Error('Restore every phase before enabling adaptive policy.');d={...d,phases:d.phases.filter(p=>!p.editorOff)};}
  const token=(v,integer=false)=>{inputNumber(v,integer);return v};
  // Do not round a typed decimal through JavaScript before the native parser.
  const arr=t=>'['+t.join(',')+']',phase=p=>'{"predictive":'+arr(p.predictive.map((v,i)=>i<4?JSON.stringify(v):token(v)))+',"target":'+arr(p.target.map((v,i)=>i===3?JSON.stringify(v):token(v,i===4)))+',"stop":'+arr(p.stop.map((v,i)=>token(v,i===0)))+'}';
  const base=token(d.temperature),phaseTemps=d.phases.map(p=>token(p.temperature));const v3=!!d.adaptive,v2=v3||base!=='-1'||phaseTemps.some(t=>t!=='-1');
  const body='{"format":"gaggia-native-v'+(v3?'3':v2?'2':'1')+'","name":'+JSON.stringify(d.name)+',"stop":'+arr(d.stop.map((v,i)=>token(v,i===0)))+',"phases":'+arr(d.phases.map(phase))+(v2?',"temperature_c":'+base+',"phase_temperatures_c":'+arr(phaseTemps):'')+(v3?',"adaptive":'+arr(d.adaptive.map((v,i)=>token(v,i<4))):'')+'}';
  checkNative(JSON.parse(body));if(utf8len(body)>16384)throw Error('Native profile too large.');return body;
}
class CatalogCache {
  constructor(){this.reset()}
  reset(){this.generation=null;this.entries=[];this.favorites=null;this.total=null;this.factoryCount=null;this.complete=false}
  get userCount(){return this.total===null?0:this.total-(this.factoryCount??0)}
  isFactory(id){return !!this.factoryCount&&factoryId(id)}
  next(){if(this.complete)return null;return this.generation===null?'/api/v1/catalog':'/api/v1/catalog/'+this.generation+'/'+this.entries.length}
  accept(d){
    if(this.generation===null){if(!d||!uint32(d.generation))throw Error('Invalid catalog generation');this.generation=d.generation;return}
    const factories=d?.factory_count??0;
    if(!uint32(factories)||factories>5||this.factoryCount!==null&&this.factoryCount!==factories)throw Error('Invalid factory catalog');
    if(this.complete||!d||d.generation!==this.generation||d.offset!==this.entries.length||!uint32(d.total)||d.total<factories||d.total-factories>8||!Array.isArray(d.entries)||d.entries.length>4||d.offset+d.entries.length>d.total||(!d.entries.length&&d.offset<d.total)||!list(d.favorites,5)||!d.favorites.every(uint32)||(this.total!==null&&d.total!==this.total)||(this.favorites&&d.favorites.some((v,i)=>v!==this.favorites[i])))throw Error('Invalid catalog page');
    const copy=this.entries.slice(),ids=new Set(copy.map(r=>r.id));for(const r of d.entries){if(!r||!positiveId(r.id)||!positiveId(r.revision)||!nativeName(r.name)||!Number.isInteger(r.phases)||r.phases<1||r.phases>16||ids.has(r.id)||(factories&&factoryId(r.id)!==(copy.length<factories)))throw Error('Invalid catalog entry');ids.add(r.id);copy.push({id:r.id,revision:r.revision,name:r.name,phases:r.phases})}
    const complete=copy.length===d.total;const favoriteIds=d.favorites.filter(Boolean);if(new Set(favoriteIds).size!==favoriteIds.length||(complete&&favoriteIds.some(id=>!ids.has(id)||(factories&&factoryId(id)))))throw Error('Invalid favorites');
    this.entries=copy;this.total=d.total;this.factoryCount=factories;this.favorites=d.favorites.slice();this.complete=complete;
  }
  observeGeneration(d){if(!this.complete||!d||!uint32(d.generation))throw Error('Invalid catalog generation check');if(d.generation===this.generation)return false;this.reset();this.accept(d);return true}
  identity(id){if(!this.complete)throw Error('Refresh the catalog first.');const r=this.entries.find(r=>r.id===id);if(!r)throw Error('Profile no longer in catalog.');return {generation:this.generation,id:r.id,revision:r.revision}}
}
function profilePath(i){if(!i||!uint32(i.generation)||!positiveId(i.id)||!positiveId(i.revision))throw Error('Invalid profile identity');return '/api/v1/profiles/'+i.generation+'/'+i.id+'/'+i.revision}
function recipeCommand(cache,d,copy=false){
  if(!cache.complete)throw Error('Refresh the catalog first.');const body=draftBody(d);
  if(copy||cache.isFactory(d.id))return {method:'POST',path:'/api/v1/profiles/'+cache.generation,expected:201,body,generation:cache.generation,id:0,revision:0};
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

// Authoring-only UI: the existing native draft remains the sole source of truth.
const studioKinds=['Preinfusion','Soak / bloom','Ramp','Hold','Transition','Main extraction','Decline','Custom'];
const studioColors=['#318a68','#a98332','#397eb6','#8668ac','#b47150','#347c84','#a65d87','#71834c'];
function studioStage(kind,mode,target,seconds,rampSeconds){
  const p=freshPhase(),ms=secondsToMs(seconds),ramp=[2,4,6].includes(kind)?secondsToMs(rampSeconds):'0';
  if(!Number.isInteger(kind)||kind<0||kind>=studioKinds.length||!['pressure','flow'].includes(mode)||target===''||inputNumber(target)<0||ms===''||Number(ms)<=0||ramp===''||Number(ramp)>Number(ms))throw Error('Enter a nonnegative target, positive time and ramp no longer than the phase.');
  p.editorName=studioKinds[kind];p.predictive[0]=mode==='pressure';p.predictive[1]=[2,3,4,5,6].includes(kind);p.predictive[2]=kind===1;p.target=['-1',target,'-1',Number(ramp)>0?3:4,ramp];p.stop[0]=ms;return p;
}
function studioGraph(d,svg,onCommit,isLocked,beforeCommit,onCancel){
  const ns='http://www.w3.org/2000/svg',num=(v,def=-1)=>v!==''&&Number.isFinite(Number(v))?Number(v):def;
  const active=d.phases.map((p,i)=>({p,i})).filter(({p})=>!p.editorOff),widths=active.map(({p})=>num(p.stop[0])>0?num(p.stop[0])/1000:num(p.stop[0])===0?.8:10),total=widths.reduce((a,b)=>a+b,0)||1;
  const max=[10,5];active.forEach(({p})=>{let k=p.predictive[0]?0:1;max[k]=Math.max(max[k],num(p.target[0]),num(p.target[1]));max[1-k]=Math.max(max[1-k],num(p.target[2]));});
  if(d.adaptive)max[1]=Math.max(max[1],num(d.adaptive[5]));
  const top=[38,205],bottom=[166,333],y=(k,v)=>bottom[k]-Math.max(0,Math.min(max[k],v))/max[k]*128;
  const add=(tag,attrs={},text)=>{let n=document.createElementNS(ns,tag);Object.entries(attrs).forEach(([k,v])=>n.setAttribute(k,v));if(text!==undefined)n.textContent=text;svg.append(n);return n};
  const curve=(f,c)=>c===0?.5*(Math.sin((f-.5)*Math.PI)+1):c===1?f**1.675:c===2?1-(1-f)**1.675:c===4?1:f;
  svg.replaceChildren();svg.setAttribute('viewBox','0 0 900 375');
  for(let k=0;k<2;k++){add('text',{x:6,y:top[k]-15,fill:'currentColor'},k?'Flow (mL/s)':'Pressure (bar)');for(let j=0;j<=4;j++){let v=max[k]*(j/4),yy=y(k,v);add('line',{x1:58,x2:886,y1:yy,y2:yy,stroke:'currentColor','stroke-opacity':.15});add('text',{x:50,y:yy+4,'text-anchor':'end',fill:'currentColor'},String(+v.toFixed(2)));}}
  let x=58;const pps=828/total;
  active.forEach(({p,i},j)=>{let w=widths[j]*pps,right=x+w,k=p.predictive[0]?0:1,t=num(p.stop[0]),end=num(p.target[1]),start=num(p.target[0]),ramp=num(p.target[4],0),c=p.target[3],color=studioColors[i%studioColors.length],instant=c===4||ramp===0;
    add('rect',{x,y:38,width:w,height:295,fill:color,'fill-opacity':.07,'data-stage-band':i});add('line',{x1:x,x2:x,y1:38,y2:333,stroke:color,'stroke-dasharray':'3 4'});
    if(w>65)add('text',{x:x+w/2,y:12,'text-anchor':'middle',fill:color},p.editorName||'Phase '+(i+1));
    if(w>42)add('text',{x:x+w/2,y:361,'text-anchor':'middle',fill:'currentColor'},t>0?t/1000+'s':t===0?'0s':'untimed');
    if(d.adaptive&&i===Number(d.adaptive[0])){let win=Math.min(w,Math.max(0,num(d.adaptive[3],0)/1000*pps));add('rect',{x:right-win,y:38,width:win,height:295,fill:'#b98b3f','fill-opacity':.18});}
    if(d.adaptive&&i===Number(d.adaptive[0])+1&&num(d.adaptive[4])>=0&&num(d.adaptive[5])>=num(d.adaptive[4]))add('rect',{x,y:y(1,num(d.adaptive[5])),width:w,height:y(1,num(d.adaptive[4]))-y(1,num(d.adaptive[5])),fill:'#318a68','fill-opacity':.2});
    if(num(p.target[2])>0)add('line',{x1:x+1,x2:right-1,y1:y(1-k,num(p.target[2])),y2:y(1-k,num(p.target[2])),stroke:color,'stroke-dasharray':'5 4','stroke-width':2});
    const handle=(kind,hx,hy)=>{let n=add('circle',{cx:hx,cy:hy,r:7,fill:color,stroke:'white','stroke-width':1.5,tabindex:0,role:'button','aria-label':`Phase ${i+1} ${kind}`,'data-studio-handle':kind,'data-phase':i});
      const apply=(dx,dy,base)=>{if(kind==='duration'){p.stop[0]=String(Math.max(100,Math.round((Number(base)+dx/pps*1000)/100)*100));}else if(kind==='ramp'){p.target[4]=String(Math.max(0,Math.round((Number(base)+dx/pps*1000)/100)*100));}else{let z=kind==='start'?0:1;p.target[z]=String(+Math.max(0,Number(base)-dy*max[k]/128).toFixed(2));}};
      const value=()=>kind==='duration'?p.stop[0]:kind==='ramp'?p.target[4]:p.target[kind==='start'?0:1];
      n.addEventListener('keydown',e=>{if(isLocked()||!['ArrowUp','ArrowDown','ArrowLeft','ArrowRight'].includes(e.key))return;e.preventDefault();let timed=kind==='duration'||kind==='ramp';if(timed&&!['ArrowLeft','ArrowRight'].includes(e.key)||!timed&&!['ArrowUp','ArrowDown'].includes(e.key))return;beforeCommit();apply(e.key==='ArrowLeft'?-pps*.1:e.key==='ArrowRight'?pps*.1:0,e.key==='ArrowUp'?-128*.1/max[k]:e.key==='ArrowDown'?128*.1/max[k]:0,value());onCommit();});
      n.addEventListener('pointerdown',e=>{if(isLocked()||e.button!==0)return;e.preventDefault();const base=value(),point=svg.createSVGPoint();point.x=e.clientX;point.y=e.clientY;const origin=point.matrixTransform(svg.getScreenCTM().inverse());n.setPointerCapture(e.pointerId);let last=null;
        const move=ev=>{if(ev.pointerId!==e.pointerId||isLocked())return;point.x=ev.clientX;point.y=ev.clientY;let q=point.matrixTransform(svg.getScreenCTM().inverse());last=q;n.setAttribute('cx',kind==='duration'||kind==='ramp'?Math.max(58,Math.min(886,hx+q.x-origin.x)):hx);n.setAttribute('cy',kind==='start'||kind==='target'?Math.max(top[k],Math.min(bottom[k],hy+q.y-origin.y)):hy);};
        const end=ev=>{if(ev.pointerId!==e.pointerId)return;cleanup();if(last&&!isLocked()){beforeCommit();apply(last.x-origin.x,last.y-origin.y,base);onCommit();}else onCancel();};const cancel=()=>{cleanup();onCancel();};const cleanup=()=>{n.removeEventListener('pointermove',move);n.removeEventListener('pointerup',end);n.removeEventListener('pointercancel',cancel);n.removeEventListener('lostpointercapture',cancel);};n.addEventListener('pointermove',move);n.addEventListener('pointerup',end);n.addEventListener('pointercancel',cancel);n.addEventListener('lostpointercapture',cancel);});};
    if(t!==0&&end>=0){let hx=instant?right-6:x+Math.min(w,ramp/1000*pps),ey=y(k,end);if(instant)add('line',{x1:x+1,x2:right-1,y1:ey,y2:ey,stroke:color,'stroke-width':3});else if(start>0){let pts=[];for(let h=0;h<=40;h++){let f=h/40,elapsed=f*widths[j]*1000;pts.push(`${x+w*f},${y(k,start+(end-start)*curve(Math.min(1,elapsed/ramp),c))}`);}add('polyline',{points:pts.join(' '),stroke:color,fill:'none','stroke-width':3});handle('start',x+5,y(k,start));}else{add('line',{x1:x+1,x2:hx,y1:ey,y2:ey,stroke:color,'stroke-dasharray':'3 5'});add('line',{x1:hx,x2:right-1,y1:ey,y2:ey,stroke:color,'stroke-width':3});}
      handle('target',Math.max(x+3,hx),ey);if(!instant)handle('ramp',Math.max(x+3,hx),bottom[k]+13);}
    if(t>0)handle('duration',Math.max(x+3,right-5),343);x=right;});
}

// Community source workspace: exact-token editing, never a native Program.
// No profile-library writes or selection. All edits must be screened again.
function communityFields(raw){
  communityRequest(raw);let pos=0;const nodes=new Map();
  const ws=()=>{while(/[ \r\n\t]/.test(raw[pos]||'!'))pos++};
  function string(){const start=pos++;while(pos<raw.length){const c=raw[pos++];if(c==='\\'){pos++;continue}if(c==='"')return JSON.parse(raw.slice(start,pos));}throw Error('Unterminated source string')}
  function value(path,depth){if(depth>5)throw Error('Unexpected source nesting');ws();const start=pos,c=raw[pos];let type;
    if(c==='{'){type='object';pos++;ws();const keys=new Set();if(raw[pos]!=='}')while(true){ws();if(raw[pos]!=='"')throw Error('Expected source key');const k=string();if(keys.has(k))throw Error('Duplicate source key');keys.add(k);ws();if(raw[pos++]!==':')throw Error('Expected colon');value([...path,k],depth+1);ws();if(raw[pos]!==',')break;pos++;}if(raw[pos++]!=='}')throw Error('Expected object end');}
    else if(c==='['){type='array';pos++;ws();let i=0;if(raw[pos]!==']')while(true){if(i>=32)throw Error('Too many source phases');value([...path,i++],depth+1);ws();if(raw[pos]!==',')break;pos++;}if(raw[pos++]!==']')throw Error('Expected array end');}
    else if(c==='"'){type='string';string()}
    else{const m=/^(?:true|false|null|-?(?:0|[1-9]\d*)(?:\.\d+)?(?:[eE][+-]?\d+)?)/.exec(raw.slice(pos));if(!m)throw Error('Invalid source token');pos+=m[0].length;type=m[0]==='true'||m[0]==='false'?'boolean':m[0]==='null'?'null':'number';}
    nodes.set(JSON.stringify(path),{path,type,start,end:pos,token:raw.slice(start,pos)});
  }
  value([],0);ws();if(pos!==raw.length||nodes.get('[]').type!=='object')throw Error('Invalid source document');return nodes;
}
const communityRootFields=[['name','Profile name','string'],['id','Source ID','number'],['waterTemperature','Brew temperature (°C)','number']];
const communityRecipeFields=[['coffeeIn','Coffee dose (g)','number'],['coffeeOut','Coffee output (g)','number'],['ratio','Brew ratio','number']];
const communityGlobalFields=[['time','Global time (ms)','number'],['weight','Global measured weight (g; scale unavailable)','number'],['waterPumped','Global water (mL)','number'],['switchToManualPressureCtrl','Switch to manual pressure (unsupported)','boolean'],['switchToManuaFlowCtrl','Switch to manual flow (unsupported)','boolean']];
const communityPhaseFields=[['name','Stage name','string'],['type','Control mode','enum',['FLOW','PRESSURE','MANUAL']],['skip','Skip stage','boolean'],['waterTemperature','Stage temperature (°C)','number'],['restriction','Opposite restriction (bar or mL/s)','number']];
const communityTargetFields=[['start','Starting target','number'],['end','Ending target','number'],['curve','Transition curve','enum',['INSTANT','LINEAR','EASE_IN','EASE_OUT','EASE_IN_OUT']],['time','Transition time (ms)','number'],['volume','Transition volume (mL; unsupported runtime)','number']];
const communityStopFields=[['time','Stage time (ms)','number'],['pressureAbove','Pressure above (bar)','number'],['pressureBelow','Pressure below (bar)','number'],['flowAbove','Flow above (mL/s)','number'],['flowBelow','Flow below (mL/s)','number'],['weight','Measured weight (g; scale unavailable)','number'],['waterPumpedInPhase','Water in stage (mL)','number']];
function communityWorkspace(raw){
  const nodes=communityFields(raw),groups=[];const get=p=>nodes.get(JSON.stringify(p));
  const fields=(base,defs)=>defs.map(([key,label,kind,options])=>{const path=[...base,key],node=get(path);return {path,label,kind,options,value:node?(kind==='string'||kind==='enum'?JSON.parse(node.token):node.token):'',present:!!node}});
  groups.push({title:'Recipe information',fields:[...fields([],communityRootFields),...fields(['recipe'],communityRecipeFields)]});groups.push({title:'Global stop and manual settings',fields:fields(['globalStopConditions'],communityGlobalFields)});
  const phases=JSON.parse(raw).phases;if(!Array.isArray(phases)||!phases.length||phases.length>32)throw Error('Invalid community phases');
  phases.forEach((p,i)=>{const base=['phases',i];groups.push({title:'Stage '+(i+1)+(typeof p.name==='string'&&p.name?' · '+p.name:'')+(p.skip===true?' · skipped':''),fields:[...fields(base,communityPhaseFields),...fields([...base,'target'],communityTargetFields),...fields([...base,'stopConditions'],communityStopFields)]})});return groups;
}
// Visualization only: candidate progress model using the native curve family.
// Volume is estimated water within the phase, never scale weight or time.
function communityRampPreview(p){
  if(!p||p.skip===true||!['FLOW','PRESSURE'].includes(p.type)||!p.target)return null;
  const t=p.target,volume=t.volume>0,time=t.time>0,curves=['INSTANT','LINEAR','EASE_IN','EASE_OUT','EASE_IN_OUT'];
  if(!curves.includes(t.curve)||!Number.isFinite(t.end)||t.end<0||!Number.isFinite(t.start)||t.start<=0||volume===time||t.curve==='INSTANT')return null;
  const span=volume?t.volume:t.time;if(!Number.isFinite(span)||span<=0)return null;
  const points=Array.from({length:33},(_,i)=>{let f=i/32;switch(t.curve){case 'EASE_IN':f=f**1.675;break;case 'EASE_OUT':f=1-(1-f)**1.675;break;case 'EASE_IN_OUT':f=.5*(Math.sin((f-.5)*Math.PI)+1);break;}return [i/32*span,Math.round((t.start+(t.end-t.start)*f)*10)/10]});
  return {axis:volume?'Estimated phase water (mL)':'Phase time (ms)',unit:p.type==='FLOW'?'mL/s':'bar',points};
}
function editCommunity(raw,changes){
  const groups=communityWorkspace(raw),nodes=communityFields(raw),get=p=>nodes.get(JSON.stringify(p)),patches=[],insertions=new Map(),missingSections=new Map();
  const allowed=new Map(groups.flatMap(g=>g.fields).map(f=>[JSON.stringify(f.path),f]));
  for(const [key,text] of changes){const f=allowed.get(key);if(!f||typeof text!=='string')throw Error('Invalid source edit');if(text===f.value)continue;
    // A missing value is not equivalent to zero; blank optional inputs are unchanged.
    if(!text&&!f.present)continue;
    let token;if(f.kind==='string'){if(utf8len(text)>128)throw Error('Source name too long');token=JSON.stringify(text)}else if(f.kind==='enum'){if(!f.options.includes(text))throw Error('Invalid source enum');token=JSON.stringify(text)}else if(f.kind==='boolean'){if(!['true','false'].includes(text))throw Error('Choose true or false');token=text}else{if(text.length>64||!/^(?:0|[1-9]\d*)(?:\.\d+)?(?:[eE][+-]?\d+)?$/.test(text)||!Number.isFinite(Number(text)))throw Error('Enter a nonnegative source number');token=text}
    const node=get(f.path);if(node){patches.push([node.start,node.end,token]);continue}
    const parent=f.path.slice(0,-1),parentNode=get(parent);if(!parentNode){const outer=parent.slice(0,-1),section=parent.at(-1);if(!get(outer)||get(outer).type!=='object'||!['recipe','globalStopConditions','target','stopConditions'].includes(section))throw Error('Invalid optional section');const k=JSON.stringify(parent);if(!missingSections.has(k))missingSections.set(k,[]);missingSections.get(k).push(JSON.stringify(f.path.at(-1))+':'+token);continue}
    if(parentNode.type!=='object')throw Error('Invalid source parent');const k=JSON.stringify(parent);if(!insertions.has(k))insertions.set(k,[]);insertions.get(k).push(JSON.stringify(f.path.at(-1))+':'+token);
  }
  for(const [key,items] of missingSections){const path=JSON.parse(key),outer=JSON.stringify(path.slice(0,-1));if(!insertions.has(outer))insertions.set(outer,[]);insertions.get(outer).push(JSON.stringify(path.at(-1))+':{'+items.join(',')+'}');}
  for(const [key,items] of insertions){const p=nodes.get(key);const comma=raw.slice(p.start+1,p.end-1).trim()?',':'';patches.push([p.end-1,p.end-1,comma+items.join(',')]);}
  patches.sort((a,b)=>b[0]-a[0]);let result=raw;for(const [start,end,token] of patches)result=result.slice(0,start)+token+result.slice(end);communityRequest(result);communityFields(result);return result;
}

// Fixed public HTTPS origin; never pass local session headers or arbitrary URLs.
const communityGithub='https://api.github.com/repos/Zer0-bit/gaggiuino';
async function communityGithubJson(fetcher,path,max,signal){
  if(path!=='/contents/profiles?ref=community'&&!/^\/git\/blobs\/[0-9a-f]{40}$/.test(path))throw Error('Unexpected catalog path.');
  const response=await fetcher(communityGithub+path,{method:'GET',credentials:'omit',cache:'no-store',redirect:'error',referrerPolicy:'no-referrer',headers:{Accept:'application/vnd.github+json'},signal});
  if(!response.ok||!response.body)throw Error('Community service unavailable (HTTP '+response.status+').');
  const length=response.headers.get('Content-Length');if(length!==null&&Number(length)>max)throw Error('Community response too large.');
  const reader=response.body.getReader();let n=0;const chunks=[];
  try{for(;;){const {done,value}=await reader.read();if(done)break;n+=value.byteLength;if(n>max)throw Error('Community response too large.');chunks.push(value)}}finally{await reader.cancel().catch(()=>{});reader.releaseLock()}
  const bytes=new Uint8Array(n);let at=0;for(const chunk of chunks){bytes.set(chunk,at);at+=chunk.byteLength}return JSON.parse(new TextDecoder('utf-8',{fatal:true}).decode(bytes));
}
function communityCatalogEntries(data){
  if(!Array.isArray(data)||data.length>256)throw Error('Unsupported community catalog layout.');const seen=new Set(),out=[];
  for(const row of data){if(!row||row.type!=='file'||typeof row.name!=='string'||!row.name.toLowerCase().endsWith('.json'))continue;
    if(!/^[^/\\\u0000-\u001f\u007f]{1,120}\.json$/i.test(row.name)||row.path!=='profiles/'+row.name||!Number.isSafeInteger(row.size)||row.size<1||row.size>16384||typeof row.sha!=='string'||!/^[0-9a-f]{40}$/.test(row.sha)||seen.has(row.name))throw Error('Unexpected community file identity.');
    if(/calibrat|boiler.?off|pump.?test|tube.?fill|utility|test.?profile/i.test(row.name))continue;
    seen.add(row.name);out.push({name:row.name,sha:row.sha,size:row.size});}
  return out.sort((a,b)=>a.name.localeCompare(b.name));
}
function communityBlob(data,entry){
  if(!data||data.sha!==entry.sha||data.size!==entry.size||data.encoding!=='base64'||typeof data.content!=='string'||data.content.length>25000)throw Error('Community file identity changed.');
  const encoded=data.content.replace(/\r?\n/g,'');if(!/^(?:[A-Za-z0-9+/]{4})*(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?$/.test(encoded))throw Error('Invalid community file encoding.');
  const binary=atob(encoded);if(binary.length!==entry.size)throw Error('Community file length mismatch.');const raw=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(Uint8Array.from(binary,c=>c.charCodeAt(0)));communityWorkspace(raw);return raw;
}
function profilePanel($,enqueue){
  const cache=new CatalogCache();let draft=null,pending=null,locked=false,dirty=false,studioRefresh=null,studioHistory=[],readFileEpoch=0,communityEpoch=0,nextCatalogCheck=0,nextStorageCheck=0,ramState=null,onlineAbort=null,onlineEntries=[];
  const notice=s=>{$('profileStatus').textContent=s};
  const rememberStudio=()=>{if(draft?.mode!=='fields')return;studioHistory.push(JSON.parse(JSON.stringify(draft)));if(studioHistory.length>40)studioHistory.shift()};
  const el=(tag,text)=>{const e=document.createElement(tag);if(text!==undefined)e.textContent=text;return e};
  function button(text,fn){const b=el('button',text);b.type='button';b.addEventListener('click',()=>{try{fn()}catch(e){notice(e.message)}});return b}
  function field(parent,label,value,change,kind='text',options=[],markDirty=true){const l=el('label',label),input=el(kind==='select'?'select':'input');input.setAttribute('aria-label',label);if(kind==='select'){for(const [v,t] of options){const o=el('option',t);o.value=String(v);input.append(o)}input.value=String(value)}else{input.type=kind;if(kind==='checkbox')input.checked=value;else{input.value=value;input.inputMode=kind==='text'&&label!=='Profile name'?'decimal':'text'}}input.addEventListener(kind==='select'||kind==='checkbox'?'change':'input',()=>{if(markDirty)rememberStudio();change(kind==='checkbox'?input.checked:input.value);if(markDirty){dirty=true;if(studioRefresh)studioRefresh()}});l.append(input);parent.append(l);return input}
  function setLock(value){locked=value;$('profileControls').disabled=value;updateButtons()}
  function updateButtons(){const ready=cache.complete;
    $('factorySource').disabled=locked;$('factoryInspect').disabled=locked||!$('factorySource').value;$('communityBrowse').disabled=locked||!!onlineAbort;$('communityOpen').disabled=locked||!!onlineAbort||!onlineEntries.length||!$('communityChoice').value;$('communityChoice').disabled=locked||!!onlineAbort;if($('ramSelect'))$('ramSelect').disabled=locked||!!pending||!ramState?.present||$('ramSelect').dataset.selectService!=='enabled';$('ramCheck').disabled=locked;$('ramLoad').disabled=locked||!ready||!ramState?.present;$('ramUpload').disabled=locked||!draft||!ramState||ramState.revision===4294967295;$('ramSave').disabled=locked||!ready||!ramState?.present||cache.userCount>=8;$('ramDiscard').disabled=locked||!ramState?.present||ramState.revision===4294967295;for(const id of ['newProfile','newAdaptive','importProfile'])$(id).disabled=locked||!ready;$('saveProfile').disabled=locked||!ready||!draft||draft.generation!==cache.generation||(draft.id===0&&cache.userCount>=8);$('copyProfile').disabled=locked||!ready||!draft||cache.userCount>=8;$('discardProfile').disabled=locked||!draft;$('exportDraft').disabled=locked||!draft||draft.mode!=='fields';$('catalogState').textContent=ready?cache.userCount+' / 8 resident profiles'+(cache.factoryCount?' · '+cache.factoryCount+' read-only factory':'')+' · catalog generation '+cache.generation:'Catalog not ready';$('draftIdentity').textContent=draft?(draft.id?'Saved identity '+draft.id+' · base revision '+draft.revision:'New profile draft')+(draft.generation!==cache.generation?' · catalog changed; reload or save a new copy':''):''}
  function replaceDraft(next,force=false){if(!force&&dirty&&!window.confirm('Discard the unsaved browser draft?'))return false;++readFileEpoch;draft=next;dirty=false;studioHistory=[];renderDraft();return true}
  function renderDraft(){const root=$('draftFields');studioRefresh=null;root.replaceChildren();$('editor').hidden=!draft;if(!draft){updateButtons();return}if(draft.mode==='raw'){
      const l=el('label','Native JSON (submitted unchanged; server validates exact fields and tokens)'),t=el('textarea');t.rows=12;t.spellcheck=false;t.value=draft.raw;t.addEventListener('input',()=>{++readFileEpoch;draft.raw=t.value;dirty=true});l.append(t);root.append(l);
      const file=el('input');file.type='file';file.accept='.json,application/json';file.addEventListener('change',async()=>{const f=file.files[0],stamp=++readFileEpoch,original=draft;if(!f)return;try{if(f.size>16384||!f.size)throw Error('File must be 1–16,384 bytes.');const raw=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(await f.arrayBuffer());if(stamp!==readFileEpoch||draft!==original||locked)return;nativeImport(raw);draft.raw=raw;t.value=raw;dirty=true;notice('Native file loaded into a local draft. Nothing saved yet.')}catch(e){if(stamp===readFileEpoch)notice('File not loaded: '+e.message)}finally{file.value=''}});root.append(file);
    }else if(draft.guided){
      renderGuided(root);
    }else{
      const studio=el('section');studio.className='profileStudio';studio.append(el('h3','Profile Studio'),el('p','Drag colored target dots vertically; drag ramp and duration handles horizontally. Dashed auto-start ramp (start -1 or 0) is not a predicted trajectory. Dragged values are applied on release. Timed positions are nominal; untimed and immediate stages have display-only widths. Device validation still required. Adaptive shading is a learning window / permitted flow range, not measured flow.'));
      const graphWrap=el('div');graphWrap.className='studioScroll';const graph=document.createElementNS('http://www.w3.org/2000/svg','svg');graph.setAttribute('aria-label','Editable programmed pressure and flow targets');graph.setAttribute('role','group');graphWrap.append(graph);studio.append(graphWrap);
      const switches=el('div');switches.className='studioSwitches';draft.phases.forEach((p,i)=>{let label=el('label',p.editorName||'Phase '+(i+1)),c=el('input');c.type='checkbox';c.checked=!p.editorOff;c.setAttribute('aria-label','Enable stage '+(i+1));c.disabled=!!draft.adaptive||(!p.editorOff&&draft.phases.filter(q=>!q.editorOff).length===1);c.addEventListener('change',()=>{if(locked)return;rememberStudio();p.editorOff=!c.checked;dirty=true;renderDraft()});label.prepend(c);switches.append(label)});studio.append(switches,el('small','Off stages retain settings until the draft is closed. Saving/exporting omits them; names are editor-only. Adaptive stage switches are locked.'));
      const controls=el('div');controls.className='editGrid';let kind=0,reg='pressure',target='',seconds='',ramp='',pos=draft.phases.length;
      field(controls,'Stage type',kind,v=>kind=Number(v),'select',studioKinds.map((v,i)=>[i,v]),false);field(controls,'Stage control',reg,v=>reg=v,'select',[['pressure','Pressure (bar)'],['flow','Flow (mL/s)']],false);field(controls,'Stage target',target,v=>target=v,'text',[],false);field(controls,'Stage duration (s)',seconds,v=>seconds=v,'text',[],false);field(controls,'Stage ramp (s; ramp, transition, decline)',ramp,v=>ramp=v,'text',[],false);field(controls,'Insert stage',pos,v=>pos=Number(v),'select',[...draft.phases.map((_,i)=>[i,'Before phase '+(i+1)]),[draft.phases.length,'At end']],false);
      studio.append(controls);const insert=button('Add named stage',()=>{if(locked||draft.adaptive||draft.phases.length>=16)return;const phase=studioStage(kind,reg,target,seconds,ramp);rememberStudio();draft.phases.splice(pos,0,phase);dirty=true;renderDraft()});insert.disabled=!!draft.adaptive||draft.phases.length>=16;studio.append(insert);const undo=button('Undo profile edit',()=>{if(locked||!studioHistory.length)return;draft=studioHistory.pop();dirty=true;renderDraft()});studio.append(undo);root.append(studio);
      studioRefresh=()=>{undo.disabled=!studioHistory.length;studioGraph(draft,graph,()=>{dirty=true;renderDraft()},()=>locked||!graph.isConnected,rememberStudio,()=>{if(graph.isConnected)studioRefresh()})};studioRefresh();
      field(root,'Profile name',draft.name,v=>draft.name=v);field(root,'Profile temperature (°C; -1 machine default)',draft.temperature,v=>draft.temperature=v);root.append(el('small','Phase temperature overrides apply during that phase; -1 inherits the profile temperature. The machine validates its configured bounds.'));const g=el('fieldset');g.append(el('legend','Global stop conditions'));g.className='editGrid';globals.forEach((label,i)=>field(g,label,draft.stop[i],v=>draft.stop[i]=v));root.append(g);
      const adaptive=el('details');adaptive.append(el('summary','Adaptive pressure / flow (preview only)'));field(adaptive,'Store adaptive learning policy',!!draft.adaptive,v=>{if(v&&draft.phases.some(p=>p.editorOff)){notice('Restore all stages before enabling adaptive policy.');renderDraft();return}draft.adaptive=v?['0','5','100','1000','','','','']:null;renderDraft()},'checkbox');adaptive.append(el('small','Conventional flow fallback executes; learned control is not enabled. Disable the policy before changing phase order, then explicitly reconfigure it.'));if(draft.adaptive){['Learning phase (zero-based)','Minimum samples (3–16)','Sample spacing (ms)','End window (ms)','Minimum flow (mL/s)','Maximum flow (mL/s)','Maximum sample spread (mL/s)','Slew (mL/s per second)'].forEach((label,i)=>field(adaptive,label,draft.adaptive[i],v=>draft.adaptive[i]=v));}root.append(adaptive);
      draft.phases.forEach((p,i)=>{const section=el('fieldset');section.append(el('legend','Phase '+(i+1)+(p.editorName?' · '+p.editorName:'')+(p.editorOff?' · OFF':'')));const controls=el('div');controls.className='actions';for(const [text,fn,disabled] of [['Move up',()=>{[draft.phases[i-1],draft.phases[i]]=[p,draft.phases[i-1]]},i===0],['Move down',()=>{[draft.phases[i+1],draft.phases[i]]=[p,draft.phases[i+1]]},i===draft.phases.length-1],['Duplicate',()=>draft.phases.splice(i+1,0,JSON.parse(JSON.stringify(p))),draft.phases.length===16],['Remove',()=>draft.phases.splice(i,1),draft.phases.length===1||(!p.editorOff&&draft.phases.filter(q=>!q.editorOff).length===1)]]){const b=button(text,()=>{rememberStudio();fn();dirty=true;renderDraft()});b.disabled=disabled||!!draft.adaptive;controls.append(b)}section.append(controls);
        const grid=el('div');grid.className='editGrid';field(grid,'Phase temperature (°C; -1 inherits)',p.temperature,v=>p.temperature=v);const mode=field(grid,'Regulation mode',p.predictive[0]?'pressure':'flow',v=>{p.predictive[0]=v==='pressure';renderDraft()},'select',[['pressure','Pressure (bar)'],['flow','Flow (mL/s)']]);void mode;
        const unit=p.predictive[0]?'bar':'mL/s',opposite=p.predictive[0]?'mL/s':'bar';['Start target ('+unit+'; -1 auto)','End target ('+unit+')','Opposite restriction ('+opposite+'; -1 off)'].forEach((label,k)=>field(grid,label,p.target[k],v=>p.target[k]=v));field(grid,'Curve',p.target[3],v=>p.target[3]=Number(v),'select',curves.map((s,k)=>[k,s]));field(grid,'Transition time (ms)',p.target[4],v=>p.target[4]=v);section.append(grid);
        const sg=el('div');sg.className='editGrid';section.append(el('h3','Phase stop conditions (other than time, -1 disables)'));stops.forEach((label,k)=>field(sg,label,p.stop[k],v=>p.stop[k]=v));section.append(sg);
        const details=el('details');details.append(el('summary','Advanced legacy predictive metadata'));const pg=el('div');pg.className='editGrid';flags.slice(1).forEach((label,k)=>field(pg,label,p.predictive[k+1],v=>p.predictive[k+1]=v,'checkbox'));metadata.forEach((label,k)=>field(pg,label,p.predictive[k+4],v=>p.predictive[k+4]=v));details.append(pg);section.append(details);root.append(section);
      });const add=button('Add phase',()=>{rememberStudio();draft.phases.push(freshPhase());dirty=true;renderDraft()});add.disabled=draft.phases.length===16||!!draft.adaptive;root.append(add);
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
  function catalogRender(){
    const list=$('recipes'),favs=$('favorites');list.replaceChildren();favs.replaceChildren();
    if(cache.complete){
      if(!cache.entries.length)list.append(el('li','No saved profiles.'));
      for(const r of cache.entries){
        const factory=cache.isFactory(r.id),li=el('li'),name=el('b',r.name),actions=el('div');actions.className='actions';
        li.append(name,el('small',r.phases+' phases · '+(factory?'Read-only factory · native translation · ':'')+'ID '+r.id+' · revision '+r.revision));
        if(factory){
          const adaptations={2147483649:'No scale: 4 g exit omitted; original 20 s, 4 bar and 60 mL exits retained.',2147483650:'Londinium: initial flow reduced from 9 to 8 mL/s.',2147483651:'Adaptive: fixed native sequence, not the Gen3 learning policy.',2147483652:'No scale: 45 g hold exit omitted; hold capped at 60 s instead of 90 s.',2147483653:'Blooming espresso: 5 g bloom exit omitted; original 30 s and 0.6 bar exits retained.'};
          li.append(el('small',(adaptations[r.id]||'Native factory variant.')+' Global weight target is not armed; stop with the brew switch or explicitly enable time/volume stopping.'));
        }
        actions.append(button(factory?'Open as new copy':'Open / edit',()=>{
          const identity=cache.identity(r.id);if(dirty&&!window.confirm('Discard unsaved browser draft and open the profile?'))return;
          enqueue({path:profilePath(identity),expected:200,done:d=>{replaceDraft(loadedDraft(d,factory?{generation:identity.generation,id:0,revision:0}:identity),true);notice(factory?'Factory original unchanged. Save creates a separate user profile.':'Saved profile loaded. Edits stay local until saved.')}})
        }),button(factory?'Select factory revision':'Select saved revision',()=>select(r.id)),button(factory?'Export factory JSON':'Export saved JSON',()=>{
          const identity=cache.identity(r.id);enqueue({path:profilePath(identity),expected:200,done:d=>{checkNative(d);download(JSON.stringify(d));notice('Native JSON exported on this browser.')}})
        }));
        if(!factory)actions.append(button('Delete',()=>{const identity=cache.identity(r.id);if(!window.confirm('Delete saved profile '+r.name+' (ID '+r.id+')? This does not unload an already selected program.'))return;mutation({method:'DELETE',path:profilePath(identity),expected:200},d=>{checkGeneration(d,identity.generation,false);notice('Profile deleted from resident library; existing selected program is not unloaded.');refresh()})}));
        li.append(actions);list.append(li);
      }
      for(let slot=0;slot<5;slot++){const row=el('div');row.className='actions';let id=cache.favorites[slot];field(row,'Favorite '+(slot+1),id,v=>id=Number(v),'select',[[0,'None'],...cache.entries.filter(r=>!cache.isFactory(r.id)).map(r=>[r.id,r.name])],false);row.append(button('Apply slot',()=>{const generation=cache.generation;mutation({method:'PUT',path:'/api/v1/favorites/'+generation+'/'+slot+'/'+id,expected:200},d=>{checkGeneration(d,generation,true);notice('Favorite slot updated in resident library.');refresh()})}));favs.append(row)}
    }updateButtons()
  }
  function checkGeneration(d,g,allowSame){if(!d||!uint32(d.generation)||(d.generation!==g+1&&!(allowSame&&d.generation===g)))throw Error('Unconfirmed library receipt')}
  function refresh(){cache.reset();nextCatalogCheck=0;nextStorageCheck=0;$('catalogDurability').textContent='Profile storage: not yet checked.';catalogRender()}
  function failure(err,write){if(write){refresh();notice(err.status===409?'Catalog conflict or busy; no automatic retry. Draft preserved.':err.status===400?'Device rejected the profile. Draft preserved; check native values.':err.status===429?'Device rate limit. No automatic retry.':err.status===403?'Write not authorized. No automatic retry.':'Write outcome not confirmed. Refresh and inspect the library before repeating.')}else{if(err.status===409)refresh();notice(err.status===409?'Catalog changed; refresh before editing. Draft preserved.':'Read failed. No changes made by this read.')}}
  function mutation(command,done){enqueue({...command,write:true,done,fail:e=>failure(e,true)})}
  function save(copy){if(!draft)throw Error('No draft');if(draft.guided)guidedPlan(draft);if(draft.phases?.some(p=>p.editorOff)&&!window.confirm('Save only enabled stages? Disabled-stage settings will not be retained after saving.'))return;const command=recipeCommand(cache,draft,copy);mutation(command,d=>{checkSaveReceipt(command,d);replaceDraft(null,true);notice('Saved ID '+d.id+' revision '+d.revision+' in resident memory. Reopen for canonical values. Not a durable-storage receipt. Not selected.');refresh()})}
  function select(id){
    if(pending)throw Error('A selection receipt is still pending.');const i=cache.identity(id);
    enqueue({method:'POST',path:'/api/v1/select/'+i.generation+'/'+i.id+'/'+i.revision,expected:202,write:true,done:d=>{if(!d||!positiveId(d.ticket)||d.state!=='pending')throw Error('Unconfirmed selection submission');pending={...i,ticket:d.ticket,attempts:0};$('selectionStatus').textContent='Selection queued; waiting for controller receipt. No brew start.'},fail:e=>{failure(e,true);$('selectionStatus').textContent=e.status===409||e.status===403||e.status===429?'Selection request rejected; no automatic retry.':'Selection outcome not confirmed; no automatic retry.'},cancel:()=>{$('selectionStatus').textContent='Selection was not submitted.'}});
    $('selectionStatus').textContent='Selection request waiting to be sent. Not selected yet.';
  }
  function receiptJob(){if(!pending)return null;const p=pending;return {path:'/api/v1/selection/'+p.ticket,expected:200,done:d=>{const state=checkSelectionReceipt(p,d);if(state==='pending'){if(++p.attempts>=10){pending=null;$('selectionStatus').textContent='Selection outcome unconfirmed. No automatic resubmission.'}return}pending=null;updateButtons();$('selectionStatus').textContent=state==='applied'?(p.id===0?'Controller accepted temporary revision '+p.revision+' for one shot. USB bench switch still controls brewing.':'Controller accepted profile '+p.id+' revision '+p.revision+' for selection. Physical switches still control brewing.'):state==='busy'?'Controller busy or switches held; selection rejected. No automatic retry.':'Controller rejected selection. No automatic retry.'},fail:e=>{if(e.status===404||++p.attempts>=10){pending=null;$('selectionStatus').textContent='Selection outcome unconfirmed. No automatic resubmission.'}}}}
  function download(text,filename='gaggia-native-profile.json'){const url=URL.createObjectURL(new Blob([text],{type:'application/json'}));const a=el('a');a.href=url;a.download=filename;document.body.append(a);a.click();a.remove();setTimeout(()=>URL.revokeObjectURL(url),1000)}
  const communityStatus=s=>{$('communityStatus').textContent=s};
  let sourceOriginal=null,sourceReviewed=null;
  function renderCommunity(raw,report){
    const lines=communityReportLines(report),root=$('communityReport');root.replaceChildren(...lines.map(line=>el('p',line)));const groups=communityWorkspace(raw),changes=new Map();sourceReviewed=raw;
    const editor=el('section');editor.append(el('h3','Community numerical settings'),el('p','Source format only. All values retain their original units and exact numeric tokens. Blank means absent. These edits are not a native recipe and cannot be selected. Re-inspect changes before export.'));
    const sourcePhases=JSON.parse(raw).phases;for(const [groupIndex,g] of groups.entries()){const section=el('details');section.open=g===groups[0];section.append(el('summary',g.title));const grid=el('div');grid.className='editGrid';for(const f of g.fields){const key=JSON.stringify(f.path),options=f.kind==='boolean'?[['','Absent'],['false','False'],['true','True']]:f.kind==='enum'?[['','Absent'],...f.options.map(v=>[v,v])]:[];field(grid,f.label,f.value,v=>{changes.set(key,v);saveSource.disabled=true;communityStatus('Source edits not screened. Nothing saved or selected.')},options.length?'select':'text',options,false);}section.append(grid);if(groupIndex>=2){const p=sourcePhases[groupIndex-2],r=communityRampPreview(p);if(r){const svg=document.createElementNS('http://www.w3.org/2000/svg','svg');svg.setAttribute('viewBox','0 0 330 125');svg.setAttribute('role','img');svg.setAttribute('aria-label','Illustrative '+r.axis+' transition');const low=Math.min(...r.points.map(x=>x[1])),high=Math.max(...r.points.map(x=>x[1])),line=document.createElementNS(svg.namespaceURI,'polyline');line.setAttribute('fill','none');line.setAttribute('stroke','currentColor');line.setAttribute('stroke-width','3');line.setAttribute('points',r.points.map(([x,y])=>(10+310*x/r.points.at(-1)[0])+','+(100-85*(y-low)/(high-low||1))).join(' '));svg.append(line);section.append(el('p','Candidate curve · '+r.axis+' · '+r.points[0][1]+' to '+r.points.at(-1)[1]+' '+r.unit+' · not verified Gen 3 semantics'),svg)}else if(p.target&&p.target.volume>0)section.append(el('p','Volume transition preserved; no curve prediction for automatic start, instant, skipped or ambiguous time/volume settings.'));}editor.append(section);}
    const actions=el('div');actions.className='actions';const saveSource=button('Export screened community JSON',()=>{if(sourceReviewed!==raw||changes.size&&Array.from(changes).some(([k,v])=>groups.flatMap(g=>g.fields).find(f=>JSON.stringify(f.path)===k)?.value!==v))throw Error('Re-inspect edits before export.');download(raw,'gaggia-community-profile.json')});
    actions.append(button('Convert to native editor',()=>{if(locked||sourceReviewed!==raw||changes.size)throw Error('Re-inspect source edits first.');if(!window.confirm('Convert to native control semantics? Global stop targets are not armed; phase weight exits and unsupported recipes are rejected. Review the converted recipe before selection.'))return;const stamp=communityEpoch;enqueue({...communityRequest(raw),path:'/api/v1/community/convert',done:d=>{if(stamp!==communityEpoch)return;if(replaceDraft(loadedDraft(d,{generation:cache.generation,id:0,revision:0})))communityStatus('Native recipe opened. Review, then upload to RAM or save. Original stop suggestions remain in the source.');},fail:e=>communityStatus(e.status===422?'Recipe cannot be converted within the current native envelope.':'Conversion failed: '+e.message)});}),button('Re-inspect source edits',()=>{if(locked)return;const edited=editCommunity(raw,changes);screenSource(edited,'Edited source',true) }),saveSource,button('Export original community JSON',()=>{if(sourceOriginal!==null)download(sourceOriginal,'gaggia-community-original.json')}),button('Discard community source',()=>{++communityEpoch;sourceOriginal=sourceReviewed=null;root.replaceChildren();communityStatus('Temporary source discarded.')}));editor.append(actions);root.append(editor);
  }
  function screenSource(raw,label,retain=false){const stamp=++communityEpoch;sourceReviewed=null;if(!retain)$('communityReport').replaceChildren();enqueue({...communityRequest(raw),done:d=>{if(stamp!==communityEpoch)return;try{renderCommunity(raw,d)}catch(e){communityStatus('Source workspace unavailable: '+e.message+'. Nothing saved.');return}communityStatus('Inspected '+label+'; nothing saved.')},fail:e=>{if(stamp===communityEpoch)communityStatus('Preview unavailable: '+e.message+'. No file saved or selected. No automatic retry.')},cancel:()=>{if(stamp===communityEpoch)communityStatus('Preview not submitted.')}});communityStatus('Preview queued. Nothing will be saved.');}
  const onlineStatus=text=>{$('onlineCommunityStatus').textContent=text};
  function cancelOnline(){if(onlineAbort){onlineAbort.abort();onlineAbort=null;onlineStatus('Online request cancelled. Manual import remains available.');}updateButtons()}
  async function onlineRead(work){if(locked||onlineAbort||$('onlineCommunity').hidden)return;const controller=new AbortController();onlineAbort=controller;const timer=setTimeout(()=>controller.abort(),10000);updateButtons();try{await work(controller.signal);if(controller.signal.aborted)throw Error('Online request cancelled.')}catch(e){if(onlineAbort===controller)onlineStatus(e.message+' Manual JSON import remains available.')}finally{clearTimeout(timer);if(onlineAbort===controller){onlineAbort=null;updateButtons()}}}
  $('factorySource').addEventListener('change',updateButtons);
  $('factoryInspect').addEventListener('click',()=>{try{if(locked)return;const option=$('factorySource').selectedOptions[0];if(!option?.dataset.source)throw Error('Choose a factory source.');if(sourceOriginal!==null&&!window.confirm('Replace the current community source workspace?'))return;const raw=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(Uint8Array.from(atob(option.dataset.source),c=>c.charCodeAt(0)));communityWorkspace(raw);sourceOriginal=raw;screenSource(raw,option.textContent+' (factory source reference)')}catch(e){communityStatus(e.message)}});
  $('communityChoice').addEventListener('change',updateButtons);
  $('communityBrowse').addEventListener('click',()=>onlineRead(async signal=>{onlineStatus('Reading public catalog…');const entries=communityCatalogEntries(await communityGithubJson(fetch.bind(window),'/contents/profiles?ref=community',262144,signal));if(signal.aborted)return;onlineEntries=entries;$('communityChoice').replaceChildren(el('option','Choose a recipe'));$('communityChoice').firstChild.value='';for(const entry of entries){const o=el('option',entry.name);o.value=entry.name;$('communityChoice').append(o)}onlineStatus(entries.length+' source files listed. Compatibility is not established.')}));
  $('communityOpen').addEventListener('click',()=>onlineRead(async signal=>{const entry=onlineEntries.find(e=>e.name===$('communityChoice').value);if(!entry)throw Error('Select a source file first.');onlineStatus('Reading selected source…');const raw=communityBlob(await communityGithubJson(fetch.bind(window),'/git/blobs/'+entry.sha,32768,signal),entry);if(signal.aborted||document.hidden||locked)return;if(sourceOriginal!==null&&!window.confirm('Replace the current community source workspace?'))return;sourceOriginal=raw;screenSource(raw,entry.name);onlineStatus('Downloaded source queued for machine screening. Nothing saved or selected.')}));
  $('communityFile').addEventListener('change',async()=>{
    const input=$('communityFile'),f=input.files[0],stamp=++communityEpoch;input.value='';sourceOriginal=sourceReviewed=null;$('communityReport').replaceChildren();if(!f)return;
    try{if(!f.size||f.size>16384)throw Error('File must be 1–16,384 bytes.');const raw=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(await f.arrayBuffer());if(stamp!==communityEpoch||locked)return;sourceOriginal=raw;screenSource(raw,f.name);
    }catch(e){if(stamp===communityEpoch)communityStatus('File not inspected: '+e.message)}
  });
  function ramReport(message){$('ramDraftStatus').textContent=message;updateButtons()}
  function ramAccept(d,expected,present){if(!exactKeys(d,['revision','present','persistent'])||!uint32(d.revision)||typeof d.present!=='boolean'||d.persistent!==false||(expected!==undefined&&d.revision!==expected)||(present!==undefined&&d.present!==present))throw Error('Unconfirmed RAM draft receipt');ramState=d;ramReport(d.present?'RAM draft available · revision '+d.revision+' · not selected or persistent':'No RAM draft · revision '+d.revision)}
  function ramFail(e){ramState=null;ramReport(e.status===404?'RAM draft unavailable on this composition or removed. Check again.':e.status===409?'RAM revision or catalog changed. Check again; no automatic retry.':e.status===429?'Device rate limit. Check again before retrying.':'RAM request outcome unconfirmed. Check again; no automatic retry.');}
  function ramJob(command,done){enqueue({...command,done,fail:ramFail,cancel:()=>{ramState=null;ramReport('RAM request not sent. Check again.')}})}
  function ramAction(id,fn){$(id).addEventListener('click',()=>{try{fn()}catch(e){ramReport(e.message)}})}
  ramAction('ramCheck',()=>ramJob({path:'/api/v1/draft',expected:200},d=>ramAccept(d)));
  ramAction('ramLoad',()=>{if(!ramState?.present||!cache.complete)return;if(dirty&&!window.confirm('Replace unsaved browser edits with the machine RAM draft?'))return;const rev=ramState.revision;ramJob({path:'/api/v1/draft/'+rev,expected:200},d=>{replaceDraft(loadedDraft(d,{generation:cache.generation,id:0,revision:0}),true);ramReport('Opened RAM revision '+rev+' in both editors. Changes stay local until uploaded again.')})});
  ramAction('ramUpload',()=>{if(!draft||!ramState)return;if(ramState.present&&!window.confirm('Replace the existing machine RAM draft?'))return;if(draft.phases?.some(p=>p.editorOff)&&!window.confirm('Upload enabled stages only? Disabled-stage settings remain only in this browser.'))return;const body=draftBody(draft),rev=ramState.revision;ramJob({path:'/api/v1/draft/'+rev,method:'PUT',write:true,body,expected:200},d=>{ramAccept(d,rev+1,true);ramReport('Uploaded enabled native stages to RAM revision '+d.revision+'. No selection or persistent write. Reopen to inspect canonical values.')})});
  if($('ramSelect'))ramAction('ramSelect',()=>{if(pending||!ramState?.present||$('ramSelect').dataset.selectService!=='enabled')return;const rev=ramState.revision;ramJob({path:'/api/v1/draft-select/'+rev,method:'POST',write:true,expected:202},d=>{if(!d||!positiveId(d.ticket)||d.state!=='pending')throw Error('Unconfirmed RAM selection');pending={id:0,revision:rev,ticket:d.ticket,attempts:0};$('selectionStatus').textContent='Temporary selection queued. No brew start.';updateButtons()})});
  ramAction('ramSave',()=>{if(!ramState?.present||!cache.complete||cache.userCount>=8)return;if(!window.confirm('Copy the machine RAM revision to a new resident profile? Unuploaded editor changes are not included.'))return;const rev=ramState.revision,generation=cache.generation;ramJob({path:'/api/v1/draft-save/'+rev+'/'+generation,method:'POST',write:true,expected:201},d=>{if(d.durable!==false)throw Error('Unexpected durability receipt');checkSaveReceipt({generation,id:0},d);ramReport('Copied RAM revision '+rev+' to resident ID '+d.id+'. Not a durable-storage receipt; check storage status.');refresh()})});
  ramAction('ramDiscard',()=>{if(!ramState?.present||!window.confirm('Discard the machine RAM draft? Browser edits are unchanged.'))return;const rev=ramState.revision;ramJob({path:'/api/v1/draft/'+rev,method:'DELETE',write:true,expected:200},d=>ramAccept(d,rev+1,false))});
  $('newProfile').addEventListener('click',()=>{if(cache.complete)replaceDraft(freshDraft(cache.generation))});$('newAdaptive').addEventListener('click',()=>{if(cache.complete)replaceDraft(freshAdaptiveDraft(cache.generation))});$('importProfile').addEventListener('click',()=>{if(cache.complete)replaceDraft({generation:cache.generation,id:0,revision:0,mode:'raw',raw:''})});$('saveProfile').addEventListener('click',()=>{try{save(false)}catch(e){notice(e.message)}});$('copyProfile').addEventListener('click',()=>{try{if(window.confirm('Create a separate native profile using the current catalog generation?'))save(true)}catch(e){notice(e.message)}});$('discardProfile').addEventListener('click',()=>replaceDraft(null));$('exportDraft').addEventListener('click',()=>{try{if(draft.guided)guidedPlan(draft);download(draftBody(draft));notice('Local draft exported; device validation not performed.')}catch(e){notice(e.message)}});
  updateButtons();return {setLock,refresh,hasUnsavedDraft(){return !!draft&&dirty},cancelCommunityRead(){++communityEpoch;cancelOnline()},clear(){cancelOnline();onlineEntries=[];$('communityChoice').replaceChildren();onlineStatus('Manual JSON import remains available offline.');ramState=null;ramReport('Check availability first.');++communityEpoch;sourceOriginal=sourceReviewed=null;$('communityFile').value='';$('communityReport').replaceChildren();communityStatus('');pending=null;replaceDraft(null,true);refresh();notice('');$('selectionStatus').textContent=''},catalogJob(){const path=cache.next();if(path)return {path,expected:200,done:d=>{cache.accept(d);catalogRender();if(cache.complete)nextCatalogCheck=performance.now()+5000},fail:e=>{refresh();failure(e,false)}};
      if(performance.now()<nextCatalogCheck){if(performance.now()<nextStorageCheck)return null;return {path:'/api/v1/runtime',expected:200,done:d=>{$('catalogDurability').textContent=profileDurability(d);nextStorageCheck=performance.now()+5000},fail:()=>{$('catalogDurability').textContent='Profile storage: status unavailable.';nextStorageCheck=performance.now()+5000}};}
      return {path:'/api/v1/catalog',expected:200,done:d=>{nextCatalogCheck=performance.now()+5000;if(cache.observeGeneration(d)){nextStorageCheck=0;$('catalogDurability').textContent='Profile storage: not yet checked.';catalogRender();notice('Catalog changed on the machine or another client. Draft preserved; reload before saving or explicitly create a copy.')}},fail:e=>{refresh();failure(e,false)}}},receiptJob,notice,failure};
}
if(typeof module!=='undefined')module.exports={CatalogCache,checkNative,nativeImport,freshDraft,freshAdaptiveDraft,secondsToMs,guidedShape,guidedPlan,loadedDraft,draftBody,profilePath,recipeCommand,checkSaveReceipt,checkSelectionReceipt,checkCommunityReport,communityReportLines,communityRequest,studioStage,communityFields,communityWorkspace,editCommunity,communityRampPreview,communityGithubJson,communityCatalogEntries,communityBlob};
