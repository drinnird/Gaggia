'use strict';
// Service-only measurement entry. No start, readiness, approval or save routes.
const wizardId=v=>typeof v==='string'&&/^[1-9][0-9]{0,19}$/.test(v)&&BigInt(v)<=18446744073709551615n;
function wizardMeasurement(session,ticket,unit,source,values){
  if(!wizardId(session)||!wizardId(ticket)||![0,1].includes(unit)||![0,1].includes(source)||values.length!==6||values.some(v=>typeof v!=='string'||v.length>63||!/^(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?$/.test(v)||!Number.isFinite(Number(v))))throw Error('Enter valid nonnegative measurements.');
  return '['+[JSON.stringify(session),JSON.stringify(ticket),unit,source,...values].join(',')+']';
}
// Validate complete replies before changing the editable ticket or showing a prediction.
function wizardSnapshot(d){
  if(!d||d.schema!==1||typeof d.available!=='boolean')throw Error('Invalid calibration reply');
  if(!d.available)return [];
  const integer=v=>Number.isSafeInteger(v)&&v>=0;
  const amount=v=>typeof v==='number'&&Number.isFinite(v)&&v>=0;
  if(!wizardId(d.session)||!wizardId(d.ticket)||!integer(d.state)||d.state>10||!integer(d.kind)||d.kind>2||!integer(d.index)||!integer(d.total)||d.index>d.total||!integer(d.revision)||typeof d.can_measure!=='boolean'||typeof d.review_accepted!=='boolean'||(d.can_measure&&d.state!==6)||!Array.isArray(d.verification)||d.verification.length>3)throw Error('Invalid calibration snapshot');
  const seen=new Set();return d.verification.map(v=>{
    if(!v||!wizardId(v.ticket)||seen.has(v.ticket)||!['legacy_ml','candidate_ml','legacy_g','candidate_g'].every(k=>amount(v[k]))||typeof v.accepted!=='boolean')throw Error('Invalid prediction');
    seen.add(v.ticket);const frozen='Run '+v.ticket+' · Frozen factory '+v.legacy_ml.toFixed(2)+' mL / '+v.legacy_g.toFixed(2)+' g · Comparison '+v.candidate_ml.toFixed(2)+' mL / '+v.candidate_g.toFixed(2)+' g';
    const measured=['actual_ml','actual_g','legacy_error_percent','candidate_error_percent','uncertainty_ml'];
    if(v.actual_ml===null){if(v.accepted||!measured.every(k=>v[k]===null))throw Error('Invalid unmeasured prediction');return frozen+' · awaiting measurement'}
    if(!measured.every(k=>amount(v[k]))||v.actual_ml<=0||v.actual_g<=0)throw Error('Invalid measured prediction');
    return frozen+' · measured '+v.actual_ml.toFixed(2)+' mL / '+v.actual_g.toFixed(2)+' g · factory error '+v.legacy_error_percent.toFixed(2)+'% · comparison error '+v.candidate_error_percent.toFixed(2)+'% · uncertainty ±'+v.uncertainty_ml.toFixed(2)+' mL · '+(v.accepted?'accepted':'not accepted');
  });
}
function sensorDiagnosticText(d){
  if(!d||d.schema!==1||d.calibration_applied!==false)throw Error('Invalid sensor response');
  function reading(v,label,unit,maxRaw,minCode,maxCode){
    if(v===null)return label+': unavailable';
    if(!v||!wizardId(v.sequence)||typeof v.timestamp_us!=='string'||!/^(0|[1-9][0-9]{0,19})$/.test(v.timestamp_us)||BigInt(v.timestamp_us)>18446744073709551615n||!Number.isInteger(v.raw)||v.raw<0||v.raw>maxRaw||!Number.isInteger(v.code)||v.code<minCode||v.code>maxCode||typeof v.value!=='number'||!Number.isFinite(v.value))throw Error('Invalid sensor sample');
    return label+': '+v.value.toFixed(3)+' '+unit+' | code '+v.code+' | sample '+v.sequence;
  }
  return reading(d.pressure,'Pressure','bar',65535,-2048,2047)+'\n'+reading(d.temperature,'Temperature','C',4294967295,-8192,8191)+'\nSnapshot; no correction applied';
}
function wizardPanel($,enqueue){
  const native=$('deliveryCapture')?.dataset.deliveryCapture==='enabled';
  let current=null,locked=false,submitted='';const ids=['wizardGross','wizardTare','wizardResolution','wizardTemp','wizardTempUncertainty','wizardInstrument'];
  const status=t=>$('wizardStatus').textContent=t;
  function render(){const ready=current&&current.can_measure&&submitted!==current.session+':'+current.ticket;$('wizardEntry').hidden=!ready;for(const el of $('wizardEntry').querySelectorAll('input,select,button'))el.disabled=locked||!ready}
  function clear(){current=null;submitted='';for(const id of ids)$(id).value='';$('wizardReports').replaceChildren();render();status(native?'Use the guided delivery calibration above.':'No locally authorized calibration session.')}
  function readJob(){if(native)return null;return {path:'/api/v1/calibration',expected:200,done:d=>{
    const reports=wizardSnapshot(d);
    if(!d.available){clear();return}
    const labels=['Idle','Waiting for local readiness','Running','Settling','Fitting','Freezing prediction','Waiting for measurement','Review','Preview complete','Cancelled','Failed'];
    if(!current||current.session!==d.session||current.ticket!==d.ticket)for(const id of ids)$(id).value='';
    current=d;$('wizardReports').replaceChildren();status(labels[d.state]+(d.total?' · stage '+String(Math.min(d.index+1,d.total))+' / '+String(d.total):'')+(d.review_accepted?' · verification accepted (not applied)':''));
    for(const report of reports){const p=document.createElement('p');p.textContent=report;$('wizardReports').append(p)}render();
  },fail:()=>{current=null;$('wizardReports').replaceChildren();render();status('Calibration status unavailable. Local controls remain authoritative.')}}}
  $('wizardEntry').addEventListener('submit',ev=>{ev.preventDefault();if(!current||!current.can_measure||locked)return;try{const key=current.session+':'+current.ticket;const body=wizardMeasurement(current.session,current.ticket,Number($('wizardUnit').value),Number($('wizardSource').value),ids.map(id=>$(id).value));enqueue({path:'/api/v1/calibration/measurement',method:'POST',write:true,body,expected:202,done:d=>{if(d.accepted!==true)throw Error('Measurement not confirmed');submitted=key;render();status('Measurement accepted by service; await local controller.')},fail:()=>{submitted=key;render();status('Outcome unconfirmed; inspect the next local snapshot. No automatic retry.')}})}catch(e){status(e.message)}});
  const sensorRead=$('sensorRead'),sensorReading=$('sensorReading');
  if(sensorRead&&sensorReading)sensorRead.onclick=()=>{sensorReading.textContent='';try{enqueue({path:'/api/v1/calibration/sensors',expected:200,done:d=>{sensorReading.textContent=sensorDiagnosticText(d)},fail:()=>{sensorReading.textContent='Sensor readings unavailable'},cancel:()=>{sensorReading.textContent=''}})}catch(e){sensorReading.textContent=e.message}};
  clear();return {clear:()=>{clear();if(sensorReading)sensorReading.textContent=''},readJob,refresh:()=>{current=null;render();if(sensorReading)sensorReading.textContent=''},setLock:v=>{locked=v;render();if(sensorRead)sensorRead.disabled=v}};
}
if(typeof module!=='undefined')module.exports={wizardMeasurement,wizardSnapshot,sensorDiagnosticText};
