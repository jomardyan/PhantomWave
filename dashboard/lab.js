'use strict';
window.RadarLab = (() => {
  const modes={
    replay:['Ghost Replay','Rewind a minute of CSI and compare two takes.','#51e4cc'],
    sculpture:['Wi-Fi Sculpture','Orbit a 3D landscape shaped by 24 frequency bands.','#8eb0ff'],
    dna:['Motion DNA','Compare the shape and rhythm of motion events.','#c196ff'],
    gestures:['Gesture control','Teach a movement sequence to trigger an automation.','#70ddf5'],
    memory:['Room memory','Learn and compare quiet room configurations.','#ffba7d'],
    mapping:['Sensitivity map','Walk a grid to measure which areas respond.','#63e4ad'],
    stealth:['Stealth challenge','Cross the room without tripping the sensor.','#ffd078'],
    noise:['Environmental learning','Learn recurring disturbances and filter alerts.','#86acff'],
    micro:['Micro-motion','Explore small, periodic changes in the channel.','#f399cb'],
    painting:['Light painting','Turn a recording into high-resolution generative art.','#d6afef']
  };
  const names=Object.keys(modes), TAU=Math.PI*2;
  let mode='',built=false,gamePending=false,gamePreview=null,gameStart=0,gameHits=0;
  let galleryAt=0,scope='',cache=[],library=[],chosen='',dnaKey='',dnaFrame=null;
  let clip=null,shadow=null,playing=false,position=0,last=0,loop=0,span=60000,clipSource='';
  const panel=k=>$('lab-'+k);
  const recent=()=>historyData.filter(v=>v.t>=Date.now()-60000);
  const isSample=v=>v&&Number.isFinite(v.t)&&Number.isFinite(v.a)&&Array.isArray(v.b)&&v.b.length===24;
  const html=(el,content)=>{el.innerHTML=content;};
  function option(select,text,value){select.add(new Option(text,value));}
  function configKey(k){return 'lab-v3-'+scope+'-'+k;}
  function save(k,value){
    try{localStorage.setItem(storageKey+configKey(k),JSON.stringify(value));return true;}
    catch{toast('Storage is full or unavailable. Changes last only in this tab.');return false;}
  }
  function changeScope(){
    const next=demo?'demo':state.linkId;
    if(!next||next==='00000000'||next===scope)return;
    scope=next;clip=shadow=null;clipSource='';playing=false;chosen=dnaKey='';dnaFrame=null;
    const clips=read(configKey('clips'),[]),saved=read(configKey('dna'),[]);
    cache=Array.isArray(clips)?clips.filter(x=>x&&Array.isArray(x.rows)&&x.rows.some(isSample)).slice(0,6):[];
    library=Array.isArray(saved)?saved.filter(v=>v&&v.dna?.length===24).slice(0,24):[];
    if(built){clipMenus();dnaMenus();}
  }

  // Decorative thumbnails. Only the preview terrain uses live observations.
  function tile(k){
    const frame=context('tile-'+k);if(!frame)return;
    const [c,w,h]=frame,col=modes[k][2],scale=Math.min(w/280,h/140);
    c.translate(w*.5,h*.52);c.scale(scale,scale);c.lineJoin='round';
    function path(points,color=col,width=1,opacity=1){
      c.globalAlpha=opacity;c.beginPath();c.strokeStyle=color;c.lineWidth=width;
      points.forEach(([x,y],i)=>i?c.lineTo(x,y):c.moveTo(x,y));c.stroke();
    }
    const run=(n,f)=>Array.from({length:n},(_,i)=>f(i));
    if(k==='sculpture'||k==='replay'){
      const records=recent().filter(isSample).slice(-20);
      for(let j=0;j<20;j++){
        const d=records[j-(20-records.length)];
        path(run(96,i=>{
          const x=i/95*2-1;
          const v=k==='replay'?(d?d.b[Math.floor(i/4)]*.43:0):
            (Math.sin(x*7-j*.25)+1)*17*Math.exp(-x*x*2)+11*Math.cos(4*x+j*.15);
          return [x*165+(j-10)*2.8, (j-10)*4+12-v-6*Math.sin(x*4+j*.21)];
        }),j%6===0?'#d4fffc':col,1.15,.22+j*.034);
      }
    }else if(k==='dna'||k==='painting'){
      for(let j=0;j<33;j++)path(run(128,i=>{
        const a=i/127*TAU,r=49-1*j+9*Math.sin(a*(k==='dna'?8:4)+j*.16);
        return [r*Math.cos(a)*(k==='dna'?1:1.55),r*Math.sin(a)];
      }),j%5===0?'#65fce4':j<14?col:'#ed9bc7',.96,.68);
    }else if(k==='stealth'){
      for(let i=0;i<36;i++)path([46,53].map(r=>[r*Math.cos(i/36*TAU),r*Math.sin(i/36*TAU)]),i<12?col:'#61d7bd',1.8);
      path([[0,-30],[23,-20],[20,10],[0,30],[-20,10],[-23,-20],[0,-30]],col,2);
      path([[-9,-2],[-2,5],[11,-9]],col,2);
    }else if(k==='memory'){
      for(let j=0;j<10;j++){
        const x=(j-4)*5,y=6-j*1.6;
        path([[-40,39],[-40,-7],[-52,-7],[0,-49],[52,-7],[40,-7],[40,39],[-40,39]]
          .map(([u,v])=>[x+u,y+v]),j===9?'#ffe2be':col,1.3,.16+j*.08);
      }
    }else if(k==='mapping'){
      for(let x=-3;x<=3;x++)for(let y=-2;y<=2;y++){
        const u=(x+y)*18,v=(y-x)*10;
        path([[u-16,v],[u,v-9],[u+16,v],[u,v+9],[u-16,v]],col,1.1,.55);
        c.fillStyle=k==='mapping'&&x===y?'#fee684':col;c.globalAlpha=.12+.65*rand(x*y+x*2+y*7);c.fill();
      }
    }else if(k==='noise'){
      for(let j=-22;j<=22;j++){
        const ht=(7+36*rand(j+23))*(1-Math.abs(j/29));
        path([[j*4,-ht],[j*4,ht]],col,2.4,.4);
      }
      path(run(96,i=>[i*2-96,14*Math.sin(i/9)]),'#73ffe4',2.4);
    }else for(let j=0;j<9;j++)path(run(128,i=>{
      const x=(i-64)/64, f=8;
      if(k==='gestures')return [x*102,Math.cos(x*17+j*.16)*Math.exp(-((Math.abs(x)-.38)**2)*20)*(46-j)+j*2-8];
      return [x*97,Math.cos(x*f+j*.19)*Math.exp(-x*x*2)*(35-j)+j*2-8];
    }),j>4?col:'#7ccefa',1.4,.74);
    c.globalAlpha=1;
  }
  function mount(){
    if(built)return;built=true;
    for(const k of names){
      const [title,desc,ink]=modes[k];
      option($('labSwitch'),title,k);
      $('labGallery').insertAdjacentHTML('beforeend','<a class="card labDoor" style="--ink:'+ink+';--wash:'+ink+'18" href="#lab/'+k+'"><span class="labGo">'+icon('arrow')+'</span><canvas aria-hidden="true" id="tile-'+k+'"></canvas><div><h2>'+title+'</h2><p>'+desc+'</p></div></a>');
      $('labPanels').insertAdjacentHTML('beforeend','<div id="lab-'+k+'" hidden></div>');
    }
    $('labSwitch').onchange=()=>{location.hash='lab/'+$('labSwitch').value;};
    makeReplay();makeDna();makeGame();
    RadarVisuals.mount(panel('sculpture'),panel('painting'));
    RadarSpatial.mount(panel('memory'),panel('mapping'),panel('micro'));
    RadarSignatures.mount(panel('gestures'),panel('noise'));
    window.addEventListener('resize',()=>{galleryAt=0;update();});
  }
  function route(sectionName){
    if(built){
      RadarVisuals.leave();RadarSpatial.leave();RadarSignatures.leave();
      playing=false;cancelAnimationFrame(loop);loop=0;
      if(panel('sculpture').parentElement!==$('labPanels'))$('labPanels').append(panel('sculpture'));
    }
    mode='';if(sectionName!=='lab')return;
    mount();changeScope();
    const key=location.hash.split('/')[1];mode=names.includes(key)?key:'hub';
    const hub=mode==='hub';galleryAt=0;
    write('labTitle',hub?'Signal Lab':modes[mode][0]);
    write('labBlurb',hub?'Ten ways to explore one Wi-Fi link. Choose a tool to begin.':modes[mode][1]);
    $('labSwitch').hidden=$('labBack').hidden=hub;
    $('labTop').querySelector('.actions').hidden=hub;
    $('labSwitch').value=mode;$('labGallery').hidden=!hub;
    for(const k of names)panel(k).hidden=k!==mode;
    if(mode==='replay'){
      $('ghostScene').append(panel('sculpture'));panel('sculpture').hidden=false;
      if(!clip&&lastPacket)take();
    }
    if(mode==='dna')dnaKey='';
    update();
  }
  function update(){
    if(!mode)return;
    changeScope();
    const rows=recent(),s={...state,demo,replay:false};
    const msg=!lastPacket?'Waiting for the ESP32. Saved captures remain available.':
      !validSignal()?'Live measurements paused. '+(s.state==='calibrating'?'Keep still during calibration.':'Check your network and sampling rate.'):
      s.unstable?'Signal is unstable. Wait for steady samples before recording.':'';
    $('labNotice').hidden=!msg;write('labNotice',msg);
    if(mode==='hub'){
      if(performance.now()-galleryAt>700||!galleryAt){names.forEach(tile);galleryAt=performance.now();}
    }else if(mode==='replay'){
      if(!clip&&rows.some(isSample))take();
      if(!playing)showReplay();
    }else if(mode==='dna')showDna();
    else if(mode==='stealth')showGame();
    else if(mode==='painting'||mode==='sculpture')RadarVisuals.render(mode,rows,s);
    else if(mode==='gestures'||mode==='noise')RadarSignatures.render(mode,rows,s);
    else RadarSpatial.render(mode,rows,s);
  }

  function makeReplay(){
    html(panel('replay'),`
      <article class="card labTray labReplay">
       <div class="labLine"><h2><span class="labDot"></span><span id="clipName">No recording yet</span></h2>
       <div class="labTools"><select aria-label="Capture length" id="clipLength"><option value="60">Last 60 s</option><option value="30">Last 30 s</option><option value="10">Last 10 s</option></select>
       <button class="btn" id="takeClip">Capture latest</button></div></div>
       <canvas id="replayPlot" aria-label="Activity for the recording, with a second recording in violet if selected"></canvas>
       <div class="labTools">
        <button class="btn primary" id="playClip">Replay</button>
        <select id="clipSpeed" aria-label="Replay speed"><option value=".25">0.25×</option><option value=".5">0.5×</option><option value="1" selected>1×</option><option value="2">2×</option></select>
        <input id="replaySlider" type="range" min="0" max="60000" step="1" value="0" aria-label="Playback position"><output id="replayTime"></output>
       </div>
       <div class="labTools">
        <button class="btn" id="saveClip">Save take</button>
        <label>Open<select id="clipA"></select></label>
        <label id="compareName">Overlay<select id="clipB"></select></label>
        <button class="btn" id="deleteClip">Delete take</button>
       </div>
       <p id="replayNote" class="labInfo"></p>
      </article>
      <div id="ghostScene"></div>`);
    $('takeClip').onclick=()=>take(true);
    $('clipSpeed').onchange=()=>{last=performance.now();};
    $('replaySlider').oninput=e=>{position=+e.target.value;last=performance.now();showReplay();};
    $('replayPlot').onpointerdown=e=>{
      if(!clip)return;const rect=e.currentTarget.getBoundingClientRect();
      position=clamp((e.clientX-rect.left)/rect.width,0,1)*span;showReplay();
    };
    $('playClip').onclick=()=>{
      if(!clip)return;
      if(position>=span)position=0;
      playing=!playing;last=performance.now();showReplay();
      if(playing&&!loop)loop=requestAnimationFrame(advance);
    };
    $('saveClip').onclick=()=>{
      if(!clip||cache.length>=6)return;
      const take={...clip,id:Date.now(),label:'Take '+clock(clip.rows.at(-1).t)+' · '+(span/1000).toFixed(1)+'s'};
      cache.unshift(take);save('clips',cache);openClip(take);toast('Saved in this browser');
    };
    $('clipA').onchange=e=>{const selected=cache.find(x=>x.id===+e.target.value);if(selected)openClip(selected);else take(true);};
    $('clipB').onchange=e=>{shadow=cache.find(x=>x.id===+e.target.value)||null;showReplay();};
    $('deleteClip').onclick=()=>modal('Delete this take?','Remove the selected recording from this browser.','Delete',()=>{
      cache=cache.filter(x=>x.id!==clip.id);save('clips',cache);
      openClip(cache[0]||null);if(!clip)take();
    });
    clipMenus();
  }
  function clipMenus(){
    const a=$('clipA'),b=$('clipB');a.replaceChildren();b.replaceChildren();
    option(a,'Latest capture','');option(b,'Off','');
    for(const x of cache){option(a,x.label,x.id);if(x.id!==clip?.id)option(b,x.label,x.id);}
    a.value=clip?.id||'';b.value=shadow?.id||'';
  }
  function take(explicit=false){
    const rows=recent().filter(x=>x.t>=Date.now()-+$('clipLength').value*1000);
    if(rows.filter(isSample).length<2){
      if(explicit)toast('Wait for a few good samples before capturing.');
      clipMenus();return;
    }
    openClip({id:0,rows:rows.map(x=>({...x,b:x.b?.slice()||null})),label:'Captured '+clock(rows.at(-1).t)});
  }
  function openClip(value){
    playing=false;clip=value;shadow=null;
    span=clip?Math.max(1,clip.rows.at(-1).t-clip.rows[0].t):1;
    position=span;clipSource=clip?.label||'';
    clipMenus();showReplay();
  }
  function advance(now){
    loop=0;if(!playing||mode!=='replay'||!clip)return;
    if(now-last>48){
      position=Math.min(span,position+(now-last)*+$('clipSpeed').value);
      if(position===span)playing=false;
      last=now;showReplay();
    }
    if(playing)loop=requestAnimationFrame(advance);
  }
  function showReplay(){
    const v=clip?.rows||[];
    $('playClip').disabled=$('replaySlider').disabled=!clip;
    $('saveClip').disabled=!clip||!!clip.id||cache.length>=6;
    $('deleteClip').disabled=!clip?.id;
    $('clipB').disabled=!clip||$('clipB').options.length===1;
    write('clipName',clipSource||'Waiting for usable samples');
    write('playClip',playing?'Pause':position>=span?'Replay':'Play');
    $('replaySlider').max=span;$('replaySlider').value=position;
    write('replayTime',clip?(position/1000).toFixed(1)+' / '+(span/1000).toFixed(1)+' s':'—');
    write('replayNote',shadow?'Mint and violet traces start together. The 3D view follows the mint trace.':
      'Capture freezes the recent signal. Save up to six takes in this browser and select another to compare.');
    const sub=clip?v.filter(row=>row.t-v[0].t<=position):[];
    const f=context('replayPlot');
    if(f){
      const [c,w,h]=f;
      const grid=themeColor('line');
      for(let j=0;j<=4;j++)line(c,0,h*j/4,w,h*j/4,grid,1);
      const plot=(set,col)=>{
        c.beginPath();let prev;
        for(const row of set){
          let x=(row.t-set[0].t)/span*w;
          if(x>w)break;
          if(!isSample(row)){prev=null;continue;}
          const y=h-5-row.a*(h-10)/100;
          if(!prev||row.t-prev.t>1100)c.moveTo(x,y);else c.lineTo(x,y);
          prev=row;
        }
        c.strokeStyle=col;c.lineWidth=2;c.stroke();
      };
      if(clip)plot(v,themeColor('green'));if(shadow)plot(shadow.rows,themeColor('purple'));
      const x=position/span*w;
      c.fillStyle=themeColor('bg');c.globalAlpha=.44;c.fillRect(x,0,w-x,h);c.globalAlpha=1;
      line(c,x,0,x,h,themeColor('text'),1.4);
    }
    RadarVisuals.render('sculpture',sub,{...state,replay:true,demo,activity:sub.at(-1)?.a||0});
  }

  function makeDna(){
    html(panel('dna'),`
      <div class="labColumns">
      <article class="card labArt"><canvas id="dnaCanvas" aria-label="Circular fingerprint of the 24 Wi-Fi bands"></canvas>
       <div class="labCaption" id="dnaCaption">Waiting for a motion event</div></article>
      <article class="card padded">
        <h2>Motion fingerprint</h2>
        <label for="dnaEvent">Recorded event</label><select class="labWide" id="dnaEvent"></select>
        <div class="labMetrics"><div><small>Duration</small><strong id="dnaDuration">—</strong></div><div><small>Peak activity</small><strong id="dnaPeak">—</strong></div><div><small>Pulses</small><strong id="dnaPulses">—</strong></div></div>
        <div class="labAction"><input type="text" class="labInput" id="dnaName" aria-label="Fingerprint name" placeholder="Name this motion" maxlength="32"><button class="btn primary" id="saveDna">Save print</button></div>
        <div class="labSplit"><h2>My library</h2>
         <div class="labAction"><select id="dnaLibrary" aria-label="Compare with saved fingerprint"></select><button class="btn" id="deleteDna">Remove</button></div>
         <p id="dnaMatch"></p>
        </div>
        <p class="labInfo">Each spoke represents one frequency band. Compare mean band activity, peak, duration and rhythm. Violet shows the saved print. Similarity cannot identify a person. Up to 24 prints stay in this browser.</p>
      </article></div>`);
    $('dnaEvent').onchange=e=>{chosen=e.target.value;showDna();};
    $('dnaLibrary').onchange=showDna;
    $('saveDna').onclick=()=>{
      if(!dnaFrame||library.length>=24)return;
      const label=$('dnaName').value.trim()||'Motion '+clock(dnaFrame.time);
      const item={...dnaFrame,id:Date.now(),label};
      library.unshift(item);save('dna',library);$('dnaName').value='';dnaMenus();showDna();toast('Fingerprint saved in this browser');
    };
    $('deleteDna').onclick=()=>{
      const id=+$('dnaLibrary').value;
      modal('Remove fingerprint?','This removes the selected print from this browser.','Remove',()=>{
        library=library.filter(v=>v.id!==id);save('dna',library);dnaMenus();showDna();
      });
    };
    dnaMenus();
  }
  function dnaMenus(){
    const m=$('dnaLibrary');m.replaceChildren();
    if(!library.length)option(m,'No saved prints','');
    for(const rec of library)option(m,rec.label,rec.id);
    $('deleteDna').disabled=m.disabled=!library.length;
  }
  function similarity(a,b){
    const spectral=Math.sqrt(a.dna.reduce((v,n,i)=>v+(n-b.dna[i])**2,0)/24);
    const delta=(key)=>Math.abs(a[key]-b[key])/Math.max(1,a[key],b[key]);
    return Math.max(0,Math.round(100-.60*spectral-.1*Math.abs(a.peak-b.peak)-18*delta('duration')-12*delta('pulses')));
  }
  function showDna(){
    const list=events.filter(e=>e.type==='motion'&&e.dna?.length===24&&!e.interrupted&&e.link===scope);
    const m=$('dnaEvent'),key=list.map(e=>e.time).join('-');
    if(key!==dnaKey||!m.options.length){
      dnaKey=key;m.replaceChildren();
      option(m,list.length?'Latest motion':'Awaiting motion','');
      for(const row of list)option(m,day(row.time)+' · '+clock(row.time)+' · '+(row.match==='human'?'Walking':row.match==='object'?'Object':'Motion'),row.time);
      if(!list.some(row=>String(row.time)===chosen))chosen='';
      m.value=chosen;
    }
    const a=dnaFrame=list.find(row=>String(row.time)===chosen)||list[0],b=library.find(r=>r.id===+$('dnaLibrary').value);
    $('saveDna').disabled=!a||library.length>=24;
    write('dnaDuration',a?shortTime(a.duration,true):'—');write('dnaPeak',a?a.peak+'/100':'—');write('dnaPulses',a?a.pulses:'—');
    write('dnaMatch',a&&b?similarity(a,b)+' / 100 similarity':b?'Saved print':'Save a motion to compare');
    write('dnaCaption',a?day(a.time)+' · '+clock(a.time)+' · 24 bands':b?b.label:'Walk across the Wi-Fi link to create a print');
    const f=context('dnaCanvas');if(!f)return;
    const [c,w,h]=f,R=Math.min(h,w)*.40;c.translate(w/2,h/2+5);
    for(let i=1;i<=5;i++)circle(c,0,0,R*i/5,null,'#253546',1);
    for(let j=0;j<120;j++){
      const v=j*TAU/120,r=j%5?1.012:1.04;
      line(c,R*Math.cos(v),R*Math.sin(v),r*R*Math.cos(v),r*R*Math.sin(v),'#536075',1);
    }
    function draw(d,color,angle,fill){
      const xy=(i,p)=>[R*p*Math.cos(i*TAU/24-Math.PI/2+angle),R*p*Math.sin(i*TAU/24-Math.PI/2+angle)];
      const points=d.dna.map((n,i)=>xy(i,.25+.67*n/100));
      c.beginPath();points.forEach(([x,y],i)=>{if(!i)c.moveTo(x,y);else c.lineTo(x,y);});
      c.closePath();c.fillStyle=color+'16';c.fill();c.strokeStyle=color;c.lineWidth=1.6;c.stroke();
      points.forEach(([x,y],i)=>{
        const inner=xy(i,.18);line(c,...inner,x,y,color+'96',fill?3:1.5);
        circle(c,x,y,fill?3:2,color);
      });
      const n=Math.min(32,Math.max(1,d.pulses));
      for(let j=0;j<n;j++){
        const pos=xy(24*j/n,fill?.15:.1);circle(c,...pos,2.4,color);
      }
    }
    // Keep the artwork luminous on its dark canvas in both themes.
    if(b)draw(b,'#b19cff',0,false);if(a)draw(a,'#4deabe',0,true);
  }

  function makeGame(){
    html(panel('stealth'),`
      <div class="labColumns labGame">
       <article class="card labArt"><canvas id="stealthDial" aria-label="Live activity relative to game threshold"></canvas>
        <div class="labCaption" id="gameCaption"></div></article>
       <article class="card padded">
        <h2 id="gameResult" role="status">Ready for a challenge?</h2>
        <div class="labTools">
         <select id="gameLevel" aria-label="Difficulty"><option value="1">Easy</option><option value="2" selected>Standard</option><option value="3">Expert</option></select>
         <button class="btn primary" id="startGame">Start round</button>
        </div>
        <div class="labMetrics">
         <div><small>Score</small><strong id="gameScore">—</strong></div>
         <div><small>Personal best</small><strong id="gameBest">—</strong></div>
         <div><small>Peak activity</small><strong id="gamePeak">—</strong></div>
        </div>
        <ol><li>Place your phone near the finish. After the five-second countdown, cross the Wi-Fi path in 20 seconds.</li><li>Stay green. Yellow means you are close to the limit. Sustained activity above it turns the light red and ends the round.</li><li>A lower peak and less total activity earn more points. You judge whether you made it across.</li></ol>
        <p id="gameMessage" class="labInfo"></p>
       </article>
      </div>`);
    $('startGame').onclick=async()=>{
      if(gamePending)return;
      const level=state.stealth?.active?0:+$('gameLevel').value;
      gamePending=true;showGame();
      try{
        if(demo){
          gameStart=Date.now()+5000;gameHits=0;
          gamePreview=level?{level,round:gameStart,phase:'ready',active:true,peak:0,remainingMs:5000,threshold:Math.max(12,state.threshold+(2-level)*12),score:0,energy:0}:{...gamePreview,phase:'stopped',active:false};
          simTick();
        }else await send('stealth',{level});
      }catch{toast('Round unavailable. Check signal quality and other recordings.');}
      finally{gamePending=false;showGame();}
    };
    $('gameLevel').onchange=showGame;
  }
  const gameLabels={idle:'Ready for a challenge?',ready:'Get into position',playing:'Move as quietly as you can',detected:'Motion detected',clear:'Undetected for 20 seconds',signal:'Signal interrupted',stopped:'Round stopped'};
  function showGame(){
    const g=state.stealth||{},phase=g.phase||'idle',good=validSignal()&&!state.unstable&&state.quality>=60;
    const active=g.active&&lastPacket,level=$('gameLevel');
    if(active)level.value=g.level;
    const limit=active?g.threshold:Math.max(12,state.threshold+(2-Number(level.value))*12);
    level.disabled=!!active||gamePending;
    $('startGame').disabled=gamePending||!lastPacket||(!active&&(!good||!state.stealth||state.signatures?.busy||trainingBusy()));
    write('startGame',active?'Stop round':'Start round');
    const label=!lastPacket?'Offline':gameLabels[phase]||'Ready';
    const a=validSignal()?state.activity:0;
    const tone=!lastPacket?'muted':phase==='detected'?'red':phase==='ready'?'cool':phase==='clear'?'green':a>=limit*.7?'amber':'green';
    const col={muted:'#b8cadd',red:'#ff777e',cool:'#6bbaff',green:'#4deabe',amber:'#ffc459'}[tone];
    $('gameResult').style.color='var(--'+tone+')';write('gameResult',label);
    write('gameCaption',validSignal()?'Activity '+a+' · Limit '+limit+' · '+state.activeBands+' bands active':'No live samples');
    const bestKey=configKey('best-'+level.value);
    const previous=read(bestKey,0);
    if(phase==='clear'&&lastPacket&&+level.value===g.level&&g.score>previous)storeLocal(bestKey,g.score);
    write('gameScore',['playing','clear','detected'].includes(phase)?g.score:'—');
    write('gamePeak',g.round?g.peak:'—');write('gameBest',read(bestKey,'—'));
    write('gameMessage',demo?'Simulation follows the demo signal. Connect a board to play with real motion.':
      !good?'A calibrated link with quality of at least 60 is required.':trainingBusy()||state.signatures?.busy?'Finish training first.':
      state.led?.supported&&state.led?.brightness?'The RGB LED follows this round, then returns to the heatmap.':'Follow the color of the dial on screen.');
    const f=context('stealthDial');if(!f)return;
    const [c,w,h]=f,r=Math.min(w,h)*.38;
    c.translate(w*.5,h*.55);
    for(let i=0;i<60;i++){
      const v=Math.PI*(.77+1.46*i/59),X=Math.cos(v),Y=Math.sin(v);
      line(c,r*.86*X,r*.86*Y,r*X,r*Y,i<Math.min(60,a/limit*60)?col:'#2c3948',3);
    }
    c.fillStyle=col;c.textAlign='center';c.font='680 '+Math.floor(r*.49)+'px DM';
    c.fillText(active?(g.remainingMs/1000).toFixed(1):phase==='clear'?g.score:phase==='detected'?'OUT':'20s',0,12);
    c.font='600 13px DM';c.fillStyle='#b8cadd';
    c.fillText(active?(phase==='ready'?'GET READY':'SECONDS LEFT'):phase==='clear'?'POINTS':'STEALTH',0,42);
  }
  // The standalone demo is isolated from live telemetry and never sends commands.
  function preview(s,now){
    s.linkId='demo';const cal=s.state==='calibrating';
    s.fingerprint=cal?null:Array.from({length:24},(_,i)=>Math.round(100+27*Math.sin(i*.32)+(Math.floor(s.uptime/24000)%2?19*Math.cos(i):0)+Math.cos(s.uptime*.002+i)));
    const end=Math.floor(s.uptime/50)*50;
    s.micro=cal?[]:Array.from({length:21},(_,i)=>{
      const t=end-1000+i*50;return [t,Math.round(16*Math.sin(TAU*.25*t/1000)+4*rand(t)+((t%30000)<2000?15*Math.sin(t*.042):0))];
    });
    if(s.state==='motion'&&s.events[0]){
      const e=s.events[0],d=e.dna||s.bins;
      e.dna=s.bins.map((n,i)=>Math.round(d[i]*.84+n*.16));e.pulses=Math.max(1,Math.ceil(e.duration/1500));
    }
    const g=gamePreview;
    if(g?.active){
      const dt=now-gameStart;g.remainingMs=dt<0?-dt:Math.max(0,20000-dt);
      if(dt>=0){
        g.phase='playing';g.peak=Math.max(g.peak,s.activity);
        g.energy+=s.activity*250;gameHits=s.activity>=g.threshold?gameHits+1:0;
        g.score=Math.max(0,1000-Math.floor((g.energy*700/20000+g.peak*300)/g.threshold));
        if(gameHits>=2){g.active=false;g.phase='detected';g.score=0;}
        else if(dt>=20000){g.active=false;g.phase='clear';}
      }
    }
    s.stealth=g?{...g}:{active:false,phase:'idle'};
    RadarSignatures.preview(s,now);
    return s;
  }
  return {route,update,preview};
})();
