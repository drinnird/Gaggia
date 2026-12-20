'use strict';
const assert=require('assert');
const {deliveryMeasuredRun}=require('./dashboard');
const copy=x=>JSON.parse(JSON.stringify(x));
const boot='fedcba9876543210';
function sample(i){const start=1000000+i*200000, rate=i%2?120:100;return {header:{state:'complete',token:i+1,boot_id:boot,count:2,shot_id:String(i+1),initial_us:String(start),initial_activations:'10',edge_rate:rate,end_us:String(start+100000),reference_volume_required:true},windows:[0,1].map(j=>({count_us:String(start+(j+1)*50000),pressure_us:String(start+(j+1)*50000-1000),activations:String(12+2*j),edge_rate:rate,pressure_bar:2+i}))};}
let prior;for(let i=0;i<6;i++){const d=sample(i);prior=deliveryMeasuredRun(d.header,d.windows,1+i,true,prior);assert.strictEqual(prior.reference_start_us,d.header.initial_us);assert.strictEqual(prior.reference_end_us,d.header.end_us);}
for(const change of [d=>d.header.boot_id='0123456789abcdef',d=>d.header.token=1,d=>d.header.shot_id='1',d=>d.header.count=0,d=>d.windows[1].count_us='1',d=>d.windows[0].activations='100',d=>d.windows[0].pressure_us='0',d=>d.windows[0].edge_rate=50,d=>d.windows[0].pressure_bar=null,d=>d.header.end_us='1']){const first=sample(0),d=sample(1);const prev=deliveryMeasuredRun(first.header,first.windows,1,true);change(d);assert.throws(()=>deliveryMeasuredRun(d.header,d.windows,1,true,prev));}
const d=sample(0);for(const ml of [0,-1,NaN,Infinity])assert.throws(()=>deliveryMeasuredRun(d.header,d.windows,ml,true));assert.throws(()=>deliveryMeasuredRun(d.header,d.windows,1,false));
console.log('PASS: six-run browser wizard evidence validation, 10 invalid capture mutations, unmeasured reference rejection. Synthetic data only.');
