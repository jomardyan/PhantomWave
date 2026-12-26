'use strict';
// Local profiles and layouts are scoped to a board, access point and channel.
// Keep the micro-motion signal in memory only, and clear it on navigation.
window.RadarSpatial = (() => {
  const el=id=>document.getElementById('sp-'+id);
  const text=(id,value)=>{const node=el(id);if(node.textContent!==String(value))node.textContent=value;};
  const clamp=(v,min,max)=>Math.max(min,Math.min(max,v));
  const sum=a=>a.reduce((s,n)=>s+n,0);
  const mean=a=>sum(a)/a.length;
  const rms=a=>Math.sqrt(mean(a.map(v=>v*v)));
  const percentile=(a,p)=>[...a].sort((x,y)=>x-y)[Math.floor((a.length-1)*p)];
  const sane=(n,lo,hi)=>Number.isFinite(n)&&n>=lo&&n<=hi;
  const goodShape=f=>Array.isArray(f)&&f.length===24&&f.every(n=>sane(n,0,255))&&mean(f)>5;
  const summary=(...pairs)=>'<div class="sp-summary">'+pairs.map(([label,id])=>
    '<div><span>'+label+'</span><strong id="sp-'+id+'">—</strong></div>').join('')+'</div>';
  const privacy='<p class="sp-note sp-storage">Saved in this browser for this board, router and channel.</p>';
  const memoryHTML=`
    <div class="sp-columns">
      <article class="card sp-card">
        <div class="sp-row"><h2>Channel fingerprint</h2><span class="sp-tag" id="sp-memQuality">Waiting</span></div>
        <strong class="sp-stat" id="sp-memTitle">Waiting for samples</strong>
        <p id="sp-memHint"></p>
        <div class="sp-plot"><canvas id="sp-memPlot" aria-label="Current and saved normalized CSI amplitudes across 24 bands"></canvas></div>
        <div class="sp-key"><span><b></b>Current</span><span id="sp-comparison"><b class="sp-dash"></b><span id="sp-compareName"></span></span></div>
        <div class="sp-rule"></div>
        <form id="sp-profileForm" class="sp-controls">
          <label>Room state<input class="sp-input" id="sp-profileName" required maxlength="32" autocomplete="off" placeholder="e.g. Balcony door open"></label>
          <button type="submit" class="btn primary" id="sp-capture">Save profile</button>
          <button type="button" class="btn" id="sp-cancelProfile" hidden>Cancel</button>
        </form>
        <div class="sp-progress" id="sp-memoryProgress" hidden><i id="sp-memoryBar"></i></div>
        <div class="sp-callout" role="status" id="sp-memoryMessage" hidden></div>
      </article>
      <article class="card sp-card">
        <div class="sp-row"><h2>Saved profiles</h2><span class="sp-tag" id="sp-memoryCount">0 / 8</span></div>
        <div id="sp-profiles" class="sp-list"></div>
        <p class="sp-note" id="sp-noProfiles">No profiles yet. Save a quiet reference, change one thing, then save another.</p>
        <p class="sp-note" id="sp-profileGuide" hidden>Choose a profile to overlay it. Choose it again to follow the nearest one. Lower offsets mean closer matches.</p>
        <div class="sp-rule"></div>
        <h2>One change at a time</h2>
        <ol class="sp-steps">
          <li>Calibrate with the board and router fixed. Name a state you can repeat, such as a door closed.</li>
          <li>Press Save profile. Stay out of the signal path for four quiet seconds. Movement restarts the sample.</li>
          <li>Try another state. Similar or unfamiliar shapes stay undecided. A match cannot identify a person or an object.</li>
        </ol>
        <p>Offsets measure the typical difference across 24 bands. The mean signal level is about 100. The limit adapts to variation during recording.</p>
        ${privacy}
      </article>
    </div>`;

  const options=n=>Array.from({length:n-1},(_,i)=>'<option>'+(i+2)+'</option>').join('');
  const mapHTML=`
    <div class="sp-columns">
      <article class="card sp-card">
        <div class="sp-row"><h2 id="sp-roomCaption">Coverage survey</h2><span class="sp-tag" id="sp-mapCount">0 measured</span></div>
        <div class="sp-controls sp-gap">
          <label>Room name<input class="sp-input" id="sp-room" maxlength="28" autocomplete="off" placeholder="Living room"></label>
          <label>Rows<select id="sp-rows">${options(5)}</select></label>
          <label>Columns<select id="sp-cols">${options(6)}</select></label>
        </div>
        <div class="sp-floor" id="sp-grid" role="group" aria-label="Room survey cells"></div>
        <div class="sp-row">
          <div class="sp-row sp-tight"><small>Weak</small><span class="sp-scale"></span><small>Strong</small></div>
          <button id="sp-clearMap" class="textLink">Reset survey</button>
        </div>
        ${summary(['Cells tested','tested'],['Motion detected','covered'],['Lowest score','weakest'])}
        <div class="sp-callout" id="sp-advice"></div>
        <p class="sp-note">Each score is the upper range of activity during your walk above the starting level, scaled to 0–100. Dashed cells are untested. This map relies on the locations you select.</p>
      </article>
      <article class="card sp-card">
        <div class="sp-row"><h2>Guided walk</h2><span class="sp-tag" id="sp-walkQuality">Waiting</span></div>
        <div class="sp-guide">
          <div class="sp-time" id="sp-walkTimer"><span id="sp-walkTime">A1</span></div>
          <div><small class="sp-cap" id="sp-currentCell">Cell A1</small><strong class="sp-stat" id="sp-walkTitle">Ready</strong></div>
        </div>
        <p class="sp-gap" id="sp-walkHint"></p>
        <div class="sp-controls sp-gap">
          <button type="button" id="sp-startWalk" class="btn primary">Measure cell</button>
          <button type="button" id="sp-next" class="btn">Next cell</button>
          <button type="button" id="sp-cancelWalk" class="btn" hidden>Cancel</button>
        </div>
        <div id="sp-walkMessage" role="status" class="sp-callout" hidden></div>
        <div class="sp-rule"></div>
        <h2>Repeat the same steps</h2>
        <ol class="sp-steps">
          <li>Face the same wall each time. Row 1 is the far side of the room. Tap the cell where you will stand.</li>
          <li>Press Measure cell. Get in place, stay still for the baseline, then step in place at a normal pace for four seconds.</li>
          <li>Check each cell. Keep the hardware and sensitivity fixed. Reset before measuring a different layout.</li>
        </ol>
        ${privacy}
      </article>
    </div>`;
  const microHTML=`
    <article class="card sp-card">
      <div class="sp-row">
        <div><h2 id="sp-rhythm">Collecting signal</h2><p id="sp-rhythmHint"></p></div>
        <div class="sp-row sp-tight">
          <label for="sp-window">Window</label>
          <select id="sp-window"><option value="15">15 s</option><option value="30" selected>30 s</option><option value="60">60 s</option></select>
          <button class="btn" id="sp-restart">Start over</button>
        </div>
      </div>
      <div class="sp-progress"><i id="sp-fill"></i></div>
      ${summary(['Signal quality','labQuality'],['Continuous span','span'],['Effective rate','rate'])}
    </article>
    <div class="sp-columns sp-micro sp-gap">
      <article class="card sp-card">
        <div class="sp-row"><h2>Micro-motion trace</h2><span class="sp-cap">Signed CSI</span></div>
        <div class="sp-plot"><canvas id="sp-wave" aria-label="Signed Wi-Fi residuals over time in percent of normalized amplitude"></canvas></div>
        <p class="sp-note" id="sp-rms">Waiting for the first sample</p>
      </article>
      <article class="card sp-card">
        <div class="sp-row"><h2>Frequency spectrum</h2><span class="sp-cap" id="sp-peak">—</span></div>
        <div class="sp-plot"><canvas id="sp-spectrum" aria-label="Relative signal power by frequency up to two hertz"></canvas></div>
        <div class="sp-key"><span><b class="sp-band"></b>0.10–0.50 Hz</span><span id="sp-bandPower"></span></div>
      </article>
    </div>
    <div class="sp-callout">Keep the room still and this page open. The shaded band covers slow, breathing-like rhythms. Fans, interference and other movement can produce similar peaks. This experiment cannot confirm breathing, health or occupancy.</div>
    <p class="sp-note">The trace shows small changes around the filtered Wi-Fi signal. Each spectrum is scaled to its strongest component. A steady result needs at least three cycles and a consistent peak in both halves of the window. Gaps restart the trace. Samples stay in this tab until you leave.</p>`;

  let current='', s={}, storageKey=null, book, job=null, chosen=-1, overlay=-1, storageOK=true;
  let stillAt=null, lastTime=null, captureNote='', attempt=null;
  const blank=()=>({profiles:[],room:'',rows:3,cols:4,cells:{},threshold:null});
  const ready=()=>['idle','changed','motion'].includes(s.state)&&Number.isFinite(s.uptime)&&!s.replay;
  const trusted=()=>ready()&&!s.unstable&&s.quality>=60&&s.pps>=8;
  const quiet=()=>trusted()&&s.state!=='motion'&&s.activity<s.threshold;
  const quality=()=>ready()?'Quality '+s.quality+'/100':s.state==='calibrating'?'Calibrating':'Waiting';
  const waitMessage=()=>s.replay?'Switch back to live data to measure this room.':
    !ready()?'Wait for a calibrated Wi-Fi link.':!trusted()?'Measurements need stable sampling and quality of at least 60.':
    !storageKey?'Waiting for the board and router identity.':'';
  const label=i=>String.fromCharCode(65+i%book.cols)+(1+Math.floor(i/book.cols));
  function forgetJob(note=''){
    job=null;captureNote=note;attempt=null;
  }
  function message(id){
    el(id).hidden=!captureNote;
    text(id,captureNote);
  }
  function setStorageNotice(){
    for(const node of document.querySelectorAll('.spatial .sp-storage')){
      node.textContent=!storageKey?'Waiting for a link.':!storageOK?'Browser storage unavailable. Changes last only in this tab.':
        s.demo?'Simulated examples are stored separately in this browser.':'Saved in this browser for this board, router and channel.';
      node.classList.toggle('sp-warning',!storageOK);
    }
  }
  function save(){
    if(!storageKey)return;
    try{localStorage.setItem(storageKey,JSON.stringify(book));storageOK=true;}
    catch{storageOK=false;}
    setStorageNotice();
  }
  function load(key){
    storageKey=key;storageOK=true;book=blank();chosen=0;overlay=-1;forgetJob();
    if(key)try{
      const data=JSON.parse(localStorage.getItem(key));
      if(data){
        if(Array.isArray(data.profiles))book.profiles=data.profiles.filter(p=>p&&goodShape(p.bands)&&
          typeof p.name==='string'&&p.name.length<=32&&sane(p.limit,1,10)).slice(0,8);
        if(Number.isInteger(data.rows)&&sane(data.rows,2,5)&&Number.isInteger(data.cols)&&sane(data.cols,2,6)){
          book.rows=data.rows;book.cols=data.cols;
          if(sane(data.threshold,1,100)){
            book.threshold=data.threshold;
            for(let i=0;i<book.rows*book.cols;i++){
              const v=data.cells?.[i];
              if(v&&sane(v.score,0,100)&&typeof v.detected==='boolean')book.cells[i]=v;
            }
          }
        }
        if(typeof data.room==='string')book.room=data.room.slice(0,28);
      }
    }catch{storageOK=false;}
    el('room').value=book.room;el('cols').value=book.cols;el('rows').value=book.rows;el('profileName').value='';
    setStorageNotice();populateProfiles();buildGrid();
  }
  function confirmAction(key,note){
    if(attempt?.key===key&&attempt.until>Date.now()){forgetJob();return true;}
    captureNote=note;attempt={key,until:Date.now()+6000};refresh();return false;
  }

  // Draw data only from the current link. Coordinates are normalized to the
  // visible canvas rather than the viewport, including narrow phone screens.
  function plot(id,{yMax=100,yMin=0,xMax=1,xMin=0,ticks=[],palette=themeColor('green'),labels,shade,empty,series=[]}){
    const c=el(id),d=Math.min(window.devicePixelRatio||1,2),box=c.getBoundingClientRect();
    const w=box.width,h=box.height;if(w<2||h<2)return;
    if(c.width!==Math.round(w*d)||c.height!==Math.round(h*d)){c.width=Math.round(w*d);c.height=Math.round(h*d);}
    const ctx=c.getContext('2d');ctx.setTransform(d,0,0,d,0,0);ctx.clearRect(0,0,w,h);
    const x=t=>42+(w-60)*(t-xMin)/(xMax-xMin),y=v=>10+(h-36)*(yMax-v)/(yMax-yMin);
    ctx.font='11px DM, sans-serif';ctx.textBaseline='middle';ctx.textAlign='right';
    const muted=themeColor('muted'),grid=themeColor('line');
    if(shade){
      ctx.fillStyle=themeColor('cool');ctx.globalAlpha=.22;
      ctx.fillRect(x(shade[0]),10,x(shade[1])-x(shade[0]),h-36);ctx.globalAlpha=1;
    }
    for(let i=0;i<5;i++){
      const n=yMin+(yMax-yMin)*i/4;
      ctx.fillStyle=muted;ctx.fillText(labels?labels(n):Math.round(n),37,y(n),37);
      ctx.fillStyle=grid;ctx.fillRect(x(xMin),y(n),w-60,1);
    }
    ctx.fillStyle=muted;ctx.textAlign='center';
    for(const [t,name] of ticks)ctx.fillText(name,x(t),h-9);
    if(empty){ctx.fillStyle=themeColor('pale');ctx.fillText(empty,w/2+12,h/2-19,w-66);return;}
    series.forEach(({points,color=palette,dashed=false})=>{
      if(!points.length)return;
      ctx.save();ctx.beginPath();
      for(const [t,n] of points)ctx.lineTo(x(t),y(clamp(n,yMin,yMax)));
      ctx.lineWidth=dashed?1.8:1.75;ctx.strokeStyle=color;if(dashed)ctx.setLineDash([5,4]);ctx.stroke();
      if(!dashed){
        const grad=ctx.createLinearGradient(0,0,0,h);
        grad.addColorStop(0,color);grad.addColorStop(1,'transparent');
        ctx.lineTo(x(points[points.length-1][0]),y(Math.max(0,yMin)));
        ctx.lineTo(x(points[0][0]),y(Math.max(0,yMin)));ctx.closePath();
        ctx.fillStyle=grad;ctx.globalAlpha=.26;ctx.fill();
      }
      ctx.restore();
    });
  }

  // Root-mean-square offset from the saved amplitude shape. Comparison is
  // conservative when the nearest two profiles are too close to distinguish.
  const distance=(a,b)=>rms(a.map((x,i)=>x-b[i]));
  function populateProfiles(){
    const list=el('profiles');list.replaceChildren();
    book.profiles.forEach((p,i)=>{
      const row=document.createElement('div');
      row.innerHTML='<button class="sp-choice"><span><strong></strong><small></small></span><span></span></button><button class="sp-delete" title="Remove profile">×</button>';
      const pick=row.firstChild,remove=row.lastChild;
      pick.querySelector('strong').textContent=p.name;
      pick.querySelector('small').textContent='Offset limit '+p.limit.toFixed(1);
      pick.onclick=()=>{overlay=i===overlay?-1:i;refresh();};
      remove.setAttribute('aria-label','Remove '+p.name);
      remove.onclick=()=>{
        if(job||!confirmAction('delete'+i,'Press × again within six seconds to remove “'+p.name+'”.'))return;
        book.profiles.splice(i,1);overlay=-1;save();populateProfiles();refresh();
      };
      list.append(row);
    });
    text('memoryCount',book.profiles.length+' / 8');
    el('noProfiles').hidden=!!book.profiles.length;
    el('profileGuide').hidden=!book.profiles.length;
  }
  function captureProfile(event){
    event.preventDefault();
    if(job||waitMessage()||!goodShape(s.fingerprint)||book.profiles.length>=8)return;
    const name=el('profileName').value.trim();
    if(!name||book.profiles.some(p=>p.name.toLowerCase()===name.toLowerCase())){
      captureNote='Give each profile a different name.';refresh();return;
    }
    forgetJob();job={name,start:s.uptime,quiet:null,frames:[]};refresh();
  }
  function measureState(){
    if(!goodShape(s.fingerprint)){forgetJob('No fingerprint. Try again when the signal returns.');return;}
    if(!quiet()){
      job.quiet=null;job.frames=[];captureNote='Waiting for four quiet seconds. Stay still.';return;
    }
    if(job.quiet===null)job.quiet=s.uptime;
    // A lasting shift can change the static shape without tripping the
    // motion gate. Begin a fresh quiet interval when that happens.
    if(job.frames.length&&distance(job.frames[0],s.fingerprint)>7){
      job.quiet=s.uptime;job.frames=[];job.shift=true;
    }
    const elapsed=s.uptime-job.quiet;
    job.frames.push(s.fingerprint.slice());
    captureNote=(job.shift?'Signal shifted. Keep still':'Keep still')+' · '+Math.max(0,4-elapsed/1000).toFixed(1)+' s left';
    if(elapsed<4000)return;
    if(job.frames.length<8){forgetJob('Too few updates. Check your connection and try again.');return;}
    const bands=job.frames[0].map((_,i)=>mean(job.frames.map(f=>f[i])));
    const spread=percentile(job.frames.map(f=>distance(f,bands)),.9);
    if(spread>4){
      job.quiet=null;job.frames=[];job.shift=true;
      captureNote='Signal shifted. Waiting for four quiet seconds.';return;
    }
    const limit=clamp(2+spread*2,3,8);
    const close=book.profiles.some(p=>distance(p.bands,bands)<Math.max(limit,p.limit));
    book.profiles.unshift({name:job.name,bands,limit});overlay=-1;
    save();populateProfiles();el('profileName').value='';
    forgetJob(close?'Saved. This state resembles another profile, so matches may be ambiguous.':'Profile saved. Change one thing and compare the result.');
  }
  function showMemory(){
    const valid=goodShape(s.fingerprint)&&trusted(),stable=valid&&stillAt!==null&&s.uptime-stillAt>=1200;
    const scores=book.profiles.map((profile,i)=>({i,profile,d:valid?distance(profile.bands,s.fingerprint):Infinity}));
    [...el('profiles').children].forEach((row,i)=>{
      const item=scores[i];
      row.firstChild.lastChild.textContent=stable?item.d.toFixed(1):'—';
      row.firstChild.lastChild.style.color=stable&&item.d<=item.profile.limit?'var(--green)':'var(--muted)';
      row.firstChild.setAttribute('aria-pressed',String(i===overlay));
      row.lastChild.disabled=!!job;
    });
    const [best,other]=scores.sort((a,b)=>a.d-b.d);
    const selected=book.profiles[overlay]||(valid&&best?.profile);
    const blocked=waitMessage()||(!valid?'No fingerprint from this firmware.':'');
    let title='Create a reference',hint='Save the current channel shape for comparison.';
    if(blocked){title='Waiting for signal';hint=blocked;}
    else if(!stable){title='Waiting for stillness';hint='The comparison pauses while the room is moving.';}
    else if(best){
      const offset='Offset '+best.d.toFixed(1)+' · limit '+best.profile.limit.toFixed(1);
      if(best.d>best.profile.limit){title='Unfamiliar pattern';hint='Closest to '+best.profile.name+' · '+offset;}
      else if(other&&other.d-best.d<Math.max(1.25,best.d*.35,best.profile.limit*.3)){
        title='Similar profiles';hint='Too close to separate “'+best.profile.name+'” and “'+other.profile.name+'”.';
      }else{title=best.profile.name;hint='Closest saved state · '+offset;}
    }
    text('memTitle',title);text('memHint',hint);text('memQuality',quality());
    el('comparison').hidden=!selected;text('compareName',selected?.name||'');
    const series=[];
    const curve=v=>v.map((n,i)=>[i+1,n]);
    if(selected)series.push({points:curve(selected.bands),color:themeColor('amber'),dashed:true});
    if(valid)series.push({points:curve(s.fingerprint)});
    const yMax=Math.min(260,Math.max(160,Math.ceil(Math.max(...series.flatMap(x=>x.points.map(p=>p[1])))/40)*40));
    plot('memPlot',{xMin:1,xMax:24,yMax,ticks:[1,6,12,18,24].map(i=>[i,i===1?'Band 1':String(i)]),series,empty:!series.length?'No samples yet':''});
    const full=book.profiles.length>=8;
    el('profileName').disabled=!!job||full||!storageKey;
    el('capture').disabled=!!blocked||!!job||full;
    text('capture',full?'Library full':'Save profile');
    el('cancelProfile').hidden=!job;el('memoryProgress').hidden=!job;
    el('memoryBar').style.width=job&&job.quiet!==null?clamp((s.uptime-job.quiet)/40,0,100)+'%':'0%';
    message('memoryMessage');
  }

  function buildGrid(){
    const grid=el('grid');grid.replaceChildren();
    grid.style.gridTemplateColumns='repeat('+book.cols+',minmax(0,1fr))';
    const stops=['cool','green','amber','red'];
    for(let i=0;i<book.rows*book.cols;i++){
      const button=document.createElement('button'),v=book.cells[i];
      button.className='sp-cell'+(v?' measured':'');
      button.innerHTML='<span>'+label(i)+'</span><strong>'+(v?v.score:'·')+'</strong>';
      if(v){
        const position=clamp(v.score,0,100)*3/100,band=Math.min(2,Math.floor(position));
        button.style.backgroundColor=`color-mix(in srgb,var(--${stops[band]}),var(--${stops[band+1]}) ${(position-band)*100}%)`;
      }
      button.setAttribute('aria-label','Cell '+label(i)+(v?', score '+v.score+', '+(v.detected?'motion detected':'no trigger'):', untested'));
      button.onclick=()=>{if(!job){chosen=i;forgetJob();refresh();}};
      grid.append(button);
    }
  }
  function changeGrid(){
    if(job||!storageKey||Object.keys(book.cells).length)return;
    book.cols=+el('cols').value;book.rows=+el('rows').value;
    chosen=0;forgetJob();buildGrid();save();refresh();
  }
  function nextCell(){
    if(job)return;
    const count=book.rows*book.cols;
    for(let i=1;i<=count;i++){
      const n=(chosen+i)%count;
      if(!book.cells[n]){chosen=n;break;}
    }
    forgetJob();refresh();
  }
  function measureCell(){
    const elapsed=s.uptime-job.start;
    if(job.threshold!==s.threshold){forgetJob('Sensitivity changed. Measurement discarded.');return;}
    if(elapsed<3000)return;
    if(job.walk===null){
      if(!quiet()){job.quiet=null;job.baseline=[];return;}
      if(job.quiet===null)job.quiet=s.uptime;
      job.baseline.push(s.activity);
      if(s.uptime-job.quiet>=2000&&job.baseline.length>=5)job.walk=s.uptime;
      return;
    }
    job.walking.push(s.activity);
    if(s.state==='motion')job.hits++;
    if(s.uptime-job.walk<4000)return;
    if(job.walking.length<8){forgetJob('Not enough readings to score this walk. Try again.');return;}
    const floor=percentile(job.baseline,.5),high=percentile(job.walking,.85);
    const score=Math.round(clamp(100*(high-floor)/Math.max(1,100-floor),0,100));
    book.cells[chosen]={score,detected:job.hits>=2};book.threshold=job.threshold;
    save();buildGrid();forgetJob('Saved '+label(chosen)+' · '+score+'/100. Choose another cell or repeat the test.');
  }
  function showMap(){
    const values=Object.entries(book.cells),n=values.length,total=book.cols*book.rows;
    const weakest=values.sort((a,b)=>a[1].score-b[1].score)[0];
    const v=book.cells[chosen];
    const mismatch=n&&ready()&&book.threshold!==s.threshold;
    const blocked=waitMessage()||(mismatch?'Sensitivity changed. Restore the original threshold of '+book.threshold+' or reset the survey.':'');
    text('walkQuality',quality());text('mapCount',n+' / '+total+' tested');
    text('tested',n+' / '+total);text('covered',n?values.filter(([,v])=>v.detected).length+' / '+n:'—');
    text('weakest',n?label(+weakest[0])+' · '+weakest[1].score:'—');
    text('roomCaption',book.room||'Coverage survey');
    let advice='Pick a tile to begin. Test several spots to compare coverage.';
    if(n>=3){
      const missing=values.filter(([,cell])=>!cell.detected);
      const weak=missing.length?missing[0]:weakest;
      advice=missing.length||weak[1].score<25?'Retest '+label(+weak[0])+' with the same steps. If it stays weak, try moving the ESP32 so the link crosses this cell, recalibrate and start a fresh survey.':
        n===total?'Every tested cell triggered motion. Repeat the weakest cell before deciding on placement.':'The tested cells respond to movement. Try the corners and doorways next.';
    }
    text('advice',advice);
    el('room').disabled=!storageKey||!!job;
    el('cols').disabled=el('rows').disabled=!!n||!!job||!storageKey;
    el('clearMap').disabled=!!job||!storageKey||!n;
    el('next').disabled=!storageKey||n===total;
    [...el('grid').children].forEach((button,i)=>{
      button.disabled=!!job||!storageKey;
      button.setAttribute('aria-pressed',String(i===chosen));
    });
    el('startWalk').disabled=!!blocked;
    el('startWalk').hidden=el('next').hidden=!!job;el('cancelWalk').hidden=!job;
    text('startWalk',(v?'Retest ':'Measure ')+label(chosen));
    text('currentCell','Cell '+label(chosen)+' · '+(ready()?'activity '+s.activity+'/100':'—'));
    let title=v?'Score '+v.score+'/100':'Ready to test';
    let hint=blocked||(v?(v.detected?'The detector responded during this walk.':'No sustained motion trigger during this walk.'):'Select your location and get ready for the countdown.');
    let time=label(chosen),progress=0;
    if(job){
      const setup=s.uptime-job.start<3000,walking=job.walk!==null;
      const duration=setup?3000:walking?4000:2000;
      const elapsed=setup?s.uptime-job.start:walking?s.uptime-job.walk:job.quiet===null?0:s.uptime-job.quiet;
      time=Math.max(0,Math.ceil((duration-elapsed)/1000))+'s';
      progress=100*clamp(elapsed/duration,0,1);
      title=setup?'Get in place':walking?'Walk now':'Stand still';
      hint=setup?'Face the same wall for each test.':walking?'Step in place at a normal pace until the countdown ends.':'Waiting for two quiet seconds to measure this cell’s starting level.';
    }
    text('walkTime',time);text('walkTitle',title);text('walkHint',hint);
    el('walkTimer').style.setProperty('--done',progress+'%');
    message('walkMessage');
  }

  // Sample times are device uptime, independent of WebSocket delivery jitter.
  // Weight samples by the time they represent, remove a linear trend, and
  // evaluate the Hann-windowed DFT directly at irregular timestamps.
  let samples=[], lastSample=-1, lastScan=null;
  function clearMicro(cutoff=-1){
    samples=[];lastSample=cutoff;lastScan=null;
  }
  function ingest(){
    if(!ready()){clearMicro();return;}
    if(Array.isArray(s.micro))for(const point of s.micro){
      if(!Array.isArray(point))continue;
      const [at,value]=point;
      if(!sane(at,0,s.uptime)||!sane(value,-32768,32767)||at<=lastSample||s.uptime-at>2000)continue;
      if(lastSample>=0&&at-lastSample>350)clearMicro();
      samples.push({at,y:value*.01,moving:s.state==='motion'});
      lastSample=at;
    }
    while(samples.length&&(samples[0].at<s.uptime-60000||samples.length>3100))samples.shift();
    if(s.uptime-lastSample>700)clearMicro(Math.max(0,s.uptime-700));
  }
  function spectrum(points){
    const n=points.length,first=points[0].at;
    const t=points.map(p=>(p.at-first)*.001),T=t[n-1];
    const dt=t.map((_,i)=>.5*(t[Math.min(n-1,i+1)]-t[Math.max(0,i-1)]));
    const avg=sum(points.map((p,i)=>p.y*dt[i]))/T;
    const tx=sum(t.map((u,i)=>u*dt[i]))/T;
    const slope=sum(t.map((u,i)=>dt[i]*(u-tx)*(points[i].y-avg)))/
                sum(t.map((u,i)=>dt[i]*(u-tx)**2));
    const tapered=t.map((u,i)=>(points[i].y-avg-slope*(u-tx))*dt[i]*(.5-.5*Math.cos(2*Math.PI*u/T)));
    const residual=rms(t.map((u,i)=>points[i].y-avg-slope*(u-tx)));
    const power=[],step=1/Math.max(20,Math.round(T*4));
    let peak=0,freq=0,all=0,slow=0;
    for(let k=1;k<=Math.round(2/step);k++){
      const hz=k*step;
      let a=0,b=0;
      for(let j=0;j<n;j++){
        const phase=2*Math.PI*hz*t[j];
        a+=tapered[j]*Math.cos(phase);b+=tapered[j]*Math.sin(phase);
      }
      const p=a*a+b*b;
      if(p>peak){peak=p;freq=hz;}
      if(hz>=.1&&hz<=.5)slow+=p;
      all+=p;power.push([hz,p]);
    }
    const concentration=all>0?sum(power.map(([hz,p])=>Math.abs(hz-freq)<=1.4/T?p:0))/all:0;
    const usable=residual>=.015&&peak>1e-8;
    return {freq,concentration,usable,slow:usable?100*slow/all:0,
      series:power.map(([hz,p])=>[hz,usable?100*p/peak:0])};
  }
  function scan(points,span){
    const full=spectrum(points);
    let stable=false;
    if(full.usable&&full.concentration>.42&&span>=12&&full.freq*span>=3){
      const half=Math.floor(points.length/2);
      stable=[points.slice(0,half),points.slice(half)].every(section=>{
        const local=spectrum(section);
        return local.usable&&local.concentration>.32&&Math.abs(local.freq-full.freq)<=1.3/span;
      });
    }
    return {...full,stable,at:lastSample};
  }
  function showMicro(){
    const windowSec=+el('window').value;
    const points=samples.filter(p=>lastSample-p.at<=windowSec*1000);
    const n=points.length,span=n?(lastSample-points[0].at)/1000:0;
    const rate=span?(n-1)/span:0;
    const motion=n?points.filter(v=>v.moving).length/n:0;
    const qualityOK=trusted()&&rate>=8;
    if(span>=6&&qualityOK){
      if(!lastScan||lastSample-lastScan.at>=1000)lastScan=scan(points,span);
    }else lastScan=null;
    const result=lastScan;
    text('labQuality',ready()?s.quality+'/100':'—');
    text('span',span.toFixed(1)+' s');
    text('rate',n>1?rate.toFixed(1)+' Hz':'—');
    el('fill').style.width=clamp(100*span/windowSec,0,100)+'%';
    let title='Collecting signal',hint='Keep still. The spectrum appears after six continuous seconds.';
    if(!ready()){title='Measurement paused';hint=s.replay?'Return to live data to measure micro-motion.':'Waiting for the ESP32 to calibrate or reconnect.';}
    else if(!n){title='Waiting for micro samples';hint='Keep this page open. Check the connection and firmware if the trace stays blank.';}
    else if(!trusted()||span>1&&!qualityOK){title='Unstable sampling';hint='A reliable spectrum needs stable sample quality of 60 or higher and at least 8 samples per second.';}
    else if(result){
      if(!result.usable){title='Very little variation';hint='The residual signal is too small to interpret.';}
      else if(s.state==='motion'||motion>.2){title='Movement in the window';hint='Larger motion may dominate the spectrum. Once the room is still, start over.';}
      else if(span<12||result.freq*span<3){title='Checking repeatability';hint='Wait for at least 12 seconds and three complete cycles. A longer window helps with slow changes.';}
      else if(!result.stable){title='No steady rhythm';hint='The spectral peak is weak or inconsistent between the two halves of the recording.';}
      else{
        title=result.freq>=.1&&result.freq<=.5?'Slow repeating pattern':'Repeating pattern';
        hint='One cycle about every '+(1/result.freq).toFixed(1)+' s. The source of this variation is unknown.';
      }
    }
    text('rhythm',title);text('rhythmHint',hint);
    text('peak',result?.usable?'Peak '+result.freq.toFixed(2)+' Hz':'—');
    text('bandPower',result?.usable?Math.round(result.slow)+'% of plotted power':'');
    const residual=points.map(p=>p.y);
    text('rms',n?rms(residual).toFixed(2)+'% RMS · '+n+' samples · auto scale':'Waiting for the first sample');
    const top=Math.max(.04,Math.ceil(Math.max(0,...residual.map(Math.abs))*25)/25);
    plot('wave',{xMin:-windowSec,xMax:0,yMin:-top,yMax:top,
      ticks:[[-windowSec,'−'+windowSec+'s'],[-windowSec/2,'−'+windowSec/2+'s'],[0,'Now']],
      labels:v=>(Math.abs(v)<.001?0:v).toFixed(top>=10?0:top>=1?1:2)+'%',
      series:[{points:points.map(p=>[(p.at-lastSample)/1000,p.y])}],empty:n?'':'Waiting for samples'});
    plot('spectrum',{xMax:2,palette:themeColor('cool'),shade:[.1,.5],ticks:[[0,'0'],[.5,'0.5'],[1,'1'],[1.5,'1.5'],[2,'2 Hz']],
      labels:v=>Math.round(v)+'%',series:[{points:result?.series||[]}],
      empty:result?.usable?'':result?'Very little variation':span>=6?'Sampling unstable':'Collecting samples'});
  }
  function refresh(){
    if(current==='memory')showMemory();
    if(current==='mapping')showMap();
    if(current==='micro')showMicro();
  }
  function leave(){
    forgetJob();clearMicro();current='';lastTime=null;stillAt=null;
  }
  function render(mode,rows,status){
    if(!['memory','mapping','micro'].includes(mode))return;
    if(current!==mode){leave();current=mode;}
    const link=status.demo?'demo':status.linkId;
    const key=link&&link!=='00000000'?'lolisoft:spatial:1:'+(status.demo?'demo:':'board:')+link:null;
    const changed=status.session!==s.session||status.uptime<s.uptime||storageKey!==key;
    s=status;
    if(changed){
      forgetJob();clearMicro();stillAt=null;lastTime=null;
      if(storageKey!==key)load(key);
    }
    if(attempt&&attempt.until<Date.now()){attempt=null;captureNote='';}
    const gap=lastTime!==null&&s.uptime-lastTime>1400;
    if(!quiet()||gap)stillAt=null;
    if(quiet()&&stillAt===null)stillAt=s.uptime;
    if(job){
      if(!trusted()||gap)forgetJob('Measurement interrupted. Check signal quality and try again.');
      else if(s.uptime-job.start>30000)forgetJob('No quiet interval found. Try again with the room still.');
      else if(lastTime!==s.uptime){
        if(current==='memory')measureState();
        else if(current==='mapping')measureCell();
      }
    }
    lastTime=s.uptime;
    if(current==='micro')ingest();
    refresh();
  }
  function mount(memory,mapping,micro){
    for(const [container,html] of [[memory,memoryHTML],[mapping,mapHTML],[micro,microHTML]]){
      container.classList.add('spatial');container.innerHTML=html;
    }
    load(null);
    el('profileForm').onsubmit=captureProfile;
    el('startWalk').onclick=()=>{
      if(job||waitMessage()||(Object.keys(book.cells).length&&book.threshold!==s.threshold))return;
      forgetJob();
      job={start:s.uptime,threshold:s.threshold,quiet:null,baseline:[],walk:null,walking:[],hits:0};
      refresh();
    };
    el('cancelProfile').onclick=el('cancelWalk').onclick=()=>{forgetJob('Measurement cancelled.');refresh();};
    el('next').onclick=nextCell;
    el('room').onchange=()=>{
      if(!storageKey)return;
      book.room=el('room').value.trim().slice(0,28);save();refresh();
    };
    el('cols').onchange=el('rows').onchange=changeGrid;
    el('clearMap').onclick=()=>{
      if(job||!confirmAction('map','Press Reset survey again within six seconds to remove all measured cells.'))return;
      book.cells={};book.threshold=null;chosen=0;forgetJob('Survey cleared.');save();buildGrid();refresh();
    };
    el('window').onchange=()=>{lastScan=null;refresh();};
    el('restart').onclick=()=>{clearMicro(s.uptime);refresh();};
    window.addEventListener('resize',()=>{if(current)requestAnimationFrame(refresh);});
    document.addEventListener('visibilitychange',()=>{
      if(document.hidden&&job){forgetJob('Measurement interrupted. Keep this page visible and retry.');refresh();}
    });
  }
  return {mount,render,leave};
})();
