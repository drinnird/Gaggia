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
