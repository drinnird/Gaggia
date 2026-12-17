'use strict';
// No dependencies, actuator calls, persistent tokens, concurrent fetches or
// graph work on the ESP32. One completed request per scheduled service slot.
const fields=['pressure_bar','temperature_c','estimated_flow_ml_s','estimated_weight_g'];
const number=v=>typeof v==='number'&&Number.isFinite(v);
const ordinal=v=>typeof v==='string'&&/^(0|[1-9][0-9]{0,19})$/.test(v)&&BigInt(v)<=18446744073709551615n;
const display=(v,d)=>number(v)?v.toFixed(d):'—';
class TraceCache {
  constructor(){this.reset('0',0n)}
  reset(id,first){this.id=id;this.next=first;this.end=first;this.points=[]}
  summary(s){if(!ordinal(s.shot_id)||!ordinal(s.first_ordinal)||!Number.isSafeInteger(s.count)||s.count<0||s.count>768)throw Error('Invalid shot summary');const first=BigInt(s.first_ordinal),end=first+BigInt(s.count);if(end>18446744073709551615n)throw Error('Invalid trace bounds');if(s.shot_id!==this.id||this.next<first||this.next>end)this.reset(s.shot_id,first);this.end=end;this.points=this.points.filter(p=>p.ordinal>=first)}
  page(p){if(p.shot_id!==this.id||!ordinal(p.first_ordinal)||!ordinal(p.next_ordinal)||!ordinal(p.available_end)||BigInt(p.first_ordinal)!==this.next||!Array.isArray(p.points)||p.points.length>16||BigInt(p.next_ordinal)!==this.next+BigInt(p.points.length)||BigInt(p.available_end)<BigInt(p.next_ordinal))throw Error('Invalid trace page');let last=this.points.length?this.points[this.points.length-1].elapsed_us:-1;const copy=p.points.map((v,i)=>{if(!Number.isSafeInteger(v.elapsed_us)||v.elapsed_us<0||v.elapsed_us<=last||typeof v.gap_before!=='boolean'||fields.some(k=>v[k]!==null&&!number(v[k])))throw Error('Invalid trace point');last=v.elapsed_us;return {...v,ordinal:this.next+BigInt(i)}});this.points=this.points.concat(copy).slice(-768);this.next=BigInt(p.next_ordinal);this.end=BigInt(p.available_end)}
}
// At most one request is in flight even if a menu changes or a timer fires.
class SerialRequests {
  constructor(fetcher){this.fetcher=fetcher;this.busy=false;this.abort=null}
  async run(path,options={},timeout=8000,expected=0){if(this.busy)throw Error('Request already in progress');this.busy=true;const a=new AbortController();this.abort=a;const timer=setTimeout(()=>a.abort(),timeout);try{const r=await this.fetcher(path,{...options,signal:a.signal,cache:'no-store',credentials:'omit',redirect:'error'});if(!r.ok){const e=Error('HTTP '+r.status);e.status=r.status;throw e}if(expected&&r.status!==expected)throw Error('Unexpected response status');return r.status===204?null:await r.json()}finally{clearTimeout(timer);this.busy=false;this.abort=null}}
  cancel(){if(this.abort)this.abort.abort()}
}
function graphSegments(points,key){const parts=[];let part=[];for(const p of points){if(p.gap_before||!number(p[key])){if(part.length)parts.push(part);part=[]}if(number(p[key]))part.push([p.elapsed_us/1e6,p[key]])}if(part.length)parts.push(part);return parts}
function boot(){
const $=id=>document.getElementById(id),requests=new SerialRequests(fetch.bind(window)),trace=new TraceCache();let freshnessTimer=null;let auth=null,view='live',timer=null,epoch=0,slot=0,backoff=1000,queued=null,explicit=false,background=false;const graphs=[['pressureChart',fields[0],12,'#8ed3b7'],['temperatureChart',fields[1],110,'#f3b779'],['flowChart',fields[2],8,'#8dbde7'],['weightChart',fields[3],40,'#d3a7e6']];
function status(s){$('status').textContent=s}
function clearMetrics(){clearTimeout(freshnessTimer);for(const id of ['pressure','temperature','flow','weight'])$(id).textContent='—';$('machine').textContent='Live measurements unavailable'}
function draw(){if(view!=='live'||document.hidden)return;for(const [id,key,base,color] of graphs){const c=$(id),w=Math.max(1,c.clientWidth),h=170,dpr=Math.min(2,window.devicePixelRatio||1);c.width=Math.round(w*dpr);c.height=Math.round(h*dpr);const ctx=c.getContext('2d');ctx.scale(dpr,dpr);const parts=graphSegments(trace.points,key),values=parts.flat();const maxX=Math.max(30,...values.map(v=>v[0])),maxY=Math.max(base,...values.map(v=>v[1])),minY=Math.min(0,...values.map(v=>v[1]));const x=v=>35+(w-47)*v/maxX,y=v=>h-24-(h-38)*(v-minY)/(maxY-minY);ctx.font='11px system-ui';ctx.fillStyle='#a6b8b5';ctx.strokeStyle='#435853';for(let i=0;i<=3;i++){const v=minY+(maxY-minY)*i/3,yy=y(v);ctx.fillText(v.toFixed(1),0,yy+3);ctx.beginPath();ctx.moveTo(35,yy);ctx.lineTo(w-12,yy);ctx.stroke()}ctx.fillText('0s',35,h-7);ctx.fillText(Math.round(maxX)+'s',Math.max(35,w-42),h-7);ctx.strokeStyle=color;ctx.fillStyle=color;ctx.lineWidth=2;for(const p of parts){ctx.beginPath();p.forEach(([t,v],i)=>i?ctx.lineTo(x(t),y(v)):ctx.moveTo(x(t),y(v)));ctx.stroke();if(p.length===1){ctx.beginPath();ctx.arc(x(p[0][0]),y(p[0][1]),2,0,2*Math.PI);ctx.fill()}}}}
function schedule(ms=backoff){clearTimeout(timer);if(auth&&!document.hidden)timer=setTimeout(tick,ms)}
function headers(write=false,body=false){return {Authorization:'Bearer '+auth.session,...(write?{'X-CSRF-Token':auth.csrf}:{}),...(body?{'Content-Type':'application/json'}:{})}}
const profiles=profilePanel($,enqueue);
function lock(value){profiles.setLock(value);for(const id of ['live','library','logout'])$(id).disabled=value}
function enqueue(job){if(!auth||document.hidden||queued||explicit)throw Error('Another action is in progress.');queued=job;lock(true);profiles.notice('Request queued; no machine operation is blocked.');if(!requests.busy)schedule(1000)}
function signedOut(message){epoch++;auth=null;queued=null;clearTimeout(timer);requests.cancel();trace.reset('0',0n);profiles.clear();view='live';$('monitor').hidden=false;$('catalog').hidden=true;$('live').setAttribute('aria-pressed','true');$('library').setAttribute('aria-pressed','false');$('panel').hidden=true;$('logout').hidden=true;$('login').hidden=false;clearMetrics();$('shot').textContent='No recording yet';lock(false);status(message)}
function liveJob(){const which=slot++%3;let path='/api/v1/telemetry';if(which===1)path='/api/v1/shot';else if(which===2&&trace.id!=='0'&&trace.next<trace.end)path='/api/v1/shot/'+trace.id+'/'+trace.next;return {path,expected:200,done:d=>{if(d.schema!==1)throw Error('Unsupported monitor schema');if(path.endsWith('telemetry')){if(d.fresh===true){clearTimeout(freshnessTimer);freshnessTimer=setTimeout(clearMetrics,6000);$('pressure').textContent=display(d.pressure_bar,1);$('temperature').textContent=display(d.temperature_c,1);$('flow').textContent=display(d.estimated_flow_ml_s,1);$('weight').textContent=display(d.estimated_weight_g,1);$('machine').textContent=String(d.mode)+' · '+display(d.shot_elapsed_us/1e6,1)+' s'+(d.fault!=='none'?' · '+String(d.fault):'')}else clearMetrics()}else if(path.endsWith('/shot')){trace.summary(d);$('shot').textContent=d.shot_id==='0'?'No recording yet':String(d.state)+' · '+display(d.elapsed_us/1e6,1)+' s · '+d.count+' samples'+(d.missed_slots?' · gaps recorded':'');draw()}else{trace.page(d);draw()}},fail:err=>{if(err.status===409)slot=1;clearMetrics();status('Monitoring delayed; machine control is independent.')}}}
async function tick(){
  if(!auth||document.hidden)return;if(requests.busy){schedule(1000);return}
  const e=epoch,v=view,job=queued||profiles.receiptJob()||(v==='live'?liveJob():profiles.catalogJob());if(!job)return;
  explicit=!!queued;queued=null;background=!explicit;const isExplicit=explicit;
  try{
    const d=await requests.run(job.path,{method:job.method||'GET',headers:headers(!!job.write,job.body!==undefined),...(job.body!==undefined?{body:job.body}:{})},8000,job.expected);
    if(!isExplicit&&(e!==epoch||v!==view||document.hidden))return;
    job.done(d);backoff=1000;if(auth)status('Connected · local monitor');
  }catch(err){
    if(!isExplicit&&(e!==epoch||v!==view||document.hidden))return;
    if(err.status===401){signedOut(job.write?'Session ended. Write outcome not confirmed; inspect the catalog after sign-in.':'Session ended. Sign in again.');return}
    if(job.fail)job.fail(err);else profiles.failure(err,!!job.write);
    backoff=Math.min(8000,backoff*2);
  }finally{background=false;explicit=false;if(isExplicit)lock(false);if(auth)schedule()}
}
$('login').addEventListener('submit',async ev=>{ev.preventDefault();if(requests.busy)return;const button=$('login').querySelector('button');button.disabled=true;const password=new TextEncoder().encode($('password').value);$('password').value='';try{const d=await requests.run('/api/v1/login',{method:'POST',headers:{'Content-Type':'application/octet-stream'},body:password},45000);if(!/^[0-9a-f]{64}$/.test(d.session)||!/^[0-9a-f]{64}$/.test(d.csrf))throw Error('Invalid credentials reply');auth=d;epoch++;$('login').hidden=true;$('panel').hidden=false;$('logout').hidden=false;slot=0;backoff=1000;status('Connected · local monitor');schedule(1000)}catch{status('Sign-in failed or unavailable. Try again later.')}finally{password.fill(0);button.disabled=false}});
$('logout').addEventListener('click',()=>{try{enqueue({path:'/api/v1/logout',method:'POST',expected:204,write:true,done:()=>signedOut('Signed out.'),fail:()=>signedOut('Signed out locally; server revocation not confirmed.')})}catch(e){status(e.message)}});
function change(next){if(queued||explicit)return;profiles.cancelCommunityRead();view=next;epoch++;if(background)requests.cancel();$('monitor').hidden=next!=='live';$('catalog').hidden=next!=='catalog';$('live').setAttribute('aria-pressed',String(next==='live'));$('library').setAttribute('aria-pressed',String(next==='catalog'));if(next==='live'){slot=0;clearMetrics();draw()}else profiles.refresh();schedule(1000)}
$('live').addEventListener('click',()=>change('live'));$('library').addEventListener('click',()=>change('catalog'));$('refresh').addEventListener('click',()=>change('catalog'));document.addEventListener('visibilitychange',()=>{if(document.hidden){profiles.cancelCommunityRead();epoch++;clearTimeout(timer);if(background)requests.cancel();if(queued){const cancelled=queued;queued=null;lock(false);if(cancelled.cancel)cancelled.cancel();profiles.notice('Unsent request cancelled when tab was hidden. Nothing was submitted.')}clearMetrics()}else{draw();schedule(1000)}});window.addEventListener('resize',()=>requestAnimationFrame(draw));
}
if(typeof document!=='undefined')boot();
if(typeof module!=='undefined')module.exports={TraceCache,SerialRequests,graphSegments};
