'use strict';
// Bundled with the firmware. All searches and navigation stay on this device.
window.RadarHelp = (() => {
  const articles = new Map(RadarGuide.map(article=>[article.id,article]));
  const icons = {
    overview:'radar',calibration:'target',settings:'tune',sensors:'plug',system:'chip',led:'sun',training:'learn',
    events:'history',wifi:'wifi',integrations:'plug',troubleshooting:'help',lab:'lab',
    replay:'history',sculpture:'wave',dna:'pulse',gestures:'person',memory:'changed',
    mapping:'grid',stealth:'shield',noise:'tune',micro:'wave',painting:'sun'
  };
  const related = {
    overview:'calibration',calibration:'training',training:'dna',events:'replay',
    settings:'led',sensors:'integrations',system:'integrations',led:'stealth',wifi:'troubleshooting',troubleshooting:'calibration',
    integrations:'gestures',lab:'replay',replay:'sculpture',sculpture:'painting',
    dna:'training',gestures:'integrations',noise:'gestures',memory:'mapping',
    mapping:'stealth',stealth:'led',micro:'memory',painting:'sculpture'
  };
  const compact = matchMedia('(max-width: 720px)');
  const normalize = value=>value.toLowerCase().replace(/[\s\-‑–—]+/g,'');
  const index = RadarGuide.map(a=>({
    a, title:normalize(a.title), terms:normalize([a.id,a.group,a.title,a.intro,...a.sections.flat()].join(' '))
  }));
  let guide, popup, search, list, page, current, context, trigger, data;
  let delay, pinned=false, skipFocus=false;
  const make=(tag,txt,cls)=>{
    const el=document.createElement(tag);
    if(cls)el.className=cls;
    if(txt)el.textContent=txt;
    return el;
  };
  function here(){
    if(inPortal)return 'wifi';
    const name=section==='lab'?location.hash.split('/')[1]||'lab':section;
    return articles.has(name)?name:'overview';
  }
  function showTopics(show){
    guide.classList.toggle('isBrowsing',show);
    $('guideBrowse').setAttribute('aria-expanded',String(show));
    $('guideBrowse').querySelector('span').textContent=show?'Article':'Topics';
  }
  function topics(){
    const query=search.value.trim().toLowerCase().split(/\s+/).map(normalize).filter(Boolean);
    const matches=index.filter(item=>query.every(word=>item.terms.includes(word)));
    const rank=item=>query.length?query.filter(w=>item.title.includes(w)).length:Number(item.a.id===context);
    matches.sort((a,b)=>rank(b)-rank(a));
    list.replaceChildren();
    if(!matches.length){
      const empty=make('p','No topics found. Try “motion”, “LED” or “Wi-Fi”.','guideEmpty');
      empty.setAttribute('role','status');
      list.append(empty);
      return;
    }
    let previous='';
    for(const {a} of matches){
      const group=query.length?matches.length+(matches.length===1?' result':' results'):
        a.id===context?'On this page':a.group;
      if(group!==previous)list.append(make('div',group,'guideLabel'));
      previous=group;
      const btn=make('button');
      btn.dataset.topic=a.id;
      btn.innerHTML=icon(icons[a.id]||'book');
      btn.append(make('span',a.title));
      if(a.id===current.id)btn.setAttribute('aria-current','true');
      btn.onclick=()=>readTopic(a.id);
      list.append(btn);
    }
  }
  function readTopic(id){
    current=articles.get(id)||articles.get('overview');
    showTopics(false);
    if(compact.matches)search.blur();
    const group=$('guideGroup');
    group.innerHTML=icon(icons[current.id]||'book');
    group.append(document.createTextNode(current.group));
    write('guideTitle',current.title);
    write('guideIntro',current.intro);
    const steps=$('guideSteps');
    steps.replaceChildren();
    for(const [heading,body] of current.sections){
      const block=make('div');
      block.append(make('h4',heading),make('p',body));
      steps.append(block);
    }
    const next=articles.get(related[current.id]);
    $('guideRelated').hidden=!next;
    if(next){
      $('guideRelated').replaceChildren(make('span',next.title));
      $('guideRelated').insertAdjacentHTML('beforeend',icon('arrow'));
      $('guideRelated').onclick=()=>{search.value='';readTopic(next.id);};
    }
    $('guideGo').hidden=inPortal||!current.route;
    $('guideGo').onclick=()=>{
      guide.close();
      if(location.hash!==current.route)location.hash=current.route;
      else window.scrollTo(0,0);
    };
    const previousTop=list.scrollTop;
    topics();
    list.scrollTop=previousTop;
    page.scrollTop=0;
    if(guide.open)$('guideTitle').focus({preventScroll:true});
  }
  function open(id,source){
    if(guide.open||$('modal').open)return;
    const origin=source||trigger;
    dismiss();
    if(origin)restore(origin);
    context=here();
    search.value='';
    readTopic(id||context);
    list.scrollTop=0;
    document.body.classList.add('readingGuide');
    guide.showModal();
    list.querySelector('[aria-current]')?.scrollIntoView({block:'nearest'});
  }
  function restore(el){
    skipFocus=true;
    el.focus({preventScroll:true});
    skipFocus=false;
  }

  // The floater is outside the cards so their overflow and the chart canvas
  // cannot clip it. Anchor it to the current viewport, including after scroll.
  function position(){
    if(!trigger)return;
    const r=trigger.getBoundingClientRect(),w=document.documentElement.clientWidth,h=innerHeight;
    if(!r.width||r.bottom<0||r.top>h){dismiss();return;}
    const pw=popup.offsetWidth,ph=popup.offsetHeight;
    const below=r.bottom+ph+14<h||r.top<h-r.bottom;
    const x=clamp(r.left+r.width/2-pw/2,10,w-pw-10);
    popup.style.left=x+'px';
    popup.style.top=clamp(below?r.bottom+6:r.top-ph-6,8,h-ph-8)+'px';
    popup.style.setProperty('--pin',clamp(r.left+r.width/2-x,15,pw-15)+'px');
    popup.classList.toggle('tipBelow',below);
  }
  function dismiss(focus=false){
    clearTimeout(delay);
    if(!trigger)return;
    const old=trigger;
    trigger=null;
    pinned=false;
    popup.hidden=true;
    old.setAttribute('aria-expanded','false');
    old.removeAttribute('aria-describedby');
    if(focus)restore(old);
  }
  function exitSoon(){
    clearTimeout(delay);
    delay=setTimeout(()=>{
      if(!pinned&&!popup.contains(document.activeElement)&&!trigger?.matches(':focus-visible'))dismiss();
    },180);
  }
  function reveal(button,tip){
    if(document.body.classList.contains('readingGuide'))return;
    clearTimeout(delay);
    if(trigger&&trigger!==button)dismiss();
    trigger=button;
    data=tip;
    if(button.parentElement.matches('.cap h2')){
      if(view==='heat')data=['','Activity heatmap','Each heatmap row tracks one frequency band. New samples appear at the right. In light mode, darker cells mean more activity and stripes mark missing data. Tap a cell or use the arrow keys to inspect it.','overview'];
      if(view==='map')data=['','Room layout','Drag the two devices to match your room. For measured coverage, walk the grid in Sensitivity map.','mapping'];
    }
    write('tipTitle',data[1]);
    write('tipBody',data[2]);
    popup.hidden=false;
    trigger.setAttribute('aria-expanded','true');
    trigger.setAttribute('aria-describedby','tipBody');
    position();
  }
  function attach(parent,tip){
    if(!parent||parent.querySelector('.tipButton'))return;
    const b=make('button',null,'tipButton');
    b.type='button';
    b.innerHTML=icon('info');
    b.setAttribute('aria-label','Help with '+tip[1]);
    b.setAttribute('aria-controls','quickHelp');
    b.setAttribute('aria-expanded','false');
    b.onpointerenter=e=>{
      if(e.pointerType==='mouse'&&(!pinned||trigger===b))reveal(b,tip);
    };
    b.onpointerleave=exitSoon;
    b.onfocus=()=>{if(!skipFocus&&b.matches(':focus-visible'))reveal(b,tip);};
    b.onblur=exitSoon;
    b.onclick=e=>{
      e.stopPropagation();
      if(trigger===b&&pinned){dismiss();return;}
      reveal(b,tip);
      pinned=true;
      if(e.detail===0)$('tipOpen').focus({preventScroll:true});
    };
    parent.append(b);
  }
  function sync(){
    dismiss();
    if(guide.open)guide.close();
    for(const tip of RadarTips)attach(document.querySelector(tip[0]),tip);
    document.querySelector('#labTop .tipButton').hidden=here()!=='lab';
  }
  function init(){
    guide=$('guide');popup=$('quickHelp');search=$('guideSearch');list=$('guideTopics');page=$('guidePage');
    $('help').onclick=$('guideLink').onclick=e=>open(null,e.currentTarget);
    $('guideClose').onclick=()=>guide.close();
    guide.addEventListener('close',()=>{
      if(!guide.open)document.body.classList.remove('readingGuide');
    });
    guide.onclick=e=>{
      if(e.target!==guide)return;
      const r=guide.getBoundingClientRect();
      if(e.clientX<r.left||e.clientX>r.right||e.clientY<r.top||e.clientY>r.bottom)guide.close();
    };
    search.oninput=()=>{topics();list.scrollTop=0;showTopics(true);};
    search.onfocus=()=>{if(compact.matches)showTopics(true);};
    search.onkeydown=e=>{
      if(e.isComposing)return;
      const first=list.querySelector('button');
      if(e.key==='Enter')first?.click();
      if(e.key==='ArrowDown'){e.preventDefault();first?.focus();}
    };
    $('guideBrowse').onclick=()=>{
      const show=!guide.classList.contains('isBrowsing');
      if(show){search.value='';topics();list.scrollTop=0;}
      showTopics(show);
    };
    $('tipOpen').onclick=()=>open(data[3]);
    $('tipClose').onclick=()=>dismiss(true);
    popup.onpointerenter=()=>clearTimeout(delay);
    popup.onpointerleave=exitSoon;
    document.addEventListener('pointerdown',e=>{
      if(trigger&&!popup.contains(e.target)&&!trigger.contains(e.target))dismiss();
    },true);
    document.addEventListener('focusin',e=>{
      if(trigger&&!popup.contains(e.target)&&trigger!==e.target)dismiss();
    });
    document.addEventListener('keydown',e=>{
      if(e.key==='Escape'&&trigger){e.preventDefault();dismiss(true);}
      if(e.key==='?'&&!e.ctrlKey&&!e.metaKey&&!e.altKey&&!e.target.closest('input,textarea,select,[contenteditable]')){
        e.preventDefault();open();
      }
    });
    window.addEventListener('scroll',position,{passive:true});
    window.addEventListener('resize',position);
  }
  return {init,sync};
})();
