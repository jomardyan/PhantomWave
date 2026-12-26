// Apple Home shares the board's live status stream. Send only the edited
// setting so a phone, a browser and the physical buttons can work together.
const RadarHome = (() => {
  const panel = document.getElementById('homeConfig');
  const controls = panel.querySelectorAll('[data-home-key]');
  const pages = panel.querySelectorAll('[data-home-page]');
  const editing = new Set(), pending = new Map();
  let jump = false;

  function showPanel(){
    if ($('appleHome').hidden || section !== 'settings') return;
    jump = false;
    $('homeTitle').focus({preventScroll:true});
    $('appleHome').scrollIntoView({block:'start'});
  }
  for (const id of ['homeJump','homeShortcut']) {
    document.getElementById(id).addEventListener('click', () => {
      if (location.hash === '#settings/home') showPanel();
    });
  }
  function route(){
    jump = location.hash === '#settings/home';
    if (jump) requestAnimationFrame(showPanel);
  }
  function feedback(message,error=false){
    write('homeFeedback',message);
    $('homeFeedback').classList.toggle('error',error);
    toast(message);
  }
  async function change(key,value){
    if (pending.has(key) || !lastPacket || !state.homekit?.ready) return;
    pending.set(key,value);
    renderAppleHome();
    try {
      await send('homekit',{[key]:value});
      if (key==='calibrate') feedback('Calibration started. Keep the room still.');
      else if (key==='page') feedback(['Activity','Heatmap','Stats'][value]+' selected on the TTGO.');
      else feedback('Apple Home settings updated.');
    } catch {
      feedback('Change failed. Check the connection and wait for the radar to be ready.',true);
    } finally {
      pending.delete(key);
      renderAppleHome();
    }
  }
  function rangeLabel(el){
    const threshold=el.id==='homeThreshold';
    write(el.id+'Value',el.value+(threshold?' / 100':' s'));
  }
  for (const el of controls){
    const key=el.dataset.homeKey;
    if (el.type==='range'){
      el.addEventListener('input',()=>{editing.add(key);rangeLabel(el);});
      el.addEventListener('change',()=>{editing.delete(key);change(key,el.valueAsNumber);});
      el.addEventListener('blur',()=>{editing.delete(key);renderAppleHome();});
      el.addEventListener('pointercancel',()=>{editing.delete(key);renderAppleHome();});
    } else {
      el.addEventListener('click',()=>change(key,!state.homekit[key]));
    }
  }
  for (const el of pages) el.addEventListener('click',()=>change('page',Number(el.dataset.homePage)));
  document.getElementById('homeCalibrate').addEventListener('click',()=>{
    modal('Calibrate radar','<p>Keep the room still while the radar measures its baseline. Home sensor readings will pause during calibration.</p>',
          'Calibrate',()=>change('calibrate',true));
  });
  function update(h,s){
    const advanced=typeof h.alerts==='boolean' && Number.isInteger(h.page);
    for (const el of document.querySelectorAll('[data-home-advanced]')) el.hidden=!advanced;
    $('homeLegacy').hidden=advanced;
    write('homeName',h.accessory||'');
    if (advanced){
      $('homePages').hidden=h.page<0;
      for (const el of controls){
        const key=el.dataset.homeKey;
        const value=pending.has(key)?pending.get(key):h[key];
        el.disabled=!h.ready || pending.has(key);
        if (el.type==='range'){
          if (!editing.has(key)) {el.value=value;rangeLabel(el);}
        } else {
          el.setAttribute('aria-checked',String(value));
          el.title=value?'On':'Off';
        }
      }
      for (const el of pages){
        el.disabled=!h.ready || pending.has('page');
        el.setAttribute('aria-pressed',String(h.display && h.page===Number(el.dataset.homePage)));
      }
      const busy=h.calibrating || pending.has('calibrate');
      $('homeCalibrate').disabled=busy || !h.ready || !h.valid || trainingBusy() || !!s.signatures?.busy || !!s.stealth?.active;
      write('homeCalibrate',busy?'Calibrating…':'Calibrate');
      write('homeHold',s.hold+' s');
      write('homeActivity',h.valid?s.activity+' / 100':'—');
      write('homeQuality',h.valid?s.quality+' / 100':'—');
      write('homeRssi',s.rssi?s.rssi+' dBm':'—');
      write('homeRate',s.pps+' Hz');
      write('homeChannel',s.channel||'—');
      write('homeMotions',s.stats?.motions??'—');
      write('homeChanges',s.stats?.changes??'—');
      if (!h.alerts){
        $('homeSignal').hidden=false;
        write('homeSignal','Radar Alerts are paused. Live board readings and local detection continue.');
      }
    }
    if (jump) requestAnimationFrame(showPanel);
  }
  return {route,update};
})();
