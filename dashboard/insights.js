'use strict';
const heatStops=[[41,121,255],[0,206,209],[56,232,115],[255,174,50],[255,56,78]];
function heatRGB(value){
  const n=clamp(value,0,100)/25,i=Math.min(3,Math.floor(n));
  return heatStops[i].map((c,j)=>Math.round(c+(n-i)*(heatStops[i+1][j]-c)));
}
function heatColor(value,alpha=1){return 'rgba('+heatRGB(value).join(',')+','+alpha+')';}
function shortTime(ms,precise=false){
  if(!Number.isFinite(ms))return '—';
  const s=Math.max(ms,0)/1000;
  if(s<60)return (precise?s.toFixed(1):Math.floor(s))+'s';
  if(s<3600)return Math.floor(s/60)+'m '+Math.floor(s%60)+'s';
  return Math.floor(s/3600)+'h '+Math.floor(s/60%60)+'m';
}
let trainPending=false,ledPending=false,ledDirty=false;
function trainingBusy(){return ['preparing','recording','saving'].includes(state.training?.result);}
const resultMessages={
  accepted:'Example saved to this ESP32.',weak:'Too little movement. Try again closer to the path between the devices.',
  poor_signal:'Too few stable samples. Check your connection and try again.',cancelled:'Recording cancelled.',
  cleared:'Examples cleared.',save_error:'Save failed. The previous examples are still in use.'
};
function trainingBlock(){
  if(state.signatures?.busy||state.stealth?.active)return 'Finish the active Lab session before training.';
  if(!lastPacket)return 'Waiting for the ESP32 to connect.';
  if(!state.training)return 'Update your ESP32 firmware to use motion training.';
  if(state.training.mismatch)return 'The router or channel changed. Reconnect to the original link or clear the examples and retrain.';
  if(state.state==='calibrating')return 'Keep still while the room baseline is measured.';
  if(!validSignal()||state.unstable||!(state.quality>=60))return 'Training needs stable samples and a quality score of at least 60. Check Signal diagnostics in Settings.';
  return '';
}
function renderTraining(t,pattern,count){
  const block=trainingBlock(),busy=trainingBusy(),prep=t.result==='preparing',record=t.result==='recording';
  const target=t.target==='human'?'a walk':'object movement';
  let title=t.ready?'Ready to compare':'Ready to learn';
  let hint=t.ready?'Try the two actions separately. The sensor will compare new motion with your saved examples.':'Record three walks and three movements of the same object. Each recording lasts eight seconds.';
  let number=count+'/6',unit='examples',progress=count*100/6;
  if(prep){
    title='Get ready for '+target;hint='Stay still until recording begins.';
    number=Math.ceil(t.prepMs/1000);unit='seconds';progress=100-t.prepMs/30;
  }else if(record){
    title='Recording '+target;hint='Perform the action once now, then stay still.';
    number=Math.ceil((100-t.progress)*.08);unit='sec left';progress=t.progress;
  }else if(busy){title='Saving examples…';hint='Keep the board powered.';}
  else if(block){title='Training paused';hint=block;}
  else if(t.result==='accepted'){title='Example saved';}
  else if(t.result==='weak'||t.result==='poor_signal'||t.result==='save_error'){title='Example not saved';}
  const msg=block||resultMessages[t.result]||'';
  $('trainingNotice').hidden=!msg;
  write('trainingNotice',block?'Recording unavailable · '+(t.mismatch?'Network changed':state.state==='calibrating'?'Calibrating':!lastPacket?'Offline':'Check signal'):demo&&t.result==='accepted'?'Example saved in this demo.':msg);
  write('trainTitle',title);write('trainHint',hint);
  write('trainNumber',number);write('trainUnit',unit);
  $('trainingRing').style.setProperty('--progress',clamp(progress,0,100)+'%');
  write('trainQuality','Quality '+(lastPacket?state.quality??'—':'—')+'/100');
  write('trainBands',(validSignal()?state.activeBands??'—':'—')+' active bands');
  write('trainMatch',pattern);
  for(const key of ['human','object']){
    const n=t[key]||0;
    write(key+'Count',n+' / 6 saved');
    [...$(key+'Slots').children].forEach((el,i)=>el.classList.toggle('filled',i<n));
  }
  $('trainHuman').disabled=$('trainObject').disabled=!!block||busy||trainPending;
  $('resetExamples').disabled=!lastPacket||busy||trainPending||!(count||t.mismatch);
  $('cancelTraining').hidden=!(prep||record);
  $('cancelTraining').disabled=!lastPacket||trainPending;
}
function renderLed(){
  const l=state.led,available=!!l?.supported;
  $('ledForm').hidden=!available;$('ledLink').hidden=!available||!lastPacket;
  if(!available)return;
  const reading=lastPacket&&l.ok;
  const desc=!lastPacket?'Offline':!l.ok?'Driver error':({calibration:'Calibrating',no_signal:'No signal',test:'RGB test',off:'Off',heatmap:l.heat+' / 100',gesture:'Gesture',stealth:'Stealth'})[l.mode]||'—';
  document.documentElement.style.setProperty('--led-color',reading&&l.mode!=='off'?'rgb('+[l.red,l.green,l.blue].join(',')+')':'#687685');
  write('ledShort','LED '+(l.mode==='heatmap'&&reading?l.heat:desc));
  write('ledValue',desc);
  $('ledMark').hidden=!reading||l.mode!=='heatmap';
  $('ledMark').style.left=clamp(l.heat,0,100)+'%';
  if(!ledDirty&&!ledPending){$('ledBrightness').value=l.brightness;$('ledPin').value=l.pin;}
  const value=+$('ledBrightness').value;
  write('brightnessValue',value+'%');
  const disabled=!lastPacket||l.testing||ledPending;
  $('ledPin').disabled=$('ledBrightness').disabled=disabled;
  $('testLed').disabled=disabled||ledDirty;
  $('saveLed').disabled=disabled||!ledDirty;
}
function renderDiagnostics(){
  const s=state,valid=validSignal(),seen=!!lastPacket;
  write('bandCount',valid?(s.activeBands??'—')+' of 24 active':'—');
  [...$('liveBands').children].forEach((el,i)=>{
    const v=valid?s.bins[i]:0;
    el.style.height=Math.max(3,v)+'%';el.style.background=valid?heatColor(v):'#374452';
    el.title='Band '+(i+1)+' · '+(valid?v+'/100':'—');
  });
  const rows=[['Firmware',s.version],['Sample quality',s.quality!=null?s.quality+' / 100':null],
    ['Calibration samples',s.calibrationSamples],['Accepted packets',s.accepted],['Skipped packets',s.skipped],
    ['Room shift',valid&&s.sceneScore!=null?s.sceneScore+' / 100':null]];
  if(!$('signalData').children.length)for(const [key] of rows){
    const dt=document.createElement('dt');dt.textContent=key;
    $('signalData').append(dt,document.createElement('dd'));
  }
  rows.forEach(([,value],i)=>{$('signalData').children[i*2+1].textContent=seen?value??'—':'—';});
  write('signalTip',!seen?'Waiting for the ESP32.':s.state==='calibrating'?'Keep still for at least 12 seconds. Movement can extend calibration.':
    !valid||s.unstable||s.quality<60?'Keep the ESP32 and router still. Check the router responds to ping and place the board closer if samples are sparse.':
    'Quality reflects sample rate, packet gaps and calibration noise. The bars show changes across Wi-Fi frequencies.');
}
function renderInsights(){
  const s=state,t=s.training||{},st=s.stats||{},valid=validSignal(),busy=trainingBusy();
  const count=Math.min(3,t.human||0)+Math.min(3,t.object||0);
  const match=valid&&!busy&&!s.unstable&&!t.mismatch&&t.ready?({human:'Walking match',object:'Object match'})[t.match]:'';
  const pattern=!valid?'—':busy?'Training':s.unstable?'Signal weak':t.mismatch?'Link changed':!t.ready?'Needs training':match||(s.state==='motion'?'Unclassified':'No motion');
  write('patternName',pattern);
  write('patternHint',!valid?'Waiting for samples':busy?'View recording':s.unstable?'Check sample quality':t.mismatch?'Check saved examples':!t.ready?count+'/6 examples · Train':match?t.similarity+'/100 similarity':s.state==='motion'?'No clear match':'Monitoring patterns');
  const age=Number.isFinite(st.lastMotion)?Math.max(0,s.uptime-st.lastMotion):null;
  write('lastMovement',!lastPacket?'—':s.state==='motion'?'Now':age===null?'None yet':age<1000?'Just now':shortTime(age)+' ago');
  write('holdHint',!valid?'Waiting for samples':s.state==='motion'?shortTime(st.activeMs,true)+' in motion':s.presence&&age!==null?'Hold · '+Math.max(0,Math.ceil(s.hold-age/1000))+'s left':'Hold · '+s.hold+'s');
  write('sceneName',!valid?'—':s.sceneChanged?'Changed':s.state==='motion'?'In motion':s.sceneScore>=50?'Settling':'Stable');
  write('sceneHint',valid?(s.sceneScore??'—')+'/100 signal shift':s.state==='calibrating'?'Learning baseline':'Waiting for samples');
  const measured=!!lastPacket&&valid&&Number.isFinite(s.quality);
  const quality=measured?(s.unstable?'unstable':'stable'):'waiting';
  if($('sampleQuality').dataset.status!==quality)$('sampleQuality').dataset.status=quality;
  write('qualityName',measured?s.quality+' / 100':'—');
  write('qualityHint',measured?(s.unstable?'Unstable sampling':(s.activeBands??'—')+' of 24 bands active'):'Waiting for samples');
  renderLed();
  if(section==='settings')renderDiagnostics();
  if(section==='training')renderTraining(t,pattern,count);
  if(section==='events'){
    write('totalMotions',lastPacket?st.motions??'—':'—');write('totalChanges',lastPacket?st.changes??'—':'—');
    write('totalTime',lastPacket?shortTime(st.motionMs):'—');write('sessionTime',lastPacket?shortTime(s.uptime):'—');
  }
}
async function trainAction(action){
  if(trainPending)return;
  trainPending=true;renderInsights();
  try{
    if(demo){
      const t=preview.training;
      if(action==='reset')Object.assign(t,{human:0,object:0,result:'cleared'});
      else if(action==='cancel')t.result='cancelled';
      else Object.assign(t,{target:action,start:Date.now(),result:'preparing'});
      simTick();
    }else await send('train',{action});
  }catch{toast('Training command failed. Check the signal and try again.');}
  finally{trainPending=false;renderInsights();}
}
async function ledAction(test){
  if(ledPending)return;
  const config={brightness:+$('ledBrightness').value,pin:+$('ledPin').value};
  ledPending=true;renderLed();
  try{
    if(demo){
      if(test)preview.ledStart=Date.now();else Object.assign(preview.led,config);
      simTick();
    }else await send('led',test?{test:true}:config);
    if(!test){ledDirty=false;Object.assign(state.led,config);}
    toast((demo?'Demo · ':'')+(test?'Testing red, green and blue on GPIO '+config.pin:'LED settings saved'));
  }catch{toast('LED command failed. Check the connection and try again.');}
  finally{ledPending=false;renderLed();}
}
function initInsights(){
  if(inPortal)return;
  $('sceneInfo').onclick=()=>modal('Room baseline','The score measures how much the Wi-Fi signal differs from calibration. A sustained shift after movement stops can come from an open door, moved furniture or a person. A return toward the original signal clears the change.');
  $('trainHuman').onclick=()=>trainAction('human');
  $('trainObject').onclick=()=>trainAction('object');
  $('cancelTraining').onclick=()=>trainAction('cancel');
  $('resetExamples').onclick=()=>modal('Clear all examples?','This removes the walking and object examples from '+(demo?'this demo':'your ESP32')+'. Your Wi-Fi and sensitivity settings stay the same.','Clear examples',()=>trainAction('reset'));
  for(const key of ['human','object'])for(let i=0;i<6;i++)$(key+'Slots').append(document.createElement('b'));
  for(let i=0;i<24;i++)$('liveBands').append(document.createElement('i'));
  $('ledBrightness').oninput=$('ledPin').onchange=()=>{
    ledDirty=+$('ledBrightness').value!==state.led.brightness||+$('ledPin').value!==state.led.pin;renderLed();
  };
  $('ledForm').onsubmit=e=>{e.preventDefault();ledAction(false);};
  $('testLed').onclick=()=>ledAction(true);
}

// Isolated preview state. Live mode never calls this generator.
const preview={led:{brightness:25,pin:48},ledStart:-Infinity,training:{human:3,object:3,result:'idle'},
  stats:{motions:0,changes:0,motionMs:0,activeMs:0,lastMotion:null},prev:'',at:0};
function previewMetrics(s,now,phase){
  const p=preview,t=p.training,st=p.stats,u=s.uptime,moving=s.state==='motion',isCal=s.state==='calibrating';
  if(['preparing','recording'].includes(t.result)){
    const elapsed=now-t.start;
    t.prepMs=Math.max(0,3000-elapsed);t.progress=clamp(Math.round((elapsed-3000)/80),0,100);
    t.result=t.prepMs?'preparing':'recording';
    if(elapsed>=11000){t[t.target]=Math.min(6,t[t.target]+1);t.result='accepted';}
  }
  const ready=t.human>=3&&t.object>=3;
  const match=moving&&ready&&!['preparing','recording'].includes(t.result)?(phase<12?'human':phase<30?'object':'unknown'):'unknown';
  if(moving){
    if(p.prev!=='motion')st.motions++;
    const dt=p.prev==='motion'?Math.min(500,u-p.at):0;
    st.motionMs+=dt;st.activeMs+=dt;st.lastMotion=u;
    Object.assign(s.events[0],{duration:st.activeMs,match});
  }else st.activeMs=0;
  if(s.state==='changed'&&p.prev!=='changed')st.changes++;
  p.prev=s.state;p.at=u;
  const heat=Math.round([...s.bins].sort((a,b)=>b-a).slice(0,6).reduce((a,b)=>a+b,0)/6);
  const step=Math.floor((now-p.ledStart)/1500),testing=step<3;
  const [red,green,blue]=testing?[[255,0,0],[0,255,0],[0,0,255]][step]:isCal?[170,75,255]:heatRGB(heat);
  s.led={...p.led,testing,supported:true,ok:true,heat,red,green,blue,mode:testing?'test':!p.led.brightness?'off':isCal?'calibration':'heatmap'};
  s.training={...t,ready,match,similarity:match==='unknown'?0:84};
  return Object.assign(s,{stats:{...st},quality:Math.round(93+4*Math.sin(u/2900)),activeBands:s.bins.filter(n=>n>20).length,
    sceneChanged:s.state==='changed',sceneScore:s.state==='changed'?69:Math.round(s.activity*.56),version:'3.0.0 · Demo',
    accepted:Math.floor(u/50),skipped:Math.floor(u/730),calibrationSamples:Math.round(2.4*s.progress)});
}
