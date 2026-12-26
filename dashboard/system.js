'use strict';
// Board diagnostics have their own sampling clock and are independent of CSI.
window.SystemView=(()=>{
  let visible=false,paused=false,timer,requestInFlight,current,history=[],lastRead=0;
  let unit='C',range=60,cursorX=null,simulationStart;
  const valid=Number.isFinite;
  const percent=n=>valid(n)?n.toFixed(1)+'%':'—';
  const size=n=>!valid(n)?'—':n>=1048576?(n/1048576).toFixed(n%1048576?2:0)+' MiB':(n/1024).toFixed(1)+' KiB';
  const temp=n=>valid(n)?(unit==='F'?n*1.8+32:n).toFixed(1)+' °'+unit:'—';
  const avg=values=>values.length&&values.every(valid)?values.reduce((a,b)=>a+b)/values.length:null;
  const taskNames=new Map(Object.entries({
    tiT:'IP stack',httpd:'Web server',wifi:'Wi-Fi driver',ping:'Gateway probes',
    radar_sensor:'Motion detector',radar_modules:'Sensor modules',radar_led:'RGB LED',radar_network:'Connection manager',
    radar_usb:'USB setup',radar_mqtt:'MQTT publisher',radar_storage:'Settings storage',
    esp_timer:'Timer service',sys_evt:'System events',mdns:'Local discovery','Tmr Svc':'RTOS timers'
  }));
  function element(tag,text,cls){
    const el=document.createElement(tag);
    if(text!=null)el.textContent=text;
    if(cls)el.className=cls;
    return el;
  }
  function details(id,rows){
    const el=$(id);
    if(el.children.length!==rows.length*2){
      el.replaceChildren();
      for(const row of rows)el.append(element('dt'),element('dd'));
    }
    rows.flat().forEach((value,i)=>{
      if(el.children[i].textContent!==value)el.children[i].textContent=value;
    });
  }
  function sample(t){
    const step=t/1000;
    const pulse=offset=>Math.pow(Math.max(0,Math.sin(step*.31+offset)),8);
    const cpu=[13+6*Math.sin(step*.45)+20*rand(step)+24*pulse(2),
      6+3*Math.sin(step*.29)+10*rand(step+77)+21*pulse(1)].map(n=>Math.round(n*10)/10);
    return {uptime:t,cpu,dieC:+(43.6+Math.sin(step*.15)*1.6+rand(step)*.5).toFixed(1),
      free:Math.round(151000+4000*Math.sin(step*.2)+1600*rand(step)-5300*pulse(1))};
  }
  function simulate(){
    if(!simulationStart)simulationStart=Date.now()-11547000;
    const at=Math.floor((Date.now()-simulationStart)/1000)*1000;
    if(!history.length)for(let t=at-900000;t<at;t+=1000)history.push(sample(t));
    const s=sample(at);
    const tasks=['httpd','radar_sensor','wifi','tiT','radar_led','esp_timer'].map((name,i)=>({
      name,cpu:+((s.cpu[0]+s.cpu[1])*[.32,.21,.17,.12,.08,.04][i]).toFixed(1)
    }));
    return {board:'ESP32-S3',version:document.querySelector('meta[name="radar-version"]').content,revision:2,cores:2,mhz:160,idf:'v5.5',reset:'Power on',
      flashBytes:16777216,configuredBytes:4194304,appBytes:1020144,partitionBytes:3145728,
      nvs:{used:68,total:630},psram:null,taskCount:17,windowMs:1000,session:'demo',tasks,
      heap:{free:s.free,total:297984,minimum:124700,largest:94208},cpu:s.cpu,dieC:s.dieC,uptime:at};
  }
  function status(text,color){
    write('sysStatus',text);
    $('sysStatus').style.setProperty('--status',color);
  }
  function receive(s){
    if(!Array.isArray(s.cpu)||!s.cpu.length||!valid(s.uptime)||!s.heap||!Array.isArray(s.tasks))throw Error('Missing metrics');
    if(current&&(s.session!==current.session||s.uptime<current.uptime))history=[];
    if(history.at(-1)?.uptime!==s.uptime)
      history.push({uptime:s.uptime,cpu:s.cpu.slice(),dieC:s.dieC,free:s.heap.free});
    while(history.length>901||history[0].uptime<s.uptime-900000)history.shift();
    current=s;
    lastRead=Date.now();
    status(demo?'Demo · Simulated hardware':'Live · Refreshing every second',demo?'var(--amber)':'var(--green)');
    $('sysReport').disabled=false;
    render();
  }
  function stop(){
    clearTimeout(timer);
    requestInFlight?.abort();
    requestInFlight=null;
  }
  async function poll(){
    stop();
    if(!visible||paused||document.hidden)return;
    const controller=requestInFlight=new AbortController();
    const timeout=setTimeout(()=>controller.abort(),4500);
    try{
      let s;
      if(demo)s=simulate();
      else{
        const res=await fetch('/api/system',{cache:'no-store',signal:controller.signal});
        if(!res.ok)throw Error('No diagnostics');
        s=await res.json();
      }
      if(controller===requestInFlight&&!controller.signal.aborted)receive(s);
    }catch{
      if(controller===requestInFlight){
        const age=lastRead?'Showing last reading from '+clock(lastRead):'Board data unavailable';
        status(age+' · retrying','var(--amber)');
      }
    }finally{
      clearTimeout(timeout);
      if(controller===requestInFlight){
        requestInFlight=null;
        timer=setTimeout(poll,1000);
      }
    }
  }
  function route(sectionName){
    visible=sectionName==='system';
    stop();
    if(!visible)return;
    paused=false;cursorX=null;
    pauseButton();
    if(!current)status('Waiting for the board','var(--muted)');
    else status('Refreshing last reading','var(--muted)');
    poll();
  }
  function pauseButton(){
    $('sysPause').innerHTML=icon(paused?'play':'pause')+'<span>'+(paused?'Resume':'Pause')+'</span>';
  }
  function taskList(s){
    const container=$('sysTaskList');
    container.replaceChildren();
    if(!s.tasks.length){
      container.append(element('div',s.windowMs?'No measurable task load in this window.':'Waiting for runtime samples.','sysEmpty'));
    }
    for(const t of s.tasks){
      const row=element('div',null,'sysProcess');
      const meter=element('div',null,'sysMeter');
      meter.append(element('b'));
      meter.firstChild.style.width=clamp(t.cpu,0,100)+'%';
      const label=element('span',taskNames.get(t.name)||t.name);
      if(taskNames.has(t.name))label.append(element('small',t.name));
      row.append(label,meter,element('strong',percent(t.cpu)));
      container.append(row);
    }
  }
  function render(){
    const s=current;
    if(!s||!visible)return;
    write('sysAverage',percent(avg(s.cpu)));
    write('sysCore0',percent(s.cpu[0]));write('sysCore1',percent(s.cpu[1]));
    $('sysSecond').hidden=s.cpu.length<2;
    write('sysWindow',s.windowMs?(s.windowMs/1000).toFixed(2)+' s measurement window':
      history.length<2?'Measuring CPU usage…':'CPU counters unavailable');
    write('sysChip',s.board);
    write('sysClock',s.cores+' core'+(s.cores===1?'':'s')+' · '+s.mhz+' MHz');
    details('sysIdentity',[
      ['Uptime',duration(s.uptime/1000)],['Last reset',s.reset],
      ['Firmware','v'+s.version],['ESP-IDF',s.idf],
      ['Chip revision',Math.floor(s.revision/100)+'.'+s.revision%100],
      ['PSRAM',s.psram?size(s.psram.free)+' free / '+size(s.psram.total):'Not in use']
    ]);
    write('sysFree',size(s.heap.free));
    details('sysHeap',[['Internal heap',size(s.heap.total)],['Minimum free',size(s.heap.minimum)],['Largest free block',size(s.heap.largest)]]);
    write('sysDie',temp(s.dieC));
    const temperatures=history.slice(-60).map(v=>v.dieC).filter(valid);
    const hasTemp=valid(s.dieC);
    $('sysUnits').hidden=!hasTemp;
    details('sysThermal',hasTemp?[
      ['Low · last minute',temp(Math.min(...temperatures))],
      ['High · last minute',temp(Math.max(...temperatures))],['Sensor','On-chip']
    ]:[['Sensor','Unavailable'],['Source','Chip die'],['Reading','No data']]);
    write('sysFlash',size(s.flashBytes));
    $('sysSpace').style.width=(s.appBytes&&s.partitionBytes?clamp(s.appBytes/s.partitionBytes*100,0,100):0)+'%';
    write('sysApp',size(s.appBytes)+' of '+size(s.partitionBytes)+' app partition');
    details('sysDisk',[['Configured flash',size(s.configuredBytes)],
      ['App space left',s.appBytes?size(s.partitionBytes-s.appBytes):'—'],
      ['NVS entries',s.nvs?s.nvs.used+' / '+s.nvs.total:'—']]);
    write('sysCount',s.taskCount+' total');
    taskList(s);
    plots();
  }
  function series(c,points,x,y,color,bottom){
    const gradient=c.createLinearGradient(0,0,0,bottom);
    gradient.addColorStop(0,color);gradient.addColorStop(1,'transparent');
    let prev=null,first=0;
    function finish(){
      if(!prev)return;
      c.strokeStyle=color;c.lineWidth=1.8;c.lineJoin='round';c.stroke();
      c.lineTo(prev.x,bottom);c.lineTo(first,bottom);c.closePath();c.fillStyle=gradient;
      c.globalAlpha=.3;c.fill();c.globalAlpha=1;
      circle(c,prev.x,prev.y,2.4,color);
      prev=null;
    }
    for(const [t,v] of points){
      if(prev&&t-prev.t>2600)finish();
      if(!valid(v)){finish();continue;}
      const a=x(t),b=y(v);
      if(!prev){first=a;c.beginPath();c.moveTo(a,b);}else c.lineTo(a,b);
      prev={t,x:a,y:b};
    }
    finish();
  }
  function spark(id,key,color){
    const f=context(id);if(!f)return;
    const [c,w,h]=f,start=current.uptime-60000;
    const samples=history.filter(s=>s.uptime>=start).map(s=>[s.uptime,s[key]]);
    const values=samples.map(p=>p[1]).filter(valid);
    if(!values.length)return;
    const min=Math.min(...values),max=Math.max(...values);
    series(c,samples,t=>2+(t-start)/60000*(w-5),v=>max===min?h/2:5+(max-v)/(max-min)*(h-10),color,h);
  }
  function plots(){
    if(!current||!visible)return;
    const keyColors=[themeColor('green'),themeColor('cool')];
    spark('sysRamLine','free',themeColor('purple'));
    spark('sysThermalLine','dieC',themeColor('amber'));
    const f=context('sysChart');if(!f)return;
    const [c,w,h]=f,start=current.uptime-range*1000;
    const rows=history.filter(s=>s.uptime>=start);
    const peak=Math.max(0,...rows.flatMap(s=>s.cpu).filter(valid));
    const ceiling=[5,10,20,40,60,80,100].find(v=>v>=peak)||100;
    const x=t=>34+(t-start)/(range*1000)*(w-40),y=v=>8+(1-v/ceiling)*(h-40);
    const grid=themeColor('line'),muted=themeColor('muted');
    c.font='11px DM';c.fillStyle=muted;c.textBaseline='middle';
    for(let i=0;i<=4;i++){
      const n=ceiling*i/4,vy=y(n);
      line(c,34,vy,w-5,vy,grid);
      c.fillText(+n.toFixed(2)+'%',0,vy);
    }
    c.textAlign='right';
    for(let i=0;i<=4;i++){
      const seconds=range*i/4;
      c.textAlign=i===4?'left':i?'center':'right';
      const ago=seconds<60?seconds+'s':Math.floor(seconds/60)+'m'+(seconds%60||'');
      c.fillText(i?'−'+ago:'Latest',x(current.uptime-seconds*1000),h-9);
    }
    current.cpu.forEach((v,i)=>series(c,rows.map(r=>[r.uptime,r.cpu[i]]),x,y,keyColors[i],y(0)));
    write('sysPeak',rows.some(s=>s.cpu.some(valid))?'Peak '+percent(peak):'');
    const point=$('sysPoint');
    point.hidden=true;
    if(cursorX==null||cursorX<30||cursorX>w)return;
    const closest=rows.reduce((a,b)=>Math.abs(x(a.uptime)-cursorX)<Math.abs(x(b.uptime)-cursorX)?a:b);
    const at=x(closest.uptime);
    if(Math.abs(at-cursorX)>Math.max(8,w/range))return;
    line(c,at,4,at,y(0),muted);
    point.textContent=Math.round((current.uptime-closest.uptime)/1000)+' s ago\n'+closest.cpu.map((v,i)=>'Core '+i+'   '+percent(v)).join('\n');
    point.hidden=false;
    point.style.left=clamp(at+(at>w/2?-point.offsetWidth-9:9),1,w-point.offsetWidth-1)+'px';
    point.style.top='12px';
  }
  function report(){
    if(!current)return;
    const snapshot={};
    for(const k of ['board','revision','cores','mhz','version','idf','reset','dieC','flashBytes','configuredBytes',
      'appBytes','partitionBytes','heap','psram','nvs','uptime','taskCount','windowMs','cpu','tasks'])snapshot[k]=current[k];
    const payload={source:demo?'simulation':'board',readAt:new Date(lastRead).toISOString(),snapshot,history};
    const url=URL.createObjectURL(new Blob([JSON.stringify(payload,null,2)],{type:'application/json'}));
    const a=element('a');a.download='radar-system-'+(demo?'demo-':'')+lastRead+'.json';a.href=url;a.click();
    setTimeout(()=>URL.revokeObjectURL(url),10000);
  }
  function init(){
    $('sysPause').onclick=()=>{
      paused=!paused;pauseButton();
      if(paused){stop();status('Paused · Board continues running','var(--amber)');}
      else{status('Refreshing…','var(--muted)');poll();}
    };
    $('sysReport').onclick=report;
    $('sysRanges').onclick=e=>{
      const b=e.target.closest('button');if(!b)return;
      range=+b.dataset.seconds;selectGroup('sysRanges','seconds',range);plots();
    };
    $('sysUnits').onclick=e=>{
      const b=e.target.closest('button');if(!b)return;
      unit=b.dataset.unit;selectGroup('sysUnits','unit',unit);render();
    };
    $('sysChart').onpointermove=$('sysChart').onpointerdown=e=>{
      cursorX=e.clientX-e.currentTarget.getBoundingClientRect().left;plots();
    };
    $('sysChart').onpointerleave=()=>{cursorX=null;plots();};
    window.addEventListener('resize',plots);
    document.addEventListener('visibilitychange',()=>{if(visible)poll();});
  }
  return {init,route};
})();
