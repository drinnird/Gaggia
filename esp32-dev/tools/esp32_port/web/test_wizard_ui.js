'use strict';
const assert=require('assert');const {wizardMeasurement,wizardSnapshot}=require('./wizard_ui');const v=['123.45','10','0.1','20','1','0.2'];
assert.deepStrictEqual(JSON.parse(wizardMeasurement('18446744073709551615','2',0,1,v)),['18446744073709551615','2',0,1,123.45,10,.1,20,1,.2]);
for(const id of ['0','01','18446744073709551616','-1','1e2',1])assert.throws(()=>wizardMeasurement(id,'2',0,1,v));
for(const invalid of ['NaN','Infinity','01','-1','1e999','1,2','0.','+1',''])assert.throws(()=>wizardMeasurement('1','2',0,1,[invalid,...v.slice(1)]));
assert.throws(()=>wizardMeasurement('1','2',2,1,v));console.log('Wizard browser exact ticket and bounded measurement serialization passed.');

const v0={ticket:'3',legacy_ml:123.5,candidate_ml:112.4,legacy_g:123.28,candidate_g:112.2,actual_ml:null,actual_g:null,legacy_error_percent:null,candidate_error_percent:null,uncertainty_ml:null,accepted:false};
const snapshot={schema:1,available:true,session:'1',ticket:'3',state:6,kind:2,index:2,total:3,revision:1,can_measure:true,review_accepted:false,verification:[v0]};
assert(wizardSnapshot(snapshot)[0].includes('awaiting measurement'));assert(wizardSnapshot(snapshot)[0].includes('123.28 g'));
const compared={...v0,actual_ml:111.8,actual_g:111.6,legacy_error_percent:10.47,candidate_error_percent:.54,uncertainty_ml:.2,accepted:true};
const report=wizardSnapshot({...snapshot,verification:[compared]})[0];assert(report.includes('factory error 10.47%')&&report.includes('comparison error 0.54%')&&report.includes('111.60 g')&&report.includes('uncertainty ±0.20 mL'));
for(const bad of [{...snapshot,state:2},{...snapshot,index:4},{...snapshot,verification:[v0,v0]},{...snapshot,verification:[{...v0,accepted:true}]},{...snapshot,verification:[{...compared,candidate_error_percent:null}]},{...snapshot,verification:[{...compared,actual_g:0}]},{...snapshot,verification:[{...v0,legacy_g:'123'}]}])assert.throws(()=>wizardSnapshot(bad));
assert.deepStrictEqual(wizardSnapshot({schema:1,available:false}),[]);console.log('Calibration snapshot, frozen g/mL, both errors, uncertainty, and seven malformed or inconsistent replies passed.');
const {sensorDiagnosticText}=require('./wizard_ui');
const sample={sequence:'1',timestamp_us:'1234',raw:2656,code:166,value:0};
const diagnostic={schema:1,calibration_applied:false,pressure:sample,temperature:null};
assert(sensorDiagnosticText(diagnostic).includes('Pressure: 0.000 bar'));
assert(sensorDiagnosticText(diagnostic).includes('Temperature: unavailable'));
for(const bad of [{...diagnostic,calibration_applied:true},{...diagnostic,pressure:{...sample,sequence:'0'}},{...diagnostic,pressure:{...sample,value:NaN}},{...diagnostic,pressure:{...sample,raw:65536}},{...diagnostic,pressure:{...sample,timestamp_us:'-1'}}])assert.throws(()=>sensorDiagnosticText(bad));
console.log('Sensor diagnostic presentation and malformed responses passed.');

assert(wizardSnapshot({...snapshot,expected_ml:30,flow_level:1,verification:[{...v0,target_ml:30}]})[0].includes('Target 30.0 mL'));
assert.throws(()=>wizardSnapshot({...snapshot,expected_ml:30,flow_level:3}));
assert.throws(()=>wizardSnapshot({...snapshot,verification:[{...v0,target_ml:-30}]}));

const improved={...compared,target_ml:30,previous_revision:2,recommended:false,actual_ml:29.0,actual_g:28.95,target_error_ml:1};
assert(wizardSnapshot({...snapshot,verification:[improved]})[0].includes('Improved — eligible to save'));
assert(wizardSnapshot({...snapshot,verification:[{...improved,recommended:true}]})[0].includes('Verification passed'));
assert(wizardSnapshot({...snapshot,verification:[{...improved,accepted:false}]})[0].includes('keep previous calibration'));
assert.throws(()=>wizardSnapshot({...snapshot,verification:[{...improved,target_error_ml:2}]}));
assert.throws(()=>wizardSnapshot({...snapshot,verification:[{...improved,accepted:false,recommended:true}]}));

const {wizardQuantity,wizardDispenseError,wizardReferenceDensity}=require("./wizard_ui.js");
assert(Math.abs(wizardReferenceDensity-.9982067)<1e-6);assert.equal(wizardQuantity(30,"0",3),"29.946 g");assert.equal(wizardQuantity(30,"1",3),"30.000 mL");assert(Math.abs(wizardDispenseError(30.05,30)-1/6)<1e-10);
