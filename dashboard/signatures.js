// On-board pattern controls. The isolated preview at the end runs only when
// the demo generator explicitly calls preview(). No demo command uses HTTP.
window.RadarSignatures = (() => {
  const views = {}, labels = ['Double wave','Slow sweep','Triple wave','Fan oscillation','Door swing','Curtain drift'];
  const notices = {
    accepted:'Example saved.', weak:'No clear action. Try a stronger, more distinct movement.',
    poor_signal:'Samples were too sparse to save. Check the link and retry.',
    cancelled:'Recording cancelled.', cleared:'Examples cleared.',
    save_error:'The board could not save this change. Previous examples have been restored.'
  };
  let latest, sending = false, session;
  const recent=[];
  const slotName = n => (n <= 3 ? 'Gesture ' + n : 'Filter ' + (n - 3));
  const isLive = s => ['motion','idle','changed'].includes(s.state);
  const blocked = s => {
    if (!s.signatures) return 'Waiting for signature support from the board.';
    if (s.replay) return 'Switch to live input to record examples.';
    if (s.signatures.mismatch) return 'The router or channel changed. Reconnect to the saved link or clear both libraries to train here.';
    if (s.stealth?.active) return 'Wait for the stealth round to finish.';
    if (['preparing','recording','saving'].includes(s.training?.result)) return 'Finish the motion training session first.';
    if (!isLive(s)) return s.state === 'calibrating' ? 'Waiting for calibration.' : 'Waiting for a live signal.';
    if (s.unstable || !(s.quality >= 60) || !(s.pps >= 10)) return 'Recording needs quality of 60 or higher and at least 10 samples per second.';
    return '';
  };
  function build(host, noise) {
    const start = noise ? 4 : 1;
    host.innerHTML = '<div class="sigRoot' + (noise ? ' sigNoise' : '') + '">' +
      '<div class="card sigMeter"><div class="sigMeterHead"><div><small class="sigState"></small>' +
      '<h2 class="sigTitle" role="status"></h2></div><strong class="sigBadge"></strong></div>' +
      '<div class="sigStrip" aria-label="Recent activity over eight seconds"></div>' +
      '<div class="sigCaption"><span class="sigDetail"></span><span class="sigQuality"></span></div>' +
      '<div class="sigProgress" hidden><b></b></div></div>' +
      '<div class="sigInfo"><p class="sigFeedback"></p><button class="btn sigCancel" hidden>Cancel capture</button>' +
      '<button class="btn sigReset" hidden>Clear both libraries</button></div>' +
      '<div class="sigSlots"></div><div class="card sigRecent" hidden><h2>' +
      (noise ? 'Recent suppressions' : 'Recent matches') +
      '</h2><p>Seen on this page during this session</p><div></div></div>' +
      '<div class="card sigTips"><h2>' +
      (noise ? 'How filtering works' : 'Use a gesture in Home Assistant') + '</h2><p>' +
      (noise ? 'Record one recurring disturbance at a time with the rest of the room still. For a sustained source, let it run for at least four seconds. Only motion that crosses the detection threshold can be learned.' :
        'Use a short movement near the antenna, such as two hand waves with a brief pause. Repeat the same timing and distance. Keep each action under three seconds and let the signal settle.') +
      '</p><p>' + (noise ?
        'After three examples, a close match can mute the filtered alert. Decisions take up to four seconds. Raw motion and the event log remain available. Unclear matches pass through. Similar movements can be mistaken for noise.' :
        'A match briefly lights the compatible RGB LED. In <a href="#lab/sculpture">Wi-Fi Sculpture</a>, turn on gesture control to change style, toggle orbit or pause with slots 1, 2 or 3. With MQTT configured, listen to <code>lolisoft/&lt;id&gt;/gesture</code> for the slot number 1, 2 or 3. Use it for reversible actions such as changing a light. Avoid locks and other sensitive controls.') +
      '</p><p>Examples are saved as feature summaries. Each slot rotates its three most recent examples. Clear a slot to change its name or action.</p>' +
      '<p class="sigDelivery"></p></div></div>';
    const get = selector => host.querySelector(selector);
    const strip = get('.sigStrip');
    for (let i=0; i<32; ++i) strip.append(document.createElement('i'));
    const slots = [];
    for (let n=start; n<start+3; ++n) {
      const card = document.createElement('form');
      card.className = 'card sigSlot';
      card.innerHTML = '<div class="sigLine"><label for="sigName' + n + '">' + slotName(n) +
        '</label><small></small></div><input id="sigName' + n + '" maxlength="20" type="text" autocomplete="off" spellcheck="false">' +
        '<div class="sigCount"><i></i><i></i><i></i></div><div class="sigButtons"><button class="btn primary" type="submit" id="sigRecord' + n +
        '">Record</button><button type="button" class="btn" aria-label="Clear ' + slotName(n) + '" id="sigClear' + n + '">Clear</button></div>';
      get('.sigSlots').append(card);
      const [record, clear] = card.querySelectorAll('button'), input = card.querySelector('input');
      input.value = labels[n-1];
      card.onsubmit = e => {
        e.preventDefault();
        if (record.disabled) return;
        const name = input.value.trim();
        if (!/^[a-zA-Z0-9 _-]{1,20}$/.test(name)) {
          toast('Use up to 20 letters, digits, spaces, hyphens or underscores.');
          input.focus();
          return;
        }
        if (latest.signatures.names.some((v,i)=>i!==n-1 && v===name)) {
          toast('Choose a different name for each slot.');
          return;
        }
        act({action:'record', slot:n, name});
      };
      clear.onclick = () => modal('Clear ' + slotName(n).toLowerCase() + '?',
        'This removes the name and all saved examples for this slot.', 'Clear slot', ()=>act({action:'clear',slot:n}));
      slots.push({n, card, record, clear, input, count:card.querySelector('small'), bars:card.querySelectorAll('.sigCount i')});
    }
    const reset = get('.sigReset'), cancel = get('.sigCancel');
    reset.onclick = () => modal('Clear both libraries?',
      'All gesture and noise examples will be removed. Walking and object training stays intact.',
      'Clear libraries', ()=>act({action:'reset'}));
    cancel.onclick = () => act({action:'cancel'});
    return {get, strip, slots, reset, cancel};
  }
  function mount(gestures, noise) {
    views.gestures = build(gestures, false);
    views.noise = build(noise, true);
  }
  async function act(body) {
    if (!latest || sending) return;
    sending = true;
    try {
      if (latest.demo) {
        simulate(body);
        if (typeof simTick === 'function') simTick();
      } else {
        await send('signatures',body);
      }
    } catch {
      toast('Command failed. Check signal quality, slot name and current training status.');
    } finally {sending = false;}
  }
  function render(mode, rows, s) {
    const view = views[mode];
    if (!view) return;
    latest = s;
    const {get, slots, cancel, reset, strip} = view, noise = mode === 'noise';
    const q = s.signatures || {names:[], counts:[]};
    const prep=q.result==='preparing', capture=q.result==='recording', busy=q.busy;
    const issue=blocked(s), mismatch=q.mismatch;
    const ready=slots.filter(v=>q.counts[v.n-1]===3).length;
    const match=!busy && isLive(s) && !s.unstable && !mismatch && !s.replay && q.match && (noise ? q.match>3 : q.match<=3);
    const recorded=slots.some(v=>v.n===q.slot);
    let title=ready ? (noise?'Monitoring for familiar motion':'Watching for gestures') : (noise?'Teach a recurring disturbance':'Teach a movement sequence');
    let badge=ready+' / 3 ready';
    let detail=noise ? 'Filtered alert · '+(isLive(s)?q.alert?'On':'Off':'—')+' · '+(q.suppressed||0)+' suppressed since restart' :
      '8 s activity · '+(s.state==='motion'?'Motion detected':isLive(s)?'Quiet':'No signal');
    let feedback='Choose a name. Save three examples of the same movement in one slot.';
    if (ready) feedback='Try the action again outside a recording. Similar or unfamiliar patterns can stay unclassified.';
    if (recorded && notices[q.result]) feedback=notices[q.result]+' '+(q.result==='accepted'?feedback:'');
    if (issue) feedback=issue;
    if (match) {
      title=(noise?'Suppressed · ':'Matched · ')+q.names[q.match-1];
      badge=q.similarity+'/100 similarity';
      feedback=(noise ? 'The recent motion closely resembled two or more saved examples. Raw motion is still visible.' :
        'Gesture '+q.match+' matched. Timing and signal distribution resembled your examples.');
    }
    if (busy) {
      title=(prep?'Get ready for ':capture?'Recording ':'Saving ')+slotName(q.slot).toLowerCase();
      badge=prep||capture ? Math.max(1,Math.ceil((100-q.progress)*(prep?3:8)/100))+' s' : 'Saving';
      feedback=prep ? 'Stay still until recording begins.' : capture ?
        (q.slot>3?'Run the disturbance by itself. Keep other movement to a minimum.':'Perform one short sequence now, then stay still.') :
        'Keep the board powered.';
    } else if (issue) title='Learning paused';
    get('.sigState').textContent=(s.demo?'Simulation · ':'')+(noise?'Environmental learning':'Gesture controls');
    get('.sigTitle').textContent=title;
    get('.sigBadge').textContent=badge;
    get('.sigDetail').textContent=detail;
    get('.sigQuality').textContent='Quality '+(isLive(s)?s.quality:'—')+'/100';
    get('.sigFeedback').textContent=feedback;
    get('.sigProgress').hidden=!(prep||capture);
    get('.sigProgress b').style.width=(q.progress||0)+'%';
    reset.hidden=!mismatch;
    reset.disabled=sending || busy || s.replay || !isLive(s);
    cancel.hidden=!busy || !(prep||capture);
    cancel.disabled=sending || s.replay || !isLive(s);
    for (const v of slots) {
      const count=q.counts[v.n-1]||0, saved=q.names[v.n-1];
      if (saved && v.input.value!==saved) v.input.value=saved;
      v.input.readOnly=!!count || !!busy;
      v.count.textContent=count===3?'Ready':count+' / 3';
      v.card.classList.toggle('sigHighlight', (busy && q.slot===v.n) || !!(match && q.match===v.n));
      v.bars.forEach((b,i)=>b.classList.toggle('sigFilled',i<count));
      v.record.disabled=sending || !!busy || !!issue;
      v.record.textContent=busy && q.slot===v.n ? 'Capturing…' : count===3?'Record again':'Record';
      v.clear.disabled=sending || busy || !count || !!mismatch || s.replay || !isLive(s);
    }
    get('.sigDelivery').textContent=s.demo?'Demo examples stay in this tab. The simulation sends no MQTT messages.':
      s.mqtt ? (noise?'Home Assistant receives the filtered decision on the Filtered motion entity.':'MQTT is connected.') :
      'MQTT is offline or disabled. On-board recognition works without a broker.';
    if (session!==s.session) {
      recent.length=0;
      session=s.session;
    }
    if (match && !recent.some(entry=>entry.sequence===q.sequence)) {
      recent.unshift({sequence:q.sequence, noise, time:new Date().toLocaleTimeString('en-GB'),
        label:q.names[q.match-1], similarity:q.similarity});
      if (recent.length>12) recent.pop();
    }
    const audit=get('.sigRecent');
    const entries=recent.filter(entry=>entry.noise===noise).slice(0,4);
    audit.hidden=!entries.length;
    if (entries.length && audit.dataset.key!==s.session+'-'+entries[0].sequence) {
      audit.dataset.key=s.session+'-'+entries[0].sequence;
      const body=audit.querySelector('div');
      body.replaceChildren();
      for (const entry of entries) {
        const row=document.createElement('div'), label=document.createElement('strong');
        const score=document.createElement('span'), when=document.createElement('time');
        label.textContent=entry.label;
        score.textContent=entry.similarity+'/100 similarity';
        when.textContent=entry.time;
        row.append(label,score,when);
        body.append(row);
      }
    }
    const latestTime=rows.length?rows[rows.length-1].t:0;
    const levels=Array(32).fill(null);
    for (let i=rows.length-1;i>=0;--i) {
      const entry=rows[i], n=31-Math.floor((latestTime-entry.t)/250);
      if (n<0) break;
      if (entry.a!=null && isLive(s)) levels[n]=Math.max(levels[n]||0,entry.a);
    }
    levels.forEach((v,i)=>{
      const mark=strip.children[i];
      mark.style.height=Math.max(4,v||0)+'%';
      mark.style.opacity=v==null?'.15':v>=s.threshold?'1':'.45';
    });
  }

  const sim = {names:['Double wave','','','Fan oscillation','',''], counts:[3,0,0,3,0,0],
    busy:false, mismatch:false, result:'idle', slot:0, progress:0, match:0, similarity:0, muted:false,
    sequence:0, suppressed:0, alert:false};
  let pending, began, previous, eventAt=-Infinity;
  function simulate(body) {
    sim.slot=body.slot||0;
    sim.progress=0;
    sim.busy=body.action==='record';
    sim.match=sim.similarity=0;
    if (sim.busy) {pending=body;began=Date.now();sim.result='preparing';}
    else if (body.action==='cancel') sim.result='cancelled';
    else {
      if (sim.slot) {sim.counts[sim.slot-1]=0;sim.names[sim.slot-1]='';}
      else {sim.names.fill('');sim.counts.fill(0);sim.mismatch=false;}
      sim.result='cleared';
    }
  }
  function preview(s, now) {
    if (sim.busy) {
      const ms=now-began;
      if (ms<3000) sim.progress=Math.floor(ms/30);
      else if (ms<11000) {sim.result='recording';sim.progress=Math.floor((ms-3000)/80);}
      else {
        const i=pending.slot-1;
        sim.counts[i]=Math.min(3,sim.counts[i]+1);
        sim.names[i]=pending.name;
        sim.busy=false;sim.result='accepted';sim.progress=100;
      }
    }
    if (sim.busy || !isLive(s) || now-eventAt>=3200) sim.match=sim.similarity=0;
    if (!sim.busy && previous==='motion' && s.state==='idle') {
      const slot=sim.sequence%2 ? 4 : 1;
      if (sim.counts[slot-1]===3) {
        sim.match=slot; sim.similarity=91; sim.sequence++;
        if (slot===4) sim.suppressed++;
        eventAt=now;
      }
    }
    previous=s.state;
    sim.muted=sim.match>3;sim.alert=s.state==='motion'&&!sim.muted;
    s.signatures={...sim, counts:sim.counts.slice(), names:sim.names.slice()};
    return s;
  }
  return {mount, render, preview, leave(){latest=null;}};
})();
