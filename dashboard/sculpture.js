/* Offline signal views. Each surface, trace and light mark is derived from the
   supplied snapshot rows. There is no timer generating replacement samples. */
(() => {
  'use strict';
  const tau=Math.PI*2, clamp=(n,a=0,b=1)=>Math.max(a,Math.min(n,b));
  const sin=Math.sin, cos=Math.cos, dist=(a,b)=>Math.hypot(a.x-b.x,a.y-b.y);
  const valid=s=>s && Number.isFinite(s.t) && s.b?.length===24 && s.b.every(v=>Number.isFinite(v)&&v>=0&&v<=100);
  const samples=rows=>rows.filter(valid);
  const peak=row=>Math.max(...row.b);
  const mean=row=>row.b.reduce((a,b)=>a+b,0)/24;
  const seconds=rows=>rows.length<2?0:(rows[rows.length-1].t-rows[0].t)/1000;
  const badSignal=s=>!s.replay&&['connecting','offline','no_signal','calibrating'].includes(s.state);
  const source=s=>s.replay?(s.demo?'Demo replay':'Replay'):s.demo?'Demo':'Live';
  const rgb=color=>color.match(/../g).map(v=>parseInt(v,16));
  const cssColor=(c,a=1)=>'rgba('+c.join(',')+','+a+')';
  function ramp(colors){
    const stops=colors.map(rgb);
    return value=>{
      const t=clamp(value)*(stops.length-1),i=Math.min(stops.length-2,Math.floor(t));
      return stops[i].map((c,j)=>Math.round(c+(stops[i+1][j]-c)*(t-i)));
    };
  }
  const modes=[
    ['Neon ocean','Height shows signal change. Each ridge spans 24 bands, with the newest edge in mint.',['12699e','00c5e8','25fdb6','eaffbc']],
    ['Holographic wireframe','Follow each band through time. Violet peaks show stronger changes in the channel.',['485bd3','9464fe','eb9aff','fbf3ff']],
    ['Plasma cloud','The cloud expands with activity. Each layer holds 24 bands, with newer samples near the top.',['4548c1','615bff','fc429d','ffc964']],
    ['Frequency waterfall','Amber traces follow the 24 bands. The newest sample appears on the lowest step.',['5a557e','fa6369','ffac4b','fff2aa']],
    ['Cyberpunk radar','Each spoke represents one band. New samples appear at the rim. Angles have no physical direction.',['21468b','128dff','12f5ff','ff3c92']]
  ].map(([label,info,colors])=>({label,info,paint:ramp(colors),color:'#'+colors[2]}));

  // Preserve missing bands as holes. Limit geometry on long or high-rate feeds.
  function timeline(rows){
    if(!rows.length)return [];
    const newest=rows[rows.length-1].t;
    const seq=rows.filter(s=>s.t>=newest-60000&&s.t<=newest);
    const begin=seq[0].t, span=Math.max(1000,newest-begin);
    const out=[];
    let last=null,gap=false;
    for(let i=0;i<seq.length;i++){
      const s=seq[i];
      if(!valid(s)){gap=true;continue;}
      if(last&&s.t-last.t<span/114&&i<seq.length-1&&!gap)continue;
      out.push({t:s.t,b:s.b,age:clamp((newest-s.t)/span),gap:gap||!!(last&&s.t-last.t>1400)});
      gap=false;last=s;
    }
    return out;
  }

  // The same CPU-side buffers supply both renderers. Only the populated
  // ranges are uploaded to WebGL as new signal rows arrive.
  const scratch=[];
  function buffer(i,size){
    if(!scratch[i]||scratch[i].length<size)scratch[i]=new Float32Array(size+6144);
    return {data:scratch[i],used:0};
  }
  function geometry(series,mode){
    const nRows=series.length;
    const faces=buffer(0,(mode===0||mode===3)?nRows*69*48:0);
    const edges=buffer(1,16*(nRows*100+1050)),stars=buffer(2,8*(nRows*120+48));
    const paint=modes[mode].paint;
    const vert=(dst,p,c,a,w)=>{
      const b=dst.data,i=dst.used;
      b[i]=p[0];b[i+1]=p[1];b[i+2]=p[2];b[i+3]=c[0];b[i+4]=c[1];b[i+5]=c[2];
      b[i+6]=a;b[i+7]=w;dst.used+=8;
    };
    const line=(p,q,c,a,d=c)=>{vert(edges,p,c,a,1);vert(edges,q,d,a,1);};
    const dot=(p,c,w,a)=>vert(stars,p,c,a,w);
    const quad=(p,q,r,s)=>{
      const b=faces.data,i=faces.used;
      b.set(p,i);b.set(q,i+8);b.set(r,i+16);
      b.set(p,i+24);b.set(r,i+32);b.set(s,i+40);faces.used+=48;
    };
    const floor=[44,117,155],mint=[105,255,219],az=[41,188,255];
    const ring=(radius,y,color,opacity)=>{
      let p=[radius,y,0];
      for(let j=1;j<=120;j++){
        const angle=j*tau/120,q=[radius*cos(angle),y,radius*sin(angle)];
        line(p,q,color,opacity);p=q;
      }
    };
    if(mode===2){
      // A helix wraps each 24-band sweep around the time axis. Each little
      // cluster has a deterministic offset within its band's sector.
      ring(1.47,-1.02,floor,.62);ring(1.25,-1.02,floor,.32);
      for(const row of series){
        const y=.96-1.92*row.age;
        for(let i=0;i<24;i++){
          const a=row.b[i]/100,angle=(i+.5)/24*tau+row.age*2.7;
          const radius=.56+.72*a, height=y+.09*sin(angle*2+row.age*3);
          const col=paint(.72*a+.28*(1-row.age));
          const p=[radius*cos(angle),height,radius*sin(angle)];
          dot(p,col,11+25*a,.1+.14*a);
          for(let j=0;j<4;j++){
            const phase=j*2.37+i*.283+row.age*13;
            const r=radius+.21*cos(phase)+.055*sin(phase*4);
            const theta=angle+.112*sin(phase);
            dot([r*cos(theta),height+.086*cos(phase*1.7),r*sin(theta)],col,1.4+j*.7+.7*a,.43+.39*a);
          }
        }
      }
    }else if(mode===4){
      for(let i=1;i<=5;i++)ring(i*.32,-.49,i===5?az:floor,i===5?.86:.5);
      ring(1.65,-.49,floor,.44);
      for(let i=0;i<96;i++){
        const a=tau*i/96;
        const ray=(r,y)=>[cos(a)*r,y,sin(a)*r];
        line(ray(i%4?1.67:.1,-.49),ray(i%4?1.69:1.75,-.49),i%4?az:mint,i%4?.53:.28);
      }
      let prev;
      for(const row of series){
        const radius=.23+1.35*(1-row.age),current=[];
        const newest=row===series[series.length-1];
        for(let i=0;i<24;i++){
          const a=tau*i/24,v=row.b[i]/100,c=paint(v);
          const p=[radius*cos(a),-.46+v*(.53+.67*(1-row.age)),radius*sin(a)];
          if(prev&&!row.gap)line(prev[i],p,c,.36);
          if(newest){
            line([p[0],-.49,p[2]],p,c,.92);
            dot(p,c,20,.61);dot(p,[208,255,253],4,.95);
          }else dot(p,c,2.4+v*2,.4);
          current.push(p);
        }
        for(let i=0;i<24;i++)line(current[i],current[(i+1)%24],paint(row.b[i]/100),newest?1:.22);
        prev=current;
      }
    }else{
      const wire=mode===1,falls=mode===3;
      const base=-.55,xAt=i=>(i/23-.5)*3.58;
      for(let i=0;i<24;i++)line([xAt(i),base,-1.12],[xAt(i),base,1.12],floor,.32);
      for(let i=0;i<=12;i++)line([xAt(0),base,-1.12+i*2.24/12],[xAt(23),base,-1.12+i*2.24/12],floor,.32);
      let prev=null;
      // Subdivide between adjacent bands to soften the crests without
      // changing the values at any measured band or bridging a time gap.
      const last=series[series.length-1], subdivisions=wire?1:3;
      for(let n=0;n<series.length;n++){
        const row=series[n],z=(.5-row.age)*2.22,now=row===last;
        const current=[];
        for(let j=0;j<=23*subdivisions;j++){
          const k=Math.floor(j/subdivisions),t=j/subdivisions-k,blend=t*t*(3-2*t);
          const v=(row.b[k]*(1-blend)+row.b[Math.min(k+1,23)]*blend)/100;
          const y=base+.05+(falls?row.age*1.16+.81*v:1.42*v),p=[xAt(j/subdivisions),y,z];
          const c=paint(v),shade=(falls?.035:.078)+v*v*(falls?.16:.26);
          const fill=[p[0],p[1],p[2],c[0]*shade,c[1]*shade,c[2]*shade,1,1];
          const above=prev&&!row.gap?prev[j]:null,back=current[j-1];
          if(back){
            if(!wire&&!falls&&above)quad(back.fill,fill,above.fill,prev[j-1].fill);
            if(falls){
              const bottom=base+1.16*row.age;
              const under=a=>[a[0],bottom,z,16,11,26,1,1];
              quad(back.fill,fill,under(p),under(back.p));
            }
            if(!falls||n%2===0||now)line(back.p,p,now&&!falls?mint:back.c,now?1:wire?.49:falls?.76:.45+.35*v,c);
          }
          if(above&&!falls&&j%subdivisions===0)line(above.p,p,above.c,wire?.64:.23,c);
          if(j%subdivisions===0){
            if(now){
              line([p[0],base,z],p,falls?c:mint,.27);
              dot(p,falls?c:mint,14,.34);dot(p,[210,252,255],3.2,.9);
            }
            if(wire||v>.24){
              dot(p,c,1.5+v*2,.34+v*.45);
              if(v>.56)dot(p,c,8+14*v,.05+v*.065);
            }
          }
          current.push({p,c,fill});
        }
        if(prev&&!row.gap&&wire&&n%8===0){
          for(let k=0;k<24;k+=3)line(current[k].p,[xAt(k),base,z],paint(row.b[k]/100),.17);
        }
        prev=current;
      }
    }
    return [faces,edges,stars].map(part=>part.data.subarray(0,part.used));
  }

  const vertex='attribute vec3 pos;attribute vec3 tone;attribute vec2 effect;'+
    'uniform vec4 turn;uniform vec3 fit;varying vec4 tint;'+
    'void main(){float x=pos.x*turn.x-pos.z*turn.y;float z=pos.z*turn.x+pos.x*turn.y;'+
    'float y=pos.y*turn.z-z*turn.w;float d=pos.y*turn.w+z*turn.z;'+
    'float w=1.0-d*0.102;gl_Position=vec4(x*fit.x,y*fit.y,-d*.13,w);'+
    'gl_PointSize=effect.y*fit.z/w;tint=vec4(tone/255.0,effect.x);}';
  const fragment='precision mediump float;varying vec4 tint;uniform bool sprite;'+
    'void main(){float a=1.;if(sprite){vec2 p=gl_PointCoord*2.-1.;a=max(0.,1.-dot(p,p));a*=a;}'+
    'gl_FragColor=vec4(tint.rgb,tint.a*a);}';
  function webgl(canvas){
    const gl=canvas.getContext('webgl',{antialias:true,alpha:true,premultipliedAlpha:true});
    if(!gl)return null;
    const program=gl.createProgram();
    function attach(type,code){
      const shader=gl.createShader(type);
      gl.shaderSource(shader,code);gl.compileShader(shader);
      if(!gl.getShaderParameter(shader,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(shader));
      gl.attachShader(program,shader);gl.deleteShader(shader);
    }
    attach(gl.VERTEX_SHADER,vertex);attach(gl.FRAGMENT_SHADER,fragment);
    gl.linkProgram(program);
    if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(program));
    gl.useProgram(program);
    const attr=['pos','tone','effect'].map(k=>gl.getAttribLocation(program,k));
    const [turn,fit,sprite]=['turn','fit','sprite'].map(k=>gl.getUniformLocation(program,k));
    const buffers=[gl.createBuffer(),gl.createBuffer(),gl.createBuffer()];
    let batch;
    gl.enable(gl.DEPTH_TEST);gl.depthFunc(gl.LEQUAL);gl.clearColor(0,0,0,0);
    return function draw(parts,yaw,pitch,size,ratio){
      const w=canvas.width,h=canvas.height;
      gl.viewport(0,0,w,h);
      gl.depthMask(true);gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
      gl.uniform4f(turn,cos(yaw),sin(yaw),cos(pitch),sin(pitch));
      gl.uniform3f(fit,2*size/w,2*size/h,ratio);
      for(let n=0;n<3;n++){
        const data=parts[n];if(!data.length)continue;
        gl.bindBuffer(gl.ARRAY_BUFFER,buffers[n]);
        if(batch!==parts)gl.bufferData(gl.ARRAY_BUFFER,data,gl.DYNAMIC_DRAW);
        for(let i=0;i<3;i++){
          gl.enableVertexAttribArray(attr[i]);gl.vertexAttribPointer(attr[i],i===2?2:3,gl.FLOAT,false,32,i*12);
        }
        gl.uniform1i(sprite,n===2?1:0);
        if(n===0){
          gl.disable(gl.BLEND);gl.enable(gl.POLYGON_OFFSET_FILL);gl.polygonOffset(1,1);
        }else{
          gl.disable(gl.POLYGON_OFFSET_FILL);gl.depthMask(false);gl.enable(gl.BLEND);
          gl.blendFuncSeparate(gl.SRC_ALPHA,gl.ONE,gl.ONE,gl.ONE_MINUS_SRC_ALPHA);
        }
        gl.drawArrays([gl.TRIANGLES,gl.LINES,gl.POINTS][n],0,data.length/8);
      }
      batch=parts;
    };
  }

  // A low-resolution line-and-particle projection for contexts lacking WebGL.
  function software(canvas){
    const ctx=canvas.getContext('2d');
    return function draw(parts,yaw,pitch,size,ratio){
      const w=canvas.width,h=canvas.height;
      ctx.clearRect(0,0,w,h);ctx.globalCompositeOperation='lighter';
      const cy=cos(yaw),sy=sin(yaw),cp=cos(pitch),sp=sin(pitch);
      let x,y;
      function project(a,i){
        const z=cy*a[i+2]+sy*a[i],k=size/(1-.102*(cp*z+sp*a[i+1]));
        x=w/2+k*(cy*a[i]-sy*a[i+2]);y=h/2-k*(cp*a[i+1]-sp*z);
      }
      ctx.lineWidth=.85*ratio;
      for(let n=1;n<3;n++){
        const a=parts[n];
        for(let i=0;i<a.length;i+=n===1?16:8){
          if(n===2&&a[i+7]>6&&a[i+6]<.2)continue;
          project(a,i);
          const col='rgb('+a[i+3]+','+a[i+4]+','+a[i+5]+')';
          ctx.globalAlpha=clamp(a[i+6]*(n===1?.83:.55));
          if(n===1){
            ctx.beginPath();ctx.moveTo(x,y);project(a,i+8);ctx.lineTo(x,y);
            ctx.strokeStyle=col;ctx.stroke();
          }else{
            const r=ratio*a[i+7]*.30;
            ctx.fillStyle=col;ctx.beginPath();ctx.arc(x,y,r,0,tau);ctx.fill();
          }
        }
      }
      ctx.globalAlpha=1;
    };
  }


  // Light paintings are deterministic projections of one fixed capture.
  // The download follows the same paths as the preview, at print resolution.
  const palettes=[
    ['Aurora','35f3c6','43a3ff','aa7aff','ffe5ac'],
    ['Solar','f84972','ff8542','ffd084','8d51ff'],
    ['Marine','1554ff','22d1ff','49ffdf','dcffc9'],
    ['Blossom','805bff','f185ef','f2517b','ffd698']
  ];
  const styles=['Orbit bloom','Silk current','Afterglow'];
  function painting(canvas,rows,style,index,width){
    canvas.width=width;canvas.height=width*2/3;
    const c=canvas.getContext('2d',{alpha:false});
    if(!c)throw Error('Canvas unavailable');
    c.setTransform(width/1200,0,0,width/1200,0,0);
    const colors=palettes[index].slice(1),paint=ramp(colors);
    const seq=timeline(rows),span=seconds(rows);
    const summary=Array.from({length:24},(_,j)=>seq.reduce((a,s)=>a+s.b[j],0)/seq.length/100);
    const average=summary.reduce((a,b)=>a+b)/24;
    const energy=seq.map(s=>mean(s)/100);
    // Session-dependent phase, independent of start date or device identity.
    let phase=span*.074;
    for(let i=0;i<seq.length;i++)phase+=energy[i]*(i+1)*.008;
    phase%=tau;
    c.fillStyle='#040814';c.fillRect(0,0,1200,800);
    c.globalCompositeOperation='lighter';
    const halo=(x,y,r,col,a)=>{
      const g=c.createRadialGradient(x,y,0,x,y,r);
      g.addColorStop(0,cssColor(col,a));g.addColorStop(.38,cssColor(col,a*.37));
      g.addColorStop(1,cssColor(col,0));c.fillStyle=g;c.fillRect(x-r,y-r,r*2,r*2);
    };
    const stroke=(color,a,w)=>{c.strokeStyle=cssColor(color,a);c.lineWidth=w;c.stroke();};
    const spark=(x,y,r,col,a)=>{c.fillStyle=cssColor(col,a);c.beginPath();c.arc(x,y,r,0,tau);c.fill();};
    halo(315,370,490,paint(.28),.125);halo(828,436,495,paint(.64),.134);
    c.translate(600,400);c.lineCap='round';c.lineJoin='round';
    const tw=seq.length;
    for(let i=0;i<tw;i++){
      const row=seq[i];
      for(let j=0;j<24;j++){
        const a=row.b[j]/100, angle=phase+i*2.39996+j*1.939;
        const radius=100+340*a+154*cos(2.42*i+j*.341);
        spark(1.59*radius*cos(angle),radius*sin(angle),.48+.85*a,paint(a),.085+.4*a);
      }
    }

    if(style===0){
      // Each of the 24 petals bends according to its band across time.
      for(let band=0;band<24;band++){
        const adjacent=(band+1)%24,theta=band/24*tau+phase*.14;
        const core=100+summary[band]*130;
        const col=paint(.08+band/26);
        halo(core*cos(theta),core*sin(theta),130,col,.086);
        for(let l=0;l<28;l++){
          const lane=l/28,angle=theta+.31*lane;
          const twist=sin(theta*3+phase)*.56+.42;
          c.beginPath();
          let prevX,prevY;
          for(let k=0;k<tw;k++){
            const row=seq[k],t=1-row.age;
            const a=(row.b[band]*(1-lane)+row.b[adjacent]*lane)/100;
            const scale=sin(Math.PI*t);
            const theta2=angle+(.4+.61*t+.39*lane)*sin(t*tau+lane*.64)+t*twist+.26*a;
            const r=core*(.7+.3*lane)+(70+112*a+lane*46)*scale+33*sin(t*tau+phase+theta*2);
            const x=1.28*r*cos(theta2),y=r*sin(theta2);
            if(!k||row.gap)c.moveTo(x,y);
            else c.quadraticCurveTo(prevX,prevY,(prevX+x)*.5,(prevY+y)*.5);
            prevX=x;prevY=y;
          }
          stroke(col,.101+summary[band]*.09,l%7?.79:1.48);
          if(l%7===0){
            // One highlight on each bundle at the strongest sampled crest.
            const crest=seq.reduce((a,b)=>a.b[band]>b.b[band]?a:b);
            const t=1-crest.age,v=crest.b[band]/100;
            const phi=angle+(.4+.61*t+.39*lane)*sin(t*tau+lane*.64)+t*twist+.26*v;
            const r=core*(.7+.3*lane)+(70+112*v+lane*46)*sin(Math.PI*t)+33*sin(t*tau+phase+theta*2);
            const x=1.28*r*cos(phi),y=r*sin(phi);
            halo(x,y,9+12*v,col,.17+.18*v);
            spark(x,y,.6+1.1*v,col,.72);
          }
        }
        // Arc filaments ensure a brief capture remains visible.
        for(let lane=0;lane<7;lane++){
          const r=core+14*lane;
          c.beginPath();c.ellipse(0,0,r*1.28,r,0,theta,theta+.28+.87*summary[band]);
          stroke(col,.24,.8);
        }
      }
    }else if(style===1){
      const sparkPath=[];
      // The x axis follows the capture timeline. No curves cross a sample gap.
      for(let band=0;band<24;band++){
        for(let line=0;line<15;line++){
          const k=(band+line/15)/24, col=paint(k);
          c.beginPath();
          let prevX,prevY;
          for(let i=0;i<tw;i++){
            const row=seq[i],t=1-row.age;
            const a=row.b[band]/100;
            const x=(t-.5)*1110;
            const width=sin(t*Math.PI);
            const y=width*((k-.5)*340+119*sin(4.5*t+6*k+phase)+
              62*sin(t*tau*2+8*k+phase)+86*(summary[band]-a)*cos(k*tau+phase));
            if(!i||row.gap)c.moveTo(x,y);
            else c.quadraticCurveTo(prevX,prevY,(prevX+x)*.5,(prevY+y)*.5);
            if(i%5===0&&line===0)sparkPath.push([x,y,.6+1.3*a,col,.11+.35*a]);
            prevX=x;prevY=y;
          }
          stroke(col,.14+.088*summary[band],line%6?.85:1.53);
        }
      }
      for(const args of sparkPath)spark(...args);
    }else{
      // Spokes encode samples clockwise, layered by frequency band.
      const base=108+68*average;
      for(let i=0;i<tw;i++){
        const row=seq[i],t=1-row.age;
        const theta=tau*t+phase;
        const strength=energy[i];
        const radius=base+30*sin(theta*3+phase)+29*strength;
        halo(1.23*radius*cos(theta),radius*sin(theta),56+54*strength,paint(t),.042);
        for(let j=0;j<24;j++){
          const v=row.b[j]/100,a=theta+j*tau/(24*Math.max(tw,3));
          const r=radius+33+148*v+.83*j;
          const peak=r+18+7*sin(j*3+phase);
          const twist=(j/24-.5)*.24+.44*(1+sin(a*2+phase));
          const col=paint((t*.62+v*.54)%1);
          c.beginPath();c.moveTo(1.23*radius*cos(a),radius*sin(a));
          c.quadraticCurveTo(1.29*r*cos(a+.17*twist),r*sin(a+.17*twist),
            1.28*r*cos(a+twist),r*sin(a+twist));
          stroke(col,.085+.14*v,j%7?.78:1.46);
          if(j%2===0)spark(1.28*peak*cos(a+twist),peak*sin(a+twist),.65+1.36*v,col,.17+.36*v);
        }
      }
    }
  }


  const paths={
    camera:'M3 8h4l2-3h6l2 3h4v12H3z M16 13.5a4 4 0 1 1-8 0a4 4 0 1 1 8 0',
    pause:'M8 5v14M16 5v14',play:'M7 4v16l12-8z',
    orbit:'M20 6c-4-3-13-1-17 4-4 5 1 10 8 9 5-1 10-4 11-7M20 2v5h-5 M14 12a2 2 0 1 1-4 0a2 2 0 1 1 4 0',
    reset:'M4 9a9 9 0 1 1 1 9M4 4v6h6',
    zoom:'M17 10a7 7 0 1 1-14 0a7 7 0 1 1 14 0M15 15l6 6M7 10h6M10 7v6',
    download:'M12 3v12m-5-5 5 5 5-5M4 16v5h16v-5',record:'M21 12a9 9 0 1 1-18 0a9 9 0 1 1 18 0M16 12a4 4 0 1 1-8 0a4 4 0 1 1 8 0',
    stop:'M5 5h14v14H5z'
  };
  const icon=key=>'<svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="'+paths[key]+'"/></svg>';
  const reduced=window.matchMedia('(prefers-reduced-motion: reduce)');
  let sRoot,pRoot,engine,view,art,canvas,renderFrame,resize;
  let gestureSequence;
  let active='',style=0,scheme=0,scene=0,turntable=!reduced.matches,freeze=false;
  let latest=[],shown=[],status={},lastSession,inputKey='',snapshot=null,capture=null;
  let yaw,pitch,scale,parts,previousFrame=0,glReady=false,dirty=false,previousGeometry='';
  const find=(root,part)=>root.querySelector('[data-viz="'+part+'"]');
  const label=(el,s)=>{if(el.textContent!==s)el.textContent=s;};
  const get=key=>find(sRoot,key),pic=key=>find(pRoot,key);
  const placeholder=(root,content)=>{const box=find(root,'empty');box.hidden=!content;if(content)label(box,content);};
  function mount(sculptureDiv,paintingDiv){
    if(sRoot===sculptureDiv&&pRoot===paintingDiv)return;
    leave();
    if(resize)resize.disconnect();
    sRoot=sculptureDiv;pRoot=paintingDiv;
    sRoot.classList.add('rv-root');pRoot.classList.add('rv-root');
    sRoot.innerHTML=
      '<article class="card rv-viewport">'+
      '<div class="rv-styles" role="group" aria-label="Sculpture style">'+
      modes.map((m,i)=>'<button type="button" data-scene="'+i+'" style="--swatch:'+m.color+'"><i></i>'+m.label+'</button>').join('')+
      '</div><div class="rv-stage" data-viz="stage">'+
      '<div class="rv-overlay"><span data-viz="input"></span><span data-viz="led"><i></i><b></b></span></div>'+
      '<div class="rv-empty" data-viz="empty" role="status">Waiting for signal samples</div>'+
      '<div class="rv-legend"><span data-viz="reading"></span><span data-viz="engine"></span></div>'+
      '</div><div class="rv-commands">'+
      '<button class="btn" type="button" data-viz="pause"></button>'+
      '<button class="btn" type="button" data-viz="spin">'+icon('orbit')+'Orbit</button>'+
      '<button class="btn" type="button" data-viz="home">'+icon('reset')+'Reset</button>'+
      '<label class="rv-zoom">'+icon('zoom')+'Zoom<input type="range" min="55" max="185" step="5" aria-label="Sculpture zoom" data-viz="scale"><output data-viz="percent"></output></label>'+
      '</div></article><p class="rv-note"><span data-viz="explain"></span> Drag to orbit, pinch to zoom or use the arrow keys.</p>'+
      '<label class="rv-note" data-viz="hands"><input type="checkbox" data-viz="gestures"> Control with trained gestures · 1 next style · 2 toggle orbit · 3 pause or resume</label>';
    pRoot.innerHTML=
      '<article class="card rv-painter">'+
      '<div class="rv-gallery"><div class="rv-paper"><canvas data-viz="print" aria-label="Light painting made from Wi-Fi samples"></canvas>'+
      '<div class="rv-empty" role="status" data-viz="empty">Waiting for signal samples</div></div>'+
      '<div class="rv-stats"><span data-viz="origin"></span><span data-viz="count"></span></div></div>'+
      '<div class="rv-tools"><h2>Light painting</h2><p>Turn 24 Wi-Fi bands into a still image. Draw from recent history or record a new movement.</p>'+
      '<fieldset><legend>Pattern</legend><div class="rv-patterns">'+styles.map((name,i)=>'<button type="button" data-art="'+i+'">'+name+'</button>').join('')+'</div></fieldset>'+
      '<fieldset><legend>Palette <span data-viz="scheme"></span></legend><div class="rv-swatches">'+palettes.map((c,i)=>'<button type="button" title="'+c[0]+'" aria-label="'+c[0]+'" data-palette="'+i+'"><i style="background:linear-gradient(112deg,#'+c.slice(1).join(',#')+')"></i></button>').join('')+'</div></fieldset>'+
      '<div class="rv-acquire"><button type="button" class="btn" data-viz="recent">'+icon('camera')+'Use recent</button>'+
      '<button type="button" class="btn" data-viz="record">'+icon('record')+'Record 20s</button></div>'+
      '<progress data-viz="progress" max="20" value="0" hidden></progress><p data-viz="msg" role="status"></p>'+
      '<button type="button" class="btn primary" data-viz="save">'+icon('download')+'Download PNG</button></div></article>'+
      '<p class="rv-note">The preview holds one capture. A fresh capture replaces it. Recording stops when you leave this page. All rendering runs in this browser.</p>';
    view=get('stage');art=pic('print');
    for(const button of sRoot.querySelectorAll('[data-scene]'))button.onclick=()=>{
      scene=Number(button.dataset.scene);previousGeometry='';home();renderScene();
    };
    get('pause').onclick=()=>{freeze=!freeze;toggle();renderScene();};
    get('spin').onclick=()=>{turntable=!turntable;toggle();queue();};
    get('home').onclick=()=>{turntable=false;home();toggle();};
    get('scale').oninput=e=>setScale(+e.target.value/100);
    home();toggle();
    for(const button of pRoot.querySelectorAll('[data-art]'))button.onclick=()=>{style=+button.dataset.art;preview();};
    for(const button of pRoot.querySelectorAll('[data-palette]'))button.onclick=()=>{scheme=+button.dataset.palette;preview();};
    pic('recent').onclick=()=>{if(canAcquire()){setCapture(latest,source(status));}};
    pic('record').onclick=()=>{
      if(capture){finishCapture();return;}
      if(badSignal(status)||status.replay||!latest.length)return;
      capture={start:performance.now(),at:latest[latest.length-1].t,rows:[],source:source(status)};
      updatePainting();
    };
    pic('save').onclick=exportImage;
    preview();
    if(typeof ResizeObserver==='function'){
      resize=new ResizeObserver(()=>queue());resize.observe(view);
    }else window.addEventListener('resize',()=>queue());
    document.addEventListener('visibilitychange',()=>queue());
  }

  function toggle(){
    const b=get('pause');
    b.innerHTML=freeze?icon('play')+'Resume':icon('pause')+'Freeze';
    b.setAttribute('aria-pressed',String(freeze));
    get('spin').setAttribute('aria-pressed',String(turntable));
  }
  function home(){
    yaw=scene===4?-.24:-.39;pitch=[.49,.47,.29,.45,.81][scene];setScale(1);
  }
  function setScale(v){
    scale=clamp(v,.55,1.85);
    get('scale').value=Math.round(scale*100);label(get('percent'),Math.round(scale*100)+'%');
    queue();
  }
  function interact(el){
    const touch=new Map();
    const length=()=>touch.size===2?dist(...touch.values()):0;
    el.onpointerdown=e=>{
      if(touch.size>1)return;
      el.setPointerCapture(e.pointerId);
      touch.set(e.pointerId,{x:e.clientX,y:e.clientY});
      turntable=false;toggle();
    };
    el.onpointermove=e=>{
      const p=touch.get(e.pointerId);if(!p)return;
      const before=length(),dx=e.clientX-p.x,dy=e.clientY-p.y;
      p.x=e.clientX;p.y=e.clientY;
      if(touch.size===1){yaw-=dx*.009;pitch=clamp(pitch+dy*.008,.06,1.54);queue();}
      else if(before>4)setScale(scale*length()/before);
    };
    el.onpointerup=el.onlostpointercapture=el.onpointercancel=e=>touch.delete(e.pointerId);
    el.onkeydown=e=>{
      switch(e.key){
        case 'ArrowRight':yaw+=.12;break;case 'ArrowLeft':yaw-=.12;break;
        case 'ArrowUp':pitch=clamp(pitch+.09,.06,1.54);break;
        case 'ArrowDown':pitch=clamp(pitch-.09,.06,1.54);break;
        case '+':case '=':setScale(scale+.05);break;case '-':setScale(scale-.05);break;
        case 'Home':home();break;default:return;
      }
      e.preventDefault();turntable=false;toggle();queue();
    };
  }
  function install(useGPU){
    if(canvas)canvas.remove();
    canvas=document.createElement('canvas');
    canvas.tabIndex=0;
    canvas.setAttribute('aria-label','3D Wi-Fi activity. Drag or use arrow keys to rotate. Plus and minus zoom.');
    view.prepend(canvas);
    engine=null;
    if(useGPU){
      try{engine=webgl(canvas);}catch{install(false);return;}
    }
    glReady=!!engine;
    if(!engine)engine=software(canvas);
    else canvas.addEventListener('webglcontextlost',event=>{
      event.preventDefault();install(false);queue();
    },{once:true});
    interact(canvas);
    label(get('engine'),glReady?'WebGL':'Canvas');
  }
  function queue(){
    if(active!=='sculpture'||document.hidden)return;
    dirty=true;
    if(!renderFrame)renderFrame=requestAnimationFrame(animate);
  }
  function animate(now){
    renderFrame=null;
    if(active!=='sculpture'||document.hidden||!parts||!canvas)return;
    if(view.clientWidth<1||view.clientHeight<1)return;
    const orbit=turntable&&!freeze&&(!badSignal(status)||status.replay);
    if(dirty||orbit&&now-previousFrame>(glReady?33:84)){
      const dt=clamp(now-previousFrame,0,120)/1000;previousFrame=now;
      if(orbit)yaw+=dt*.10;
      const ratio=Math.min(2,window.devicePixelRatio||1);
      const w=Math.round(view.clientWidth*ratio),h=Math.round(view.clientHeight*ratio);
      if(canvas.width!==w||canvas.height!==h){canvas.width=w;canvas.height=h;}
      const fit=Math.min(w/(scene===2?3.7:4.85),h/(scene===4?3.60:3.37))*scale;
      engine(parts,yaw,pitch,fit,ratio);dirty=false;
    }
    if(orbit)renderFrame=requestAnimationFrame(animate);
  }
  function renderScene(){
    if(!engine)install(true);
    get('pause').hidden=!!status.replay;
    const invalid=badSignal(status);
    if(!freeze)shown=invalid?[]:latest;
    get('pause').disabled=!shown.length;
    label(get('input'),freeze?'Frozen · '+source(status):invalid?'Waiting':source(status)+' · '+seconds(shown).toFixed(1)+' s');
    const led=status.led,mark=get('led');
    mark.hidden=!(led?.supported&&led.ok&&led.mode==='heatmap'&&!status.replay&&!freeze&&!invalid);
    if(!mark.hidden){
      mark.querySelector('i').style.background='rgb('+[led.red,led.green,led.blue].join(',')+')';
      label(mark.querySelector('b'),'LED '+led.heat+'/100');
    }
    label(get('explain'),modes[scene].info);
    for(const b of sRoot.querySelectorAll('[data-scene]'))b.setAttribute('aria-pressed',String(+b.dataset.scene===scene));
    view.style.setProperty('--rv-tone',modes[scene].color);
    const last=shown[shown.length-1];
    if(!last||!valid(last)){
      placeholder(sRoot,invalid?'Waiting for calibrated signal…':'Waiting for measured bands…');
      label(get('reading'),'');canvas.hidden=true;
      previousGeometry='';parts=null;return;
    }
    placeholder(sRoot,'');canvas.hidden=false;
    label(get('reading'),'24 bands · peak '+peak(last)+'/100');
    const key=[scene,shown.length,shown[0].t,last.t,last.b.join('.')].join('/');
    if(previousGeometry!==key){
      parts=geometry(timeline(shown),scene);previousGeometry=key;
      queue();
    }
  }

  function canAcquire(){return !badSignal(status)&&samples(latest).length>=3;}
  function setCapture(rows,kind){
    const clean=samples(rows);
    if(clean.length<3){label(pic('msg'),'Wait for at least three valid samples.');return;}
    snapshot={rows:clean.map(s=>({t:s.t,b:s.b.slice()})),source:kind};
    preview();
  }
  function preview(){
    const rows=snapshot?.rows||[];
    for(const b of pRoot.querySelectorAll('[data-art]'))b.setAttribute('aria-pressed',String(+b.dataset.art===style));
    for(const b of pRoot.querySelectorAll('[data-palette]'))b.setAttribute('aria-pressed',String(+b.dataset.palette===scheme));
    label(pic('scheme'),palettes[scheme][0]);
    placeholder(pRoot,rows.length?'':'Waiting for calibrated signal…');
    art.hidden=!rows.length;
    label(pic('count'),rows.length?rows.length+' snapshots':'');
    label(pic('origin'),rows.length?snapshot.source+' · '+seconds(rows).toFixed(1)+' s':'No capture yet');
    label(pic('msg'),'');
    pic('save').disabled=!rows.length||!!capture;
    if(rows.length)painting(art,rows,style,scheme,1200);
  }
  let exporting=false;
  function exportImage(){
    if(!snapshot||exporting)return;
    exporting=true;pic('save').disabled=true;
    const width=3840,output=document.createElement('canvas'),name=styles[style].toLowerCase().replace(/ /g,'-');
    const done=msg=>{
      output.width=output.height=1;
      exporting=false;label(pic('msg'),msg);pic('save').disabled=!!capture||!snapshot;
    };
    const fail='Could not create the PNG. Close other tabs and retry.';
    try{
      painting(output,snapshot.rows,style,scheme,width);
      output.toBlob(blob=>{
        if(!blob){done(fail);return;}
        const anchor=document.createElement('a'),url=URL.createObjectURL(blob);
        anchor.href=url;anchor.download='wifi-'+name+'-'+Date.now()+'.png';
        document.body.appendChild(anchor);anchor.click();anchor.remove();
        setTimeout(()=>URL.revokeObjectURL(url),60000);
        done('PNG ready · 3840 × 2560 pixels.');
      },'image/png');
    }catch{done(fail);}
  }
  function finishCapture(abort=false){
    if(!capture)return;
    const clip=capture;capture=null;
    if(!abort&&clip.rows.length>=3){
      setCapture(clip.rows,clip.source);
      label(pic('msg'),'Capture complete.');
    }else label(pic('msg'),abort?'Recording stopped because the signal source changed.':'Recording too short. Try again.');
    pic('record').innerHTML=icon('record')+'Record 20s';
    pic('progress').hidden=true;
    pic('recent').disabled=!canAcquire();pic('record').disabled=badSignal(status)||!!status.replay;
    pic('save').disabled=!snapshot||exporting;
  }
  function updatePainting(){
    const enough=canAcquire();
    if(!snapshot&&!capture&&enough)setCapture(latest,source(status));
    pic('recent').disabled=!enough||!!capture;
    pic('record').disabled=!capture&&(badSignal(status)||status.replay||!latest.length);
    pic('record').hidden=!!status.replay;
    pic('save').disabled=!snapshot||!!capture||exporting;
    if(!capture)return;
    if(badSignal(status)||status.replay){finishCapture(true);return;}
    const elapsed=(performance.now()-capture.start)/1000;
    for(const s of latest){
      if(s.t<=capture.at||!valid(s))continue;
      capture.at=s.t;capture.rows.push(s);
    }
    if(elapsed>=20){finishCapture();return;}
    const button=pic('record');
    if(!button.querySelector('span'))button.innerHTML=icon('stop')+'<span>Finish</span>';
    label(button.querySelector('span'),'Finish · '+Math.ceil(20-elapsed)+'s');
    pic('progress').hidden=false;pic('progress').value=elapsed;
    label(pic('msg'),'Recording '+capture.rows.length+' snapshots. Finish early or wait for the full capture.');
  }
  function leave(){
    if(renderFrame)cancelAnimationFrame(renderFrame);
    renderFrame=null;previousFrame=0;
    if(capture)finishCapture();
    gestureSequence=undefined;
    active='';freeze=false;previousGeometry='';parts=null;shown=[];
  }
  function render(mode,rows,state){
    if(!sRoot||!['painting','sculpture'].includes(mode))return;
    if(active&&active!==mode)leave();
    active=mode;status=state||{};latest=Array.isArray(rows)?rows:[];
    const key=source(status);
    if(key!==inputKey||status.session!=null&&status.session!==lastSession){
      if(capture)finishCapture(true);
      freeze=false;previousGeometry='';
      if(mode==='painting'&&snapshot&&snapshot.source!==key&&canAcquire())setCapture(latest,key);
      inputKey=key;lastSession=status.session;
    }
    if(mode==='painting')updatePainting();
    else{
      const q=status.signatures;
      get('hands').hidden=!!status.replay||!q;
      const usable=q&&!q.busy&&!q.mismatch&&!status.unstable&&!status.replay&&['idle','motion','changed'].includes(status.state);
      const link=status.session+'/'+status.linkId;
      const fired=usable&&gestureSequence?.link===link&&q.sequence!==gestureSequence.value;
      gestureSequence=usable?{link,value:q.sequence}:undefined;
      if(fired&&q.match>=1&&q.match<=3&&get('gestures').checked){
        if(q.match===1)sRoot.querySelectorAll('[data-scene]')[(scene+1)%modes.length].click();
        else get(q.match===2?'spin':'pause').click();
        toast('Gesture · '+q.names[q.match-1]);
      }
      if(get('pause').getAttribute('aria-pressed')!==String(freeze))toggle();
      renderScene();
    }
  }
  window.RadarVisuals={mount,render,leave};
})();
