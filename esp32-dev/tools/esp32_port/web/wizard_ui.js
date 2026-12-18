'use strict';
// Service-only measurement entry. No start, readiness, approval or save routes.
const wizardId=v=>typeof v==='string'&&/^[1-9][0-9]{0,19}$/.test(v)&&BigInt(v)<=18446744073709551615n;
function wizardMeasurement(session,ticket,unit,source,values){
  if(!wizardId(session)||!wizardId(ticket)||![0,1].includes(unit)||![0,1].includes(source)||values.length!==6||values.some(v=>typeof v!=='string'||v.length>63||!/^(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?$/.test(v)||!Number.isFinite(Number(v))))throw Error('Enter valid nonnegative measurements.');
  return '['+[JSON.stringify(session),JSON.stringify(ticket),unit,source,...values].join(',')+']';
}
function wizardPanel($,enqueue){
  let current=null,locked=false,submitted='';const ids=['wizardGross','wizardTare','wizardResolution','wizardTemp','wizardTempUncertainty','wizardInstrument'];
  const status=t=>$('wizardStatus').textContent=t;
  function render(){const ready=current&&current.can_measure&&submitted!==current.session+':'+current.ticket;$('wizardEntry').hidden=!ready;for(const el of $('wizardEntry').querySelectorAll('input,select,button'))el.disabled=locked||!ready}
  function clear(){current=null;submitted='';for(const id of ids)$(id).value='';$('wizardReports').replaceChildren();render();status('No locally authorized calibration session.')}
  function readJob(){return {path:'/api/v1/calibration',expected:200,done:d=>{
    if(d.schema!==1||typeof d.available!=='boolean')throw Error('Invalid calibration reply');
    if(!d.available){clear();return}
    if(!wizardId(d.session)||!wizardId(d.ticket)||!Number.isInteger(d.state)||d.state<0||d.state>10||typeof d.can_measure!=='boolean'||!Array.isArray(d.verification)||d.verification.length>3)throw Error('Invalid calibration snapshot');
    const labels=['Idle','Waiting for local readiness','Running','Settling','Fitting','Freezing prediction','Waiting for measurement','Review','Preview complete','Cancelled','Failed'];
    if(!current||current.session!==d.session||current.ticket!==d.ticket)for(const id of ids)$(id).value='';
    current=d;$('wizardReports').replaceChildren();status(labels[d.state]+' · stage '+String(d.index)+' / '+String(d.total)+(d.review_accepted?' · verification accepted (not applied)':''));
    for(const v of d.verification){if(!wizardId(v.ticket)||!Number.isFinite(v.legacy_ml)||!Number.isFinite(v.candidate_ml)||!(v.actual_ml===null||Number.isFinite(v.actual_ml)))throw Error('Invalid prediction');const p=document.createElement('p');p.textContent='Run '+v.ticket+' · Frozen factory '+v.legacy_ml.toFixed(2)+' mL · Candidate '+v.candidate_ml.toFixed(2)+' mL'+(v.actual_ml===null?' · awaiting measurement':' · measured '+v.actual_ml.toFixed(2)+' mL · candidate error '+Number(v.candidate_error_percent).toFixed(2)+'%');$('wizardReports').append(p)}render();
  },fail:()=>{current=null;render();status('Calibration status unavailable. Local controls remain authoritative.')}}}
  $('wizardEntry').addEventListener('submit',ev=>{ev.preventDefault();if(!current||!current.can_measure||locked)return;try{const key=current.session+':'+current.ticket;const body=wizardMeasurement(current.session,current.ticket,Number($('wizardUnit').value),Number($('wizardSource').value),ids.map(id=>$(id).value));enqueue({path:'/api/v1/calibration/measurement',method:'POST',write:true,body,expected:202,done:d=>{if(d.accepted!==true)throw Error('Measurement not confirmed');submitted=key;render();status('Measurement accepted by service; await local controller.')},fail:()=>{submitted=key;render();status('Outcome unconfirmed; inspect the next local snapshot. No automatic retry.')}})}catch(e){status(e.message)}});
  clear();return {clear,readJob,refresh:()=>{current=null;render()},setLock:v=>{locked=v;render()}};
}
if(typeof module!=='undefined')module.exports={wizardMeasurement};
