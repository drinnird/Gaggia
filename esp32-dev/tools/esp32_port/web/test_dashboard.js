'use strict';
const assert=require('node:assert/strict');
const {TraceCache,SerialRequests,graphSegments,graphBounds,overlayData,observedPhases}=require('./dashboard.js');
const t=new TraceCache();const summary=(id,first,count)=>({shot_id:id,first_ordinal:first,count});
const point=i=>({elapsed_us:i*200000,pressure_bar:i===5?null:9,temperature_c:93,estimated_flow_ml_s:2,estimated_weight_g:i/5,gap_before:i===8});
t.summary(summary('1','0',150));for(let i=0;i<150;i+=16){const n=Math.min(16,150-i);t.page({shot_id:'1',first_ordinal:String(i),next_ordinal:String(i+n),available_end:'150',points:Array.from({length:n},(_,j)=>point(i+j))})}
assert.equal(t.points.length,150);assert.equal(t.next,150n);const seg=graphSegments(t.points,'pressure_bar');assert.equal(seg.length,3);assert.equal(seg[0].length,5);assert.equal(seg[1].length,2);assert.equal(seg[2][0][0],1.6);assert.equal(seg.flat().length,149);
t.summary(summary('1','100',50));assert.equal(t.points.length,50);t.summary(summary('2','0',1));assert.equal(t.points.length,0);assert.throws(()=>t.page({shot_id:'1',first_ordinal:'0',next_ordinal:'1',available_end:'1',points:[point(0)]}));assert.equal(t.next,0n);assert.throws(()=>t.summary(summary('2','0',769)));assert.throws(()=>t.page({shot_id:'2',first_ordinal:'0',next_ordinal:'1',available_end:'1',points:[{...point(0),pressure_bar:'9'}]}));assert.equal(t.points.length,0);
t.summary(summary('18446744073709551615','9007199254740993',1));t.page({shot_id:t.id,first_ordinal:'9007199254740993',next_ordinal:'9007199254740994',available_end:'9007199254740994',points:[point(0)]});assert.equal(t.next,9007199254740994n);
(async()=>{let calls=0;const req=new SerialRequests((_,options)=>new Promise((resolve,reject)=>{calls++;options.signal.addEventListener('abort',()=>reject(Error('cancelled')),{once:true});setTimeout(()=>resolve({ok:true,status:200,json:async()=>({ok:true})}),15)}));const pending=req.run('/api/v1/telemetry');await assert.rejects(req.run('/api/v1/shot'));assert.equal(calls,1);req.cancel();await assert.rejects(pending);assert(!req.busy);assert.deepEqual(await req.run('/api/v1/shot'),{ok:true});assert.equal(calls,2);await assert.rejects(req.run('/api/v1/shot',{},1));assert(!req.busy);console.log('150 point trace, explicit gaps, replacement, overwritten history, exact 64-bit cursors, invalid page rejection, serial requests, cancellation and timeout passed.')})().catch(e=>{console.error(e);process.exitCode=1});

for(let n=0;n<=768;n++){const p=Array.from({length:n},(_,i)=>({elapsed_us:i*200000,pressure_bar:i%7===0?null:(i%19)-3,gap_before:i%31===0}));const parts=graphSegments(p,"pressure_bar"),v=parts.flat();assert.deepEqual(graphBounds(parts,12),{maxX:Math.max(30,...v.map(x=>x[0])),maxY:Math.max(12,...v.map(x=>x[1])),minY:Math.min(0,...v.map(x=>x[1]))})}
console.log("769 exact graph bounds comparisons, including full history and missing values.");

// All series share time; their ranges are independent and never clip an observed value.
const sample=[{...point(0),temperature_c:24,phase_index:0,logical_pump_pct:30,estimated_water_ml:0},{...point(1),pressure_bar:15,temperature_c:101,estimated_flow_ml_s:12,estimated_weight_g:-1,logical_pump_pct:70,estimated_water_ml:75,phase_index:1},{...point(2),gap_before:true,phase_index:2,logical_pump_pct:null},{...point(3),phase_index:2,logical_pump_pct:10},{...point(4),phase_index:3,logical_pump_pct:20,elapsed_us:45000000}];
const over=overlayData(sample);assert.equal(over.maxX,45);assert.equal(over.series.length,7);assert.deepEqual(over.series.map(s=>[s.min,s.max]),[[0,15],[24,101],[0,12],[-1,40],[0,100],[0,75],[0,1]]);assert.equal(over.series[4].parts.length,2);assert.deepEqual(observedPhases(sample),[{time:.2,index:1},{time:45,index:3}]);assert.equal(overlayData([]).series.every(s=>s.parts.length===0),true);
const checked=new TraceCache();checked.summary(summary('8','0',1));const page=v=>({shot_id:'8',first_ordinal:'0',next_ordinal:'1',available_end:'1',points:[{...point(0),...v}]});for(const v of [{logical_pump_pct:101},{logical_pump_pct:'25'},{estimated_water_ml:-1},{phase_index:255},{phase_index:1.5},{logical_heater_request:2},{logical_heater_request:true}])assert.throws(()=>checked.page(page(v)));assert.equal(checked.points.length,0);checked.page(page({}));assert.equal(checked.points[0].logical_pump_pct,null);assert.equal(checked.points[0].phase_index,null);assert.equal(checked.points[0].logical_heater_request,null);console.log('PASS: shared time axis, independent scales, optional series and observed phase markers; missing values and invalid extra fields verified.');

// Coherent window export, independent imported reference, bounded data and missing samples.
const {snapshotReady,shotSnapshot,parseShotSnapshot,shotCsv}=require('./dashboard');
const exp=new TraceCache();exp.summary({...summary('42','10',3),state:'profile_complete',late_start:true,missed_slots:2});assert(!snapshotReady(exp));
exp.page({shot_id:'42',first_ordinal:'10',next_ordinal:'12',available_end:'13',points:[point(4),point(5)]});assert(!snapshotReady(exp));
exp.page({shot_id:'42',first_ordinal:'12',next_ordinal:'13',available_end:'13',points:[{...point(8),phase_index:2,logical_pump_pct:30}]});assert(snapshotReady(exp));
const exported=shotSnapshot(exp,'synthetic');assert.equal(exported.points[1].pressure_bar,null);assert.equal(exported.first_ordinal,'10');assert.equal(exported.late_start,true);assert.deepEqual(parseShotSnapshot(JSON.stringify(exported)),exported);assert.match(shotCsv(exported),/synthetic,42,11,profile_complete,true,2,1000000,,93,2,1,,,/, 'missing pressure blank');
for(const edit of [d=>d.points[0].elapsed_us=-1,d=>d.points[1].elapsed_us=d.points[0].elapsed_us,d=>d.points[0].logical_pump_pct=101,d=>delete d.points[0].gap_before,d=>d.source='unknown',d=>d.state='=SUM(1)',d=>d.points[0].temperature_c='=SUM(1)',d=>d.points[0].temperature_c=1e100,d=>d.first_ordinal='18446744073709551615',d=>d.points=Array(769).fill(d.points[0])]){const d=structuredClone(exported);edit(d);assert.throws(()=>parseShotSnapshot(JSON.stringify(d)))}
assert.throws(()=>parseShotSnapshot(' '.repeat(262145)));exp.summary(summary('43','0',1));assert(!snapshotReady(exp));assert.equal(exported.points.length,3);const old=structuredClone(exported);old.points.forEach(p=>delete p.logical_heater_request);assert.equal(parseShotSnapshot(JSON.stringify(old)).points[0].logical_heater_request,null);const withHeat=structuredClone(exported);withHeat.points[0].logical_heater_request=1;assert.equal(parseShotSnapshot(JSON.stringify(withHeat)).points[0].logical_heater_request,1);console.log('PASS: coherent shot export and import, missing samples, exact ordinals, bounded and hostile file rejection.');

// Persistence is optional, bounded and cannot carry machine settings or tokens.
const {graphPreferences,loadGraphPreferences,saveGraphPreferences}=require('./dashboard');
const defaults=graphPreferences(null),store=new Map(),storage={getItem:k=>store.get(k),setItem:(k,v)=>store.set(k,v)};
assert.deepEqual(loadGraphPreferences(storage),defaults);
const custom={...defaults,mode:'separate',enabled:[false,true,true,false,true,false],colors:['#abcdef',...defaults.colors.slice(1)],phases:false,token:'never stored'};
assert(saveGraphPreferences(storage,custom));assert.deepEqual(loadGraphPreferences(storage),graphPreferences(custom));assert.equal(loadGraphPreferences(storage).enabled[6],false);assert.equal(loadGraphPreferences(storage).colors.length,7);assert(![...store.values()][0].includes('token'));
for(const bad of [null,[],{mode:'x',enabled:[true],colors:['bad'],phases:1}])assert.deepEqual(graphPreferences(bad),defaults);
assert.deepEqual(loadGraphPreferences({getItem(){throw Error('blocked')}}),defaults);assert(!saveGraphPreferences(undefined,custom));
console.log('PASS: graph preferences round trip, invalid storage defaults, storage denial and no token persistence.');

const {displayPreferences,loadDisplayPreferences,saveDisplayPreferences,temperatureForDisplay,readingForDisplay}=require('./dashboard');
assert.deepEqual(displayPreferences(null),{theme:'dark',temperatureUnit:'C'});
assert.deepEqual(displayPreferences({theme:'unsafe',temperatureUnit:'K'}),displayPreferences(null));
assert(saveDisplayPreferences(storage,{theme:'auto',temperatureUnit:'F',token:'discard'}));assert.deepEqual(loadDisplayPreferences(storage),{theme:'auto',temperatureUnit:'F'});assert(![...store.values()].some(v=>v.includes('token')));assert(!saveDisplayPreferences(undefined,{}));assert.deepEqual(loadDisplayPreferences(undefined),displayPreferences(null));
assert.equal(temperatureForDisplay(93,'F'),199.4);assert.equal(temperatureForDisplay(0,'F'),32);assert.equal(temperatureForDisplay(null,'F'),null);assert.equal(temperatureForDisplay(NaN,'F'),null);assert.equal(readingForDisplay('pressure_bar',9,'F'),9);assert.equal(readingForDisplay('temperature_c',93,'C'),93);assert.equal(exported.points[0].temperature_c,93);
console.log('PASS: display preference validation and storage, temperature conversion, untouched canonical exports.');
const {clockSample,clockDisplay}=require('./dashboard');
const validClock={state:'synced',utc_seconds:1797638400,sync_age_seconds:5};
const sampleClock=clockSample(validClock,1000);assert.match(clockDisplay(sampleClock,2000,'en-US','UTC'),/Network time/);
assert.equal(clockDisplay(sampleClock,93000,'en-US','UTC'),'');
assert.equal(clockDisplay(clockSample({...validClock,state:'holdover'},0),0,'en-US','UTC'),'');
assert.equal(clockDisplay(clockSample({...validClock,sync_age_seconds:7200},0),0,'en-US','UTC'),'');
for(const state of ['syncing','unavailable'])assert.equal(clockDisplay(clockSample({state,utc_seconds:0,sync_age_seconds:0},0),0),'');
assert.equal(clockDisplay(null,0),'');assert.equal(clockDisplay(sampleClock,999),'');
assert.equal(clockDisplay(clockSample({...validClock,state:'stale'},0),0),'');
assert.equal(clockDisplay(clockSample({...validClock,sync_age_seconds:7199},0),1000),'');
for(const bad of [{...validClock,state:'x'},{...validClock,utc_seconds:0},{...validClock,utc_seconds:2145916800},{...validClock,sync_age_seconds:-1},{...validClock,state:'unavailable'}])assert.throws(()=>clockSample(bad,0));
console.log('PASS: clock schema, projection, connection expiry, holdover, stale status and malformed reply rejection.');

const {clockPreferences,loadClockPreferences,saveClockPreferences,clockFormatter}=require('./dashboard');
assert.deepEqual(clockPreferences(null),{zone:'browser',format:'auto'});
assert.deepEqual(clockPreferences({zone:'invalid',format:'bad'}),clockPreferences(null));
assert(saveClockPreferences(storage,{zone:'America/Los_Angeles',format:'24',token:'discard'}));
assert.deepEqual(loadClockPreferences(storage),{zone:'America/Los_Angeles',format:'24'});
assert(![...store.values()].some(v=>v.includes('token')));
assert(!saveClockPreferences(undefined,{}));assert.deepEqual(loadClockPreferences(undefined),clockPreferences(null));
const getHour=(formatter,date)=>Number(formatter.formatToParts(new Date(date)).find(x=>x.type==='hour').value);
const pacific=clockFormatter('en-US','America/Los_Angeles','24');
assert.equal(getHour(pacific,'2026-01-15T20:00:00Z'),12);
assert.equal(getHour(pacific,'2026-07-15T20:00:00Z'),13);
assert.match(clockFormatter('en-US','UTC','12').format(new Date('2026-01-15T20:00:00Z')),/PM/);
assert.equal(clockDisplay(sampleClock,2000,'en-US','UTC','24',clockFormatter('en-US','UTC','24')),clockDisplay(sampleClock,2000,'en-US','UTC','24'));
assert.match(clockDisplay(sampleClock,2000,'en-US','UTC','24'),/UTC$/);
console.log('PASS: clock preferences, storage denial, 12/24 hour display, Pacific daylight saving and cached formatter equivalence.');
const {stopSnapshot,stopEditBody}=require('./dashboard');
const saved=stopSnapshot({revision:7,weight_g:40,volume_ml:60,seconds:30});
assert.equal(stopEditBody(saved,'volume','65'),'7 volume 65');
for(const field of ['weight','volume','time'])for(const bad of ['0','-1','1.5','1e2',' 1','01','999',''])assert.throws(()=>stopEditBody(saved,field,bad));
for(const bad of [{...saved,revision:-1},{...saved,revision:4294967296},{...saved,seconds:121},{...saved,weight_g:'40'}])assert.throws(()=>stopSnapshot(bad));
assert.throws(()=>stopEditBody(saved,'__proto__','1'));console.log('PASS: bounded stop-target web values and revision encoding.');
// Overlay optimization must retain exactly the same bounds and separate trace segments.
for(let i=0;i<=768;i++){
 const a=Array.from({length:i},(_,j)=>({...sample[j%sample.length],elapsed_us:j*170000,gap_before:j%7===0}));
 const b=Array.from({length:Math.min(768,769-i)},(_,j)=>({...sample[j%sample.length],elapsed_us:j*210000,gap_before:j%11===0}));
 const both=overlayData(a,b),legacy=overlayData(a.concat(b));assert.equal(both.maxX,legacy.maxX);
 both.series.forEach((v,j)=>{assert.equal(v.min,legacy.series[j].min);assert.equal(v.max,legacy.series[j].max);assert.deepEqual(v.parts,graphSegments(a,v.key));assert.deepEqual(v.referenceParts,graphSegments(b,v.key));});
}
console.log('PASS: 769 overlay comparison cases; identical scales, independent segments, no redundant live/reference reconstruction.');

// Priority, receipt pacing, adaptive UI polling and failure backoff.
const {nextServiceDelay}=require('./dashboard');
assert.equal(nextServiceDelay({queued:true,failed:true,backoff:8000}),0);
assert.equal(nextServiceDelay({failed:true,backoff:4000,view:'settings'}),4000);
assert.equal(nextServiceDelay({view:'settings',path:'/api/v1/settings'}),100);
assert.equal(nextServiceDelay({view:'catalog',path:'/api/v1/selection/1'}),1000);
assert.equal(nextServiceDelay({view:'settings',path:'/api/v1/settings/receipt/1'}),1000);
assert.equal(nextServiceDelay({view:'calibration',busyCalibration:true}),250);
assert.equal(nextServiceDelay({view:'calibration',busyCalibration:false}),1000);
assert.equal(nextServiceDelay({view:'live',liveRunning:true}),200);
assert.equal(nextServiceDelay({view:'live',liveRunning:false}),250);
assert.equal(nextServiceDelay({view:'network',path:'/api/v1/wifi/scan'}),750);
console.log('PASS: next-slot user priority, receipt pacing, per-view polling and bounded error backoff.');

// Fast UI scheduling must respect the separate native service admission gates.
const {AdmissionPacer,admissionGroup}=require('./dashboard');
const pace=new AdmissionPacer(),convert={path:'/api/v1/community/convert',method:'POST'},preview={path:'/api/v1/community/preview',method:'POST'},upload={path:'/api/v1/draft/0',method:'PUT'},save={path:'/api/v1/draft-save/1/0',method:'POST'},clear={path:'/api/v1/draft/1',method:'DELETE'},select={path:'/api/v1/draft-select/1',method:'POST'},read={path:'/api/v1/draft/1'},other={path:'/api/v1/settings/1',method:'PUT'};
assert.equal(pace.delay(convert,0),0);pace.settled(convert,100);assert.equal(pace.delay(preview,100),1050);assert.equal(pace.delay(preview,1149.5),1);assert.equal(pace.delay(preview,1150),0);
assert.equal(pace.delay(upload,100),0);pace.settled(upload,200);for(const job of [save,clear,select])assert.equal(pace.delay(job,201),1049);
for(const job of [read,other]){assert.equal(admissionGroup(job),null);assert.equal(pace.delay(job,201),0);}
pace.settled(preview,1200);assert.equal(pace.delay(convert,1201),1049);assert.equal(pace.delay(save,1250),0);
console.log('PASS: shared community and RAM-draft admission intervals; unrelated requests remain unthrottled.');
