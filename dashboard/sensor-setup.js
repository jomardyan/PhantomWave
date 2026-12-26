'use strict';
// GPIO eligibility comes from the current board. The firmware also validates
// every write, including clients which do not use this form.
window.SensorSetup=(()=>{
  const i2c='Share the same SDA and SCL pins with other I²C devices. Use pull-ups to 3.3 V and a unique address.';
  const dht='Connect DATA with a pull-up to 3.3 V. Allow at least 2 seconds between samples.';
  const models={
    bme280:{title:'BME280',description:'Temperature, humidity, pressure',icon:'thermo',channels:['temperature','humidity','pressure'],addresses:[118,119],tip:i2c},
    bmp280:{title:'BMP280',description:'Temperature and pressure',icon:'thermo',channels:['temperature','pressure'],addresses:[118,119],tip:i2c},
    sht31:{title:'SHT31',description:'Temperature and humidity',icon:'drop',channels:['temperature','humidity'],addresses:[68,69],tip:i2c},
    bh1750:{title:'BH1750',description:'Ambient light',icon:'sun',channels:['light'],addresses:[35,92],tip:i2c},
    dht11:{title:'DHT11',description:'Temperature and humidity',icon:'drop',channels:['temperature','humidity'],minimum:2,tip:dht},
    dht22:{title:'DHT22',description:'Temperature and humidity',icon:'drop',channels:['temperature','humidity'],minimum:2,tip:dht},
    ds18b20:{title:'DS18B20',description:'Temperature probe',icon:'thermo',channels:['temperature'],tip:'Use one powered probe per pin. Connect DQ to the GPIO with a 4.7 kΩ pull-up to 3.3 V.'},
    pir:{title:'PIR',description:'Motion sensor',icon:'person',channels:['motion'],binary:true,tip:'Connect the motion signal to the input. Allow the sensor to warm up before interpreting readings.'},
    soil:{title:'Soil moisture',description:'Analog probe',icon:'leaf',channels:['soil'],adc:true,tip:'Connect AO to an ADC1 pin. Compare raw counts in dry and wet soil before interpreting them.'},
    analog:{title:'Analog input',description:'Light, level or potentiometer',icon:'wave',channels:['analog'],adc:true,tip:'Connect the analog signal to ADC1. The value is a raw count from 0 to 4095.'},
    digital:{title:'Digital input',description:'Switch or contact sensor',icon:'pulse',channels:['input'],binary:true,tip:'Use an external pull-up or pull-down. For a switch to ground with a pull-up to 3.3 V, choose Active low.'},
    output:{title:'Digital output',description:'LED or driver control',icon:'power',channels:['output'],binary:true,tip:'Use an LED with a resistor or a suitable driver. Saving or restarting sets this output to Off. Active low makes Off drive high. Anyone with LAN access can switch it.'}
  };
  const key=m=>m&&JSON.stringify([m.type,m.name,m.pin,m.pin2,m.address,m.interval,m.enabled,m.invert]);
  // The onboard OLED shares the sensor bus without occupying a module slot.
  const assignments=board=>board.oled?[{...board.oled,name:'OLED',enabled:true},...board.modules]:board.modules;
  const hex=n=>'0x'+n.toString(16).toUpperCase();
  const pins=m=>m.pin2?'SDA '+m.pin+' · SCL '+m.pin2+' · '+hex(m.address):'GPIO '+m.pin+(m.invert?' · Active low':'');
  let snapshot,submit,original,session,slot,model,preferred;

  function config(){
    return {slot,type:$('sensorType').value,name:$('sensorName').value.trim(),pin:+$('sensorPin').value,
      pin2:model.addresses?+$('sensorPin2').value:0,address:model.addresses?+$('sensorAddress').value:0,
      interval:+$('sensorInterval').value,enabled:$('sensorEnabled').checked,invert:!!model.binary&&$('sensorInvert').checked};
  }
  function conflict(m,others){
    if(m.pin===m.pin2)return 'Choose different pins for SDA and SCL.';
    if(!m.enabled)return '';
    for(const other of others){
      if(!other.enabled||other.slot===m.slot)continue;
      if(other.pin2&&m.pin2){
        if(other.pin!==m.pin||other.pin2!==m.pin2)return 'Share the I²C bus on SDA '+other.pin+' and SCL '+other.pin2+'.';
        if(other.address===m.address)return hex(m.address)+' is already assigned to '+other.name+'.';
      }else if(other.pin===m.pin||other.pin2===m.pin||other.pin===m.pin2)
        return 'GPIO '+(other.pin===m.pin2?m.pin2:m.pin)+' is in use by '+other.name+'.';
    }
    return '';
  }
  function problem(){
    const board=snapshot(),m=config();
    if(board.session!==session||key(board.modules.find(v=>v.slot===slot))!==key(original))
      return 'The board or slot changed. Reopen this editor.';
    if(!m.name||!/^[a-z0-9 _-]{1,24}$/i.test(m.name))
      return 'Use letters A–Z, numbers, spaces, underscores or hyphens in the name.';
    if(!(model.adc?board.adc:board.pins).includes(m.pin)||(model.addresses&&!board.pins.includes(m.pin2)))
      return 'Replace the unavailable GPIO before saving.';
    return conflict(m,assignments(board));
  }
  function preview(){
    const m=config();
    write('sensorConnection',(model.addresses?'I²C · ':model.adc?'ADC1 · ':'')+pins(m));
    write('sensorError',problem());
    write('sensorTip',m.enabled?model.tip:'This setting keeps the configuration and releases the pins. Disconnect unused hardware before sharing a pin.');
    $('sensorSave').disabled=!!$('sensorError').textContent;
  }
  function populate(type,initial){
    const board=snapshot(),other=assignments(board).filter(m=>m.slot!==slot&&m.enabled);
    const busy=n=>other.some(m=>m.pin===n||m.pin2===n);
    const bus=other.find(m=>m.pin2);
    const name=$('sensorName');
    if(!name.value||name.value===model?.title)name.value=models[type].title;
    model=models[type];
    const available=model.adc?board.adc:board.pins;
    const free=available.filter(n=>!busy(n));
    const sda=initial?.pin??(model.addresses?bus?.pin:undefined)??free.find(n=>n===preferred)??free[0]??available[0];
    const scl=initial?.pin2??bus?.pin2??free.find(n=>n!==sda)??available.find(n=>n!==sda);
    function fillPins(select,choices,selected){
      select.replaceChildren(...choices.map(n=>new Option('GPIO '+n+(busy(n)?' · in use':''),n)));
      // Firmware can retain a disabled slot from another board variant.
      if(selected&&!choices.includes(selected)){
        const old=new Option('GPIO '+selected+' · unavailable',selected);
        old.disabled=true;
        select.add(old);
      }
      select.value=selected;
    }
    fillPins($('sensorPin'),available,sda);
    fillPins($('sensorPin2'),board.pins,scl);
    $('sensorPinLabel').textContent=model.addresses?'SDA':model.adc?'ADC1 pin':'GPIO';
    $('sensorClock').hidden=$('sensorAddr').hidden=!model.addresses;
    if(model.addresses){
      $('sensorAddress').replaceChildren(...model.addresses.map(n=>new Option(hex(n),n)));
      $('sensorAddress').value=initial?.address??model.addresses.find(a=>!other.some(m=>m.address===a))??model.addresses[0];
    }
    $('sensorInterval').min=model.minimum||1;
    $('sensorInterval').value=initial?.interval??(model.binary?1:2);
    $('sensorPolarity').hidden=!model.binary;
    $('sensorInvert').checked=!!initial?.invert;
    preview();
  }
  function open(type='bme280',existing,pin){
    const board=snapshot();
    slot=existing?.slot??[1,2,3,4,5,6].find(n=>!board.modules.some(m=>m.slot===n));
    if(!slot)return;
    session=board.session;
    preferred=pin;
    original=existing;
    model=null;
    write('sensorEditorTitle',existing?'Edit module':'Add module');
    $('sensorType').value=type;
    $('sensorName').value=existing?.name||'';
    $('sensorEnabled').checked=existing?.enabled??true;
    $('sensorRemove').hidden=!existing;
    populate(type,existing);
    $('sensorEditor').showModal();
    $('sensorEditor').scrollTop=0;
    $('sensorType').focus({preventScroll:true});
  }
  async function save(command){
    const form=$('sensorForm');
    form.inert=true;
    try{
      await submit(command);
      $('sensorEditor').close();
    }catch(error){
      write('sensorError',error.message);
    }finally{form.inert=false;}
  }
  function init(current,send){
    snapshot=current;submit=send;
    for(const [type,m] of Object.entries(models)){
      const description=m.title+' · '+m.description;
      $('sensorType').add(new Option(description,type));
      const button=document.createElement('button');
      button.innerHTML=icon(m.icon)+'<span><b>'+m.title+'</b><small>'+m.description+'</small></span>'+icon('plus');
      button.onclick=()=>open(type);
      $('sensorCatalog').append(button);
    }
    $('sensorAdd').onclick=()=>open();
    $('sensorClose').onclick=$('sensorCancel').onclick=()=>$('sensorEditor').close();
    $('sensorForm').oninput=e=>{
      if(e.target===$('sensorType'))populate(e.target.value);
      else preview();
    };
    $('sensorForm').onsubmit=e=>{
      e.preventDefault();
      preview();
      if(!$('sensorSave').disabled)save(config());
    };
    $('sensorRemove').onclick=()=>modal('Remove module?',
      '<p>This frees the slot and clears its readings in this tab.</p>','Remove',()=>{
        const board=snapshot();
        if(board.session!==session||key(board.modules.find(m=>m.slot===slot))!==key(original))
          write('sensorError','This slot changed. Reopen the editor.');
        else save({slot,remove:true});
      });
  }
  return {init,open,key,pins,models,assignments};
})();
