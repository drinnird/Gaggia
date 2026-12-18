'use strict';
const assert=require('assert');const {wizardMeasurement}=require('./wizard_ui');const v=['123.45','10','0.1','20','1','0.2'];
assert.deepStrictEqual(JSON.parse(wizardMeasurement('18446744073709551615','2',0,1,v)),['18446744073709551615','2',0,1,123.45,10,.1,20,1,.2]);
for(const id of ['0','01','18446744073709551616','-1','1e2',1])assert.throws(()=>wizardMeasurement(id,'2',0,1,v));
for(const invalid of ['NaN','Infinity','01','-1','1e999','1,2','0.','+1',''])assert.throws(()=>wizardMeasurement('1','2',0,1,[invalid,...v.slice(1)]));
assert.throws(()=>wizardMeasurement('1','2',2,1,v));console.log('Wizard browser exact ticket and bounded measurement serialization passed.');
