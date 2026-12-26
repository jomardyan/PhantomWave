'use strict';
const $ = id => document.getElementById(id);
const paths = {
  home:'M3 10 12 3l9 7v10H15v-7H9v7H3z',
  plus:'M12 5v14M5 12h14',
  leaf:'M4 17C0 7 11 6 20 3c0 11-2 18-13 16M3 22 15 10',
  power:'M12 2v10M6 5a9 9 0 1 0 12 0',
  drop:'M12 2C10 6 5 10 5 15a7 7 0 0 0 14 0c0-5-5-9-7-13M9 15q0 2 2 3',
  pause:'M8 5v14m8-14v14',
  play:'M7 4v16l13-8z',
  memory:'M3 5h18v12H3zM6 17v3m4-3v3m4-3v3m4-3v3M7 9v4m5-4v4m5-4v4',
  thermo:'M9 14V5a3 3 0 0 1 6 0v9a5 5 0 1 1-6 0ZM12 10v7m6-11h2m-2 4h2',
  drive:'M3 13 6 4h12l3 9v6H3zM3 13h18M6 16h1m3 0h1',
  book:'M12 6C9 4 5 4 2 5v14c3-1 7-1 10 1 3-2 7-2 10-1V5c-3-1-7-1-10 1v14',
  search:'M18 10.5a7.5 7.5 0 1 1-15 0 7.5 7.5 0 0 1 15 0Zm-2 5.5 5 5',
  info:'M22 12a10 10 0 1 1-20 0 10 10 0 0 1 20 0M12 11v5m0-9v.4',
  lab:'M9 3h6m-5 0v7L4 19a1.5 1.5 0 0 0 1.3 2h13.4a1.5 1.5 0 0 0 1.3-2l-6-9V3M8 14h8m-5 3h.1',
  learn:'M3 9 12 4l9 5-9 5zM6 11v6q6 5 12 0v-6m3-2v7',
  person:'M16 7a4 4 0 1 1-8 0 4 4 0 1 1 8 0M4 21v-2a6 6 0 0 1 6-5h4a6 6 0 0 1 6 5v2',
  record:'M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M16 12a4 4 0 1 1-8 0 4 4 0 1 1 8 0',
  sun:'M17 12a5 5 0 1 1-10 0 5 5 0 1 1 10 0M12 1v2m0 18v2M1 12h2m18 0h2M4 4l1.5 1.5m13 13L20 20M4 20l1.5-1.5m13-13L20 4',
  refresh:'M3 11a9 9 0 0 1 16-5l2 3M21 3v6h-6M21 13a9 9 0 0 1-16 5l-2-3M3 21v-6h6',
  grid:'M3 3h7v7H3z M14 3h7v7h-7z M3 14h7v7H3z M14 14h7v7h-7z',
  list:'M9 5h12M9 12h12M9 19h12M3 5h1M3 12h1M3 19h1',
  tune:'M3 6h3m4 0h11M3 18h3m4 0h11M3 12h11m4 0h3 M10 6a2 2 0 1 1-4 0 2 2 0 1 1 4 0 M18 12a2 2 0 1 1-4 0 2 2 0 1 1 4 0 M10 18a2 2 0 1 1-4 0 2 2 0 1 1 4 0',
  help:'M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M9 9a3 3 0 1 1 4.5 2.6C12 12.5 12 13 12 14m0 3h.01',
  edit:'m4 15-1 6 6-1L21 8a2 2 0 0 0 0-3l-2-2a2 2 0 0 0-3 0ZM14 5l5 5',
  chip:'M5 5h14v14H5zM9 9h6v6H9zM9 2v3m6-3v3M9 19v3m6-3v3M2 9h3m-3 6h3M19 9h3m-3 6h3',
  plug:'m14 7 4-4m-1 7 4-4m-11 0 8 8m-7-7-5 5a4 4 0 0 0 6 6l5-5M7 17l-5 5',
  target:'M20 12a8 8 0 1 1-16 0 8 8 0 1 1 16 0M12 1v6m0 10v6M1 12h6m10 0h6M13 12a1 1 0 1 1-2 0 1 1 0 1 1 2 0',
  radar:'M22 12A10 10 0 1 1 12 2M17 12a5 5 0 1 1-5-5M12 12l8-8M12 12h.01',
  heat:'M3 3h4v4H3z M10 3h4v4h-4z M17 3h4v4h-4z M3 10h4v4H3z M10 10h4v4h-4z M17 10h4v4h-4z M3 17h4v4H3z M10 17h4v4h-4z M17 17h4v4h-4z',
  map:'m2 6 7-3 6 3 7-3v15l-7 3-6-3-7 3ZM9 3v15m6-12v15',
  wave:'M2 12h4l3-9 5 18 3-9h5',pulse:'M3 10v4m4-8v12m5-15v18m5-15v12m4-8v4',
  wifi:'M2 8a15 15 0 0 1 20 0M5 12a10 10 0 0 1 14 0m-11 4a6 6 0 0 1 8 0m-4 4h.01',
  history:'M3 11a9 9 0 1 1 2 7M3 5v6h6M12 7v5l3 2',
  arrow:'M3 12h17M14 5l7 7-7 7',
  download:'M12 3v12m-5-5 5 5 5-5M4 16v5h16v-5',
  shield:'m12 2 8 3v6q0 7-8 11-8-4-8-11V5z M8 12l3 3 5-6',
  close:'m6 6 12 12M6 18 18 6',check:'m4 13 5 5L20 6',
  idle:'M3 12h18',changed:'m12 2 9 5v10l-9 5-9-5V7z M3 7l9 5 9-5m-9 5v10',
  lost:'m3 3 18 18M2 8a13 13 0 0 1 4-2m4-1a15 15 0 0 1 12 3M5 12a10 10 0 0 1 5-2m5 .4a10 10 0 0 1 4 1.6m-11 4a6 6 0 0 1 8 0m-4 4h.01'
};
function icon(key,attr='') {
  return '<svg class="ico" '+attr+' viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="'+paths[key]+'"/></svg>';
}
for (const el of document.querySelectorAll('[data-icon]')) el.outerHTML=icon(el.dataset.icon,el.id?'id="'+el.id+'"':'');
for (const el of document.querySelectorAll('[data-symbol]')) el.innerHTML=icon(el.dataset.symbol,'x="-10" y="-10" width="20" height="20" color="var(--on-accent)"');
const clamp=(v,min,max)=>Math.max(min,Math.min(max,v));
const inPortal=document.body.classList.contains('provisioning');
const demo=!inPortal&&(location.protocol==='file:' || new URLSearchParams(location.search).get('demo')==='1');
// CSS references stay live in the DOM. Canvas needs the actual hex values.
const green='var(--green)',blue='var(--cool)',purple='var(--purple)',amber='var(--amber)';
const palette = new Map();
function themeColor(name){
  if (!palette.has(name)) {
    const css = getComputedStyle(document.documentElement);
    palette.set(name, css.getPropertyValue('--'+name).trim());
  }
  return palette.get(name);
}
let bandColors;
window.addEventListener('radarappearance', () => {palette.clear();bandColors=null;});
// Precompute the 101 colors once per palette instead of interpolating thousands
// of cells on each sample. The hardware LED keeps its own thermal scale.
function lightBands(){
  if(!bandColors){
    const stops=[0,25,50,75,100].map(n=>parseInt(themeColor('band'+n).slice(1),16));
    bandColors=Array.from({length:101},(_,v)=>{
      const i=Math.min(3,Math.floor(v/25)),f=v/25-i;
      const rgb=[16,8,0].map(shift=>Math.round(((stops[i]>>shift)&255)*(1-f)+((stops[i+1]>>shift)&255)*f));
      return 'rgb('+rgb.join(',')+')';
    });
  }
  return bandColors;
}
const labels={
  recovered:['Signal restored','wifi',green],restored:['Baseline restored','refresh',blue],
  motion:['Motion detected','wave',green], idle:['Motion stopped','idle',blue],
  changed:['Scene changed','changed',amber], calibrated:['Calibration complete','check',green],
  calibrating:['Calibrating','target',purple],no_signal:['No CSI signal','lost',amber],
  offline:['Device offline','lost',amber],connecting:['Connecting','radar',blue]
};
let state={state:'connecting',activity:0,threshold:38,sensitivity:65,hold:30,pps:0,uptime:0,bins:Array(24).fill(0),events:[]};
let view='radar',range=60,historyData=[],events=[],page=0,section,room='Living room',lastPacket=0,dirty=false;
let cursor=null, ws,loading=false,wsAttempt=0,toastTimer,deviceBoot=0,modalAction;
const storageKey='lolisoft-radar:'+ (demo?'demo':'sensor')+':';
function read(key,fallback){try{return JSON.parse(localStorage.getItem(storageKey+key))??fallback;}catch{return fallback;}}
function storeLocal(key,value){try{localStorage.setItem(storageKey+key,JSON.stringify(value));}catch{}}
function write(id,v){if($(id).textContent!==String(v))$(id).textContent=v;}
function toast(msg){clearTimeout(toastTimer);write('toast',msg);$('toast').hidden=false;toastTimer=setTimeout(()=>$('toast').hidden=true,3600);}
function clock(t){return new Date(t).toLocaleTimeString('en-GB',{hour12:false});}
function day(t){return new Date(t).toLocaleDateString('en-GB',{day:'numeric',month:'short'});}
function duration(t){return Math.floor(t/3600)+'h '+Math.floor(t/60%60)+'m '+Math.floor(t%60)+'s';}
function navigate(){
  $('toast').hidden=true;
  const route=location.hash.slice(1).split('/')[0];
  const pages=['overview','lab','events','training','sensors','system','settings','wifi'];
  section=inPortal?'portal':pages.includes(route)?route:'overview';
  for (const id of [...pages,'portal']) $(id).hidden=section!==id;
  for(const a of document.querySelectorAll('nav a')) {
    if(a.hash==='#'+section)a.setAttribute('aria-current','page');else a.removeAttribute('aria-current');
  }
  window.scrollTo(0,0);
  RadarHome.route();
  if(section==='settings'){if(!dirty)fillSettings(state.sensitivity,state.hold);info();}
  if(section==='events') renderEvents();
  if(!inPortal)RadarLab.route(section);
  if(!inPortal)SystemView.route(section);
  if(!inPortal)SensorView.route(section);
  RadarHelp.sync();
  if(!inPortal)renderInsights();
  syncAnimation();
  drawCharts();
}
function selectGroup(id,key,value){
  for(const b of $(id).children) b.setAttribute('aria-pressed',String(b.dataset[key]===String(value)));
}
function changeView(name){
  view=name;
  selectedBand=heatPointer=null;
  $('bandReadout').hidden=true;
  for(const id of ['radar','heat','map'])$(id).hidden=name!==id;
  write('fieldTitle',{radar:'Motion radar',heat:'Activity heatmap',map:'Room layout'}[view]);
  selectGroup('views','view',name);syncAnimation();drawCharts();
}
$('views').onclick=e=>{const b=e.target.closest('button');if(b) changeView(b.dataset.view);};
$('ranges').onclick=e=>{const b=e.target.closest('button');if(b){range=+b.dataset.range;selectGroup('ranges','range',range);clearCursor();}};
window.addEventListener('hashchange',navigate);
function modal(title,html,button='Got it',action=null){
  write('modalTitle',title);$('content').innerHTML=html;write('confirm',button);$('cancel').hidden=!action;
  modalAction=action;$('modal').showModal();
}
$('dismiss').onclick=$('cancel').onclick=()=>$('modal').close();
$('confirm').onclick=()=>{if(!modalAction || modalAction()!==false)$('modal').close();};
$('modal').addEventListener('keydown',e=>{if(e.key==='Enter'&&e.target.tagName==='INPUT')$('confirm').click();});
$('modal').onclick=e=>{if(e.target===$('modal')){const r=$('modal').getBoundingClientRect();if(e.clientX<r.left||e.clientX>r.right||e.clientY<r.top||e.clientY>r.bottom)$('modal').close();}};
$('editRoom').onclick=()=>{
  modal('Rename room','<p>Choose a name for this room in this browser.</p><input id="roomName" aria-label="Room name" maxlength="28" required>','Save name',()=>{
    const s=$('roomName').value.trim();if(!s){$('roomName').focus();return false;}
    storeLocal('room',room=s);write('room',room);renderEvents();
  });$('roomName').value=room;$('roomName').select();
};
function connection(){
  if(!demo){
    modal('Device connection','<p>Open the dashboard on the same local network using <strong>http://radar.local/</strong> or the IP address shown by the USB setup tool.</p><p>To change networks, open the Wi-Fi menu or hold <strong>BOOT</strong> for 4 seconds while the ESP32 is running.</p>','Wi-Fi setup',()=>{location.hash='wifi';});
    return;
  }
  modal('Connect your ESP32','<p>This preview uses simulated data. Your live dashboard runs on the ESP32.</p><ol><li>Install WiFi Radar on the board.</li><li>Join the open <strong>Lolisoft Radar-XXXX</strong> network. If setup doesn’t open, visit <strong>http://192.168.4.1/</strong>.</li><li>Choose your 2.4 GHz network. Rejoin it on this device to open the live dashboard.</li></ol><p>Already connected? Try <strong>http://radar.local/</strong> on the same network.</p>','Open radar.local',()=>{location.href='http://radar.local/';});
}
$('setup').onclick=()=>location.hash='wifi';
$('linkStatus').onclick=connection;
$('connect').onclick=()=>{if(demo)connection();else location.hash='settings';};
function fillSettings(s,h){$('sense').value=s;$('hold').value=h;showInputs();}
function showInputs(){write('senseValue',$('sense').value+' / 100');write('holdValue',$('hold').value+' seconds');}
$('sense').oninput=$('hold').oninput=()=>{dirty=true;showInputs();};
$('defaults').onclick=()=>{dirty=true;fillSettings(65,30);};
async function send(path,body){
  const res=await request('/api/'+path,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
  if(!res.ok)throw Error('Request rejected');
  return res;
}
$('settingsForm').onsubmit=async e=>{
  e.preventDefault();$('save').disabled=true;
  const cfg={sensitivity:+$('sense').value,hold:+$('hold').value};
  try{
    if(!demo)await send('settings',cfg);
    else storeLocal('config',cfg);
    Object.assign(state,cfg);dirty=false;toast(demo?'Demo settings saved in this browser.':'Settings saved on the ESP32.');
  }catch{toast('Unable to save. Check the device connection and try again.');}
  finally{$('save').disabled=false;}
};
$('calibrate').onclick=()=>modal(demo?'Simulate calibration':'Calibrate the room',
  '<p>Keep the room empty and the ESP32 and router still for at least <strong>12 seconds</strong>. The sensor will learn a new baseline.</p><p>Motion alerts pause during calibration.'+(demo?' This only changes the demo.':'')+'</p>','Start calibration',async()=>{
    try{if(demo){simCalibration=Date.now();simTick();}else await send('calibrate',{});toast('Calibration started. Keep the room still.');}
    catch{toast('Calibration could not start. Check the device connection.');}
  });
function filtered(){
  const f=$('filter').value;
  return events.filter(e=>f==='all'||e.type===f||(f==='system'&&!['motion','idle','changed','restored'].includes(e.type))||
    (['human','object'].includes(f)&&e.type==='motion'&&e.match===f));
}
function eventHtml(e,expanded){
  const [name,ic,color]=labels[e.type];
  const isMotion=['motion','idle'].includes(e.type);
  const level=isMotion||['changed','restored'].includes(e.type)?'<b style="--peak:'+e.peak+'%"></b>'+e.peak+' / 100':'—';
  const detail=[isMotion&&e.match==='human'?'Walking match':isMotion&&e.match==='object'?'Object match':'',
    e.duration>0?shortTime(e.duration,true):'',e.interrupted?'Interrupted':''].filter(Boolean).join(' · ');
  return '<div class="event" style="--accent:'+color+'"><div class="eventType"><span class="eventIcon">'+icon(ic)+'</span><div>'+name+(detail?'<small>'+detail+'</small>':'')+'</div></div><span class="where"></span><span class="level">'+level+'</span><time>'+(expanded?day(e.time)+' · ':'')+clock(e.time)+'</time></div>';
}
function renderEvents(){
  const rows=filtered(),pages=Math.max(1,Math.ceil(rows.length/12));page=Math.min(page,pages-1);
  $('eventCount').hidden=!events.length;
  write('eventCount',events.length);
  function show(id,list,full){
    $(id).innerHTML=list.length?list.map(e=>eventHtml(e,full)).join(''):'<div class="empty">No events to show yet.</div>';
    for(const node of $(id).querySelectorAll('.where'))node.textContent=room;
  }
  show('latest',events.slice(0,4),false);
  show('eventRows',rows.slice(page*12,page*12+12),true);
  write('pageCount',(page+1)+' of '+pages);
  $('prev').disabled=!page;$('next').disabled=page===pages-1;$('pager').hidden=pages===1;
  $('export').disabled=!rows.length;
  write('logInfo',rows.length+' '+(demo?'simulated ':'')+(rows.length===1?'event':'events')+' · Totals since the last restart');
}
$('prev').onclick=()=>{page--;renderEvents();};$('next').onclick=()=>{page++;renderEvents();};
$('filter').onchange=()=>{page=0;renderEvents();};
$('export').onclick=()=>{
  const header='time_utc,event,peak_score,duration_ms,pattern_match,interrupted,source\r\n';
  const lines=filtered().map(e=>[new Date(e.time).toISOString(),e.type,e.peak,Number(e.duration)||0,
    ['human','object'].includes(e.match)?e.match:'unknown',!!e.interrupted,demo?'simulated':'esp32'].join(',')).join('\r\n');
  const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([header,lines],{type:'text/csv'}));
  a.download='radar-'+(demo?'demo-':'')+new Date().toISOString().slice(0,10)+'.csv';a.click();setTimeout(()=>URL.revokeObjectURL(a.href),2000);
};
function knownEvent(e){return e && Object.hasOwn(labels,e.type) && Number.isFinite(e.peak) && e.peak>=0 && e.peak<=100;}
let lastLogSave=0;
function addEvents(list,boot){
  let changed=false;
  for(const e of list){
    if(!knownEvent(e)||!Number.isFinite(e.at))continue;
    const time=boot+e.at;
    const key=e.id!=null&&state.session!=null?state.session+'-'+e.id:null;
    const prev=events.find(v=>key?v.key===key:v.at===e.at&&v.type===e.type&&Math.abs(v.time-time)<5000);
    const evt={key,time,at:e.at,type:e.type,peak:e.peak,match:e.match||'unknown',duration:e.duration||0,interrupted:!!e.interrupted,
      dna:Array.isArray(e.dna)&&e.dna.length===24?e.dna.slice():null,pulses:e.pulses||0,link:state.linkId};
    if(prev){
      if(prev.peak!==evt.peak||prev.match!==evt.match||prev.duration!==evt.duration||prev.interrupted!==evt.interrupted){
        if(prev.match!==evt.match||prev.interrupted!==evt.interrupted)lastLogSave=0;
        Object.assign(prev,evt);changed=true;
      }
      continue;
    }
    events.push(evt);lastLogSave=0;changed=true;
  }
  if(changed){
    events.sort((a,b)=>b.time-a.time);events.length=Math.min(500,events.length);
    if(!demo&&Date.now()-lastLogSave>3000){storeLocal('events',events);lastLogSave=Date.now();}
    renderEvents();
  }
}
function info(){
  const data=[['Board',state.board||'—'],['Address',demo?'Simulation':state.ip||'—'],['Connection',demo?'Demo mode':!lastPacket?'Offline':ws?.readyState===1?'WebSocket':'HTTP'],['Uptime',lastPacket?duration(state.uptime/1000):'—'],['Recent motion',!validSignal()?'Unknown':state.presence?'Yes':'No'],['Threshold',state.threshold+' / 100']];
  $('deviceData').replaceChildren();
  for(const [key,val] of data){const dt=document.createElement('dt'),dd=document.createElement('dd');dt.textContent=key;dd.textContent=val;$('deviceData').append(dt,dd);}
  renderAppleHome();
}
function renderAppleHome(){
  const h=state.homekit;
  $('appleHome').hidden=demo||!lastPacket||!h;
  if($('appleHome').hidden)return;
  write('homePairing',h.paired?'Paired':h.ready?'Ready to pair':'Starting');
  $('homePairing').classList.toggle('online',h.paired);
  const reporting=h.valid && h.alerts!==false;
  for(const [id,value,on,off] of [
    ['homeMotion',reporting?h.motion:null,'Detected','Clear'],
    ['homeOccupancy',reporting?h.occupied:null,'Occupied','Clear'],
    ['homeStrong',reporting?h.strong:null,'Detected','Clear'],
    ['homeChange',reporting?h.changed:null,'Open','Closed'],
    ['homeDisplay',h.display,'On','Off'],
    ['homeFilter',h.filter,'On','Off']
  ]){
    write(id,value==null?'—':value?on:off);
    $(id).classList.toggle('on',value===true);
  }
  $('homeSignal').hidden=h.valid;
  write('homeSignal',state.state==='calibrating'?'Calibrating. Keep the room still.':'Waiting for usable signal samples.');
  $('homeSetup').hidden=h.paired||!h.ready;
  $('homeControls').hidden=!h.paired;
  const sig=state.signatures;
  $('homeMismatch').hidden=!sig?.mismatch;
  for(let n=1;n<=3;n++){
    const name=sig?.names?.[n-1], saved=sig?.counts?.[n-1];
    const count=Number.isInteger(saved)&&saved>=0&&saved<=3?saved:0;
    write('homeGesture'+n,count&&typeof name==='string'&&name.trim()?name:'Untrained');
    write('homeCount'+n,count+' / 3');
    $('homeCount'+n).classList.toggle('on',count===3&&!sig?.mismatch);
  }
  write('homeButton',state.board==='ESP32-C3'?'Tap BOOT to see the code.':'With USB on the left, hold the lower button for 2 seconds to see the code.');
  RadarHome.update(h,state);
}
function validSignal(){return ['motion','idle','changed'].includes(state.state);}
function renderState(){
  const s=state,k=s.state,online=!!lastPacket;
  $('homeShortcut').hidden=$('homeJump').hidden=demo||!online||!s.homekit;
  const [name,ic,color]=labels[k];
  document.documentElement.style.setProperty('--accent',color);
  write('linkLabel',demo?'Demo mode':online?'Device online':name);
  $('linkStatus').className='pill '+(demo?'demo':online?'online':'');
  write('motion',k==='idle'?'No motion':k==='calibrating'?'Calibrating · '+s.progress+'%':name);
  write('detail',{connecting:'Waiting for the sensor',motion:'Movement on the Wi-Fi link',changed:'Signal differs from baseline',idle:s.presence?'Recent movement · hold active':'Room activity is low',calibrating:'Keep the room still',no_signal:'Waiting for usable packets',offline:'Trying to reconnect'}[k]);
  $('stateIcon').querySelector('path').setAttribute('d',paths[ic]);
  write('score',validSignal()?s.activity:'—');write('threshold',s.threshold);
  write('board',s.board||'ESP32');write('channel','Channel '+(s.channel||'—'));
  write('rssi',online&&s.rssi?s.rssi:'—');write('rate',online?+s.pps.toFixed(1):'—');
  const busy=trainingBusy()||s.signatures?.busy||s.stealth?.active;
  $('calibrate').disabled=!validSignal()||!!busy;$('save').disabled=!online||!!busy;
  $('notice').hidden=!['no_signal','offline'].includes(k);
  if(!$('notice').hidden)write('notice',k==='offline'?'The ESP32 stopped responding. Check its power and Wi-Fi. Reconnecting automatically…':'Too few CSI samples. Check the 2.4 GHz connection and that your gateway answers ping requests.');
  write('source',demo?'Simulated CSI data':'Wi-Fi CSI · '+(s.ip||'Awaiting device'));
  if(typeof s.hotspot==='string' && (Boolean(s.hotspot)===$('apSteps').hidden || (s.hotspot&&s.hotspot!==$('apName').textContent)))showHotspot(!!s.hotspot,s.hotspot);
  if(!demo)$('hotspot').disabled=!online;
  if(section==='settings')info();
  renderInsights();
  RadarLab.update();
}
async function loadTrace(session,boot){
  try{
    const data=await request('/api/history');
    if(session!==state.session||data.session!==session||!Array.isArray(data.points))return;
    const points=[];
    for(const [i,[at,a,r,p]] of data.points.entries()){
      const t=boot+at;
      if(at<0||t>=Date.now()||![at,a,r,p].every(Number.isFinite))continue;
      const bands=data.heat?.[i];
      const b=a>=0&&Array.isArray(bands)&&bands.length===24&&bands.every(v=>Number.isFinite(v)&&v>=0&&v<=100)?bands:null;
      if(!historyData.some(v=>Math.abs(v.t-t)<250))points.push({t,a:a<0?null:a,r:r||null,p,b});
    }
    historyData=historyData.concat(points).sort((a,b)=>a.t-b.t);drawCharts();RadarLab.update();
  }catch{}
}
function receive(s,now=Date.now()){
  if(!s||!Object.hasOwn(labels,s.state)||!Number.isFinite(s.uptime)||!Array.isArray(s.bins)||s.bins.length!==24||!Number.isFinite(s.pps))return;
  if(!lastPacket||s.session!==state.session||s.uptime<state.uptime-1000){
    if(s.session!==state.session||s.uptime<state.uptime-1000)historyData=[];
    deviceBoot=now-s.uptime;
    if(!demo&&s.session!=null)loadTrace(s.session,deviceBoot);
    if(!dirty)fillSettings(s.sensitivity,s.hold);
  }else if(s.uptime<=state.uptime)return;
  state=s;lastPacket=now;
  const sample={t:now,a:validSignal()?s.activity:null,r:s.rssi||null,p:s.pps,b:validSignal()?s.bins:null};
  historyData.push(sample);
  while(historyData.length && historyData[0].t<now-905000)historyData.shift();
  addEvents(s.events||[],deviceBoot);
  renderState();drawCharts();
}
async function poll(){
  if(loading)return;loading=true;
  try{const r=await fetch('/api/status',{cache:'no-store',signal:AbortSignal.timeout(2500)});if(r.ok)receive(await r.json());}catch{}finally{loading=false;}
}
function openSocket(){
  if(ws&&ws.readyState<2)return;
  wsAttempt=Date.now();
  try{
    ws=new WebSocket((location.protocol==='https:'?'wss://':'ws://')+location.host+'/ws');
    ws.onmessage=e=>{try{receive(JSON.parse(e.data));}catch{}};
    ws.onerror=()=>ws.close();
  }catch{}
}
function connectLive(){
  $('connect').innerHTML=icon('chip')+'Device info';
  events=read('events',[]).filter(e=>knownEvent(e)&&Number.isFinite(e.time)).slice(0,500);renderEvents();
  poll();openSocket();
  setInterval(()=>{
    const now=Date.now(),gap=now-lastPacket;
    if(gap>1300)poll();
    if(now-wsAttempt>8000){
      if(gap>3500)ws?.close();
      if(!ws||ws.readyState>=2)openSocket();
    }
    if(gap>4500&&state.state!=='offline'&&(lastPacket||now-wsAttempt>4200)){
      lastPacket=0;state={...state,state:'offline',activity:0,bins:Array(24).fill(0)};renderState();drawCharts();
    }
    if(!lastPacket)drawCharts();
  },1000);
}

// The simulated source runs only in the standalone file or explicit preview.
// Never replace a failed live connection with a demo.
const epoch=Date.now()-960000;
let simCalibration=0,simLast=-Infinity,simPrev='',simEntries=[];
const rand=n=>{const f=Math.sin(11.13*n+1.6)*17834.921;return f-Math.floor(f);};
function simulated(now){
  const u=now-epoch, t=u/1000,phase=(t+6)%48;
  const pulse=(p,width,amp)=>amp*Math.exp(-(((phase-p)/width)**2));
  const strength=pulse(6.5,4.2,68)+pulse(22,1.8,66)+pulse(27,1.2,29)+pulse(35,3.8,49)+pulse(40,1.2,40);
  const a=clamp(Math.round(6+rand(Math.floor(t*4))*6+strength*(.9+.14*Math.sin(t*5)+.19*rand(t))),1,99);
  const isCal=now-simCalibration<12000;
  const threshold=70-Math.floor(state.sensitivity/2);
  const k=isCal?'calibrating':a>=threshold?'motion':phase>14&&phase<17?'changed':'idle';
  if(k==='motion')simLast=now;
  if(k!==simPrev){
    if(simPrev==='calibrating')simEntries.unshift({at:u,type:'calibrated',peak:0});
    if(simPrev!=='calibrating'||k!=='idle')simEntries.unshift({at:u,type:k,peak:a});
    simEntries.length=Math.min(24,simEntries.length);simPrev=k;
  }
  if(k==='motion'&&simEntries.length)simEntries[0].peak=Math.max(a,simEntries[0].peak);
  const bins=Array.from({length:24},(_,i)=>Math.round(clamp(a*(.25+.8*(.5+.5*Math.sin(i*1.1+t*.67))**2+.25*rand(i+t*.01)),0,100)));
  return RadarLab.preview(previewMetrics({state:k,activity:isCal?0:a,threshold,progress:isCal?Math.floor((now-simCalibration)/120):100,uptime:u,board:'ESP32-S3',
    channel:6,ip:'',rssi:Math.round(-53+2.4*Math.sin(t*.73)+1.2*Math.cos(t*2.7)+rand(t)*2),pps:Math.round(20+Math.sin(t*1.3)*.65+rand(t)-.5),
    sensitivity:state.sensitivity,hold:state.hold,presence:!isCal&&now-simLast<state.hold*1000,bins,events:simEntries},now,phase),now);
}
function simTick(){const now=Date.now();receive(simulated(now),now);}
function startDemo(){
  Object.assign(state,read('config',{}));
  const now=Date.now();
  for(let n=3600;n>0;n--){
    const t=now-n*250,s=simulated(t);
    historyData.push({t,a:s.activity,r:s.rssi,p:s.pps,b:s.bins});
  }
  simTick();setInterval(simTick,250);
}
// Device placement is a local annotation and never used to infer positions.
const pos=read('placement',[[58,147],[353,129]]);
function place(){
  for(const [i,id] of ['routerPos','boardPos'].entries()){
    const [x,y]=pos[i];$(id).setAttribute('transform','translate('+x+' '+y+')');
    $('path').setAttribute('x'+(i+1),x);$('path').setAttribute('y'+(i+1),y);
  }
  storeLocal('placement',pos);
}
for(const [i,id] of ['routerPos','boardPos'].entries()){
  const el=$(id);
  function move(x,y){pos[i]=[clamp(x,31,418),clamp(y,34,197)];place();}
  el.onpointerdown=e=>{e.preventDefault();el.setPointerCapture(e.pointerId);};
  el.onpointermove=e=>{
    if(!el.hasPointerCapture(e.pointerId))return;
    const p=new DOMPoint(e.clientX,e.clientY).matrixTransform($('plan').getScreenCTM().inverse());
    move(p.x,p.y);
  };
  el.onkeydown=e=>{
    const d={ArrowLeft:[-5,0],ArrowRight:[5,0],ArrowUp:[0,-5],ArrowDown:[0,5]}[e.key];
    if(d){e.preventDefault();move(pos[i][0]+d[0],pos[i][1]+d[1]);}
  };
}
function context(id){
  const c=$(id),r=c.getBoundingClientRect(),w=r.width,h=r.height,d=Math.min(devicePixelRatio||1,2);
  if(w<=1||h<=1)return null;
  if(c.width!==Math.round(w*d)||c.height!==Math.round(h*d)){c.width=Math.round(w*d);c.height=Math.round(h*d);}
  const ctx=c.getContext('2d');
  ctx.setTransform(d,0,0,d,0,0);ctx.clearRect(0,0,w,h);
  return [ctx,w,h];
}
const tau=2*Math.PI;
function circle(c,x,y,r,fill,stroke,width=1){
  c.beginPath();c.arc(x,y,r,0,tau);
  if(fill){c.fillStyle=fill;c.fill();}
  if(stroke){c.lineWidth=width;c.strokeStyle=stroke;c.stroke();}
}
function line(c,x,y,a,b,color,width=1){
  c.beginPath();c.moveTo(x,y);c.lineTo(a,b);c.strokeStyle=color;c.lineWidth=width;c.stroke();
}
function glow(c,x,y,r,inner,outer=inner.slice(0,7)+'00'){
  const g=c.createRadialGradient(x,y,0,x,y,r);g.addColorStop(0,inner);g.addColorStop(1,outer);
  circle(c,x,y,r,g);
}
const reduced=matchMedia('(prefers-reduced-motion: reduce)');
let lastFrame=0;
let selectedBand=null;
function radarRadius(w,h){return Math.max(1,Math.min(w*.425,h*.435,h/2-23));}
function selectBand(i){
  if(i===selectedBand)return;
  selectedBand=i;
  if(reduced.matches)drawRadar(0);
}
const dial=$('radar');
dial.onpointermove=dial.onpointerdown=e=>{
  const {left,top,width,height}=dial.getBoundingClientRect();
  const x=e.clientX-left-width/2,y=e.clientY-top-height*.498,d=Math.hypot(x,y);
  if(d<10||d>radarRadius(width,height)+12)return selectBand(null);
  // Light spokes are centered on the band angle. Dark sectors start there.
  const band=Math.atan2(x,-y)*24/tau+24;
  selectBand((document.documentElement.dataset.theme==='light'?Math.round(band):Math.floor(band))%24);
};
dial.onpointerleave=e=>{if(e.pointerType!=='touch')selectBand(null);};
dial.onblur=dial.onpointercancel=()=>selectBand(null);
dial.onkeydown=e=>{
  if(e.key==='Escape')return selectBand(null);
  const forward=e.key==='ArrowRight'||e.key==='ArrowDown';
  if(!forward&&e.key!=='ArrowLeft'&&e.key!=='ArrowUp')return;
  e.preventDefault();
  selectBand(forward?((selectedBand??-1)+1)%24:((selectedBand??0)+23)%24);
};
function radarSweep(c,t,r,ink,tint){
  c.save();c.rotate(t*.98-.81);
  const sweep=c.createConicGradient(-1.38,0,0);
  sweep.addColorStop(0,tint(0));sweep.addColorStop(.145,tint(.09));sweep.addColorStop(.2196,tint(.42));sweep.addColorStop(.22,tint(0));sweep.addColorStop(1,tint(0));
  circle(c,0,0,r,sweep);
  c.shadowColor=tint(.32);c.shadowBlur=6;
  line(c,0,0,r,0,ink,1.8);c.restore();
}
// Show up to three distinct peaks, counting adjacent bands across the 24/1 seam.
function radarPeaks(){
  const chosen=[];
  for(const i of state.bins.map((_,i)=>i).sort((a,b)=>state.bins[b]-state.bins[a])){
    if(chosen.length>=3||state.bins[i]<32)break;
    if(chosen.every(n=>Math.min(Math.abs(i-n),24-Math.abs(i-n))>=4))chosen.push(i);
  }
  return chosen;
}
function lightRadar(c,r,t,available,ink,tint){
  const paper=themeColor('panel'),label=themeColor('muted'),peak=themeColor('cool');
  const scale=lightBands(),step=tau/24,outer=r*.72,inner=r*.16;
  const points=[];
  circle(c,0,0,r,paper,tint(.32));
  for(let i=4;i>=1;i--){
    const radius=inner+(outer-inner)*i/4;
    circle(c,0,0,radius,tint(.017),tint(i===4 ? .31 : .21));
  }
  c.font='600 '+(r<140?11:12)+'px DM,sans-serif';
  c.textAlign='center';c.textBaseline='middle';
  // Band 01 is at the top. Each spoke encodes signal strength, never position.
  for(let i=0;i<24;i++){
    const a=i*step-Math.PI/2,cs=Math.cos(a),sn=Math.sin(a);
    const v=available?clamp(Math.round(state.bins[i]),0,100):0;
    const major=i%3===0;
    line(c,0,0,outer*cs,outer*sn,tint(major ? .21 : .105));
    for(let j=-1;j<=1;j++){
      const b=a+j*step/3,x=Math.cos(b),y=Math.sin(b),end=r+(j?5:major?11:8);
      line(c,(r+2)*x,(r+2)*y,end*x,end*y,tint(j ? .3 : major ? .8 : .52),!j&&major?1.6:1);
    }
    if(major){
      c.fillStyle=label;
      c.fillText(String(i+1).padStart(2,'0'),r*.827*cs,r*.827*sn);
    }
    c.beginPath();c.arc(0,0,r*.947,a-step*.45,a+step*.45);
    c.lineWidth=r*.045;c.strokeStyle=scale[v];c.stroke();
    const dist=inner+(outer-inner)*v/100;
    points.push([cs*dist,sn*dist]);
  }
  if(available){
    radarSweep(c,t,outer,ink,a=>tint(a*.6));
    c.beginPath();
    for(const [x,y] of points)c.lineTo(x,y);
    c.closePath();
    const fill=c.createRadialGradient(0,0,inner,0,0,outer);
    fill.addColorStop(0,tint(.06));fill.addColorStop(1,tint(.29));
    c.fillStyle=fill;c.fill();
    c.save();c.lineJoin='round';c.lineWidth=2;c.strokeStyle=ink;c.stroke();c.restore();
    for(const [x,y] of points)circle(c,x,y,2.4,ink,paper,1);
    for(const i of radarPeaks()){
      const [x,y]=points[i];
      circle(c,x,y,7+Math.sin(t*2+i),peak+'1a',peak+'a6',1.25);
      circle(c,x,y,4.2,peak,paper,1.6);
    }
  }
  circle(c,0,0,9,paper,tint(.42));
  circle(c,0,0,5,ink);
}
function drawRadar(now){
  if(view!=='radar'||section!=='overview'||document.hidden)return;
  const frame=context('radar');if(!frame)return;
  const [c,w,h]=frame,r=radarRadius(w,h),x=w/2,y=h*.498,t=reduced.matches?0:now/1000;
  const available=!!lastPacket&&state.state!=='no_signal';
  const power=available?state.activity/100:0;
  c.translate(x,y);
  c.globalAlpha=available?1:.42;
  const ink=themeColor('green'),contrast=document.documentElement.dataset.contrast;
  const bold=contrast==='high',muted=contrast==='low';
  const rgb=[1,3,5].map(i=>parseInt(ink.slice(i,i+2),16)).join(',');
  const tint=alpha=>'rgba('+rgb+','+Math.min(1,alpha*(bold ? 1.5 : muted ? .82 : 1))+')';
  const light=document.documentElement.dataset.theme==='light';
  if(light)lightRadar(c,r,t,available,ink,tint);
  else darkRadar(c,r,t,available,ink,tint,power);
  const inspect=selectedBand!==null&&available&&validSignal();
  const readout=$('bandReadout');
  readout.toggleAttribute('hidden',!inspect);
  if(inspect){
    const a=(selectedBand+(light?0:.5))*tau/24-Math.PI/2;
    readout.classList.toggle('right',Math.cos(a)<0);
    c.beginPath();c.arc(0,0,r+2,a-tau/48,a+tau/48);
    c.arc(0,0,10,a+tau/48,a-tau/48,true);c.closePath();
    c.fillStyle=themeColor('cool')+'20';c.fill();
    c.lineWidth=1.5;c.strokeStyle=themeColor('cool');c.stroke();
    write('bandNumber','Band '+(selectedBand+1));
    write('bandValue',state.bins[selectedBand]+'/100');
  }
  if(available&&state.state==='calibrating'){
    c.beginPath();c.arc(0,0,r,-Math.PI/2,tau*state.progress/100-Math.PI/2);c.strokeStyle=themeColor('purple');c.lineWidth=3;c.stroke();
  }
}
function darkRadar(c,r,t,available,ink,tint,power){
  glow(c,0,0,r*1.4,ink+'0f');
  circle(c,0,0,r,ink+'05',tint(.32));
  // Concentric rings, radial guides and a fine graticule.
  for(let i=0;i<24;i++){
    const a=i/24*tau,cos=Math.cos(a),sin=Math.sin(a);
    c.setLineDash(i%6===0?[]:[2,5]);
    line(c,0,0,(r+5)*cos,(r+5)*sin,i%6===0?tint(.31):tint(.14));
  }
  c.setLineDash([]);
  for(let i=1;i<=4;i++){
    circle(c,0,0,r*i/4,null,i===4?tint(.56):tint(.31),1);
    c.setLineDash([1.2,5]);circle(c,0,0,r*(i-.5)/4,null,tint(.17));c.setLineDash([]);
  }
  for(let i=0;i<180;i++){
    const a=i*tau/180,cs=Math.cos(a),sn=Math.sin(a),l=i%15===0?9:i%5===0?6:3;
    line(c,(r+3)*cs,(r+3)*sn,(r+3+l)*cs,(r+3+l)*sn,i%15===0?tint(.8):tint(.34),i%15===0?1.5:1);
  }
  // Twenty-four sectors correspond to frequency bands, never room coordinates.
  if(available){
    for(let i=0;i<24;i++){
      const v=state.bins[i]/100,a=i*tau/24-Math.PI/2;
      if(v<.03)continue;
      c.beginPath();c.arc(0,0,r-4,a+.028,a+tau/24-.028);
      c.lineWidth=1+v*1.9;c.strokeStyle=tint(.1+.8*v);c.stroke();
      const p=a+tau/48,dist=r*(.25+.51*rand(i*3+9)),xx=dist*Math.cos(p),yy=dist*Math.sin(p);
      if(v>.28)glow(c,xx,yy,r*.225,tint(.23*v),tint(0));
      for(let j=0;j<5+Math.round(v*40);j++){
        const seed=i*150+j,angle=a+rand(seed+4)*tau/24;
        const rad=clamp(dist+(rand(seed+6)+rand(seed+8)-1)*r*.3,12,r*.94);
        const intensity=(.16+.78*rand(seed+113))*(.4+.6*v)*(.85+.15*Math.sin(t*3+seed));
        circle(c,Math.cos(angle)*rad,Math.sin(angle)*rad,.45+1.05*rand(seed+12),tint(intensity));
      }
    }
    radarSweep(c,t,r,ink,tint);
    // Highlight the strongest separated bands when the signal is disturbed.
    for(const i of radarPeaks()){
      const p=(i+.5)*tau/24-Math.PI/2,dist=r*(.25+.51*rand(i*3+9)),xx=dist*Math.cos(p),yy=dist*Math.sin(p);
      glow(c,xx,yy,20,ink+'58');circle(c,xx,yy,8+2*Math.sin(t*2+i),null,tint(.7));
      circle(c,xx,yy,3.8,ink,themeColor('panel'));
    }
  }
  glow(c,0,0,33+power*7,ink+'55');
  circle(c,0,0,14+Math.sin(t*3)*1.5,ink+'21',tint(.52));
  circle(c,0,0,6,ink,themeColor('panel'),1.5);
}
let frameId;
function animate(now){
  if(now-lastFrame>=32){drawRadar(now);lastFrame=now;}
  frameId=requestAnimationFrame(animate);
}
function syncAnimation(){
  cancelAnimationFrame(frameId);
  if(!reduced.matches && section==='overview' && view==='radar' && !document.hidden)
    frameId=requestAnimationFrame(animate);
}
reduced.addEventListener('change',()=>{syncAnimation();drawCharts();});
document.addEventListener('visibilitychange',syncAnimation);
// Each square spans an equal time interval, including intervals with no data.
function activityPeaks(samples,start,span,count){
  const peaks=Array(count).fill(null);
  for(const sample of samples){
    const i=Math.floor((sample.t-start)*count/span);
    if(i<0||i>count||sample.a===null)continue;
    const index=Math.min(i,count-1);
    if(!peaks[index]||sample.a>peaks[index].a)peaks[index]=sample;
  }
  return peaks;
}
function peakStrip(c,peaks,left,right,top){
  const width=(right-left)/peaks.length;
  const size=Math.min(11,width-1.6);
  const colors=themeColor('peaks').split(' ');
  const focus=cursor!==null&&cursorY>=top-4&&cursorY<top+16&&cursor>=left&&cursor<=right
    ?Math.min(peaks.length-1,Math.floor((cursor-left)/width)):-1;
  peaks.forEach((s,i)=>{
    const x=left+(i+.5)*width-size/2;
    c.beginPath();c.roundRect(x,top,size,size,Math.min(2,size/4));
    if(s){
      c.fillStyle=colors[clamp(Math.floor(s.a/20),0,4)];
      c.fill();
    }
    if(!s||i===focus){
      c.strokeStyle=themeColor(i===focus?'text':'line');
      c.lineWidth=i===focus?1.5:1;c.stroke();
    }
  });
  return focus;
}
function plot(id,key,color,seconds,full=false){
  const frame=context(id);if(!frame)return;
  const [c,w,h]=frame,now=Date.now(),start=now-seconds*1000;
  const samples=historyData.filter(v=>v.t>=start&&v[key]!==null);
  const l=full?30:0,r=full?w-8:w,top=full?9:4,bottom=full?h-39:h;
  let peakSample;
  const x=t=>l+(r-l)*(t-start)/(seconds*1000);
  let min=0,max=100;
  if(!full){
    let lo=Infinity,hi=-Infinity;
    for(const s of samples){lo=Math.min(lo,s[key]);hi=Math.max(hi,s[key]);}
    const pad=Math.max(1,(hi-lo)*.25);
    min=lo-pad;max=hi+pad;
  }
  const y=v=>bottom-(v-min)/(max-min)*(bottom-top);
  c.font='550 12px DM, sans-serif';c.fillStyle=themeColor('muted');
  if(full){
    let sum=0,peak=0;
    for(const s of samples){sum+=s.a;peak=Math.max(peak,s.a);}
    write('chartAvg',samples.length?Math.round(sum/samples.length):'—');
    write('chartPeak',samples.length?peak:'—');
    if(!samples.length)$('tooltip').hidden=true;
    c.textAlign='right';c.textBaseline='middle';
    for(let i=0;i<=100;i+=25){const yy=y(i);line(c,l,yy,r,yy,themeColor('line'));c.fillText(String(i),l-9,yy);}
    const count=w<410?4:6;
    for(let i=0;i<=count;i++){
      const s=(count-i)*seconds/count;
      c.textAlign=!i?'left':i===count?'right':'center';
      const text=!s?'Now':s>=60&&s%60===0?'-'+s/60+'m':s>60?'-'+Math.floor(s/60)+'m '+s%60+'s':'-'+s+'s';
      c.fillText(text,l+(r-l)*i/count,h-6);
    }
    c.setLineDash([5,5]);line(c,l,y(state.threshold),r,y(state.threshold),themeColor('amber'),1.4);c.setLineDash([]);
    const peaks=activityPeaks(samples,start,seconds*1000,r-l<410?30:60);
    peakSample=peaks[peakStrip(c,peaks,l,r,bottom+7)];
  }
  if(!samples.length){
    if(full){c.fillStyle=themeColor('muted');c.textAlign='center';c.fillText(state.state==='calibrating'?'Learning baseline…':'Waiting for samples…',(r+l)/2,y(60));}
    return;
  }
  const grad=c.createLinearGradient(0,top,0,bottom);
  grad.addColorStop(0,color+'54');grad.addColorStop(1,color+'06');
  // Plot genuine gaps rather than drawing a continuous line across an outage.
  let path,first,prev;
  function paint(){
    if(!prev)return;
    const fill=new Path2D(path);fill.lineTo(x(prev.t),bottom);fill.lineTo(x(first.t),bottom);fill.closePath();
    c.fillStyle=grad;c.fill(fill);c.lineJoin='round';c.lineCap='round';c.lineWidth=full?2:1.75;c.strokeStyle=color;c.stroke(path);
  }
  for(const s of samples){
    if(!prev||s.t-prev.t>1600){paint();first=s;path=new Path2D();path.moveTo(x(s.t),y(s[key]));}
    else {const mid=(x(prev.t)+x(s.t))/2;path.bezierCurveTo(mid,y(prev[key]),mid,y(s[key]),x(s.t),y(s[key]));}
    prev=s;
  }
  paint();
  if(!full)return;
  if(now-prev.t<1600){glow(c,x(prev.t),y(prev[key]),10,color+'ab');circle(c,x(prev.t),y(prev[key]),3.5,color,themeColor('panel'),1.2);}
  if(cursor!==null||selectedTime!==null){
    const target=selectedTime===null?cursor:x(selectedTime);
    const tip=$('tooltip');
    if(peakSample===null){
      tip.hidden=false;write('tooltip','No samples');
      tip.style.left=clamp(target-42,0,w-104)+'px';tip.style.top=Math.max(0,bottom-30)+'px';
      return;
    }
    const pt=peakSample||samples.reduce((a,s)=>Math.abs(x(s.t)-target)<Math.abs(x(a.t)-target)?s:a);
    const xx=x(pt.t),yy=y(pt[key]);line(c,xx,top,xx,bottom,themeColor('muted')+'aa');circle(c,xx,yy,4,color,themeColor('panel'),1.5);
    tip.hidden=false;write('tooltip',(peakSample?'Peak · ':'')+clock(pt.t)+'  ·  '+pt[key]+' / 100');
    tip.style.left=clamp(xx-65,0,w-162)+'px';tip.style.top=Math.max(0,yy-39)+'px';
  }
}
let heatPointer;
function inspectHeat(e){
  const box=$('waterfall').getBoundingClientRect();
  heatPointer={x:clamp((e.clientX-box.left)/box.width,0,1),band:clamp(Math.floor(24*(e.clientY-box.top)/box.height),0,23)};
  drawHeat();
}
function clearHeat(){heatPointer=null;drawHeat();}
$('waterfall').onpointermove=$('waterfall').onpointerdown=inspectHeat;
$('waterfall').onpointerleave=e=>{if(e.pointerType!=='touch')clearHeat();};
$('waterfall').onblur=$('waterfall').onpointercancel=clearHeat;
$('waterfall').onkeydown=e=>{
  if(e.key==='Escape')return clearHeat();
  const delta={ArrowLeft:[-1,0],ArrowRight:[1,0],ArrowUp:[0,-1],ArrowDown:[0,1]}[e.key];
  if(!delta)return;
  e.preventDefault();
  const {x,band}=heatPointer||{x:1,band:0};
  heatPointer={x:clamp(x+delta[0]/60,0,1),band:clamp(band+delta[1],0,23)};
  drawHeat();
};
function drawHeat(){
  const frame=context('waterfall');if(!frame)return;
  const [c,w,h]=frame,now=Date.now(),t=now-60000;
  const light=document.documentElement.dataset.theme==='light';
  const colors=light?lightBands():null;
  const rows=historyData.filter(s=>s.t>=t-650);
  if(!light){c.fillStyle=themeColor('soft');c.fillRect(0,0,w,h);}
  // Snap cell edges to device pixels. Empty intervals expose the striped
  // background, so a dropped sample can't be mistaken for a quiet room.
  const d=c.getTransform().a,snap=p=>Math.round(p*d)/d;
  const edges=Array.from({length:25},(_,i)=>snap(i*h/24));
  let reading='24 CSI bands · 60 s';
  for(let n=0;n<rows.length;n++){
    const s=rows[n];if(!s.b)continue;
    const x=snap((s.t-t)*w/60000);
    const end=snap((Math.min(s.t+650,rows[n+1]?.t??now)-t)*w/60000);
    if(end<0||x>w)continue;
    for(let i=0;i<24;i++){
      const v=clamp(Math.round(s.b[i]),0,100);
      c.fillStyle=light?colors[v]:heatColor(v,.32+.68*v/100);
      c.fillRect(x,edges[i],Math.max(1/d,end-x),edges[i+1]-edges[i]-1/d);
    }
    if(heatPointer&&x<=heatPointer.x*w&&heatPointer.x*w<=end+.5/d){
      reading='Band '+(heatPointer.band+1)+' · '+s.b[heatPointer.band]+'/100 · −'+Math.round((1-heatPointer.x)*60)+'s';
    }
  }
  if(heatPointer){
    const x=heatPointer.x*w,y=edges[heatPointer.band],height=edges[heatPointer.band+1]-y;
    for(const width of [3,1.25]){
      c.strokeStyle=themeColor(width===3?'panel':'text');c.lineWidth=width;
      c.strokeRect(0,y,w,height);
      line(c,x,0,x,h,c.strokeStyle,width);
    }
    if(reading.startsWith('24 CSI'))reading='No sample';
  }
  write('heatReadout',reading);
}
function drawCharts(){
  if(section!=='overview'||document.hidden)return;
  plot('trace','a',themeColor('green'),range,true);
  plot('sigChart','r',themeColor('cool'),24);
  plot('rateChart','p',themeColor('purple'),24);
  if(view==='heat')drawHeat();
  else if(reduced.matches)drawRadar(0);
}
let selectedTime=null,cursorY=null;
function clearCursor(){cursor=cursorY=selectedTime=null;$('tooltip').hidden=true;drawCharts();}
$('trace').onpointermove=$('trace').onpointerdown=e=>{
  const box=$('trace').getBoundingClientRect();
  selectedTime=null;cursor=e.clientX-box.left;cursorY=e.clientY-box.top;drawCharts();
};
$('trace').onpointerleave=e=>{if(e.pointerType!=='touch'&&selectedTime===null)clearCursor();};
$('trace').onblur=$('trace').onpointercancel=clearCursor;
$('trace').onkeydown=e=>{
  if(e.key==='Escape')return clearCursor();
  if(!['Home','End','ArrowLeft','ArrowRight'].includes(e.key))return;
  e.preventDefault();
  cursor=cursorY=null;
  const start=Date.now()-range*1000;
  const samples=historyData.filter(s=>s.t>=start&&s.a!==null);
  if(!samples.length)return;
  const last=samples.length-1;
  const index=selectedTime===null?last:samples.findIndex(s=>s.t>=selectedTime);
  const next=e.key==='Home'?0:e.key==='End'?last:index+(e.key==='ArrowRight'?1:-1);
  selectedTime=samples[clamp(next,0,last)].t;
  drawCharts();
};
window.addEventListener('resize',drawCharts);
document.addEventListener('visibilitychange',drawCharts);
async function request(path,options={}){
  const abort=new AbortController(),timer=setTimeout(()=>abort.abort(),9000);
  try{
    const response=await fetch(path,{...options,cache:'no-store',signal:abort.signal});
    if(!response.ok)throw Error('Device unavailable');
    return await response.json();
  }finally{clearTimeout(timer);}
}
let apTimeout;
function showHotspot(active,name){
  $('apSteps').hidden=!active;$('hotspot').hidden=active;$('stopHotspot').hidden=!active;
  write('apName',name||'Lolisoft Radar-XXXX');
  write('wifiDescription',active?'Setup is open for up to five minutes. Complete the next steps on a phone or laptop nearby.':
    demo?'This preview shows how to connect an ESP32. Open the dashboard on the board to start its setup hotspot.':
    'Start a temporary open network to change which router the ESP32 uses. The current network stays saved until the new connection succeeds.');
  clearTimeout(apTimeout);
  if(active)apTimeout=setTimeout(()=>showHotspot(false),300000);
}
$('hotspot').onclick=()=>{
  if(demo){connection();return;}
  modal('Open the setup hotspot?','<p>For five minutes, a nearby device can join the ESP32 without a password and change its Wi-Fi network. Use this feature in a private place.</p><p>Scanning networks or changing routers may interrupt sensing.</p>','Start hotspot',async()=>{
    $('hotspot').disabled=true;
    try{const r=await send('setup/start',{});showHotspot(true,r.ssid);}
    catch{toast('Could not open setup. If the board is offline, hold BOOT for 4 seconds.');}
    finally{$('hotspot').disabled=false;}
  });
};
$('stopHotspot').onclick=async()=>{
  $('stopHotspot').disabled=true;
  try{await send('setup/stop',{});showHotspot(false);toast('Setup hotspot closed.');}
  catch{toast('Could not close the hotspot. Check the ESP32 connection.');}
  finally{$('stopHotspot').disabled=false;}
};
let networks=[],joining=false,checking=false;
function selectNetwork(){
  const manual=$('network').value==='manual',n=networks[Number($('network').value)];
  const secured=manual?!$('unsecured').checked:n?.secure!==false;
  $('manualBlock').hidden=!manual;$('manualName').required=manual;
  $('keyBlock').hidden=!secured;$('wifiKey').required=secured;
  $('wifiKey').value='';$('wifiKey').type='password';write('reveal','Show');
  $('joinWifi').disabled=joining||!$('network').value;
  write('joinStatus','');
}
$('reveal').onclick=()=>{
  const visible=$('wifiKey').type==='text';
  $('wifiKey').type=visible?'password':'text';write('reveal',visible?'Show':'Hide');
};
$('network').onchange=$('unsecured').onchange=selectNetwork;
function busy(flag){
  joining=flag;
  for(const id of ['joinWifi','network','rescan','manualName','wifiKey','unsecured','reveal'])$(id).disabled=flag;
  $('joinWifi').textContent=flag?'Connecting…':'Connect ESP32';
}
async function scan(){
  if(joining)return;
  $('joinWifi').disabled=$('rescan').disabled=$('network').disabled=true;
  $('network').replaceChildren(new Option('Scanning nearby networks…',''));
  $('wifiKey').value='';write('joinStatus','');
  networks=[];
  try{
    const data=await request('/api/setup/scan');
    const seen=new Set();
    for(const n of data.networks.sort((a,b)=>b.rssi-a.rssi)){
      if(!n.ssid||seen.has(n.ssid))continue;
      networks.push(n);seen.add(n.ssid);
    }
  }catch{}
  $('network').replaceChildren(new Option('Choose a network',''));
  networks.forEach((n,i)=>$('network').add(new Option(n.ssid+'  ·  '+(n.secure?'':'Open  ·  ')+n.rssi+' dBm',String(i))));
  $('network').add(new Option('Enter network manually','manual'));
  $('network').disabled=$('rescan').disabled=false;
  if(!networks.length)$('network').value='manual';
  selectNetwork();
  if(!networks.length)write('joinStatus','No networks found. Enter the name manually or select Rescan.');
}
$('rescan').onclick=scan;
function showJoined(ip){
  const parts=String(ip||'').split('.');
  if(parts.length!==4||!parts.every(s=>/^\d{1,3}$/.test(s)&&Number(s)<=255)||ip==='0.0.0.0')return false;
  $('wifiKey').value='';$('joinForm').hidden=true;$('joined').hidden=false;
  write('joinStatus','');write('apLabel','Your ESP32 is online');write('openLive','http://'+ip+'/');
  $('openLive').href='http://'+ip+'/';document.querySelector('.joinIntro h1').textContent='Ready to sense';
  return true;
}
async function waitForConnection(){
  if(checking)return;checking=true;
  busy(true);write('joinStatus','Connecting to your router. Stay on the ESP32 hotspot for now.');
  const until=Date.now()+32000;
  while(Date.now()<until){
    await new Promise(resolve=>setTimeout(resolve,950));
    try{
      const data=await request('/api/setup/status');
      if(data.state==='connected'&&showJoined(data.ip)){checking=false;return;}
      if(data.state==='failed'){
        busy(false);checking=false;write('joinStatus','Connection failed. Check the Wi-Fi password and signal, then try again.');return;
      }
    }catch{}
  }
  checking=false;busy(false);
  write('joinStatus','The ESP32 stopped replying. Rejoin your home Wi-Fi and try http://radar.local/ or reconnect to the setup hotspot.');
}
$('joinForm').onsubmit=async e=>{
  e.preventDefault();
  if(joining)return;
  const ssid=$('network').value==='manual'?$('manualName').value:networks[Number($('network').value)]?.ssid;
  const password=$('keyBlock').hidden?'':$('wifiKey').value,bytes=s=>new TextEncoder().encode(s).length;
  if(!ssid||bytes(ssid)>32){write('joinStatus','Enter a network name of 1–32 bytes.');return;}
  if(!$('keyBlock').hidden&&(bytes(password)<8||bytes(password)>63)){
    write('joinStatus','Enter a Wi-Fi password of 8–63 bytes.');return;
  }
  busy(true);write('joinStatus','Sending your network details to the ESP32…');
  $('wifiKey').value='';$('wifiKey').type='password';write('reveal','Show');
  try{await send('setup/wifi',{ssid,password});waitForConnection();}
  catch{busy(false);write('joinStatus','Setup did not respond. Stay connected to the ESP32 hotspot and try again.');}
};
async function setupPage(){
  document.title='Connect to Wi-Fi · Lolisoft WiFi Radar';
  write('linkLabel','Wi-Fi setup');$('linkStatus').disabled=true;
  $('joinWifi').disabled=$('rescan').disabled=true;
  try{
    const data=await request('/api/setup/status');
    if(data.ssid)write('apLabel',data.ssid);
    if(data.state==='connected'&&showJoined(data.ip))return;
    if(data.state==='connecting'){await waitForConnection();if(!$('joined').hidden)return;}
  }catch{}
  await scan();
}
initInsights();
if(!inPortal)SystemView.init();
if(!inPortal)SensorView.init();
RadarHelp.init();
navigate();
if(inPortal)setupPage();
else{
  room=read('room','Living room');write('room',room);place();renderState();info();
  showHotspot(false);
  if(demo){write('hotspot','View setup guide');startDemo();}else connectLive();
  syncAnimation();
}
