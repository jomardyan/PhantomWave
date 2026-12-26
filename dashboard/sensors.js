'use strict';
window.SensorView=(()=>{
  const {models,key,pins,assignments}=SensorSetup;
  const fields={
    temperature:['Temperature','°C','green'], humidity:['Humidity','%','cool'],
    pressure:['Pressure','hPa','purple'], light:['Light','lx','amber'],
    soil:['Soil moisture','raw','green'], analog:['Analog input','raw','cool'],
    motion:['Motion','','purple',['Still','Motion']],input:['Input','','cool',['Inactive','Active']],
    output:['Output','','green',['Off','On']]
  };
  const names={waiting:'Waiting',disabled:'Disabled',error:'Check wiring',stale:'Delayed'};
  const endpoint='/api/sensors',hour=3600000;
  let board,visible=false,paused=false,busy=false,offline=true,lastRead,timer,pending;
  let slot,channel=0,minutes=5,unit='C',cursor=null,inspectedPin,boot;
  const series=new Map();
  const clearedAt=new Map();
  const current=()=>board?.modules.find(m=>m.slot===slot);
  const metric=m=>models[m.type].channels[channel];
  const convert=(k,n)=>k==='temperature'&&unit==='F'?n*1.8+32:n;
  const suffix=k=>k==='temperature'?'°'+unit:fields[k][1];
  function format(k,n){
    if(!Number.isFinite(n))return '—';
    return fields[k][3]?.[n]??convert(k,n).toFixed(['temperature','humidity','pressure'].includes(k)?1:0);
  }
  const value=(k,n)=>format(k,n)+(suffix(k)?' '+suffix(k):'');
  const status=m=>m.state==='ok'&&board.uptime-m.at>m.interval*2000+2000?'stale':m.state;

  // File preview and ?demo=1 use a separate virtual board. No GPIO requests.
  let simulated,simStart;
  const outputs=new Map();
  function demoReading(m,at){
    const t=at/1000+m.slot*13;
    const wave=Math.sin(t/27)+.6*Math.cos(t/14)+.23*Math.sin(t/5);
    const v={
      temperature:22.8+.65*wave+.15*rand(t),
      humidity:48-3.6*wave+.6*rand(t),pressure:1013+.7*Math.sin(t/39)+.2*wave,
      light:Math.round(425+72*wave+24*rand(t)),soil:Math.round(1724+30*wave+9*rand(t)),
      analog:Math.round(2145+644*wave),motion:+(t%70<9),input:+(t%43<20),output:outputs.get(m.slot)?.on?1:0
    };
    return models[m.type].channels.map(k=>+((m.invert&&k!=='output')?1-v[k]:v[k]).toFixed(2));
  }
  function simulate(){
    if(!simulated){
      simStart=Date.now()-hour*2;
      const examples=[
        ['bme280','Room climate',8,9,118],['bh1750','Window light',8,9,35],
        ['soil','Planter',4],['pir','Hall motion',12],['output','Desk LED',16]
      ].map(([type,name,pin,pin2=0,address=0],i)=>({slot:i+1,name,type,pin,pin2,address,
        enabled:true,invert:false,interval:i<3?2:1}));
      simulated=read('sensorModules',examples);
      if(!Array.isArray(simulated)||simulated.some(m=>!m||!Object.hasOwn(models,m.type)||!Number.isInteger(m.interval)||m.interval<1||m.interval>60))simulated=examples;
    }
    const uptime=Date.now()-simStart;
    const modules=simulated.map(m=>{
      const step=m.interval*1000;
      const at=m.enabled?Math.max(uptime-uptime%step,outputs.has(m.slot)?outputs.get(m.slot).at:0):0;
      if(!board&&m.enabled){
        const points=[];
        for(let t=at-hour;t<at;t+=step)points.push({at:t,values:demoReading(m,t)});
        series.set(m.slot,points);
      }
      return {...m,at,state:m.enabled?'ok':'disabled',values:m.enabled?demoReading(m,at):[]};
    });
    return {board:'ESP32-S3',session:'demo',uptime,modules,
      pins:[1,2,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,21,47],adc:[1,2,4,5,6,7,8,9,10]};
  }
  function demoWrite(command){
    if('on' in command){
      outputs.set(command.slot,{at:Date.now()-simStart,on:command.on});
      return;
    }
    outputs.delete(command.slot);
    simulated=simulated.filter(m=>m.slot!==command.slot);
    if(!command.remove)simulated.push(command);
    simulated.sort((a,b)=>a.slot-b.slot);
    storeLocal('sensorModules',simulated);
  }

  function receive(next){
    if(!Number.isFinite(next?.uptime)||!Array.isArray(next.pins)||!Array.isArray(next.adc)||
       !Array.isArray(next.modules)||next.modules.some(m=>!Object.hasOwn(models,m.type)||
       !Array.isArray(m.values)||!Number.isFinite(m.at)||!Number.isInteger(m.interval)||
       (m.state==='ok'&&(m.values.length!==models[m.type].channels.length||!m.values.every(Number.isFinite)))))
      throw Error('Invalid board snapshot');
    const reset=board&&(board.session!==next.session||board.uptime>next.uptime);
    if(reset){series.clear();clearedAt.clear();slot=undefined;cursor=null;}
    for(const m of board?.modules||[]){
      if(key(next.modules.find(v=>v.slot===m.slot))!==key(m)){
        series.delete(m.slot);
        clearedAt.delete(m.slot);
        if(m.slot===slot){channel=0;cursor=null;}
      }
    }
    const changed=!board||reset||key(board.oled)!==key(next.oled)||
      board.modules.map(key).join('|')!==next.modules.map(key).join('|')||
      board.modules.some((m,i)=>m.slot!==next.modules[i]?.slot);
    board=next;
    lastRead=Date.now();
    boot=lastRead-board.uptime;
    offline=false;
    for(const m of board.modules){
      if(!series.has(m.slot))series.set(m.slot,[]);
      const rows=series.get(m.slot);
      if(m.at&&m.at>(rows.at(-1)?.at??clearedAt.get(m.slot)??0))rows.push({at:m.at,values:m.values});
      while(rows.length&&(rows[0].at<board.uptime-hour||rows.length>3601))rows.shift();
    }
    if(!current()){slot=board.modules[0]?.slot;channel=0;cursor=null;}
    if(changed)layout();
    render();
  }
  function stop(){
    clearTimeout(timer);
    pending?.abort();
    pending=null;
  }
  async function poll(){
    stop();
    if(!visible||paused||busy||document.hidden)return;
    const controller=pending=new AbortController();
    const timeout=setTimeout(()=>controller.abort(),4500);
    try{
      let data;
      if(demo)data=simulate();
      else{
        const response=await fetch(endpoint,{cache:'no-store',signal:controller.signal});
        if(!response.ok)throw Error('Missing sensor data');
        data=await response.json();
      }
      if(controller===pending)receive(data);
    }catch{
      if(controller===pending){offline=true;render();}
    }finally{
      clearTimeout(timeout);
      if(controller===pending){
        pending=null;
        timer=setTimeout(poll,1000);
      }
    }
  }
  async function submit(command){
    if(offline||paused||busy)throw Error('Resume live readings before making changes.');
    stop();
    busy=true;render();
    const controller=new AbortController(),timeout=setTimeout(()=>controller.abort(),7500);
    try{
      if(demo)demoWrite(command);
      else{
        const response=await fetch(endpoint,{method:'POST',headers:{'Content-Type':'application/json'},
          signal:controller.signal,body:JSON.stringify(command)});
        const reply=await response.json();
        if(!response.ok||!reply.ok)throw Error(reply.error||'The board rejected this change.');
      }
      if(!('on' in command)){
        if(!command.remove){slot=command.slot;channel=0;cursor=null;}
        toast(command.remove?'Module removed.':demo?'Demo module saved in this browser.':'Module saved on the board.');
      }
    }catch(error){
      if(error.name!=='Error')throw Error('Could not confirm the change. Check the board before retrying.');
      throw error;
    }finally{
      clearTimeout(timeout);
      busy=false;offline=true;
      poll();
    }
  }
  function route(name){
    visible=name==='sensors';
    stop();
    if(!visible){$('sensorEditor').close();return;}
    paused=false;cursor=null;offline=true;
    render();
    poll();
  }
  function choose(id){
    slot=id;channel=0;cursor=null;render();
    if(matchMedia('(max-width:760px)').matches){
      $('sensorTitle').focus({preventScroll:true});
      $('sensorTitle').scrollIntoView({block:'start'});
    }
  }
  function pinInfo(){
    const n=inspectedPin;
    const use=$('sensorUsePin');
    use.hidden=true;
    if(n==null){
      write('sensorPinInfo','Select a pin to check its role. Only supported GPIOs are shown.');
      return;
    }
    const owners=assignments(board).filter(m=>m.enabled&&(m.pin===n||m.pin2===n));
    const editable=owners.filter(m=>m.slot);
    const role=owners.map(m=>(m.pin2?(n===m.pin?'SDA':'SCL')+' · ':'')+m.name).join(', ');
    write('sensorPinInfo','GPIO '+n+' · '+(role||'Available')+(board.adc.includes(n)?' · ADC1':'')+(!board.pins.includes(n)?' only':''));
    if(!owners.length&&board.modules.length<6){
      use.hidden=false;
      use.textContent='Use GPIO '+n;
      use.onclick=()=>SensorSetup.open(board.adc.includes(n)?'analog':'digital',undefined,n);
    }else if(editable.length===1){
      use.hidden=false;
      use.textContent='Edit module';
      use.onclick=()=>SensorSetup.open(editable[0].type,editable[0]);
    }
  }
  function layout(){
    $('sensorStart').hidden=!!board.modules.length;
    $('sensorDashboard').hidden=!board.modules.length;
    $('sensorBoard').hidden=false;
    write('sensorChip',board.board);
    write('sensorCount',board.modules.length+' of 6');
    $('sensorList').replaceChildren();
    for(const m of board.modules){
      const model=models[m.type],k=model.channels[0];
      const b=document.createElement('button');
      b.dataset.slot=m.slot;
      b.style.setProperty('--ink','var(--'+fields[k][2]+')');
      b.innerHTML='<span class="sensorIcon">'+icon(model.icon)+'</span><span class="sensorName"><b></b><small></small></span><strong></strong>';
      b.querySelector('b').textContent=m.name;
      b.querySelector('small').textContent=model.title+' · '+(m.pin2?'I²C':'GPIO '+m.pin);
      b.onclick=()=>choose(m.slot);
      $('sensorList').append(b);
    }
    const all=[...new Set([...board.pins,...board.adc])].sort((a,b)=>a-b);
    const assigned=assignments(board).filter(m=>m.enabled);
    inspectedPin=null;
    $('sensorPins').replaceChildren();
    for(const n of all){
      const m=assigned.find(m=>m.pin===n||m.pin2===n);
      const b=document.createElement('button');
      let role='Free';
      if(m?.pin2)role=m.pin===n?'SDA':'SCL';
      else if(m)role=m.type==='output'?'OUT':models[m.type].adc?'ADC':models[m.type].binary?'IN':'DATA';
      b.dataset.pin=n;
      b.innerHTML='<b></b><small>'+role+'</small>';
      b.firstChild.textContent=n;
      b.setAttribute('aria-label','GPIO '+n+' · '+role);
      if(m)b.className='assigned';
      b.onclick=()=>{inspectedPin=n;selectGroup('sensorPins','pin',n);pinInfo();};
      $('sensorPins').append(b);
    }
    pinInfo();
    $('sensorMetrics').replaceChildren();
  }
  function render(){
    const locked=offline||paused||busy;
    $('sensorPause').disabled=busy||!board;
    $('sensorPause').innerHTML=icon(paused?'play':'pause')+(paused?'Resume':'Pause');
    $('sensorAdd').disabled=locked||board?.modules.length>=6;
    $('sensorUsePin').disabled=locked;
    $('sensorEdit').disabled=locked;
    $('sensorCatalog').inert=locked;
    let message=demo?'Demo · Simulated readings':'Live · Refreshing every second';
    if(offline)message=board?'Last update '+clock(lastRead)+' · Retrying…':'Waiting for sensor data · Retrying…';
    if(paused)message='Paused at '+clock(lastRead)+' · Board continues sampling';
    if(busy)message='Saving…';
    $('sensorStatus').style.setProperty('--status',locked||demo?'var(--amber)':'var(--green)');
    write('sensorStatus',message);
    const m=current();
    if(!m)return;
    selectGroup('sensorList','slot',slot);
    board.modules.forEach((v,i)=>{
      const row=$('sensorList').children[i],k=models[v.type].channels[0];
      const state=status(v);
      row.querySelector('strong').textContent=state==='ok'?value(k,v.values[0]):names[state];
      row.dataset.state=state;
    });
    const model=models[m.type],k=metric(m),state=status(m);
    write('sensorTitle',m.name);
    write('sensorMeta',model.title+' · '+pins(m)+' · '+m.interval+' s');
    const metrics=$('sensorMetrics');
    if(metrics.dataset.type!==m.type||!metrics.childElementCount){
      metrics.dataset.type=m.type;
      metrics.replaceChildren();
      model.channels.forEach((field,index)=>{
        const b=document.createElement('button');
        b.dataset.channel=index;
        b.style.setProperty('--ink','var(--'+fields[field][2]+')');
        b.innerHTML='<span>'+fields[field][0]+'</span><strong></strong>';
        b.onclick=()=>{channel=index;cursor=null;render();};
        metrics.append(b);
      });
    }
    model.channels.forEach((field,i)=>{
      metrics.children[i].querySelector('strong').textContent=state==='ok'?value(field,m.values[i]):'—';
    });
    selectGroup('sensorMetrics','channel',channel);
    const toggle=$('sensorSwitch');
    toggle.hidden=m.type!=='output';
    toggle.disabled=locked||state!=='ok';
    toggle.setAttribute('aria-checked',String(!!m.values[0]));
    toggle.textContent=m.values[0]?'Turn off':'Turn on';
    const notices={disabled:'Disabled. Edit this module to resume sampling.',waiting:'Waiting for the first sample.',
      stale:'Reading delayed. Showing earlier samples.',error:'No reading. Check the sensor model, power, pins and address.'};
    $('sensorNotice').hidden=state==='ok';
    write('sensorNotice',notices[state]||'');
    $('sensorUnits').hidden=k!=='temperature';
    selectGroup('sensorUnits','unit',unit);
    selectGroup('sensorRanges','minutes',minutes);
    plot();
  }

  function windowRows(m){
    return series.get(m.slot).filter(r=>r.at>=board.uptime-minutes*60000);
  }
  function plot(){
    const m=current();
    if(!visible||!m)return;
    const frame=context('sensorChart');
    if(!frame)return;
    const [c,w,h]=frame,k=metric(m),color=themeColor(fields[k][2]),binary=fields[k][3];
    const rows=windowRows(m),good=rows.filter(r=>r.values.length);
    const numbers=good.map(r=>r.values[channel]);
    const tip=$('sensorPoint');
    tip.hidden=true;
    $('sensorClear').disabled=!series.get(m.slot).length;
    $('sensorExport').disabled=!good.length;
    $('sensorNoData').hidden=!!good.length;
    write('sensorNoData','No readings in this window');
    const latest=good.at(-1);
    write('sensorSamples',good.length+' sample'+(good.length===1?'':'s')+(latest?' · Last at '+clock(boot+latest.at):''));
    if(!numbers.length){write('sensorStats','');return;}
    const min=Math.min(...numbers),max=Math.max(...numbers);
    const avg=numbers.reduce((a,b)=>a+b)/numbers.length;
    write('sensorStats',binary?binary[1]+' in '+Math.round(avg*100)+'% of samples':
      'Min '+format(k,min)+'   ·   Avg '+format(k,avg)+'   ·   Max '+value(k,max));
    const span=minutes*60000,start=board.uptime-span;
    const step=Math.max((max-min)/4,['temperature','humidity','pressure'].includes(k)?.1:1);
    const scale=10**Math.floor(Math.log10(step));
    const tick=binary?1:Math.ceil(step/scale)*scale;
    const lower=binary?0:Math.floor(min/tick)*tick-(max===min?2*tick:0);
    const ticks=binary?1:Math.max(4,Math.ceil((max-lower)/tick));
    const left=binary?48:46,right=w-8,bottom=h-28;
    const x=t=>left+(t-start)/span*(right-left);
    const y=n=>bottom-(n-lower)/(ticks*tick)*(bottom-14);
    const grid=themeColor('line'),muted=themeColor('muted');
    c.font='11px DM';c.textBaseline='middle';c.textAlign='left';
    for(let i=0;i<=ticks;i++){
      const n=lower+i*tick,vy=y(n);
      line(c,left,vy,right,vy,grid);
      c.fillStyle=muted;
      c.fillText(binary?binary[i]:format(k,n),0,vy,left-5);
    }
    const divisions=w<420?2:4;
    for(let i=0;i<=divisions;i++){
      const seconds=minutes*60*(divisions-i)/divisions;
      c.textAlign=!i?'left':i===divisions?'right':'center';
      const label=seconds<60?seconds+'s':Math.floor(seconds/60)+'m'+(seconds%60?seconds%60+'s':'');
      c.fillText(seconds?'−'+label:'Latest',x(board.uptime-seconds*1000),h-8);
    }
    const fill=c.createLinearGradient(0,0,0,bottom);
    fill.addColorStop(0,color);fill.addColorStop(1,'transparent');
    let first,previous;
    function finish(){
      if(!previous)return;
      const end=x(previous.at),v=y(previous.values[channel]);
      c.strokeStyle=color;c.lineWidth=2;c.lineJoin='round';c.stroke();
      c.lineTo(end,bottom);c.lineTo(first,bottom);c.closePath();c.fillStyle=fill;
      c.globalAlpha=.3;c.fill();c.globalAlpha=1;
      circle(c,end,v,3,color);
      previous=null;
    }
    for(const row of rows){
      if(!row.values.length){finish();continue;}
      if(previous&&row.at-previous.at>m.interval*1500+500)finish();
      const a=x(row.at),b=y(row.values[channel]);
      if(!previous){first=a;c.beginPath();c.moveTo(a,b);}
      else{
        if(binary)c.lineTo(a,y(previous.values[channel]));
        c.lineTo(a,b);
      }
      previous=row;
    }
    finish();
    if(cursor===null)return;
    const target=good.reduce((a,b)=>Math.abs(a.at-cursor)<Math.abs(b.at-cursor)?a:b);
    const at=x(target.at),v=target.values[channel];
    line(c,at,4,at,bottom,muted);
    circle(c,at,y(v),4,color,themeColor('panel'),1.5);
    write('sensorPoint',clock(boot+target.at)+' · '+value(k,v));
    tip.hidden=false;
    tip.style.left=clamp(at-tip.offsetWidth/2,0,w-tip.offsetWidth)+'px';
    tip.style.top=(y(v)<60?bottom-38:6)+'px';
  }
  function csv(){
    const m=current(),channels=models[m.type].channels;
    const headers=channels.map(k=>k+(fields[k][1]?'_'+fields[k][1]:''));
    const lines=[['source','estimated_utc','uptime_ms','slot','type','name','gpio','scl','address','state',...headers]];
    for(const row of windowRows(m)){
      lines.push([demo?'simulation':'board',new Date(boot+row.at).toISOString(),row.at,
        slot,m.type,m.name,m.pin,m.pin2||'',m.address||'',row.values.length?'ok':'error',
        ...(row.values.length?row.values:channels.map(()=>'') )]);
    }
    // Board names are restricted to ASCII. Protect spreadsheet formula prefixes too.
    const escapeCell=v=>typeof v==='string'&&/^[=+@-]/.test(v)?"'"+v:v;
    const file=lines.map(r=>r.map(escapeCell).join(',')).join('\r\n')+'\r\n';
    const a=document.createElement('a');
    a.href=URL.createObjectURL(new Blob([file],{type:'text/csv;charset=utf-8'}));
    a.download='radar-'+(demo?'demo-':'')+m.type+'-'+slot+'-'+lastRead+'.csv';
    a.click();setTimeout(()=>URL.revokeObjectURL(a.href),10000);
  }
  function init(){
    $('sensorDemo').hidden=demo;
    SensorSetup.init(()=>board,submit);
    $('sensorEdit').onclick=()=>SensorSetup.open(current().type,current());
    $('sensorPause').onclick=()=>{
      paused=!paused;
      if(paused)stop();
      else{offline=true;poll();}
      render();
    };
    $('sensorSwitch').onclick=async()=>{
      try{await submit({slot,on:!current().values[0]});}
      catch(e){toast(e.message);}
    };
    $('sensorRanges').onclick=e=>{
      const b=e.target.closest('button');
      if(b){minutes=+b.dataset.minutes;cursor=null;render();}
    };
    $('sensorUnits').onclick=e=>{
      const b=e.target.closest('button');
      if(b){unit=b.dataset.unit;render();}
    };
    $('sensorClear').onclick=()=>{
      const selected=slot,rows=series.get(selected);
      modal('Clear module history?','<p>Clear all readings for this module in this tab. The saved configuration stays on the board.</p>','Clear history',()=>{
        if(rows!==series.get(selected))return;
        clearedAt.set(selected,board.uptime);
        rows.length=0;cursor=null;plot();
      });
    };
    $('sensorExport').onclick=csv;
    const canvas=$('sensorChart');
    canvas.onpointermove=canvas.onpointerdown=e=>{
      const box=canvas.getBoundingClientRect();
      const left=fields[metric(current())][3]?48:46;
      cursor=board.uptime-minutes*60000*clamp((box.right-8-e.clientX)/(box.width-left-8),0,1);
      plot();
    };
    canvas.onpointerleave=e=>{if(e.pointerType==='mouse'){cursor=null;plot();}};
    canvas.onblur=()=>{cursor=null;plot();};
    canvas.onkeydown=e=>{
      if(!['ArrowLeft','ArrowRight','Escape'].includes(e.key))return;
      e.preventDefault();
      const times=windowRows(current()).filter(r=>r.values.length).map(r=>r.at);
      if(!times.length||e.key==='Escape')cursor=null;
      else if(e.key==='ArrowLeft')cursor=times.findLast(t=>t<(cursor??Infinity))??times[0];
      else cursor=times.find(t=>t>(cursor??0))??times.at(-1);
      plot();
    };
    window.addEventListener('resize',plot);
    document.addEventListener('visibilitychange',()=>{
      if(!visible||paused)return;
      if(!document.hidden){offline=true;render();}
      poll();
    });
  }
  return {init,route};
})();
