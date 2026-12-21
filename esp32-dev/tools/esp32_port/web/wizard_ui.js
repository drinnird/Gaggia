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
// Native runtime service. This is not the simulated legacy wizard. All fit
// decisions and verified storage receipts are supplied by the firmware.
function runtimeCalibrationPanel($,enqueue,schedule){
 const panel=$('runtimeCal');if(!panel||panel.dataset.runtimeCalibration!=='enabled')return null;
 const base='/api/v1/calibration/runtime',pump='/api/v1/calibration/delivery-capture',status=$('rcStatus'),legacy=document.querySelector('.nativeCalGrid');
 let snapshot=null,interval=null,locked=false,read=false,pumpRead=false,due=0;
 const controls=['rcPressure','rcTemperature','rcPump'],names={pressure:'Pressure sensor',temperature:'Thermocouple',pump:'Pump delivery'},states=['idle','references','queued','capturing','accepted','rejected','saving','saved','save_unconfirmed','save_failed','capture_failed'];
 function busy(){return locked||snapshot?.pending}
 function render(){
  const d=snapshot,active=!!d&&d.kind!=='none',isPump=d?.kind==='pump',finished=d?.state==='saved'||d?.state==='save_unconfirmed',count=d?.count||0,total=isPump?6:3,can=!!d&&d.enabled&&!busy()&&!finished,ready=can&&d.ready;
  panel.hidden=false;legacy.hidden=!!d?.enabled&&!!d?.pump;for(const item of legacy.querySelectorAll(':scope > details:not(:last-child)'))item.hidden=!!d;
  $('rcAvailability').textContent=!d?'Checking reviewed calibration policy…':d.enabled?'Reviewed calibration workflow · coefficients apply after restart':'Reviewed calibration policy required. Existing diagnostics and evidence export remain available.';
  for(let i=0;i<controls.length;i++){const k=['pressure','temperature','pump'][i],b=$(controls[i]);b.disabled=!ready||!d[k]||active;b.setAttribute('aria-pressed',String(d?.kind===k));}
  $('rcRefresh').disabled=locked;$('rcWizard').hidden=!active;if(!active)return;
  $('rcHeading').textContent=names[d.kind]+' · '+(finished?'Saved / restart required':count+' of '+total+' references');
  const stage=finished?3:d.pending&&d.state==='saving'?3:d.accepted||d.state==='rejected'?2:1;
  [...$('rcSteps').children].forEach((n,i)=>{n.classList.toggle('active',i===stage);n.classList.toggle('done',i<stage);if(i===stage)n.setAttribute('aria-current','step');else n.removeAttribute('aria-current')});
  $('rcInstruction').textContent=finished?'Stored result is not a live correction. Restart through the existing reviewed startup procedure; verify actual readings before operation.':d.state==='capture_failed'?'Capture failed or was interrupted. All three sensor references must be collected again.':d.pending?'Waiting for the controller-owned output-off window. Keep physical switches released.':d.state==='rejected'?'Firmware rejected the candidate. Cancel and repeat with qualified independent references.':d.accepted?'Review the independent verification result. Saving never changes a running controller.':isPump?'Use the reviewed independent water-measurement procedure. Start and stop brewing only with the physical controls. Fit runs 1–3; independent verification runs 4–6.':'Provide three ascending stable independent references. Endpoints define the fit; the middle point checks it. The controller withdraws output grants during each capture. '+(d.kind==='pressure'?'Use an independently calibrated pressure reference and qualified fixture.':'Use a qualified contact reference near the boiler sensor; surface gradients can affect readings. Install equipment only while cold and electrically isolated.')+'';
  $('rcSensorInput').hidden=isPump||count>=total||finished;$('rcRefLabel').textContent=d.kind==='pressure'?'Independent reference (bar)':'Independent contact reference (°C)';$('rcCapture').disabled=!ready||!$('rcConfirmReference').checked||!$('rcReference').value;
  $('rcPumpInput').hidden=!isPump||count>=total||finished;const recording=interval?.state==='recording',complete=interval?.state==='complete';$('rcPumpBegin').disabled=!can||recording||complete;$('rcPumpFinish').disabled=!can||!recording;$('rcPumpCancel').disabled=!can||(!recording&&!complete);$('rcPumpRead').disabled=locked;
  $('rcPumpMeasure').hidden=!complete||!isPump;$('rcAdd').disabled=!ready||!complete||!$('rcConfirmVolume').checked||!$('rcVolume').value;$('rcInterval').textContent=recording?'Recording · '+(Number(BigInt(interval.end_us)-BigInt(interval.initial_us))/1e6).toFixed(2)+' s · '+interval.count+' windows':complete?'Recorded '+interval.initial_us+'–'+interval.end_us+' µs. Release physical brew switch before adding the measurement.':interval?.state==='interrupted'?'Interrupted interval. Record again.':'Start a locally authorized brew before beginning the interval.';
  $('rcReferences').replaceChildren(...d.references.map((r,i)=>{const n=document.createElement('div');n.textContent=(isPump?'Run ':'Point ')+(i+1)+' · '+(isPump?(i<3?'Fit':'Verify'):i===1?'Verify':'Fit')+' · '+r.reference+' '+(isPump?'mL':d.kind==='pressure'?'bar':'°C')+(r.samples?' · '+r.samples+' samples':'');return n}));
  $('rcExport').hidden=!d.accepted;$('rcExport').disabled=locked;$('rcFit').hidden=count!==total||d.accepted||finished;$('rcFit').disabled=!ready;$('rcSave').hidden=!d.accepted||finished;$('rcSave').disabled=!ready||!$('rcApprove').checked;$('rcReviewConfirm').hidden=!d.accepted||finished;$('rcCancel').disabled=busy()||finished||interval?.state==='recording';
  const show=d.accepted||d.state==='rejected'||finished;$('rcResult').hidden=!show;$('rcResult').replaceChildren();if(show){const r=d.result,h=document.createElement('h4');h.textContent=d.state==='rejected'?'Candidate rejected':d.state==='save_unconfirmed'?'Storage outcome unconfirmed':d.state==='saved'?'Save confirmed':'Firmware validation passed';$('rcResult').append(h);if(d.accepted){const items=isPump?[['Baseline holdout RMSE',r.before+' mL'],['Candidate holdout RMSE',r.after+' mL']]:d.kind==='pressure'?[['Counts per bar',r.slope],['Zero code',r.zero]]:[['Temperature offset',r.offset+' °C']];for(const [label,value] of items){const n=document.createElement('p');n.textContent=label+' · '+value;$('rcResult').append(n)}if(Array.isArray(r.errors)){const n=document.createElement('small');n.textContent='Corrected reference errors: '+r.errors.map(v=>Number(v).toFixed(3)).join(' · ');if(Array.isArray(r.legacy_errors)){const old=document.createElement('p');old.textContent='Baseline reference errors: '+r.legacy_errors.map(v=>Number(v).toFixed(3)).join(' · ');$('rcResult').append(old)}$('rcResult').append(n)}}}
 }
 function accept(d){if(!d||!/^[0-9a-f]{16}$/.test(d.boot_id)||!Number.isInteger(d.revision)||d.revision<1||!['none','pressure','temperature','pump'].includes(d.kind)||!states.includes(d.state)||!Array.isArray(d.references)||!Number.isInteger(d.count)||d.count!==d.references.length||d.count>(d.kind==='pump'?6:3)||['enabled','pressure','temperature','pump','ready','pending','accepted'].some(k=>typeof d[k]!=='boolean')||d.applied!==false||!d.result||d.references.some(r=>!Number.isFinite(r.reference)))throw Error('Invalid calibration receipt');
  if(snapshot&&snapshot.boot_id!==d.boot_id){interval=null;$('rcApprove').checked=false;}
  if(!snapshot||snapshot.count!==d.count||snapshot.kind!==d.kind){$('rcReference').value='';$('rcConfirmReference').checked=false;$('rcVolume').value='';$('rcConfirmVolume').checked=false;}
  if(!d.accepted)$('rcApprove').checked=false;snapshot=d;read=d.pending;due=Date.now()+3000;status.textContent=d.state==='saved'?'Verified storage receipt. Restart required.':d.state==='save_unconfirmed'?'Save outcome unconfirmed. Restart and verify stored calibration.':d.state==='save_failed'?'Save failed before confirmation.':d.state==='rejected'?'Firmware rejected the fit (status '+d.result.status+').':'';render();}
 function fail(err){status.textContent='Request unavailable or rejected. Refresh to reconcile; no automatic write retry.';read=false;pumpRead=false;due=err?.status===404?Infinity:Date.now()+3000;render()}
 function send(action,arg=''){if(!snapshot)return;try{enqueue({path:base+'/'+action,method:'POST',write:true,contentType:'application/octet-stream',body:snapshot.boot_id+' '+snapshot.revision+(arg?' '+arg:''),expected:200,done:d=>{if(['start','cancel','add'].includes(action)){interval=null;pumpRead=false;}accept(d)},fail,cancel:fail})}catch(e){status.textContent=e.message}}
 function pumpAccept(d){if(!d||!['empty','recording','complete','interrupted'].includes(d.state)||!Number.isInteger(d.token)||d.boot_id!==snapshot?.boot_id)throw Error('Invalid interval receipt');interval=d;pumpRead=d.state==='recording';if(!pumpRead){if(snapshot)snapshot={...snapshot,ready:false};read=true;due=0}render()}
 function pumpSend(action){try{enqueue({path:pump+'/'+action,method:'POST',write:true,expected:200,done:pumpAccept,fail,cancel:fail})}catch(e){status.textContent=e.message}}
 for(let i=0;i<controls.length;i++)$(controls[i]).onclick=()=>send('start',['pressure','temperature','pump'][i]);
 $('rcCapture').onclick=()=>{if($('rcConfirmReference').checked&&Number.isFinite(Number($('rcReference').value)))send('point',$('rcReference').value)};
 $('rcPumpBegin').onclick=()=>pumpSend('start');$('rcPumpFinish').onclick=()=>pumpSend('finish');$('rcPumpCancel').onclick=()=>pumpSend('cancel');$('rcPumpRead').onclick=()=>{pumpRead=true;schedule(1000)};
 $('rcAdd').onclick=()=>{if(interval?.state==='complete'&&$('rcConfirmVolume').checked&&Number($('rcVolume').value)>0)send('add',interval.token+' '+$('rcVolume').value)};
 $('rcExport').onclick=()=>{if(!snapshot?.accepted)return;const doc={schema:1,source:document.querySelector('[data-shot-source=synthetic]')?'simulation':'native_runtime',review:snapshot},blob=new Blob([JSON.stringify(doc,null,2)],{type:'application/json'}),url=URL.createObjectURL(blob),a=document.createElement('a');a.href=url;a.download='gaggia-'+snapshot.kind+'-calibration-review.json';a.click();URL.revokeObjectURL(url)};$('rcFit').onclick=()=>send('fit');$('rcSave').onclick=()=>{if($('rcApprove').checked)send('save')};$('rcCancel').onclick=()=>{if(confirm('Discard unsaved calibration references?'))send('cancel')};$('rcRefresh').onclick=()=>{read=true;due=0;schedule(1000)};
 for(const id of ['rcConfirmReference','rcReference','rcConfirmVolume','rcVolume','rcApprove'])$(id).addEventListener('input',render);
 render();return {active:()=>!!snapshot?.enabled,refresh:()=>{read=true;due=0},readJob:()=>{if(pumpRead&&snapshot?.kind==='pump')return {path:pump,expected:200,done:pumpAccept,fail};if(read||(!snapshot&&Date.now()>=due)||(snapshot?.enabled&&Date.now()>=due))return {path:base,expected:200,done:accept,fail};return null},setLock:v=>{locked=v;render()},clear:()=>{snapshot=null;interval=null;read=false;pumpRead=false;due=0;panel.hidden=true;legacy.hidden=false},hasUnsaved:()=>!!snapshot&&snapshot.kind!=='none'&&!['saved','save_unconfirmed'].includes(snapshot.state)};
}
if(typeof module!=='undefined')module.exports={wizardMeasurement,wizardSnapshot,sensorDiagnosticText};
