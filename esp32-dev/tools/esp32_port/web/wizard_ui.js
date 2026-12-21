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
  if(d.expected_ml!==undefined&&(!amount(d.expected_ml)||d.expected_ml<=0||!integer(d.flow_level)||d.flow_level>2))throw Error('Invalid guided volume');
  const seen=new Set();return d.verification.map(v=>{
    if(!v||!wizardId(v.ticket)||seen.has(v.ticket)||!['legacy_ml','candidate_ml','legacy_g','candidate_g'].every(k=>amount(v[k]))||typeof v.accepted!=='boolean')throw Error('Invalid prediction');
    seen.add(v.ticket);if(v.previous_revision!==undefined&&(!integer(v.previous_revision)||v.previous_revision<1||v.target_ml===undefined))throw Error('Invalid previous model');if(v.target_ml!==undefined&&(!amount(v.target_ml)||v.target_ml<=0))throw Error('Invalid target volume');const frozen=(v.target_ml!==undefined?'Target '+v.target_ml.toFixed(1)+' mL · ':'')+'Run '+v.ticket+' · '+(v.previous_revision!==undefined?'Previous model prediction ':'Frozen factory ')+v.legacy_ml.toFixed(2)+' mL / '+v.legacy_g.toFixed(2)+' g · Comparison '+v.candidate_ml.toFixed(2)+' mL / '+v.candidate_g.toFixed(2)+' g';
    const measured=['actual_ml','actual_g','legacy_error_percent','candidate_error_percent','uncertainty_ml'];
    if(v.actual_ml===null){if(v.accepted||!measured.every(k=>v[k]===null))throw Error('Invalid unmeasured prediction');return frozen+' · awaiting measurement'}
    if(!measured.every(k=>amount(v[k]))||v.actual_ml<=0||v.actual_g<=0)throw Error('Invalid measured prediction');
    if(v.target_ml!==undefined&&v.previous_revision!==undefined){
      if(!integer(v.previous_revision)||v.previous_revision<1||typeof v.recommended!=='boolean'||(v.recommended&&!v.accepted)||!amount(v.target_error_ml)||Math.abs(v.target_error_ml-Math.abs(v.actual_ml-v.target_ml))>0.001)throw Error('Invalid volume verification');
      return 'Target '+v.target_ml.toFixed(1)+' mL · Measured '+v.actual_ml.toFixed(2)+' mL / '+v.actual_g.toFixed(2)+' g · Previous model error '+v.legacy_error_percent.toFixed(2)+'% · New model error '+v.candidate_error_percent.toFixed(2)+'% · '+(v.accepted?(v.recommended?'Verification passed':'Improved — eligible to save'):'Not improved within allowed limits — keep previous calibration');
    }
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
    current=d;$('wizardReports').replaceChildren();status(labels[d.state]+(d.total?' · stage '+String(Math.min(d.index+1,d.total))+' / '+String(d.total):'')+(d.expected_ml!==undefined?' · '+['Low','Medium','High'][d.flow_level]+' flow · '+(d.kind===2?'Target ':'Expected ')+d.expected_ml.toFixed(1)+' mL':'')+(d.review_accepted?' · verification accepted; awaiting local approval':''));
    for(let i=0;i<reports.length;i++){
      const v=d.verification[i];
      if(v.previous_revision===undefined){const p=document.createElement('p');p.textContent=reports[i];$('wizardReports').append(p);continue}
      const card=document.createElement('article');card.className='calVerifyCard';
      const title=document.createElement('h4');title.textContent=d.verification.length===1?'Volume verification':'Volume verification '+(i+1);card.append(title);
      const metrics=document.createElement('div');metrics.className='calVerifyMetrics';
      function metric(name,value){const item=document.createElement('div'),label=document.createElement('small'),number=document.createElement('strong');label.textContent=name;number.textContent=value;item.append(label,number);metrics.append(item)}
      metric('Target',v.target_ml.toFixed(1)+' mL');metric('Measured',v.actual_ml===null?'—':v.actual_ml.toFixed(2)+' mL');
      if(v.actual_ml!==null){metric('Previous model error',v.legacy_error_percent.toFixed(2)+'%');metric('New model error',v.candidate_error_percent.toFixed(2)+'%');}
      card.append(metrics);const note=document.createElement('p');note.className='calVerifyOutcome';note.dataset.outcome=v.actual_ml===null?'waiting':v.accepted?'accepted':'rejected';note.textContent=v.actual_ml===null?'Measure the collected water to continue.':v.accepted?(v.recommended?'Verification passed':'Improved — eligible to save'):'Keep previous calibration';card.append(note);$('wizardReports').append(card);
    }render();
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

// Shared automated wizard; physical stages require local touchscreen confirmation.
function automatedCalibrationPanel($,enqueue){
 const panel=$('autoPumpWizard');if(!panel||!['simulation','operational'].includes(panel.dataset.automatedCalibration))return null;
 const simulation=panel.dataset.automatedCalibration==='simulation';
 const base='/api/v1/calibration/automated',quick=$('autoCalQuick'),advanced=$('autoCalAdvanced'),verify=$('autoCalVerify'),restore=$('autoCalRestore'),instruction=$('autoCalInstruction'),input=$('autoCalInput'),unit=$('autoCalUnit'),availability=$('calModeAvailability');
 let d=null,locked=false,key='',failure='';
 function render(){
   const active=!!d?.active,state=d?.state??0,ready=!!d?.ready,starting=!!d?.starting,saving=!!d?.saving,pending=!!d?.local_ready_pending,matching=d?.wizard?.session===d?.session&&d?.wizard?.ticket===d?.ticket,measure=active&&state===6&&matching&&d.wizard?.available&&d.wizard.can_measure,standalone=d?.total===2,save=active&&!standalone&&state===8&&matching&&d.wizard?.review_accepted;
   quick.disabled=advanced.disabled=verify.disabled=locked||active||starting||!ready;restore.disabled=verify.disabled||!d?.can_restore;panel.hidden=!active&&!starting&&(!d||d.outcome==='idle');
   availability.textContent=(simulation?'USB simulation · ':'')+(ready?(d.saved_revision>1?(simulation?'Saved test calibration':'Saved calibration'):'Factory calibration'):(active||starting?'Calibration in progress':simulation?'Waiting for idle or storage':'Unavailable — reviewed configuration, cool idle machine and released switches required'));
   $('autoCalHeading').textContent=active?(standalone?'Verify existing calibration':d.total===3?'Quick calibration':'Advanced calibration'):'Pump calibration';
   $('autoCalStage').textContent=active?'Stage '+Math.min(d.stage+1,d.total)+' of '+d.total:'';
   $('autoCalProgress').value=active?(d.stage+(state===2?d.stage_progress:state===6?1:0))/d.total:d?.outcome==='saved'?1:0;
   const text={1:d?.kind===0?(simulation?'Prepare the container, then prime the simulated pump.':'Fill reservoir, remove portafilter, place a safe container under the group and release both switches. Confirm on the touchscreen. Avoid hot water.'):(simulation?'Empty or tare the container before dispensing.':'Empty or tare the container; confirm readiness on the touchscreen.'),2:d?.kind===0?'Priming…':'Dispensing…',3:'Allowing water to settle…',4:'Calculating calibration…',5:'Preparing verification with the candidate…',6:measure?'Enter the collected water measurement.':'Preparing measurement…',7:'Reviewing verification…',8:standalone?'Verification complete. No calibration changes made.':'Verification accepted. Save the calibration or keep the previous one.',10:standalone?'Verification outside allowed limits. Consider recalibrating.':'Verification did not improve sufficiently. Keep the previous calibration.'};
   const outcome={restored:'Previous calibration restored.',verified:'Verification complete. Calibration unchanged.',verification_failed:'Verification outside allowed limits. Calibration unchanged.',saved:simulation?'Calibration saved. The next simulated calibration uses this model.':'Calibration saved and applied.',cancelled:'Calibration cancelled. Previous model retained.',failed:'Calibration failed. Previous model retained.',save_failed:'Save could not be confirmed. Previous model retained or recovery required.'};
   instruction.textContent=failure||(starting?'Preparing maintenance mode…':saving?'Saving and applying calibration…':pending?'Confirm readiness at the machine touchscreen.':active?text[state]||'Working…':outcome[d?.outcome]||'');
   $('autoCalTarget').hidden=!active||!d.expected_ml||state>=7;
   $('autoCalRate').textContent=active?['Low','Medium','High'][d.flow_level]+' flow · '+(d.kind===2?'Verification target':'Expected volume'):'';
   $('autoCalAmount').textContent=active&&d.expected_ml?d.expected_ml.toFixed(1)+' mL':'';
   $('autoCalMeasure').hidden=!measure;
   $('autoCalFixture').textContent=simulation&&measure?'Simulated collected water: '+(unit.value==='0'?d.fixture_g.toFixed(2)+' g':d.fixture_ml.toFixed(2)+' mL'):'';
   $('autoCalFill').hidden=!simulation;$('autoCalPhysical').hidden=simulation||!measure;
   $('autoCalReady').hidden=!active||state!==1||pending||saving;$('autoCalReady').textContent=d?.kind===0?'Prime pump':d?.kind===2?'Verify volume':'Dispense water';
   $('autoCalSubmit').hidden=!measure;$('autoCalSave').hidden=!save||saving;$('autoCalCancel').hidden=(!active&&!starting)||saving;$('autoCalCancel').textContent=state===8||state===10?(standalone?'Done':'Keep previous calibration'):'Cancel calibration';
   for(const id of ['autoCalReady','autoCalSubmit','autoCalSave','autoCalCancel','autoCalFill','autoCalUnit','autoCalInput'])$(id).disabled=locked;
 }
 function accept(v){
   if(!v||v.simulation!==simulation||typeof v.ready!=='boolean'||typeof v.active!=='boolean'||!Number.isInteger(v.saved_revision)||v.saved_revision<1||!['idle','starting','active','saved','cancelled','failed','save_failed','restored','verified','verification_failed'].includes(v.outcome)||!Number.isInteger(v.generation)||v.generation<0||typeof v.can_restore!=='boolean'||![v.fixture_ml,v.fixture_g,v.stage_progress,v.expected_ml].every(n=>Number.isFinite(n)&&n>=0)||v.stage_progress>1||!Number.isInteger(v.state)||v.state<0||v.state>10||!Number.isInteger(v.stage)||!Number.isInteger(v.total)||(v.active&&(!wizardId(v.session)||!wizardId(v.ticket)||![2,3,13].includes(v.total)||v.stage>=v.total||![0,1,2].includes(v.flow_level)||![0,1,2].includes(v.kind))))throw Error('Invalid calibration status');
   const reports=wizardSnapshot(v.wizard);const next=v.session+':'+v.ticket;if(next!==key){input.value='';$('autoCalMeasuredConfirm').checked=false;key=next;}d=v;failure='';
   const box=$('autoCalReports');box.replaceChildren();for(let i=0;i<reports.length;i++){
     const r=v.wizard.verification[i],card=document.createElement('article');card.className='calVerifyCard';const h=document.createElement('h4');h.textContent='Verification '+(i+1);card.append(h);const metrics=document.createElement('div');metrics.className='calVerifyMetrics';
     for(const [label,value] of [['Target',r.target_ml.toFixed(1)+' mL'],['Measured',r.actual_ml===null?'—':r.actual_ml.toFixed(2)+' mL'],...(v.total===2?[['Saved model error',r.actual_ml===null?'—':r.candidate_error_percent.toFixed(2)+'%'],['Dispense error',r.actual_ml===null?'—':(100*Math.abs(r.actual_ml-r.target_ml)/r.target_ml).toFixed(2)+'%']]:[['Previous model error',r.actual_ml===null?'—':r.legacy_error_percent.toFixed(2)+'%'],['New model error',r.actual_ml===null?'—':r.candidate_error_percent.toFixed(2)+'%']])]){const item=document.createElement('div'),small=document.createElement('small'),strong=document.createElement('strong');small.textContent=label;strong.textContent=value;item.append(small,strong);metrics.append(item)}card.append(metrics);const p=document.createElement('p');p.className='calVerifyOutcome';p.textContent=r.actual_ml===null?'Awaiting measurement':r.accepted?(r.recommended?'Verification passed':v.total===2?'Within allowed limits':'Improved — eligible to save'):'Outside allowed limits';card.append(p);box.append(card);
   }render();
 }
 function fail(){failure='Action not confirmed. Refreshing calibration status.';render();}
 function send(action,body,type='application/octet-stream'){if(locked)return;try{enqueue({path:base+'/'+action,method:'POST',write:true,body,contentType:type,expected:200,done:accept,fail,cancel:fail})}catch(e){failure=e.message;render()}}
 quick.onclick=()=>send('start','quick');advanced.onclick=()=>send('start','advanced');verify.onclick=()=>send('start','verify');restore.onclick=()=>{if(d?.can_restore&&!restore.disabled&&window.confirm('Restore the previous pump calibration?'))send('restore',String(d.generation))};
 const token=()=>d.session+' '+d.ticket;
 $('autoCalReady').onclick=()=>send('ready',token());$('autoCalSave').onclick=()=>send('save',token());$('autoCalCancel').onclick=()=>send('cancel',token());
 unit.onchange=()=>{input.value='';render()};$('autoCalFill').onclick=()=>{if(d?.active)input.value=(unit.value==='0'?d.fixture_g:d.fixture_ml).toFixed(3)};
 $('autoCalSubmit').onclick=()=>{try{if(!d?.wizard?.can_measure||!(Number(input.value)>0))throw Error('Enter a positive measurement.');if(!simulation&&!$('autoCalMeasuredConfirm').checked)throw Error('Confirm the independent measurement and tared container.');const values=simulation?[input.value,'0','0.01','20','0.1','0.001']:[input.value,'0',...['autoCalResolution','autoCalTemp','autoCalTempError','autoCalInstrumentError'].map(id=>$(id).value)];send('measurement',wizardMeasurement(d.session,d.ticket,Number(unit.value),0,values),'application/json')}catch(e){failure=e.message;render()}};
 render();return {active:()=>simulation||!!(d?.active||d?.starting||d?.saving),readJob:()=>({path:base,expected:200,done:accept,fail}),setLock:v=>{locked=v;render()},clear:()=>{d=null;key='';input.value='';failure='';$('autoCalReports').replaceChildren();render()}};
}
