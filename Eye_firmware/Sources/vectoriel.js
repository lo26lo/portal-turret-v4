"use strict";
const D=466, R=233, S=D/(1.32*25.4), pi=Math.PI, tau=2*pi;
const {sin,cos,abs,max,min,sqrt,round,pow}=Math;
const sat=x=>min(1,max(0,x)),lerp=(x,y,t)=>x+(y-x)*t;
function sm(a,b,t){let u=sat((t-a)/(b-a));return u*u*(3-2*u)}
const gate=(t,a,b,c,d)=>sm(a,b,t)*(1-sm(c,d,t));
const mix=(x,y,t)=>'#'+[1,3,5].map(i=>round(lerp(parseInt(x.slice(i,i+2),16),parseInt(y.slice(i,i+2),16),sat(t))).toString(16).padStart(2,'0')).join('');
const num=x=>Math.round(x*10000)/10000;
const conf=()=>({ring:Array(8).fill('#ff2016'),led:'#ff2515',face:'#15191e',lid:'#f4f4ef',feu:'#ff4719'});
let cfg=conf();

const timeline=24;
function disque(r,x=0,y=0){return 'M'+num(x-r)+' '+num(y)+'a'+num(r)+' '+num(r)+' 0 1 0 '+num(2*r)+' 0a'+num(r)+' '+num(r)+' 0 1 0 '+num(-2*r)+' 0Z'}

class Plume{
 constructor(ctx){this.c=ctx;this.def='';this.txt='';this.nb=0;this.depth=0}
 begin(id,tx=0,ty=0,sx=1,sy=1,a=0,opacity=1,extra=''){
  const c=this.c;
  if(c){c.save();c.translate(tx,ty);c.rotate(a*pi/180);c.scale(sx,sy);c.globalAlpha*=opacity}
  else this.txt+='<g '+(id?'id="'+id+'" ':'')+'transform="translate('+num(tx)+' '+num(ty)+') rotate('+num(a)+') scale('+num(sx)+' '+num(sy)+')" opacity="'+num(opacity)+'" '+extra+'>\n';
 }
 end(){if(this.c)this.c.restore();else this.txt+='</g>\n'}
 grad(kind,p,items,ident){
  let c=this.c;
  if(c){
   let g=kind==='radial'?c.createRadialGradient(p[0],p[1],0,...p):c.createLinearGradient(...p);
   for(let [u,h,a=1] of items)g.addColorStop(u,h+round(255*sat(a)).toString(16).padStart(2,'0'));
   return g;
  }
  const id=ident||'degrade-'+(++this.nb),k=kind+'Gradient';
  this.def+='<'+k+' id="'+id+'" gradientUnits="userSpaceOnUse" '+(kind==='radial'?['cx','cy','r']:['x1','y1','x2','y2']).map((n,i)=>n+'="'+num(p[i])+'"').join(' ')+'>'+items.map(([u,h,a=1])=>'<stop offset="'+num(u)+'" stop-color="'+h+'" stop-opacity="'+num(a)+'"/>').join('')+'</'+k+'>\n';
  return 'url(#'+id+')';
 }
 rad(x,y,r,items,id){return this.grad('radial',[x,y,r],items,id)}
 lin(a,b,c,d,items,id){return this.grad('linear',[a,b,c,d],items,id)}
 path(d,fill,id='',alpha=1,stroke='',width=0){
  if(alpha<=.0001)return;
  let c=this.c;
  if(c){
   const p=new Path2D(d);c.save();c.globalAlpha*=sat(alpha);
   if(fill){c.fillStyle=fill;c.fill(p,'evenodd')}
   if(stroke){c.strokeStyle=stroke;c.lineWidth=width;c.lineCap='round';c.lineJoin='round';c.stroke(p)}
   c.restore();
  }else{
   this.txt+='<path '+(id?'id="'+id+'" ':'')+'fill="'+(fill||'none')+'" fill-rule="evenodd" '+(alpha===1?'':'opacity="'+num(alpha)+'" ')+(stroke?'stroke="'+stroke+'" stroke-width="'+num(width)+'" stroke-linejoin="round" stroke-linecap="round" ':'')+'d="'+d+'"/>\n';
  }
 }
 cut(d,name){
  if(this.c)this.c.clip(new Path2D(d),'evenodd');
  else{
   this.def+='<clipPath id="'+name+'"><path clip-rule="evenodd" d="'+d+'"/></clipPath>\n';
   this.txt+='<g clip-path="url(#'+name+')">\n';
  }
 }
 uncut(){if(!this.c)this.txt+='</g>\n'}
 svg(title,info,physical=false){
  const w=physical?35.4*S:466,dim=physical?'35.4mm':'466';
  return '<?xml version="1.0" encoding="UTF-8"?>\n<svg xmlns="http://www.w3.org/2000/svg" width="'+dim+'" height="'+dim+'" viewBox="'+[-w/2,-w/2,w,w].map(num).join(' ')+'">\n<title>'+title+'</title>\n<desc>'+info+'</desc>\n<defs>\n'+this.def+'</defs>\n'+this.txt+'</svg>\n';
 }
}
const fente=i=>[[0,-3.7],[.7,-12.3],[0,-13],[-.7,-12.3]].map(([x,y],j)=>{
 const a=i*pi/15;return (j?'L':'M')+num(x*cos(a)-y*sin(a))+' '+num(x*sin(a)+y*cos(a))}).join('')+'Z';
const fentes=Array.from({length:30},(_,i)=>fente(i)).join(' ');
const plaque=disque(16.05)+' '+disque(2.7)+' '+fentes;
const blanc='#ffffff',nuit='#091326';
const point=(r,a)=>[num(r*sin(a)),num(-r*cos(a))];
function line(o,d,col,w=2,op=1){o.path(d,'','',op,col,w)}
function arc(o,r,a,b,col,w=2,op=1){
 const unit=pi/180;
 line(o,'M'+point(r,a*unit)+'A'+r+' '+r+' 0 '+(b-a>180?1:0)+' 1 '+point(r,b*unit),col,w,op)
}
function fog(o,r,x,y,col,k){
 o.path(disque(r,x,y),o.rad(x,y,r,[[0,col,k],[.5,col,k*.38],[1,col,0]]));
}
function bezel(o){
 o.path(disque(233),'#050708');
 o.path(disque(231),o.lin(-95,-212,102,215,[[0,'#838e97'],[.035,'#242b30'],[.16,'#14181b'],[.48,'#06070a'],[.84,'#181c20'],[1,'#4b5156']]));
 line(o,disque(222),'#010305',6);line(o,disque(215),'#373b40',1.5);
 o.path(disque(213),o.rad(0,-164,365,[[0,mix(cfg.face,'#ffffff',.063)],[.51,mix(cfg.face,'#000000',.57)],[1,mix(cfg.face,'#000000',.14)]]));
 for(let k=0;k<3;k++){
  const az=120*k+60;
  arc(o,226,az-3,az+3,'#06080b',3.6);
 }
}
// Les 30 ouvertures du plan restent fixes au repos. Chaque couleur est associée
// à l'une des 8 positions de l'anneau, à partir de midi dans le sens horaire.
const zero={x:0,y:0,wide:1,tilt:0,squint:0,anger:0,laugh:0,slack:0,joy:0,blink:0,aperture:1,flare:0,spin:0,beam:0,charge:0,alive:1,light:1};
function fade(a,b,f){
 const r={};for(let k in zero)r[k]=lerp(a[k],b[k],f);return r
}
const neutral=()=>({...zero});
const sleep=()=>({...zero,alive:0});
const shut=()=>({...zero,blink:1,wide:.78});
const F=Array.from({length:30},(_,i)=>fente(i).replace(/-?\d+(?:\.\d+)?/g,s=>num(Number(s)*S)));
function rayons(o,p){
 const k=p.alive,rOuter=lerp(13*S,174,k);
 const active=cfg.ring.map((v,i)=>{
  const base=mix(v,cfg.feu,p.anger*.68);
  return o.rad(0,0,rOuter,[[0,mix(base,'#000000',.85)],[.36,mix(base,'#000000',.62)],[.65,mix(base,'#000000',.12)],[.84,base],[.985,mix(base,'#fff1e5',.31)],[1,base]],'led-'+(i+1))
 });
 fog(o,204,0,0,cfg.led,.2*p.light);
 for(let i=0;i<30;i++){
  const a=tau*i/30,sv=sin(a),cv=cos(a),cell=round(i*8/30)%8;
  let hi=pow(.5+.5*cos(a-p.spin*tau),15)*p.beam;
  const q=sat(.84-.22*p.beam+.36*hi+.14*p.charge+.1*p.anger)*p.light;
  let d=F[i];
  if(k>0){
   const u=lerp(S*3.7,79-(p.wide-1)*26+p.anger*10,k);
   const xy=(l,h)=>num(l*sv+h*cv)+' '+num(-l*cv+h*sv);
   d='M'+xy(u,0)+'L'+xy(rOuter-.7*S,.7*S)+'L'+xy(rOuter,0)+'L'+xy(rOuter-.7*S,-.7*S)+'Z'
  }
  o.path(d,'#0e0808','',1,'#060409',3);
  if(p.burst) {
   const [tone,strength,scale=1]=p.burst(i,a,cfg.ring[cell]);
   const bright=o.rad(0,0,rOuter,[[0,mix(tone,'#000000',.85)],[.36,mix(tone,'#000000',.62)],[.65,mix(tone,'#000000',.12)],[.84,tone],[.985,mix(tone,'#fff1e5',.31)],[1,tone]]);
   if(scale!==1){o.begin('',0,0,scale,scale)}
   o.path(d,bright,'fente-'+(i+1),sat(strength));
   if(scale!==1)o.end()
  } else o.path(d,active[cell],'fente-'+(i+1),q);
  o.path(d,'#fff4df','',sat(.79*hi+.36*p.charge)*q);
 }
 if(p.beam>0){
  const a=p.spin*tau;
  fog(o,94,150*sin(a),-150*cos(a),cfg.ring[round(p.spin*8+800)%8],.34*p.beam*p.light)
 }
}
function lens(o,p){
 const r=lerp(S*2.5,44.6,p.alive)*p.wide, k=p.light;
 const color=mix(cfg.led,cfg.feu,sat(p.anger*.43+p.flare));
 o.begin('lentille',p.x*.2,p.y*.18);
 o.path(disque(r+13),'#050709');
 line(o,disque(r+12),'#535153',1.2);
 line(o,disque(r+7),'#1c252d',3);
 arc(o,r+7,-57,14,'#c6c9ca',1.7,.7);
 arc(o,r+7,120,156,'#6f5b5f',1.3);
 fog(o,r*3.45,0,0,color,min(1,(.63+p.anger*.22+p.joy*.08+p.charge*.35)*k));
 fog(o,r*1.63,0,0,color,.98*k);
 const col=mix(color,'#ffede1',.48*sat(p.charge+p.flare));
 o.path(disque(r),o.rad(.02*r,-.13*r,r*1.18,[[0,'#fffce8'],[.18,mix(col,'#fffde0',.87)],[.35,mix(col,'#fff9e7',.53)],[.56,col],[.79,mix(col,'#170000',.22)],[1,mix(col,'#09070b',.76)]]),'led-centrale',k);
 line(o,disque(r-1),mix(color,'#fff6ee',.2),2.2,.85*k);
 o.begin('verre',0,0,r/40,r/40,0,k);
 o.path('M-32 -10Q-22 -36 6 -32Q-20 -25 -23 -11Q-27 -5 -32 -10Z','#fff6ec','',.78);
 o.path(disque(3.2,-16,-20),'#ffffff');
 arc(o,32,115,162,mix(color,'#ffffdb',.55),2.8,.64);
 o.end();o.end();
}
// Les deux bords partagent une courbe de fermeture, y compris en inclinaison.
function ceramic(o,p){
 const {squint,anger,laugh,slack,blink,joy,aperture}=p;
 const h=aperture*(1-blink), lh=1-blink;
 const middle=slack*25-laugh*(22+22*joy)+blink*7;
 const z=124*h;
 const top=middle-z+65*anger*lh,bottom=middle+z;
 const bend=(33+27*squint-21*slack)*min(1,h*2.1);
 const n=top+bend-152*anger*lh+145*(p.sad||0)*lh,b=bottom-bend;
 // Courbes quadratiques pour le rire, converties en deux cubiques.
 const curve=(u,v,high)=>{
  let y=lerp(u,v+82,laugh),ctrl=lerp(v+(high?-21*anger*lh:0),v,laugh);
  return 'M-270 '+num(y)+' C-184 '+num(lerp(u-(high?25*anger*lh:0),v+27,laugh))+' -62 '+num(ctrl)+' 0 '+num(v)+' C62 '+num(ctrl)+' 184 '+num(lerp(u-(high?25*anger*lh:0),v+27,laugh))+' 270 '+num(y);
 };
 const seam1=curve(n,top,true),seam2=curve(b,bottom,false);
 const one=seam1+'V-390H-270Z',two=seam2+'V390H-270Z';
 const col=cfg.lid;
 const shell=o.rad(-79,-155,375,[[0,mix(col,'#ffffff',.7)],[.25,mix(col,'#fffefb',.50)],[.53,mix(col,'#252629',.035)],[.83,mix(col,'#34383e',.17)],[.98,mix(col,'#2f3b49',.51)],[1,mix(col,'#2f3947',.67)]]);
 for(let seam of [seam1,seam2]){
  line(o,seam,'#000000',36,.46);line(o,seam,'#101215',19)
 }
 o.path(one,shell,'volet-haut');o.path(two,shell,'volet-bas');
 line(o,seam1,mix(col,'#202d39',.32),4);
 line(o,seam2,mix(col,'#ffffff',.68),4);
 line(o,seam1,'#33353b',1.4);
 // La ligne rouge du rire suit la courbure des volets.
 if(laugh>.001){
  const d=curve((n+b)/2,middle,false);
  line(o,d,cfg.led,20,.33*laugh);line(o,d,cfg.led,9,laugh);
  line(o,d,mix(cfg.led,'#fffbd7',.6),3.5,laugh);
 }
 let glow=.07+.12*anger+.23*p.flare;
 if(!laugh&&z>4){
  for(let seam of [seam1,seam2]){
   const lum=o.lin(-210,0,210,0,[[0,cfg.led,0],[.5,cfg.led,glow],[1,cfg.led,0]]);
   line(o,seam,lum,7)
  }
 }
 const dark=mix(col,'#222e35',.47);
 for(let i=-1;i<2;i++)line(o,'M'+(i*10-4)+' -169 l7 -14',dark,3,sm(-167,-144,top));
 line(o,'M-61 178H61',dark,1.45,sm(159,134,bottom));
 line(o,'M-12 178H12','#303a3f',6,sm(159,134,bottom));
}
function compose(o,p){
 if(p.story){
  const original=cfg;
  const {key,t}=p.story;
  
  try {extendedScene(o,{...p},key,t)} finally{cfg=original}
  return
 }
 baseScene(o,p)
}
function baseScene(o,p){
 bezel(o);
 o.begin('mecanisme');o.cut(disque(213),'zone-utile');
 o.begin('axe',0,0,1,1,p.tilt);
 o.begin('regard',p.x,p.y);
 if(p.rot)o.begin('rotation-iris',0,0,1,1,p.rot);
 rayons(o,p);
 if(p.rot)o.end();
 lens(o,p);
 if(p.pupil)p.pupil(o);
 o.end();
 if(p.alive>0)ceramic(o,p);
 if(p.under)p.under(o);
 o.end();if(p.above)p.above(o);o.uncut();o.end();
}
function vector(p,label){
 const o=new Plume(null);compose(o,p);
 return o.svg(label,'Œil de tourelle A + B • 30 fentes, 8 secteurs et lentille centrale. Les volets sont séparés pour la recoloration.')
}
function svgMeca(){return vector(sleep(),'A • Lentille au repos')}
function svgMasque(){
 return '<svg xmlns="http://www.w3.org/2000/svg" width="32.1mm" height="32.1mm" viewBox="-16.05 -16.05 32.1 32.1"><title>Façade seule • Ø 32,1 mm</title><path id="facade" fill="'+cfg.face+'" fill-rule="evenodd" d="'+plaque+'"/></svg>\n'
}
// Le même déroulé sert au lecteur, au défilement image par image et aux clips.
const scenes=[
 ['veille','Veille',0],['rotation','Rotation',1],['eclats','Éclats',3.7],
 ['reveil','Réveil',5.4],['surprise','Surprise',7.8],['mefiance','Méfiance',9.6],
 ['colere','Colère',12.2],['tir','Tir',14.2],['rire','Rire',15.8],
 ['ennui','Ennui',18.3],['regard','Regard',20.9],['retour','Réassemblage',21.8]
];
const titles=Object.fromEntries([...scenes.map(([k,v])=>[k,v]),['clin','Clignement'],['boucle','Boucle complète']]);
const pics={veille:0,rotation:.50,eclats:.92,reveil:1.22,surprise:.56,mefiance:.60,colere:1.04,tir:.71,rire:.77,ennui:1.19,regard:0,clin:.28,retour:1.34};
const durations={veille:2,rotation:2.4,eclats:1.7,reveil:2.4,surprise:1.8,mefiance:2.6,colere:2,tir:1.6,rire:2.5,ennui:2.6,regard:3.2,clin:.7,retour:2.2,boucle:24};
const at=(t)=>scenes.findLast(s=>t>=s[2])||scenes[0];
function pose(m,t){
 const p=neutral(),blink=(v)=>gate(t,v,v+.079,v+.116,v+.247);
 if(m==='veille'||m==='rotation'){
  p.alive=0;p.spin=t/2.4;p.beam=m==='rotation'?1:0;
  p.light=m==='veille'?.96+.04*cos(pi*t):1
 }
 if(m==='reveil'){
  p.blink=(1-.46*gate(t,.02,.4,.42,.54))*(1-sm(.62,1.03,t));
  p.aperture=1+.12*gate(t,.81,1,1.21,1.53);
  p.wide=.78+.45*sm(.54,1,t)-.23*sm(1.8,2.4,t);
  p.x=-41*gate(t,.67,.88,1.3,1.52)+46*gate(t,1.31,1.51,1.99,2.38);
  p.y=-18*gate(t,.72,.96,1.89,2.39);
  p.tilt=-11*gate(t,.62,.98,1.35,1.65)+7*gate(t,1.38,1.7,2.05,2.39);
  p.beam=.43*gate(t,.58,.99,1.95,2.4);p.spin=t*.45
 }
 if(m==='surprise'){
  const b=gate(t,.08,.205,1.15,1.61);
  p.blink=.49*gate(t,0,.075,.095,.193)+blink(1.4);
  p.aperture=1+.42*b+.11*gate(t,.13,.2,.3,.49);
  p.wide=1-.33*b-.1*gate(t,.1,.18,.24,.56);
  p.y=-15*b;p.charge=b*.33;p.beam=.52*b;p.spin=t*.85
 }
 if(m==='mefiance'){
  const k=gate(t,0,.31,2.26,2.6);
  p.squint=k;p.tilt=k*(-13+3*sin(t*3.2));p.wide=1-.21*k;
  p.x=k*(39-94*sm(.74,.92,t)+61*sm(1.84,2.07,t));p.y=k*2;
 }
 if(m==='colere'){
  let k=gate(t,0,.25,1.69,2);
  p.anger=k;p.x=k*1.7*sin(32*t);p.y=21*k+2*k*sin(20*t);
  p.wide=1+(-.29+.042*cos(t*21))*k;p.charge=.14*k;p.tilt=-2*k;
 }
 if(m==='tir'){
  let k=gate(t,.025,.75,.801,.94);
  p.aperture=1-.81*k+.24*gate(t,.805,.95,1.05,1.43);
  p.wide=1-.48*k+.3*gate(t,.8,.965,1.03,1.40);
  p.flare=k;p.charge=.65*k;p.y=8*gate(t,.83,.97,1.08,1.32);
 }
 if(m==='rire'){
  let k=gate(t,0,.21,2.25,2.5);
  p.laugh=k;p.joy=k*abs(sin(t*pi*2))**1.6;p.aperture=1-.91*k;
  p.tilt=3.4*k*sin(t*2*pi);
  p.wide=1-.05*k+.12*p.joy;p.y=-16*p.joy;
 }
 if(m==='ennui'){
  let k=gate(t,0,.4,2.3,2.6);
  p.wide=1-.24*k;p.slack=k;p.aperture=1-.63*k;
  p.x=k*(-28+55*sm(.43,.9,t)-50*sm(1.93,2.35,t));
  p.y=k*(26+8*sin(3*t));p.blink=gate(t,1.24,1.56,1.75,2.16);p.tilt=5*k;
 }
 if(m==='regard'){
  p.x=58*(gate(t,.15,.4,1.17,1.37)-gate(t,1.17,1.37,2.47,2.68));
  p.y=-22*gate(t,.18,.43,1,1.27)+15*gate(t,1.17,1.5,2.39,2.68);
  p.tilt=p.x*.10;p.blink=blink(1.19)
 }
 if(m==='clin')p.blink=gate(t,.08,.195,.295,.485);
 return p
}
function sequence(mode,time,gaze=null){
 const auto=mode==='boucle',clock=time%timeline;
 const step=auto?at(clock):null;
 const key=auto?step[0]:mode,t=auto?clock-step[2]:time%durations[mode];
 let p=pose(key,t),age=null;
 if(auto){
  if(key==='veille')p.light=1-.045*sin(t*pi)**2;
  if(key==='rotation'){
   const u=t/2.7;
   p.beam=sm(0,.28,t);p.spin=.55*u+1.45*u*u
  }
  if(key==='colere'&&t>1.68)p=fade(pose('colere',1.2),pose('colere',1.2),sm(1.68,2,t));
  if(key==='tir'&&t<.36)p=fade(pose('colere',1.2),p,sm(0,.36,t));
  if(key==='regard')p=pose('clin',t);
 }else if(gaze&&key==='regard'){
  p=neutral();p.x=gaze.x*62;p.y=gaze.y*42;p.tilt=6*gaze.x;
 }
 if(key==='eclats'||key==='retour'){
  const go=key==='eclats';
  age=go?t-.50:1.70-t;
  p=shut();p.aperture=1;
  if(!go&&t<.5){p=fade(neutral(),shut(),sm(.03,.48,t))}
 }
 return {key,t,p,age}
}

let seed=772345;
function random(){seed^=seed<<13;seed^=seed>>>17;seed^=seed<<5;return (seed>>>0)/4294967296}
const dust=Array.from({length:1650},(_,i)=>{
 const k=i<1100?0:i<1390?1:2;
 let a=k===0?(i%30)*tau/30:random()*tau;
 let d=k===0?(3.7+9.28*sqrt(random()))*S:k===1?48+34*random():224*sqrt(random());
 const w=(random()-.5)*(k===0?.14*(d-52):0);
 const b=a+(random()-.5)*(k===1?2.57:1.85);
 const v=99+random()*385;
 return {x:sin(a)*d+cos(a)*w,y:-cos(a)*d+sin(a)*w,vx:sin(b)*v,vy:-cos(b)*v,d,a,b,v,k,
 led:Math.floor(.5+a*8/tau)%8,delay:d*.00225+random()*.062,
 spin:random()*26-13,phase:random()*tau,z:(random()-.5)*.86,
 size:1.05+pow(random(),3)*(k===2?8:5.4),life:.55+random()*.8,shade:random()};
});
function shutters(p,age){
 const appear=sm(.35,1.04,age);
 p.blink*=appear;
 p.aperture=lerp(2.1,p.aperture,appear);
 p.light=sm(.67,1.15,age);
}
const additions=[
 ['duo','Deux orbites',3.2,1.28],['sonar','Radar',3,.89],['pouls','Battement',2.6,1.51],['prisme','Aurore',3.2,1.54],
 ['onde','Vibration',2.6,1.14],['eclipse','Éclipse',3.2,1.49],['spirale','Vortex',3,1.36],['nova','Supernova',2.8,1.44],
 ['amour','Coup de foudre',3,1.53],['timide','Timidité',2.8,1.22],['etoiles','Émerveillement',2.6,1.25],['larme','Chagrin',3.2,1.73],
 ['peur','Panique',2.6,1.06],['boude','Bouderie',2.8,1.5],['doute','Perplexité',2.6,1.25],['dodo','Sieste',3.6,2.02],
 ['mouche','La mouche',3.6,1.6],['atchoum','Atchoum',3,1.67],['vertige','Vertige',2.8,1.31],['photo','Déclic',2.6,.93],
 ['cache','Coucou',3.2,1.98],['pong','Partie de pong',3.6,1.2],['panne','Court-circuit',2.8,1.13],['batterie','Recharge',3.6,1.67]
];
const newNames=additions.map(row=>row[0]);
const kind=k=>Math.floor(newNames.indexOf(k)/8);
for(const [m,name,d,icon] of additions){titles[m]=name;durations[m]=d;pics[m]=icon}
const oldNames=['veille','rotation','eclats','reveil','surprise','mefiance','colere','tir','rire','ennui','regard','clin','retour'];
const hue=(h,s=.9,l=.56)=>{
 const f=n=>{const k=(n+(h%1+1)*12)%12;return round((l-s*min(l,1-l)*max(-1,min(k-3,9-k,1)))*255).toString(16).padStart(2,'0')};
 return '#'+f(0)+f(8)+f(4)
};
const frac=x=>x-Math.floor(x), hash=i=>frac(sin(i*86.381+107.33)*7417.315);
const cyc=(a,b,t)=>.5+.5*cos((t-a)*tau/b);
const gs=(t,at,width)=>Math.exp(-(((t-at)/width)**2));
const cyan='#40edff', gold='#ffb433',pink='#ff467e',ice='#c1f9ff',white='#fffdf0',ink='#101625';
function spot(o,x,y,r,c,a=1){o.path(disque(r,x,y),c,'',sat(a))}
function ring(o,x,y,r,c,w,a=1){if(r>.1)line(o,disque(r,x,y),c,w,sat(a))}
function atXY(o,x,y,r,ang,a,fn){
 if(a<.002||r<.001)return;
 o.begin('',x,y,r,r,ang,sat(a));fn(o);o.end()
}
function shine(o,x,y,r,c,k=1,theta=0){
 atXY(o,x,y,r,theta,k,()=>{
  fog(o,1.9,0,0,c,.55);
  o.path('M0 -1 Q.09 -.12 .83 0 Q.08 .09 0 1 Q-.1 .11 -.83 0 Q-.09 -.1 0 -1Z',c);
  spot(o,0,0,.145,white)
 })
}
function twinkle(o,t,i,e,x,y,color,size){
 const a=.5+.5*sin(t*6+i*12.4);
 shine(o,x+5*sin(t*4+i),y-9*cos(t*2+i),e*(.18+.82*a)*size,color,e*(.5+.5*a),10*sin(i+t*3))
}
function contour(o,points,c,w,a=1){
 if(points.length>=2)line(o,'M'+points.map(p=>p.map(num).join(' ')).join('L'),c,w,a)
}
function wake(o,rad,a,c,k,length=.95){
 if(k<=.002)return;
 for(let j=12;j>=0;j--){
  const v=j/13,b=a-v*length;
  const [x,y]=point(rad,b);
  const f=(1-v)**2;
  spot(o,x,y,1+6*k*f,mix(c,white,f*.77),k*(.18+.82*f))
 }
 const [x,y]=point(rad,a);fog(o,45,x,y,c,k);shine(o,x,y,15*k,white,k,a*180/pi)
}
function tint(p,c,e){p.theme={led:mix(cfg.led,c,e),ring:cfg.ring.map(h=>mix(h,c,e))}}
function colors(p,c,e){p.theme={led:mix(cfg.led,c,e)}}
function optics(o,p,key,t,d){
 const u=t/d,e=gate(t,0,.46,d-.55,d);
 const set=(fn)=>{if(e>.0001)p.burst=(i,a,base)=>{
  let [c,v=1,s=1]=fn(i,a,base);
  return [mix(base,c,e),lerp(.84,sat(v),e),lerp(1,s,e)]
 }};
 if(key==='duo'){
  let f=tau*(u*1.84-.25*sm(.14,.44,u)+.15*sin(u*tau)),g=f+pi,blue='#00baff',orange='#ff7819';
  set((i,a)=>{let j=cos(a-f);return [mix(blue,orange,sm(-.18,.18,j)),.37+.68*pow(abs(j),4)]});
  colors(p,ice,.86*e);p.wide=1+.12*sin(3*tau*u)*e;
  p.above=o=>{for(let [a,c] of [[f,orange],[g,blue]]){const [x,y]=point(145,a);fog(o,91,x,y,c,.66*e);wake(o,150,a,c,e,1.8)}}
 }
 if(key==='sonar'){
  const a=t*tau*.74, green='#33ffd1';
  set((i,b)=>[green,.12+.88*pow(1-frac((a-b)/tau),5)]);
  colors(p,green,e);p.light=1-e*.34;
  p.above=o=>{
   spot(o,0,0,188,'#001d24',.38*e);
   for(const r of [64,113,161,186])ring(o,0,0,r,green,2,e*.39);
   for(let i=0;i<4;i++)line(o,'M'+point(35,i*pi/2)+'L'+point(186,i*pi/2),green,1.5,.36*e);
   for(let j=0;j<14;j++){
    const b=a-j*.088;let path='M0 0L'+point(185,b)+'A185 185 0 0 0 '+point(185,b-.09)+'Z';
    o.path(path,green,'',e*(1-j/14)**2*.4)
   }
   line(o,'M0 0L'+point(186,a),ice,3.5,e);
   for(let [b,r] of [[.94,138],[3.68,93],[5.23,154]]){
    let [x,y]=point(r,b),age=frac((a-b)/tau),k=(1-sm(.15,.75,age))*e;
    fog(o,27,x,y,green,k);spot(o,x,y,6.8,white,k);
    ring(o,x,y,10+33*age,green,3,k*(1-age))
   }
  }
 }
 if(key==='pouls'){
  let b=0;
  const kicks=[.35,.63,1.43,1.71];
  for(const a of kicks)b+=gs(t,a,.088);
  p.wide=1+.55*e*b;p.charge=e*b;p.light=1-e*.3+e*.3*b;
  set((i,a,c)=>[mix(c,'#ff4845',.7),.53+b*.53]);
  p.above=o=>{
   for(const s of kicks){
    const q=(t-s)/.73;if(q<=0||q>=1)continue;
    let r=45+164*(1-(1-q)**1.5);
    ring(o,0,0,r,cfg.led,18,e*.25*(1-q));ring(o,0,0,r,'#ffbdb7',4,e*.87*(1-q))
   }
   let trace=[];
   for(let x=-175;x<=175;x+=3){
    let z=(x-lerp(-205,205,frac(t/1.18)));
    trace.push([x,15*gs(z,-27,8)-68*gs(z,-7,10)+45*gs(z,12,10)-13*gs(z,34,12)])
   }
   const a=.92*e*gate(frac(t/1.18),0,.14,.86,1);
   contour(o,trace,'#3e081a',7,a);contour(o,trace,'#fff6df',3.25,a)
  }
 }
 if(key==='prisme'){
  let phase=u*1.13;
  set((i,a)=>[hue(.53+a/tau-phase+.08*sin(2*a+t*4),.94,.58),.85+.14*sin(a*3-t*6)]);
  colors(p,hue(.68-phase,.85,.69),e);p.wide=1+e*.22;
  p.above=o=>{for(let i=0;i<6;i++){
   let a=i*tau/6+phase*tau;
   let [x,y]=point(122,a);fog(o,84,x,y,hue(.53+i/6),.36*e);
   twinkle(o,t,i,e,x,y,white,16)
  }}
 }
 if(key==='onde'){
  let phase=t*tau;
  function wav(i){let m=abs(i-15);return .5+.24*sin(phase*1.3-m*.74)+.17*cos(m*1.51-phase*2.15)+.09*cos(m*.81+phase*3)}
  set((i,a)=>{let v=wav(i);return [hue(.47+.31*v),.6+.42*v,.39+.61*v]});
  colors(p,cyan,e);p.wide=1+e*.31*wav(9);
  p.above=o=>{for(let i=0;i<30;i++){
   const v=wav(i),a=i*tau/30;let [x,y]=point(184*lerp(1,.39+.61*v,e),a);
   spot(o,x,y,3.2,ice,e*.88)
  }fog(o,70,0,0,cyan,e*.3)}
 }
 if(key==='eclipse'){
  const m=gate(t,.21,1.19,1.97,2.99),x=lerp(-290,290,sm(.22,2.94,t))*(1-m)+6*sin(t*5)*m;
  const c='#ffae44';colors(p,c,e);p.wide=1+.64*e;
  set((i,a)=>[mix('#ff7620','#fff2ac',.5+.5*sin(6*a-t*4)),1-.64*m]);
  p.above=o=>{
   fog(o,178,0,0,c,.38*e);
   for(let j=0;j<38;j++){
    let b=j*tau/38+t*.2;
    let [xx,yy]=point(77+7*sin(7*b+t*4),b);
    fog(o,33+11*sin(14*b+t*6),xx,yy,c,e*.61)
   }
   ring(o,0,0,81,white,5.3,e);
   spot(o,x,1,80,'#070b13',e);
   ring(o,x,1,80,'#ffecae',1.5,m*.76);
   let a=.68+2.35*sm(.8,2.32,t),[hx,hy]=point(83,a);
   shine(o,hx,hy,(41+16*sin(t*7))*m,white,m,35);
  }
 }
 if(key==='spirale'){
  let k=gate(t,.08,1.1,1.77,2.91),a=1.23*t*tau;
  p.rot=235*sm(.3,2.6,t)*e;colors(p,'#d38aff',e);
  set((i,b)=>[mix('#8134fd','#6cdeff',.5+.5*sin(3*b-4*t)),.93-.61*k,.99-k*.29]);
  p.above=o=>{
   fog(o,157,0,0,'#ad47ff',.7*k);
   for(let j=0;j<3;j++){
    for(let h=0;h<16;h++){
     const path=[];
     for(let v=0;v<=4;v++){
      const u=(h+v/4)/16;
      const r=40+150*u*u,b=a+tau*j/3-u*4.6;
      path.push(point(r,b));
     }
     const b=1-h/16,c=mix('#5584ff','#fff9fa',b*b);
     contour(o,path,'#7843ff',24*b+5,b*.37*e);contour(o,path,c,11*b+1,b*e)
    }
   }
   for(let j=0;j<65;j++){
    let f=frac(hash(j)-t*.49),b=hash(j+17)*tau-f*3.4,[x,y]=point(41+160*f*f,b);
    spot(o,x,y,1.35+hash(j+102)*2.2,ice,e*(1-f*f))
   }
   ring(o,0,0,47,'#e6d3ff',3.2,e);spot(o,0,0,46,'#060412',e)
  }
 }
 if(key==='nova'){
  const k=gate(t,.05,1.15,1.25,1.79),dt=t-1.19;
  colors(p,white,k);p.wide=1+k*.53-.59*gs(t,1.49,.16);
  set((i,a,c)=>[mix(c,gold,k),.77-.66*k+.23*gs(t,1.37,.16)]);
  p.above=o=>{
   for(let i=0;i<121;i++){
    const b=hash(i)*tau,v=hash(i+81),s=hash(i+65),col=mix(gold,'#fffbe6',v);
    const r=dt<0?32+frac(v-t*.93)*170:22+(130+435*v)*dt/(1+.72*dt);
    if(r>224)continue;
    let [x,y]=point(r,b);let z=sat(dt<0?e*(1-(r-32)/182):e*(1-sm(88,212,r)));
    if(dt>0)y+=dt*dt*53;
    const tail=dt<0?6:5+27*gs(t,1.46,.34);
    line(o,'M'+x+' '+y+'l'+num(-tail*sin(b))+' '+num(tail*cos(b)),col,1.2+3*s,z);
    if(i%8===0)shine(o,x,y,12*s+5,white,z,b)
   }
   const blast=gs(t,1.24,.139);fog(o,223,0,0,'#ffe1a1',blast*.8);shine(o,0,0,192*blast,white,blast,25);
   if(dt>0&&dt<.62)ring(o,0,0,31+dt*327,white,3.5,(1-dt/.62)*.86)
  }
 }
 cfg={...cfg,...p.theme};baseScene(o,p)
}
function bonusPose(key,t){
 const p=kind(key)===0?sleep():neutral();p.story={key,t};return p
}
function extendedScene(o,p,key,t){
 const d=durations[key];
 if(kind(key)===0)optics(o,p,key,t,d);
 else character(o,p,key,t,d)
}
// Accessoires vectoriels dessinés dans le repère de la lentille ou des deux volets.
const heart='M0 42 C-11 33 -48 11 -48 -15 C-48 -40 -17 -49 0 -26 C17 -49 48 -40 48 -15 C48 11 11 33 0 42Z';
function gem(o,x,y,s,a,theta=0){
 atXY(o,x,y,s,theta,a,()=>{
  fog(o,78,0,0,'#ff104a',.8);
  o.path(heart,o.lin(0,-42,0,42,[[0,'#ff92bc'],[.32,'#ff3a76'],[1,'#bc0640']]),'',1,'#fff4eb',4);
  line(o,'M-37 -12 Q-35 -29 -20 -28',white,5.5,.94);
  spot(o,-35,-4,2,white)
 })
}
function cheeks(o,t,k,y=130){
 for(const sign of [-1,1])atXY(o,109*sign,y,1,0,k,()=>{
  o.begin('',0,0,1.35,.72);fog(o,49,0,0,'#ff5376',.65);o.end();
  for(let j=-1;j<2;j++)line(o,'M'+(12*j-4)+' 7 l8 -15','#f85c6f',4,.77)
 })
}
function drop(o,x,y,s,angle,a,fat=1){
 if(s<.001||a<.001)return;
 o.begin('',x,y,s*fat,s,angle,sat(a));
 o.path('M0 -37 C-6 -18 -24 -1 -24 13 A24 24 0 0 0 24 13 C24 -1 6 -18 0 -37Z',
 o.lin(-10,-33,6,34,[[0,'#c4fdff'],[.53,'#00b1f7'],[.78,'#3994ee'],[1,'#bcfaff']]),'',.96,'#174361',3.1);
 line(o,'M-13 11 Q-12 4 -6 -5',white,5.5);
 line(o,'M4 26Q11 24 13 19',ice,3.2);o.end()
}
function sign(o,x,y,s,a,angle,type,c){
 atXY(o,x,y,s,angle,a,()=>{
  const d=type==='?'?'M-22 -14 Q-21 -40 3 -39 C34 -38 31 -6 12 1 Q0 5 0 15':type==='!'?'M0 -37 L0 10':'M-22 -23H22L-22 23H22';
  line(o,d,'#192334',18);line(o,d,c,10);
  if(type!=='Z'){spot(o,0,36,11,'#162033');spot(o,0,36,6,c)}
 })
}
function steam(o,x,y,q,side=1){
 if(q<0||q>=1)return;
 atXY(o,x+side*q*52,y-59*q,.27+1.05*q,side*q*35,gate(q,0,.16,.51,1),()=>{
  const d='M-3 32Q-6 22 -22 19C-43 17 -42 -10 -25 -13C-26 -36 5 -43 14 -25C42 -27 43 7 25 11Q12 17 -3 32Z';
  o.path(d,'#fcfdff','',1,'#667887',2.8);
  line(o,'M-28 3Q-30 -6 -16 -5Q-19 -18 -4 -23','#c6d8e2',5)
 })
}
function character(o,p,key,t,d){
 const u=t/d,k=gate(t,0,.46,d-.45,d),e=gate(t,.21,.58,d-.76,d-.21);
 const blink=a=>gate(t,a,a+.078,a+.114,a+.245);
 const act=(a,b,c,f)=>gate(t,a,b,c,f);
 if(key==='amour'){
  const beat=gs(t,.64,.11)+.63*gs(t,.94,.105)+gs(t,1.53,.117)+.63*gs(t,1.83,.114)+.7*gs(t,2.32,.115);
  const g=act(.34,.63,2.34,2.66);
  tint(p,'#ff2866',k);
  p.blink=blink(.21)+blink(2.54);p.wide=1+e*.3+beat*.22;p.aperture=1+.04*e;p.tilt=7*sin(t*3.3)*k;
  p.y=-12*k;p.pupil=o=>gem(o,0,0,(1.27+.23*beat)*g,g);
  p.under=o=>cheeks(o,t,e,139);
  p.above=o=>{
   for(let j=0;j<5;j++){
    let f=(t-.47-j*.32)/.91,s=j%2?-1:1;
    if(f<0||f>=1)continue;
    gem(o,s*(94+39*f+6*sin(f*7)),24-145*f,.24+.17*f,gate(f,0,.2,.58,1),s*(10+f*21))
   }
  }
 }
 if(key==='timide'){
  const z=act(.38,.76,2.12,2.62);
  p.x=(-49+88*sm(1.1,1.28,t)-69*sm(1.65,1.79,t))*k;
  p.y=47*z-24*act(1.08,1.28,1.57,1.81);p.tilt=13*z;
  p.aperture=1-.53*z+.16*act(1.07,1.26,1.56,1.75);
  p.slack=z*.56;p.blink=blink(.32)+blink(1.74);
  p.wide=1+z*.12;tint(p,'#ff6577',z*.69);
  p.under=o=>cheeks(o,t,z*(.87+.13*sin(9*t)),116)
 }
 if(key==='etoiles'){
  const v=act(.25,.64,1.86,2.32);
  tint(p,'#ff9918',k);
  p.aperture=1-.31*k*gs(t,.27,.1)+v*.24;
  p.wide=1+v*.48+.15*gs(t,.62,.12);p.x=18*(2*sm(1.02,1.24,t)-1)*v;p.y=-19*v;p.tilt=-8*v;
  p.pupil=o=>{spot(o,0,0,59,'#e86f12',v*.81);shine(o,0,0,v*(69+7*sin(t*9)),white,v,17*sin(t*3))};
  p.above=o=>{
   for(let i=0;i<9;i++){let b=tau*i/9-.38*t,[x,y]=point(97+hash(i+2)*75,b);twinkle(o,t,i,v,x,y,i%2?white:'#ffce24',17+15*hash(i+15))}
  }
 }
 if(key==='larme'){
  p.sad=.91*k;p.aperture=1-.33*k;p.x=-21*k;p.y=35*k+e*2.4*sin(34*t);p.tilt=8*k;
  p.wide=1+k*.15;p.blink=blink(2.32);tint(p,'#568aff',k*.85);
  p.under=o=>{
   const s=act(.48,1.55,1.86,2.19),dt=max(0,t-1.64);
   if(s>0){
    const yy=72+267*dt*dt*3.9;
    drop(o,79,yy,s,1,s,1+.22*gs(t,1.51,.12)-.19*sm(1.64,1.88,t))
   }
   const f=act(.35,.87,1.52,1.86);
   line(o,'M-127 72 Q-87 85 -59 82','#36aee3',8,.8*f);
   line(o,'M-124 71 Q-92 80 -70 80',ice,3.2,f)
  }
 }
 if(key==='peur'){
  p.x=k*(4.7*sin(t*47)-39+74*sm(.54,.67,t)-72*sm(.93,1.05,t)+37*sm(1.38,1.48,t));
  p.y=k*(5.6*cos(39*t)-10);p.wide=1-.49*k;p.aperture=1+.29*k-.24*gs(t,1.72,.14);
  p.tilt=k*3.3*sin(t*22);p.blink=blink(1.66)+blink(1.94);
  p.charge=e*.58;
  p.above=o=>{
   let f=act(.31,.55,1.64,2.04);
   drop(o,112+24*sm(.5,1.5,t),-120+147*sm(.55,1.74,t),.83*f,-21,f);
   sign(o,-112,-100,.86*e,e,-16,'!','#ffcd36');
   for(let j=0;j<3;j++){
    let r=9*cyc(0,.26,t+j*.055);
    line(o,'M'+(-98+j*11)+' 97 l-9 '+(25+r),'#7aaaca',4.2,e)
   }
  }
 }
 if(key==='boude'){
  const v=act(.2,.46,2.22,2.77);
  p.anger=v*.54;p.x=(-71+10*gs(t,1.63,.087))*v;p.y=7*k;p.tilt=14*v;
  p.aperture=1-.44*v;p.slack=.56*v;p.wide=1-.18*v;p.blink=blink(.22)+blink(2.16);
  p.above=o=>{
   for(let j=0;j<3;j++)steam(o,81,32,(t-.55-j*.52)/.81,1);
   atXY(o,81,-101,.85*e,12+10*cos(t*8),e,()=>{
    for(let i=0;i<4;i++){
     o.begin('',0,0,1,1,i*90);
     line(o,'M9 -29 Q8 -9 29 -9','#a01226',6);line(o,'M8 -30 Q8 -10 28 -10','#ff3946',3.5);o.end()
    }
   })
  }
 }
 if(key==='doute'){
  const a=act(.12,.63,1.57,1.93),b=act(1.5,1.94,2.08,2.56);
  p.tilt=22*a-15*b;p.squint=.9*k;p.aperture=1-.28*k;p.wide=1-.28*k+.26*k*gs(t,1.91,.18);
  p.x=k*32-66*b;p.y=-33*k+21*b;p.blink=blink(1.57);
  p.above=o=>sign(o,100+8*sin(t*3),-98+6*cos(7*t),(.98+.18*gs(t,.58,.12))*e,e,11+8*sin(t*5),'?',gold)
 }
 if(key==='dodo'){
  const droop=act(0,.91,2.76,3.19),v=act(.87,1.27,2.58,2.89);
  p.aperture=1-.62*droop+.22*gs(t,3.12,.13);
  p.y=40*droop;p.tilt=droop*(6+3*sin(t*4));
  p.blink=sat(v+.76*gs(t,.62,.092)+.55*gs(t,3.24,.083));
  p.slack=.72*droop;p.light=1-v*.63;
  p.above=o=>{
   for(let j=0;j<4;j++){
    let q=(t-.95-j*.36)/1.1;
    if(q<0||q>=1)continue;
    sign(o,29+88*q+8*sin(q*7),-28-110*q,.22+.57*q,gate(q,0,.2,.52,1),-12+15*q,'Z','#69cfff')
   }
   if(v>.01){
    let r=v*(14+22*cyc(.31,.94,t));
    spot(o,-107,13-r*.73,r,'#63c9f2',.51*v);
    ring(o,-107,13-r*.73,r,'#298cb1',2.7,v);
    arcAt(o,-107,13-r*.73,r*.71,-65,-3,white,4.4,v)
   }
  }
 }
 if(kind(key)===2)sketch(o,p,key,t,d,k,e,blink,act);
 cfg={...cfg,...p.theme};baseScene(o,p)
}
function arcAt(o,x,y,r,a,b,c,w,op){o.begin('',x,y);arc(o,r,a,b,c,w,op);o.end()}
function pathAt(pts,t){
 let i=1;while(i<pts.length-1&&t>pts[i][0])i++;
 const a=pts[max(0,i-2)],b=pts[i-1],c=pts[i],d=pts[min(i+1,pts.length-1)];
 const r=sat((t-b[0])/(c[0]-b[0])),v=r*r,w=v*r;
 return [1,2].map(k=>b[k]*(1-3*v+2*w)+c[k]*(3*v-2*w)+.5*(c[k]-a[k])*(r-2*v+w)+.5*(d[k]-b[k])*(w-v))
}
const flight=[[0,-240,-90],[.4,-112,-33],[.84,69,-67],[1.22,123,6],[1.61,48,-26],[2.02,22,26],[2.36,-57,39],[2.65,-98,-18],[3.03,43,-93],[3.35,228,-64],[3.6,259,-61]];
function bug(o,x,y,q,t){
 atXY(o,x,y,q,16*sin(15*t),1,()=>{
  for(let side of [-1,1]){
   o.begin('',6*side,-9,side,1,side*(12+26*sin(79*t)));
   o.path('M0 0 C-5 -26 23 -39 25 -22 C28 -9 11 1 0 0Z','#a8ecff','',.93,ink,3.5);
   line(o,'M8 -15Q13 -23 18 -22',white,3.5);o.end()
  }
  spot(o,0,0,19,ink);spot(o,0,0,15,'#ffb72b');
  line(o,'M-4 -13Q5 -1 -3 13',ink,7);
  spot(o,-14,0,13,ink);spot(o,-18,-3,4.6,white);
  line(o,'M-10 7l-7 14M-2 8l-1 15M6 10l3 10',ink,3.3)
 })
}
function star5(o,x,y,r,a,op=1){
 atXY(o,x,y,r,a,op,()=>{
  let q=[];for(let j=0;j<10;j++)q.push(point(j%2?.49:1,j*pi/5));
  o.path('M'+q.join('L')+'Z','#ffcb2b','',1,'#6f4210',.09);
  line(o,'M-.45 -.22L-.17 -.27L0 -.63',white,.09)
 })
}
function tri(t){return 1-4*abs(frac(t)-.5)}
function sketch(o,p,key,t,d,k,e,blink,act){
 if(key==='mouche'){
  let [x,y]=pathAt(flight,t),[tx,ty]=pathAt(flight,t-.084);
  y+=sin(19*t)*6;x+=4*cos(t*17);
  p.x=k*max(-71,min(71,tx*.56));p.y=k*ty*.67;
  p.wide=1-.35*e;p.tilt=5*sin(5*t)*k;
  p.aperture=1-.34*act(1.36,1.53,2.14,2.34)+.21*act(2.53,2.79,3.06,3.28);
  p.blink=blink(.53)+blink(2.17);
  p.above=o=>{
   for(let j=1;j<=12;j++){let [px,py]=pathAt(flight,t-j*.026);spot(o,px,py,2.65,white,(1-j/13)*.68*k)}
   bug(o,x,y,(.83+.44*gs(t,1.7,.41))*k,t)
  }
 }
 if(key==='atchoum'){
  const inhale=.6*gs(t,.51,.19)+gs(t,1.19,.29),boom=act(1.4,1.52,1.77,2.07),bounce=gs(t,2.08,.19);
  p.aperture=1+k*(.19*inhale-.69*boom+.25*bounce);
  p.wide=1-.32*inhale*k+.22*bounce;p.blink=blink(.78)+.72*boom+blink(2.34);
  p.y=k*(-42*inhale+64*boom-23*bounce);p.tilt=k*(-9*inhale+8*boom+3*bounce);p.squint=boom;
  p.charge=inhale*.62*k;
  p.above=o=>{
   for(let j=0;j<5;j++){
    const a=(t-1.42-hash(j+68)*.12)/.63;
    steam(o,(j-2)*49,51+109*a,a,j>2?1:-1)
   }
   for(let j=0;j<34;j++){
    const f=t-1.43-hash(j)*.1;
    if(f<0||f>.84)continue;
    const ang=(hash(j+21)-.5)*3.52,v=145+hash(j+72)*531;
    const x=v*f*sin(ang),y=17+v*f*cos(ang)+158*f*f;
    const a=gate(f,0,.061,.28,.73);
    line(o,'M'+x+' '+y+'l'+num(19*sin(ang))+' '+num(19*cos(ang)),j%3?'#10b6e8':'#ff8747',5,a);
    if(j%3===0)shine(o,x,y,11,white,a)
   }
  }
 }
 if(key==='vertige'){
  let f=t*tau*.95;
  p.x=k*33*sin(f);p.y=k*29*cos(f);p.tilt=k*15*sin(f*.6);p.wide=1+.41*e;
  p.rot=52*k*sin(t*3);tint(p,'#b476ff',e*.98);
  p.pupil=o=>{
   spot(o,0,0,64,'#371569',e);
   let pts=[];for(let i=0;i<109;i++)pts.push(point(1+.53*i,f*1.85-i*.126));
   contour(o,pts,white,9.8,e)
  };
  p.above=o=>{
   let pts=[];
   for(let j=0;j<=45;j++){let a=tau*j/45;pts.push([124*cos(a),-119+24*sin(a)+10*cos(a)])}
   contour(o,pts,'#d29a24',2.8,e*.7);
   for(let j=0;j<3;j++){
    let a=j*tau/3+f;star5(o,124*cos(a),-119+24*sin(a)+10*cos(a),20+7*sin(a),t*162,e)
   }
  }
 }
 if(key==='photo'){
  const focus=act(0,.37,1.12,1.47),close=act(1.08,1.27,1.38,1.59);
  p.x=k*24*sin(8*t)*focus;p.aperture=1+.45*k;p.wide=1+focus*.54;p.blink=blink(1.94);
  p.above=o=>{
   const r=113-21*focus;
   for(let i=0;i<4;i++){
    o.begin('',0,0,1,1,90*i);
    const z='M'+(r-45)+' '+(-r)+'H'+r+'v45';
    line(o,z,ink,10,e);line(o,z,t<.62?white:'#4bf9ba',5.5,e);o.end()
   }
   const a=act(.09,.51,1.42,1.84);
   if(a>0){
    o.begin('diaphragme',0,0,1,1,55*close+18*a,a);
    let inner=214-142*a-71*close;
    for(let j=0;j<8;j++){
     o.begin('',0,0,1,1,45*j);
     const x=inner*.707107;
     const path='M0 '+(-inner)+' L'+num(x)+' '+num(-x)+' L255 -38 L153 -207Z';
     o.path(path,o.lin(0,-206,130,-53,[[0,'#0e141e'],[.74,'#344552'],[1,'#586c76']]),'',1,'#050a13',3);
     line(o,'M0 '+(-inner)+' L'+num(x)+' '+num(-x),'#81edff',2.6,.89);o.end()
    }
    o.end()
   }
   const f=gs(t,1.36,.083);
   fog(o,331,0,0,white,f*.95);spot(o,0,0,216,white,f*.66);shine(o,0,0,195*f,ice,f)
  }
 }
 if(key==='cache'){
  let left=act(.39,.57,.77,.92),right=act(1,1.18,1.46,1.57),open=act(1.58,1.8,2.36,2.68);
  p.blink=act(0,.27,1.6,1.8)*(1-left*.24-right*.34);
  p.aperture=1+open*.28;p.tilt=-12*left+13*right-8*open;p.x=-63*left+58*right;
  p.wide=1-.25*(left+right)+.21*open;p.y=-15*open;
  p.laugh=act(2.26,2.45,2.8,3.11);
  p.aperture*=1-.93*p.laugh;
  p.above=o=>{for(let j=0;j<17;j++){
   let age=t-1.68-hash(j)*.1;
   if(age<=0||age>=1.21)continue;
   const r=57+age*(96+125*hash(j+53)),b=j*2.399;
   const [x,y]=point(r,b);
   atXY(o,x,y+112*age*age,1,b*133+age*385,gate(age,0,.14,.47,1.09),()=>{
    o.path('M-5 -9H5V9H-5Z',[pink,cyan,gold,'#a682ff'][j%4],'',1,'#142134',1)
   })
  }}
 }
 if(key==='pong'){
  const b=.32+t*.99,x=128*tri(b),y=76*tri(.59*t+.46),f=(.5+.5*cos(2*tau*b))**9;
  p.x=x*k*.47;p.y=y*k*.71;p.aperture=1+.18*k;p.tilt=0;
  p.wide=1-.24*k-.15*f*k;tint(p,'#5471ab',.6*k);
  p.above=o=>{
   for(let side of [-1,1]){
    const z=side*tri(b),a=y*(.65+.35*max(z,0))+(1-z)*10*sin(8*t);
    const xx=side*(149+f*4);
    const path='M'+xx+' '+(a-27)+'v54';
    line(o,path,ink,24,k);line(o,path,side<0?cyan:'#ffab2e',15,k);
    if(z>0)fog(o,45,xx,a,side<0?cyan:gold,k*f)
   }
   for(let j=1;j<=9;j++){
    const u=t-.016*j;spot(o,128*tri(.32+u*.99),76*tri(.59*u+.46),10-j*.61,white,k*(.65-.07*j))
   }
   fog(o,31,x,y,white,k);ring(o,x,y,11,ink,4,k);spot(o,x,y,10,white,k)
  }
 }
 if(key==='panne'){
  const jitter=k*(gs(t,.5,.15)+gs(t,1.12,.21)+.6*gs(t,2.09,.21)),z=act(.51,.87,1.76,2.33);
  const n=Math.floor(19*t);
  p.x=33*jitter*(hash(n)-.5);p.y=31*z;
  p.tilt=16*z+13*jitter*(hash(8+n)-.5);
  p.aperture=1-.44*z;p.blink=blink(.51)+blink(2.12);
  p.slack=z;p.light=1-.49*z;p.wide=1-.05*k;
  p.burst=(i,a,c)=>[mix(c,(i+n)%4?'#6647bd':cyan,.7*z),.84*(1-.58*z*hash(i+n))];
  p.pupil=o=>{
   spot(o,0,0,45,'#340722',z);
   for(let s of [-1,1]){let lineD='M-22 '+(-22*s)+'l44 '+(44*s);line(o,lineD,'#ff1842',18,z);line(o,lineD,white,7,z)}
  };
  p.above=o=>{
   for(let j=1;j<=11;j++){
    let v=hash(n*135+j*32),x=hash(n+j)*302-169,y=v*311-149;
    line(o,'M'+x+' '+y+'h'+(23+82*hash(j+13+n)),j%2?'#00deff':'#ff1e68',2+7*hash(j+22),jitter*.67)
   }
   for(let j=0;j<3;j++){
    let a=act(.34+j*.62,.42+j*.62,.52+j*.62,.71+j*.62);
    atXY(o,j%2?98:-101,-83+j*12,.8,j%2?22:-22,a,()=>{
     o.path('M-2 -52L-30 7L-6 5L-13 49L28 -12L5 -9L23 -52Z','#ffdc32','',1,ink,4)
    })
   }
  }
 }
 if(key==='batterie'){
  const down=act(0,.81,2.33,2.87),v=act(.36,.79,2.5,2.85),f=sm(.95,2.53,t);
  p.blink=down;p.tilt=10*down*(1-f);p.light=1-down*.8;
  p.wide=1+.3*gs(t,2.87,.13);p.aperture=1+.23*gs(t,2.89,.15);tint(p,'#2ff9ae',act(2.34,2.67,2.98,3.58));
  p.charge=.41*gs(t,2.97,.15);
  p.above=o=>{
   let col=f<.5?mix('#ff352f','#ffbd22',2*f):mix('#ffbd22','#14e6ad',2*f-1);
   atXY(o,-4,0,v*(1+.07*gs(t,2.43,.12)),0,v,()=>{
    fog(o,127,0,0,col,.31);line(o,'M88 -13V13',ink,15);
    o.path('M-68 -46H68Q81 -46 81 -33V33Q81 46 68 46H-68Q-81 46 -81 33V-33Q-81 -46 -68 -46Z',ink,'',1,'#63788a',3.7);
    for(let i=0;i<5;i++){
     let h=i===0?.72+.28*cos(13*t):sm(.98+i*.28,1.11+i*.28,t),x=-68+i*28;
     line(o,'M'+(x+11)+' -22v44','#293341',22);
     line(o,'M'+(x+11)+' -22v44',col,21,h)
    }
   });
   for(let j=0;j<6;j++){const f=frac(t*2+j*.371),b=j*tau/6,[x,y]=point(188-97*f,b);shine(o,x,y,17*sin(f*pi),col,v*sin(f*pi))}
  }
 }
}


/* Jeu de regard. Les durées et les gestes sont en secondes et en pixels sur l'AMOLED.
   Le regard, le support, le bord de chaque volet et l'éclairage ont leur propre rythme. */
const scenesJeu=[
 {nom:'Pas vu',cle:'01-Pas-vu',t:8.4,affiche:5.35},
 {nom:'Le dernier rebond',cle:'02-Le-dernier-rebond',t:8.2,affiche:1.84},
 {nom:'C’est toi',cle:'03-C-est-toi',t:9.4,affiche:3.75},
 {"nom": "Le mot de passe", "cle": "04-Le-mot-de-passe", "t": 8, "affiche": 3.13, "histoire": "Deux signaux brefs, un long. Elle attend, puis répond en clignant des paupières."},
 {"nom": "Le monte-charge", "cle": "05-Le-monte-charge", "t": 7.6, "affiche": 3.94, "histoire": "Elle suit la cabine d’étage en étage. Elle se trompe sur le prochain arrêt."},
 {"nom": "Ne cligne pas", "cle": "06-Ne-cligne-pas", "t": 8.4, "affiche": 4.31, "histoire": "Elle te défie de tenir son regard. Un volet commence à trembler."},
 {"nom": "Le balancier", "cle": "07-Le-balancier", "t": 8, "affiche": 3.62, "histoire": "Elle se laisse hypnotiser. Quand le balancier s’arrête, son regard continue tout seul."},
 {"nom": "Le grain de sable", "cle": "08-Le-grain-de-sable", "t": 8.2, "affiche": 3.55, "histoire": "Le volet du haut se coince. Elle examine la panne, puis tente de le décoincer d’un coup sec."},
 {"nom": "Surtout, ne pas rire", "cle": "09-Surtout-ne-pas-rire", "t": 8.2, "affiche": 4.67, "histoire": "Elle essaie de rester digne. Le premier rire lui échappe, puis le second."},
 {"nom": "L’arbitre", "cle": "10-L-arbitre", "t": 7.4, "affiche": 2.54, "histoire": "Les échanges s’accélèrent. Elle finit par tourner les yeux avant même que la balle reparte."},
 {"nom": "On la refait", "cle": "11-On-la-refait", "t": 7.6, "affiche": 3.47, "histoire": "Elle soigne son cadrage. Quelqu’un bouge pile au mauvais moment."},
 {"nom": "Contre la vitre", "cle": "12-Contre-la-vitre", "t": 8.4, "affiche": 4.12, "histoire": "Elle se méfie de la main qui approche. Puis elle vient s’y appuyer."},
 {"nom": "La relève", "cle": "13-La-releve", "t": 8.8, "affiche": 4.25, "histoire": "Elle s’assoupit en plein service. Un bruit de pas la remet instantanément au garde-à-vous."},
 {"nom": "À contretemps", "cle": "14-A-contretemps", "t": 7.4, "affiche": 3.44, "histoire": "La lentille marque une pulsation. Les deux volets s’y mettent. Elle s’arrête une mesure trop tard."},
 {"nom": "À demain", "cle": "15-A-demain", "t": 10, "affiche": 6.11, "histoire": "Elle te suit jusqu’à la porte. Un dernier regard en arrière la fait hésiter à se rendormir."}
];
const totalJeu=scenesJeu.reduce((r,j)=>r+j.t,0);
const repos={x:0,y:0,a:237,b:237,m:0,t:0,arc:0,v:0,r:1,k:0,h:0,l:1,p:0,s:0};
// x, y = centre du verre. a et b = course respective des volets. m = joint.
// t = inclinaison en degrés. arc = joue au bord. v = tension du volet supérieur.
// r = mise au point. k = passage du mode A au mode B. h = charge, l = intensité.
// p et s = intensité puis orientation du secteur mis en évidence.
const face={...repos,a:124,b:124,k:1};
function geste(i,time){
 const t=max(0,min(time,scenesJeu[i].t));
 const q={...(i===2||i>=4?face:repos)};
 // Chaque courbe est indépendante. Tangentes monotones, vitesse nulle aux extrema.
 function piste(n,...u){
  const p=[0,q[n],...u],N=p.length-2;
  if(t>=p[N]){q[n]=p[N+1];return}
  let j=0;while(t>p[j+2])j+=2;
  const pente=k=>(p[k+3]-p[k+1])/(p[k+2]-p[k]);
  function vit(k){
   if(k===0||k===N)return 0;
   const l=pente(k-2),r=pente(k);
   return l*r>0?2*l*r/(l+r):0
  }
  const dt=p[j+2]-p[j],z=(t-p[j])/dt;
  q[n]=lerp(p[j+1],p[j+3],z*z*(3-2*z))+dt*z*(1-z)*(vit(j)*(1-z)-vit(j+2)*z);
 }
 function clin(d,c,h,o,f=1){
  const z=f*gate(t,d,d+c,d+c+h,d+c+h+o);
  q.a*=1-z;q.b*=1-z;q.v*=1-z;
 }
 const g=(a,b,c,d)=>gate(t,a,b,c,d);
 if(i>=3){suite(i,t,q,piste,clin,g);return q}
 if(i===0){
  // Premier écart presque involontaire. Le verre trahit la machine avant le volet.
  piste('x',.58,0,.74,-16,.93,-13,1.16,-13,1.33,-82,1.42,-78,1.97,-78,2.13,-89,2.33,-88,2.46,3,2.54,0,
     3.86,0,4.23,13,4.6,18,4.78,77,4.87,72,5.32,77,5.46,100,5.59,97,5.99,97,6.115,-7,6.23,0,7.59,0,7.76,9,8.07,0);
  piste('y',.64,0,.95,-3,1.2,-3,1.35,-22,1.58,-17,2.05,-20,2.19,-7,2.32,-7,2.49,0,
     4.16,0,4.68,5,4.98,-5,5.4,-8,5.76,8,5.99,8,6.13,-15,6.35,-7,6.79,-7,7.18,0);
  piste('k',1.17,0,1.54,1,2.33,1,2.58,0,3.79,0,4.44,.83,4.89,1,6.93,1,7.33,0);
  piste('a',1.13,237,1.31,102,1.61,41,2,36,2.3,27,2.35,24,2.545,237,
     3.78,237,4.32,33,4.6,19,4.96,45,5.28,40,5.68,62,5.97,48,6.17,180,6.46,158,6.83,158,7.3,237);
  piste('b',1.24,237,1.58,69,2.07,55,2.34,48,2.55,237,
     3.94,237,4.37,32,4.62,23,5.07,52,5.53,50,5.98,62,6.195,164,6.44,151,6.82,151,7.36,237);
  piste('m',1.22,0,1.74,-7,2.39,0,3.85,0,4.5,13,5.34,5,6.2,0);
  piste('t',1.18,0,1.61,10,1.97,10,2.3,6,2.57,0,4.05,0,4.88,-9,5.39,-11,5.84,-6,6.065,-6,6.27,0);
  piste('r',.59,1,.8,.83,1.21,.86,1.49,.8,2.23,.75,2.36,.68,2.58,1,3.83,1,4.49,.71,4.99,.82,5.63,.92,5.99,.91,6.12,.55,6.21,.58,6.44,.66,6.82,.66,7.34,1);
  piste('l',1,1,1.58,.84,2.33,.84,2.56,1,3.78,1,4.42,.68,5.5,.91,5.98,.91,6.13,1,7.35,1);
  q.h=.19*g(6,6.12,6.19,6.45);
  q.p=.27*g(.54,.79,1.2,1.8)+.24*g(3.77,4.23,4.77,5.2);
  q.s=-.25+.5*sm(2.5,3.7,t);
  clin(6.65,.077,.038,.13);
 }else if(i===1){
  // L'objet n'est jamais dessiné. Il parcourt trois arcs de moins en moins hauts.
  // Le regard prend un peu d'avance avant chaque contact et suit la chute.
  const contacts=[1.32,2.48,3.29,3.84,4.21],hauteurs=[158,89,43,17];
  const x0=-127,V=75,sol=65;
  piste('x',.26,0,.437,-126,.527,-119,.74,-117,1.32,x0+V*.58,
    4.21,x0+V*3.47,4.49,135,4.74,111,4.9,117,5.27,117,5.44,41,5.56,28,5.72,28,5.84,0,6.56,0,
    6.82,-62,6.96,-57,7.16,-56,7.33,6,7.46,1,8.2,0);
  piste('y',.23,0,.44,-100,.55,-92,.74,-93,1.32,sol,4.21,sol,4.44,75,4.83,103,5.21,105,5.54,72,5.74,-18,5.9,0,
     6.57,0,6.9,29,7.12,26,7.35,-4,7.69,0);
  const tr=t+.022*sm(.74,.93,t)*(1-sm(3.91,4.21,t));
  if(tr>.74&&tr<=4.21){
   if(tr<1.32){
    const u=(tr-.74)/.58;q.y=sol-158*(1-u*u);q.x=lerp(-117,x0+V*.58,u*u*(1.55-.55*u))
   }else for(let k=0;k<4;k++){
    if(tr<=contacts[k+1]){
     const d=contacts[k+1]-contacts[k],u=(tr-contacts[k])/d;
     q.y=sol-4*hauteurs[k]*u*(1-u);q.x=x0+V*(tr-.74);break;
    }
   }
  }
  piste('k',.23,0,.63,1,8.2,1);
  piste('t',.32,0,.71,11,1.36,5,2.14,-3,3.28,3,4.36,8,4.92,13,5.3,13,5.86,0,6.38,0,6.84,-10,7.11,-10,7.69,0);
  piste('a',.23,237,.68,120,1.25,79,1.85,132,2.43,87,2.96,102,3.84,68,4.34,65,4.87,46,5.25,46,5.49,139,5.71,187,5.93,118,6.27,126,6.55,52,6.92,31,7.1,41,7.435,136,7.87,124);
  piste('b',.32,237,.63,104,1.32,114,1.9,91,2.78,89,4.39,75,4.95,62,5.25,64,5.71,152,5.97,102,6.46,89,6.82,44,7.09,58,7.51,127,8.05,124);
  piste('m',.3,0,.72,-48,1.32,39,1.92,-47,2.48,32,2.87,-9,3.27,27,4.31,45,4.93,77,5.25,77,5.67,-4,5.89,5,6.42,8,6.83,20,7.24,17,7.63,0);
  piste('r',.24,1,.47,.78,.75,.84,1.32,.95,1.96,.89,3.8,.86,4.43,.9,4.84,1.13,5.24,1.14,5.53,.81,5.73,.54,6.39,.79,7,.78,7.48,1.06,7.95,1);
  q.l=1-.18*g(5.83,5.96,6.38,6.88);
  q.arc=14*g(5.77,5.94,6.32,6.82);
  for(let j=0;j<4;j++){
   let k=contacts[j],w=1-j*.19;
   q.b-=28*w*g(k-.075,k+.026,k+.044,k+.16);
   q.r-=.069*w*g(k-.071,k+.03,k+.044,k+.17)
  }
  // Le verrou encaisse le dernier choc, le verre est déjà à couvert.
  if(t>=5.813){
   let dt=t-5.813;
   q.m-=14*sin(dt*38)*Math.exp(-dt*12)*(1-sm(.27,.42,dt))
  }
  clin(5.73,.087,.481,.324);clin(6.47,.076,.038,.23);clin(7.64,.09,.035,.18);
 }else{
  // Acquisition puis hésitation. La lumière culmine AVANT le relâchement.
  piste('x',.36,0,.528,104,.64,98,1.01,97,1.18,81,1.42,65,1.93,32,2.12,34,2.36,-3,2.49,0,4.12,0,4.23,-13,4.54,-13,4.69,7,4.97,7,5.17,0,
    5.88,0,6.19,20,6.4,17,6.96,17,7.28,0,9.4,0);
  piste('y',.34,0,.53,-21,.76,-15,1.2,-17,2.15,-4,2.44,0,4.11,0,4.27,-26,4.55,-24,4.73,13,5.16,-5,5.71,-6,6.22,-15,6.91,-13,7.24,0,7.53,43,7.68,45,8.14,-8,8.49,0);
  piste('a',.37,124,.55,159,.89,105,1.32,89,2.34,85,3.82,56,4.12,55,4.31,118,4.55,116,4.8,98,5.245,167,5.61,156,5.99,155,6.45,115,6.96,89,7.27,97,7.52,45,7.83,63,8.19,116,8.42,126,9.24,237);
  piste('b',.4,124,.57,141,1.2,87,2.33,64,3.97,29,4.11,29,4.34,95,4.71,96,5.23,145,5.69,146,6.05,142,6.67,68,7.03,46,7.29,62,7.52,20,7.72,20,8.26,102,8.48,117,9.19,237);
  piste('m',.94,0,1.85,7,3.45,-1,4.1,0,4.3,-13,4.85,6,5.24,0,6.1,0,6.92,-26,7.31,-14,7.65,27,8.17,-9,8.51,0);
  piste('t',.48,0,.93,-6.2,1.33,-6.5,2.51,0,4.12,0,4.43,-5,4.74,-6,5.43,-11,5.86,-11,6.61,6,6.94,5,7.42,0);
  piste('v',.66,0,1.18,.45,2.25,.82,2.58,.96,3.86,.54,4.14,.54,4.43,0,4.84,.15,5.16,0);
  piste('r',.37,1,.52,.76,1.29,.89,2.1,.9,2.38,.72,3.98,.52,4.125,.52,4.34,.83,4.61,.78,4.84,.86,5.32,1.23,5.73,1.21,6.34,1.055,6.91,1.13,7.95,.97,8.35,1);
  piste('h',1.2,0,2.38,.24,2.72,.22,3.63,.79,4.04,1,4.13,.99,4.24,.49,4.66,.32,5.19,0);
  piste('l',4.28,1,4.78,.74,5.2,.97,5.6,1,6.53,.91,7.56,.79,8.43,1);
  piste('k',8.47,1,9.24,0);
  q.arc=64*g(6.02,6.98,7.73,8.35);
  q.p=.57*g(.65,1.27,2.15,2.73)+.76*g(2.71,3.57,3.82,4.14);
  q.s=.24+.69*sm(.71,2.43,t)+1.86*sm(2.57,4.05,t);
  clin(4.895,.069,.046,.19);clin(7.26,.231,.303,.39)
 }
 return q
}
function poseJeu(i,t){
 const q=geste(i,t);
 // Support inertiel. L'optique centrale prend de l'avance sur le cône ajouré.
 const retard=geste(i,t-.043),ancien=geste(i,t-.092);
 q.dx=.82*(.46*q.x+.4*retard.x+.14*ancien.x);
 q.dy=.82*(.46*q.y+.4*retard.y+.14*ancien.y);
 // La monture limite la course indépendante du verre.
 q.dx=q.x-Math.max(-24,Math.min(24,q.x-q.dx));
 q.dy=q.y-Math.max(-23,Math.min(23,q.y-q.dy));
 return q
}

// Douze petites scènes. Les temps viennent de la prise de mouvement de chaque volet.
function suite(i,t,q,P,clin,g){
 const pic=(instant,avant,apres)=>g(instant-avant,instant,instant,instant+apres);
 const ressort=(instant,frequence,amortissement)=>{const dt=t-instant;return dt<0?0:sin(tau*dt*frequence)*Math.exp(-dt*amortissement)*(1-sm(.64,1.1,dt))};
 switch(i){
 case 3:{
  // La monture reçoit deux impulsions puis une longue. Le regard vérifie les côtés.
  const appel=g(.39,.45,.54,.68)+g(.84,.90,.99,1.13)+g(1.29,1.36,1.81,1.96);
  const echo=g(4.21,4.31,4.38,4.59)+g(4.66,4.76,4.83,5.04)+g(5.11,5.21,5.66,5.91);
  P('k',1.74,0,2.35,1);
  P('a',1.69,237,2.08,46,2.28,55,2.8,45,3.22,31,3.54,42,3.89,98,4.21,97,5.95,102,6.57,71,6.99,175,7.58,124);
  P('b',1.83,237,2.19,64,3.1,50,3.8,86,4.21,91,5.93,91,6.39,69,6.92,146,7.55,124);
  P('x',1.91,0,2.09,-83,2.21,-77,2.74,-77,2.95,89,3.04,82,3.45,82,3.61,-3,3.75,0,6.13,0,6.28,-13,6.59,-12,6.86,0);
  P('y',1.5,0,1.86,-18,2.14,-9,2.74,-10,3.08,9,3.45,9,3.67,0,5.97,0,6.47,-7,6.98,17,7.35,-4,7.62,0);
  P('t',1.84,0,2.3,8,2.72,8,3.22,-9,3.39,-9,3.85,0,6,0,6.42,9,6.79,0);
  P('r',1.74,1,2.11,.71,3.45,.79,3.78,.99,5.94,1,6.49,.76,6.98,1.16,7.54,1);
  q.h=.24*appel+.13*echo;q.p=.85*appel+.64*echo+.52*g(6.7,6.87,7.1,7.49);
  q.s=t<3?0:t<6?.5:.5+sm(6.61,7.49,t);
  q.r+=.084*appel;q.m=-7*echo;
  for(let u of [4.21,4.66,5.11])clin(u,.10,u>5?.45:.07,u>5?.25:.21);
  break}
 case 4:{
  // Le câble se tend, la cabine s'arrête puis repart. Le regard précède l'arrêt attendu.
  P('x',.26,0,.45,50,.57,45,3.66,45,3.84,31,4.02,35,4.51,35,4.69,46,5.91,44,6.13,12,6.66,12,6.83,-6,7.17,0);
  P('y',.23,0,.51,105,.61,98,.93,98,1.35,42,1.43,46,1.72,46,2.15,-15,2.22,-11,2.53,-11,2.96,-71,3.04,-67,3.31,-67,3.73,-126,3.97,-121,4.31,-120,4.48,-60,4.72,-65,4.96,-65,5.53,126,5.68,116,6.05,117,6.22,77,6.56,78,6.85,-10,7.15,0);
  P('m',.3,0,.7,78,1.13,77,1.48,37,1.84,37,2.34,-7,2.66,-8,3.15,-48,3.4,-48,3.9,-85,4.31,-85,4.69,-56,5.06,-54,5.72,89,6.08,90,6.56,57,7.17,0);
  P('a',.22,124,.56,93,2.33,72,3.22,76,3.63,112,4.16,86,4.53,39,4.89,38,5.24,140,5.8,98,6.19,48,6.59,45,7.21,124);
  P('b',.2,124,.71,76,2.59,76,3.09,69,3.87,48,4.67,55,5.04,81,5.39,169,5.76,76,6.34,51,6.63,49,7.24,124);
  P('t',.28,0,.8,6,2.54,0,3.65,-5,4.29,-6,4.65,10,4.96,10,5.59,0,6.16,-13,6.54,-13,7.17,0);
  P('r',.28,1,.65,.85,2.4,.92,3.58,.84,3.99,.89,4.51,.75,4.96,.76,5.28,.54,5.57,.6,6.4,.91,7.07,1);
  for(let t0 of [1.38,2.19,3.01]){q.b-=14*pic(t0,.045,.17);q.m+=5*ressort(t0,5,11)}
  q.m+=13*ressort(5.60,4,8);clin(6.69,.09,.04,.19);
  break}
 case 5:{
  // Le concours de regard. Tentatives de fermeture aussitôt rattrapées.
  P('x',.39,0,.53,-13,.69,-10,1.02,-11,1.17,0,4.82,0,5.05,5,5.63,5,5.8,-3,6.39,0,6.82,0,7.06,93,7.29,86,7.56,86,7.82,-4,8.12,0);
  P('y',.36,0,.65,7,1.11,0,4.35,0,4.93,-6,5.46,3,5.73,10,6.16,5,6.66,6,7.17,48,7.5,50,7.95,0);
  P('a',.27,124,.79,88,1.12,89,1.39,174,1.72,162,3.47,155,4.14,169,4.57,156,5.13,176,5.6,138,6.37,116,6.69,102,7.14,34,7.52,43,8.17,124);
  P('b',.4,124,.87,88,1.07,85,1.44,150,2.83,144,3.44,130,4.25,156,4.93,135,5.57,98,6.41,77,6.89,80,7.23,62,7.56,64,8.17,124);
  P('v',.36,0,.81,.88,1.02,.82,1.33,0,4,0,4.48,.51,5.02,.15,5.64,.67,5.9,0);
  P('r',.3,1,.78,.74,1.09,.77,1.39,.6,2.45,.66,4.42,.57,5.14,.69,5.66,.85,6.42,1.05,7.24,.82,7.63,.87,8.08,1);
  q.h=.14*g(1,1.59,4.4,5.65);q.t=13*g(6.78,7.21,7.49,8.13);q.m=17*g(6.72,7.16,7.6,8.15);
  for(const [u,f] of [[2.41,.13],[3.44,.26],[3.74,.19],[4.77,.38],[5.34,.42]])q.a-=155*f*pic(u,.073,.11);
  q.b+=g(2.2,4.57,5.53,5.73)*(4*sin(61*t)+5*sin(89*t));
  q.a+=8*g(4.53,5.27,5.63,5.71)*sin(76*t);
  clin(5.69,.087,.32,.12);clin(6.232,.074,.04,.126);clin(6.504,.077,.03,.15);clin(7.56,.12,.034,.21);
  break}
 case 6:{
  // Balancier de plus en plus rapide, puis deux oscillations résiduelles.
  const u=t-.7,phase=.545*u+.047*u*u;
  const z=g(.25,.75,4.69,6.73),l=sin(tau*phase),x=-119*cos(tau*phase);
  const stop=sm(4.69,6.68,t),reste=1-stop;
  q.x=x*z-9*pic(6.81,.17,.21);
  q.y=(15-71*(x/119)**2)*z+45*g(4.4,5.2,6.02,6.68);
  q.t=9*z*cos(tau*(phase-.08));q.m=-13*z+39*g(3.68,5.26,5.98,6.77);
  q.a=124-41*g(.28,.73,1.09,1.78)-91*g(1.61,4.71,5.96,6.78)+24*pic(6.76,.36,.38);
  q.b=124-59*g(.4,1.23,5.8,6.87)+12*pic(6.76,.35,.43);
  q.r=1-.22*g(.26,.75,1.21,1.94)+.14*g(1.54,4.52,5.88,6.38)-.29*pic(6.61,.34,.49);
  q.l=1-.36*g(1.83,5.11,5.92,6.64);
  q.p=.29*g(.33,1.03,4.39,4.76);q.s=.5+.21*cos(tau*(phase+.087));
  // Au réveil, elle cherche encore l'objet du mauvais côté.
  q.x+=94*g(6.82,6.994,7.27,7.53)-9*pic(7.57,.067,.14);
  q.t-=10*g(6.86,7.16,7.31,7.72);
  clin(5.89,.21,.22,.19);clin(7.36,.07,.051,.16);
  break}
 case 7:{
  // Un seul rail est coincé. Le volet inférieur finit par pousser celui du haut.
  P('x',.23,0,.54,36,.75,36,1.19,29,1.72,29,1.91,-62,2.06,-57,2.45,-56,2.64,83,2.76,74,3.27,74,3.46,111,3.9,109,4.32,53,4.49,55,4.78,-16,5.14,-16,5.44,12,5.63,-2,5.85,0,6.4,0,6.56,-51,6.84,-48,7.09,0);
  P('y',.33,0,.6,8,.89,9,1.11,11,1.47,22,1.91,9,2.34,5,2.8,17,3.42,-5,3.97,-3,4.55,47,5.2,17,5.58,-6,5.94,-26,6.14,-25,6.61,-72,6.91,-65,7.27,0);
  P('a',.75,124,.875,6,.935,6,1.01,32,1.7,32,1.79,23,1.88,32,2.15,32,2.26,24,2.37,32,3.87,32,4.24,29,4.78,27,5.08,9,5.39,6,5.565,185,5.74,169,6.28,166,6.69,131,7.19,118,7.62,124);
  P('b',.75,124,.875,6,.935,6,1.135,133,1.25,125,1.52,119,1.76,68,1.91,94,2.22,72,2.45,105,2.97,95,3.53,53,3.9,58,4.39,156,4.76,87,5.11,9,5.43,5,5.72,153,6.23,147,6.7,75,7.12,119,7.4,124);
  P('t',1.45,0,1.92,8,2.36,8,2.98,-5,3.45,-9,3.92,-8,4.34,7,4.84,0,5.37,0,5.51,-4,5.68,3,6.02,0,6.56,6,6.97,4,7.29,0);
  P('m',1.1,0,1.57,6,3.97,6,4.48,28,5.21,4,5.42,2,5.65,-13,5.97,0,6.55,-41,6.86,-40,7.27,0);
  q.a+=10*ressort(1.01,7.1,10)+8*ressort(2.37,8,9)+25*ressort(5.57,4.8,8);
  q.v=.22*g(2.91,3.44,3.95,4.31);q.h=.28*g(4.65,5.29,5.44,5.56);
  P('r',.7,1,1.26,.75,3.32,.64,4.42,1.06,5.5,.61,6.24,.68,6.75,.83,7.23,1);
  clin(7.31,.14,.063,.285);
  break}
 case 8:{
  // Une première secousse retenue, un accès irrégulier puis le rire de trop.
  P('x',.2,0,.37,-100,.48,-94,1.14,-92,1.31,-46,1.7,-50,2.26,-50,2.42,23,2.59,19,3.24,17,3.39,-81,3.66,-75,4.27,-25,4.71,-20,5.58,11,5.93,11,6.11,84,6.56,80,6.76,5,7.43,4,7.95,0);
  P('t',.33,0,.98,10,1.37,12,1.87,4,2.37,0,2.86,-7,3.22,-7,3.78,10,4.5,3,5.74,-7,6.1,-11,6.39,-10,6.8,0);
  const rire=g(.75,1.48,1.58,2.18)*.51+g(2.3,2.68,2.71,3.13)*.45+g(3.32,4.11,5.52,6.046)+g(6.91,7.13,7.22,7.59)*.63;
  let e=0;
  for(const [instant,force] of [[1.39,.48],[2.56,.35],[3.86,.6],[4.22,.98],[4.59,1],[4.94,.82],[5.29,.7],[5.59,.42],[7.17,.84]]){
   e+=force*pic(instant,.119,.192)
  }
  q.y=-12*rire-19*e+22*g(1.91,2.23,2.34,2.58);
  q.m=-29*rire-23*e+15*g(1.89,2.25,2.34,2.63);
  q.arc=68*rire+29*e;
  q.a=124-68*rire-25*e;q.b=124-100*rire-19*e;
  q.t+=4.2*rire*sin(17*t);
  q.r=1+.106*rire-.15*e-.19*g(5.9,6.13,6.42,6.71);
  q.v=.58*g(1.88,2.11,2.31,2.53)+.36*g(6.26,6.7,6.94,7.08);
  clin(4.12,.096,.033,.16,.93);clin(4.49,.098,.029,.19);clin(4.83,.095,.04,.16,.79);
  clin(6.02,.065,.025,.149);clin(7.09,.084,.05,.14,.91);
  break}
 case 9:{
  // Duel de part et d'autre du cadre. La dernière passe manque.
  const passes=[.32,1.33,2.19,2.94,3.54,4.05,4.49,4.86,5.17];
  let x=0,y=0,c=0,torsion=0;
  for(let n=0;n<passes.length;n++){
   const d=passes[n],sens=n%2===0?-1:1;
   const largeur=n<3?.226:n<5?.196:.176;
   const j=sm(d,d+largeur,t);
   x=lerp(x,sens*(n<4?117:99),j);
   y=lerp(y,n===8?-21:n%3===2?18:-6,j);
   c+=pic(d+largeur*.56,largeur*.48,largeur*.63);
   torsion=lerp(torsion,-sens*8,sm(d+.11,d+largeur+.26,t));
   x+=sens*6*pic(d+largeur,.065,.139);
  }
  let step=sm(5.88,6.09,t);
  q.x=lerp(x,101,step)-101*sm(6.62,6.93,t);
  q.y=y*(1-step)+45*g(5.87,6.2,6.56,6.94)-19*c;
  q.t=torsion*(1-step)-14*g(5.89,6.26,6.59,7.05);
  q.m=23*g(5.88,6.22,6.57,6.99);
  const effort=g(.3,3.46,5.06,5.31),regarde=g(5.33,5.52,5.88,6.06),depit=g(5.92,6.21,6.54,6.96);
  q.v=.53*effort;q.r=1-.21*effort-.29*regarde-.17*depit;
  q.a=124-39*effort+41*regarde-87*depit;q.b=124-51*effort+29*regarde-57*depit;
  q.p=.37*effort;q.s=.25*q.x/120;
  clin(1.32,.067,.026,.133);clin(6.57,.101,.059,.181);
  break}
 case 10:{
  // Cadrage horizontal, mise au point, pose. Un sujet sort du cadre à la fermeture.
  P('x',.25,0,.48,-97,.77,-84,1.12,101,1.31,95,1.67,6,1.9,6,2.23,-10,2.45,-10,2.63,0,3.08,0,3.25,118,3.41,113,4.05,112,4.3,74,4.66,76,4.84,119,4.98,111,5.38,5,5.58,0,6.16,0,6.27,-12,6.49,0);
  P('y',.3,0,.69,-16,1.16,-19,1.66,11,2.19,-14,2.69,0,3.18,0,3.55,21,3.92,19,4.27,-17,4.5,-16,4.96,4,5.58,0,6.67,0,6.94,18,7.25,0);
  P('t',.33,0,.73,8,1.17,-5,1.46,-5,1.86,0,3.15,0,3.62,-15,3.91,-15,4.34,7,4.53,7,4.99,-6,5.39,0);
  P('r',.35,1,1.32,.77,1.65,1.24,1.94,.7,2.19,1.11,2.44,.95,2.62,1,3.02,1,3.32,.62,3.97,.64,4.34,.95,4.91,.73,5.18,1.16,5.43,.89,5.66,1,6.48,1,6.88,1.065,7.39,1);
  let a=g(.27,.62,2.93,3.23),v=g(3.23,3.46,3.99,4.19),f=g(4.01,4.34,4.94,5.29),b=g(5.09,5.51,6.26,6.54);
  q.a=124-48*a+57*v-53*f-46*b;q.b=124-53*a+33*v-46*f-53*b-33*pic(6.96,.32,.35);
  q.v=.71*f;q.h=.49*g(2.72,2.945,2.994,3.09)+.61*g(5.56,5.84,5.922,6.04)+.38*g(6.08,6.2,6.257,6.37);
  q.p=.57*g(1.39,1.79,2.48,2.76)+.62*g(4.91,5.12,5.54,5.84);
  q.s=sm(1.39,2.63,t)-sm(4.87,5.73,t);
  q.arc=39*pic(6.98,.382,.387);
  clin(2.96,.074,.065,.116);clin(5.89,.064,.052,.11);clin(6.21,.072,.056,.13);
  break}
 case 11:{
  // Une main s'approche. Retrait instinctif, contact, puis l'œil recherche la caresse.
  P('x',.22,0,.41,-86,.55,-80,.87,-80,1.11,-28,1.31,38,1.49,32,1.76,32,2.15,-11,2.63,-79,3.08,-117,3.44,-109,3.87,-92,4.43,-39,4.83,-11,5.28,-15,5.73,-82,6.01,-108,6.44,-112,6.66,-120,7.32,-33,7.64,5,8.1,0);
  P('y',.23,0,.44,-67,.63,-59,1.11,-9,1.39,37,1.87,36,2.57,6,3.1,-33,3.69,-28,4.41,21,4.82,15,5.23,8,5.93,-16,6.42,-21,6.72,-31,7.44,-13,7.83,9,8.16,0);
  P('a',.35,124,.76,77,1.16,86,1.39,44,1.78,38,2.22,82,2.78,78,3.43,66,4.62,54,5.12,68,5.6,136,6.06,98,6.47,78,6.87,104,7.91,124);
  P('b',.51,124,1.11,81,1.32,61,1.94,60,2.27,88,2.94,48,4.63,32,5.03,46,5.53,90,6.13,72,6.94,65,8.15,124);
  P('m',.25,0,.55,-43,1.5,22,1.94,22,2.95,-17,3.55,-42,4.6,3,5.03,0,6.36,-10,7.16,-23,8.12,0);
  P('t',.37,0,1.02,13,1.51,16,1.99,11,2.67,-5,3.3,-15,3.97,-12,4.8,6,5.38,7,5.96,3,6.71,-8,7.57,-4,8.2,0);
  P('r',.41,1,.93,.78,1.31,.64,1.86,.73,2.87,1.27,3.51,1.36,4.8,1.28,5.46,.91,6.24,1.2,6.87,1.24,8.26,1);
  q.v=.57*g(.45,.98,1.18,1.48);q.arc=58*g(2.43,3.41,4.73,5.57)+44*g(6.25,6.95,7.37,8.21);
  q.l=1-.18*g(3.2,3.82,4.43,5.28);
  clin(1.26,.145,.18,.38,.84);clin(3.25,.42,.30,.74,.97);clin(6.68,.34,.16,.62);
  break}
 case 12:{
  // Trois endormissements en escalier. À la deuxième alerte la tourelle surjoue la discipline.
  P('x',.36,0,.86,67,1.41,64,1.93,44,2.08,29,2.26,35,2.66,35,3.76,19,4.25,11,4.51,9,4.65,-106,4.77,-96,5.05,-95,5.19,5,5.26,0,6.51,0,6.63,-21,7.06,-20,7.23,0,8.65,0);
  P('y',.43,0,1.01,19,1.66,28,1.97,63,2.14,-16,2.3,6,2.74,15,3.51,46,3.97,79,4.44,86,4.66,-68,4.82,-46,5.07,-39,5.25,0,6.93,0,7.79,63,7.99,-13,8.27,0);
  P('a',.31,124,.95,35,1.49,26,1.91,9,2.17,127,2.48,77,2.91,48,3.52,19,3.98,0,4.55,0,4.73,174,4.96,128,5.16,166,5.43,155,6.57,155,6.92,112,7.39,57,7.76,9,8.05,155,8.38,124);
  P('b',.56,124,1.12,78,1.52,55,1.95,5,2.2,110,2.59,88,3.57,42,3.98,0,4.55,0,4.75,153,4.98,105,5.2,150,6.57,150,7.1,82,7.73,10,8.03,138,8.36,124);
  P('t',.3,0,1.22,8,1.96,16,2.22,-5,2.58,5,3.44,11,4.32,17,4.51,17,4.76,-7,5,3,5.18,0,6.89,0,7.74,11,8.08,-2,8.31,0);
  P('m',.48,0,1.48,13,1.98,51,2.16,-8,2.53,9,3.61,36,4.26,65,4.47,64,4.72,-22,5.24,0,6.83,0,7.73,46,8.07,-4,8.35,0);
  P('r',.3,1,1.77,1.16,2.14,.81,2.64,.99,3.86,1.17,4.53,1,4.72,.56,5.31,.74,6.6,.73,7.03,.92,7.78,1.13,8.12,.81,8.59,1);
  q.l=1-.18*g(.64,1.79,1.94,2.13)-.33*g(2.45,3.98,4.52,4.72);
  q.m+=4*g(3.76,3.99,4.41,4.56)*sin((t-4)*tau*1.21);
  q.p=.47*g(4.63,4.85,5.37,5.72);q.s=sm(4.66,5.4,t);
  q.h=.15*g(4.68,5.14,5.37,5.61);
  break}
 case 13:{
  // Une pulsation passe de la couronne à l'axe, puis à toute la monture.
  const rythme=.495,u=(t-.28)/rythme;
  let force=0,contre=0;
  for(let j=0;j<11;j++){
   const d=.28+j*rythme;
   force+=pic(d,.115,.195)*(j===10?.81:1);
   if(j>2&&j<10)contre+=pic(d+.303,.067,.11);
  }
  const souple=g(.73,2.47,4.71,5.36);
  q.p=.61*force;q.s=.75+.5*sm(.55,1.6,t)+u*.048;
  q.h=.205*force+.15*contre;
  q.x=-89*sin(pi*(u+.22))*souple-111*g(5.01,5.14,5.93,6.17)+48*g(6.23,6.39,6.71,6.94);
  q.y=(39*force-14*contre-16)*souple-25*g(5.16,5.35,5.92,6.28)+13*pic(6.73,.16,.19);
  q.t=(14*sin(pi*(u-.04)))*souple+11*g(5.29,5.55,5.94,6.18)-6*g(6.32,6.49,6.8,7.07);
  q.r=1+.103*force-.14*contre-.33*g(5.04,5.21,5.97,6.59);
  q.m=(23*force-18*contre)*souple;
  q.a=124-71*force*g(.65,1.4,5.32,5.58)+27*g(5.38,5.57,5.89,6.08)-62*g(6.23,6.38,6.8,7.12);
  q.b=124-65*contre-21*souple-43*g(6.27,6.48,6.7,7.14);
  q.arc=46*souple*force;
  clin(2.668,.077,.063,.187,.91);clin(4.144,.078,.027,.149,.81);clin(6.06,.081,.04,.142);
  break}
 case 14:{
  // Le premier adieu s'interrompt. La monture se met en veille avant le verre.
  P('x',.39,0,1.26,45,2.19,97,2.65,118,2.84,113,3.36,112,3.92,79,4.65,52,5.08,46,5.33,118,5.48,108,5.98,104,6.56,94,6.94,104,7.31,112,7.62,99,8.37,31,8.82,5,9.43,0);
  P('y',.33,0,1.18,-19,2.57,-36,3.34,-37,3.86,14,4.67,47,5.13,52,5.34,-57,5.55,-42,6.05,-39,6.48,-22,6.83,-35,7.39,-38,7.65,-27,8.28,41,8.74,33,9.29,0);
  P('a',.56,124,1.47,87,2.35,68,3.31,69,4.07,33,4.85,8,5.08,7,5.36,177,5.57,149,6.01,104,6.4,78,6.92,90,7.55,72,8.36,0,8.71,0,9.71,237);
  P('b',.42,124,1.22,82,2.61,64,3.25,63,4.03,86,4.89,19,5.1,12,5.35,112,5.69,88,6.13,52,6.51,41,7.07,65,7.69,74,8.36,0,8.71,0,9.69,237);
  P('m',.37,0,2.62,-25,3.36,-22,4.9,37,5.11,38,5.42,-29,6.05,-31,6.45,-12,6.84,-27,7.47,-24,8.33,24,8.94,0);
  P('t',.27,0,2.41,-8,3.31,-7,4.65,11,5.1,11,5.43,-9,5.73,-5,6.25,6,6.87,4,7.38,-7,8.4,0);
  P('r',.35,1,1.53,1.09,3.34,.78,4.64,.81,5.12,.79,5.39,.65,5.92,1.16,6.39,1.23,7.44,.87,8.31,.96,9.24,1);
  P('l',3.38,1,4.78,.48,5.09,.45,5.41,1,6.92,1,8.23,.65,8.79,.59,9.52,1);
  q.arc=41*g(.49,1.07,1.39,2.08)+61*g(5.43,6.21,6.62,7.29);
  q.k=1-sm(8.53,9.63,t);
  q.p=.39*g(8.78,9.01,9.29,9.77);q.s=.25+.75*sm(8.71,9.68,t);
  clin(1.02,.152,.11,.31,.79);clin(6.211,.169,.127,.306,.96);
  break}
 }
}

// L'axe des volets est indépendant du cône. Les deux pièces se rejoignent sans traverser le vitrage.
function arete(q,x,haut){
 const u=x/213,f=u*u;
 const joint=q.m+x*Math.tan(q.t*pi/180)+q.arc*f;
 if(haut)return joint-q.a+min(29,q.a*.22)*f+q.v*(54-107*(sqrt(f+.009)-.095));
 return joint+q.b-min(29,q.b*.22)*f;
}
function volets(o,q){
 const col=cfg.lid;
 function trace(s){
  let y=x=>num(arete(q,x,s));
  let a='M-217 '+y(-217);
  for(let x=-210;x<=220;x+=5)a+=' L'+x+' '+y(x);
  return a
 }
 const haut=trace(true),bas=trace(false);
 const porcelaine=o.rad(-79,-155,375,[[0,mix(col,'#ffffff',.7)],[.25,mix(col,'#fffefb',.50)],[.53,mix(col,'#252629',.035)],[.83,mix(col,'#34383e',.17)],[.98,mix(col,'#2f3b49',.51)],[1,mix(col,'#2f3947',.67)]]);
 const contour=sm(0,35,q.a+q.b);
 for(const s of [haut,bas]){
  line(o,s,'#000000',39,.30*contour);line(o,s,'#040408',29,.6*contour);line(o,s,'#101215',19,.96);
 }
 const dessus=haut+'V-400H-217Z', dessous=bas+'V400H-217Z';
 o.path(dessus,porcelaine,'volet-haut');o.path(dessous,porcelaine,'volet-bas');
 function lum(s,forme,d){
  o.begin('surface-'+d);o.cut(forme,'surface-utile-'+d);
  const r=abs(arete(q,q.x,d<0)-q.y);
  const u=(.13+.33*q.h)*(1-sm(20,139,r))*contour*q.l;
  if(u>.001)fog(o,154,q.x,q.y,'#fb3b1a',u);
  const fonce=mix(col,'#202d39',.47);
  if(d<0)for(let i=-1;i<2;i++)line(o,'M'+(i*10-4)+' -169 l7 -14',fonce,3,sm(-165,-137,arete(q,0,true)));
  else{
   const alpha=sm(166,139,arete(q,0,false));
   line(o,'M-61 178H61',fonce,1.45,alpha);
   line(o,'M-12 178H12','#303a3f',6,alpha)
  }
  o.uncut();o.end();
 }
 lum(haut,dessus,-1);lum(bas,dessous,1);
 line(o,haut,mix(col,'#202d39',.32),4);line(o,bas,mix(col,'#ffffff',.68),4);
 line(o,haut,'#33353b',1.4);
 const l=o.lin(q.x-168,0,q.x+168,0,[[0,cfg.led,0],[.5,cfg.led,(.12+.49*q.h)*contour],[1,cfg.led,0]]);
 for(let s of [haut,bas])line(o,s,l,7);
}
function jouerJeu(o,q){
 bezel(o);
 o.begin('mecanisme');o.cut(disque(213),'zone-utile');
 const p={...zero,alive:q.k,wide:q.r,beam:q.p,spin:q.s,light:q.l,anger:q.v*.55,charge:q.h*.75,flare:q.h*.26};
 // Diamètre, angle, pointe et 30 fentes viennent du fichier A+B.
 o.begin('iris',q.dx,q.dy,1-.055*(q.dx/100)**2,1-.045*(q.dy/90)**2);rayons(o,p);o.end();
 o.begin('axe-verre',q.x,q.y);lens(o,p);o.end();
 if(q.h>.25){
  // La lumière rase reste derrière les volets et se résorbe sans détonation.
  const f=sm(.25,1,q.h),w=25+170*f;
  o.begin('reflet-charge',q.x,q.y,1,1,q.t);
  const reflet=o.lin(-w,0,w,0,[[0,'#ff4220',0],[.38,'#ff4620',f*.78],[.5,'#fffce7',f],[.62,'#ff4620',f*.78],[1,'#ff4220',0]]);
  for(let j=0;j<3;j++){
   const u=(j+1)*3.5*f;
   o.path('M-'+w+' 0L0 -'+u+'L'+w+' 0L0 '+u+'Z',reflet,'',j===0?.93:.31)
  }
  o.end();
 }
 if(q.a<226||q.b<226)volets(o,q);
 o.uncut();o.end()
}

// Particules, diaphragme et flash. Géométrie commune au lecteur historique.
const additionSVG='style="mix-blend-mode:screen;mix-blend-mode:plus-lighter"';
function haloSVG(o,r,col,a){
 if(a<=.0001)return;
 o.begin('',0,0,1,1,0,sat(a),additionSVG);
 o.path(disque(r),o.rad(0,0,r,[[0,col],[.44,col,.4],[1,col,0]]));o.end();
}
function etincellesSVG(o,t){
 if(t<=0||t>1.99)return;
 o.begin("eclats");
 const tr=(x,y,s,ang,w,h)=>num(x*w*cos(ang)-y*h*sin(ang)+s.x)+' '+num(x*w*sin(ang)+y*h*cos(ang)+s.y);
 for(let q of dust){
  let dt=t-q.delay;
  if(dt<0||dt>q.life)continue;
  const v=dt*1.29/(1+.74*dt),persp=1/(1-q.z*dt);
  const x=(q.x+q.vx*v)*persp,y=(q.y+q.vy*v+62*dt*dt)*persp;
  if(x*x+y*y>63800)continue;
  const alpha=(1-sm(q.life*.33,q.life,dt))*(.83+.17*sin(dt*22+q.phase));
  const r=q.size*persp*(1-.58*dt/q.life);
  const col=q.k===1?cfg.led:q.k===0?cfg.ring[q.led]:mix(cfg.face,'#cde4f7',q.shade*.7);
  const h=r+q.v*.063*(1-sm(.06,.55,dt));
  const u=(a,b)=>tr(a,b,{x,y},q.b,1,1);
  const w=(a,b)=>tr(a,b,{x,y},q.b+q.phase+q.spin*dt,r*(.24+.76*abs(cos(q.spin*dt))),r);
  const fragment='M'+w(-.9,-.7)+'L'+w(.88,-1.45)+'L'+w(.53,.58)+'L'+w(-.22,1.28)+'Z';
  function ecrire(d,c,f,add){
   if(f>.001)o.txt+='<path d="'+d+'" fill="'+c+'" opacity="'+num(f)+'" '+(add?additionSVG:'')+'/>\n'
  }
  ecrire('M'+u(-.62*r,-r)+'L'+u(.62*r,-r)+'L'+u(0,h)+'Z',col,.44*alpha,true);
  ecrire(fragment,col,alpha,q.k!==2);
  if(q.shade>.57)ecrire(fragment,'#fffdec',alpha*(q.shade-.49)*1.6,q.k!==2);
 }
 o.end();
}
function transfoSVG(o,seq){
 const {key,t,p,age}=seq;
 const reverse=key==='retour';
 const rotor=sleep();
 rotor.spin=reverse?-.56*age:1.28*t+.35*t*t;
 rotor.beam=reverse?sm(-.5,0,age):1;
 rotor.charge=gate(age,-.495,-.03,.07,.52);
 if(age>=1.04){compose(o,p);etincellesSVG(o,age);return}
 bezel(o);o.begin('transformation');o.cut(disque(213),'zone-utile');
 if(age<.69){
   o.cut(disque(208),'bord-masque');
   if(age>0){
    let fissure=disque(420);
    for(let i=0;i<180;i++){
     const a=i*tau/180;
     const d=max(0,age*414+9*sin(13*a)+12*cos(31*a)+7*sin(59*a));
     fissure+=(i?'L':'M')+num(sin(a)*d)+' '+num(-cos(a)*d);
    }
    o.cut(fissure+'Z','fissure');
   }
   rayons(o,rotor);if(age>0)o.uncut();o.uncut();
 }
 const eye={...p};shutters(eye,age);
 if(age>.72){o.begin('reprise',0,0,1,1,0,sm(.72,1.04,age));rayons(o,eye);o.end()}
 rotor.wide=1+0.15*rotor.charge;
 lens(o,fade(rotor,shut(),sm(.26,.92,age)));
 haloSVG(o,195,'#ffb987',rotor.charge*.32);
 if(age>.35){o.begin('volets',0,0,1,1,0,sm(.35,.48,age));ceramic(o,eye);o.end()}
 o.uncut();o.end();etincellesSVG(o,age);
 haloSVG(o,153,cfg.led,.39*gate(age,0,.09,.13,.48))
}
function tirSVG(o,t){
 if(t<.15||t>1.42)return;
 const k=gate(t,.215,.795,.84,1.16),p=gate(t,.80,.863,.885,1.09);
 haloSVG(o,90+54*k,cfg.feu,k*.93);haloSVG(o,44+234*p,'#fffad7',p*.88);
 const w=num(225*k),h=num(2+9*p);
 o.begin('impulsion',0,0,1,1,0,1,additionSVG);
 o.path('M-'+w+' 0L0 -'+h+'L'+w+' 0L0 '+h+'Z',mix(cfg.feu,'#ffebb4',.52),'',k*.89);
 if(t>.827)line(o,disque((t-.827)*644),mix(cfg.feu,'#ffffff',.32),6,1-sm(.9,1.28,t));
 o.end();
}
const plansSVG=[null,...oldNames.concat(newNames).map(k=>({key:k,name:titles[k],d:durations[k],pic:pics[k]}))];
for(let [name,ids,pic] of [['Éveil curieux',[2,3,4,11,12,13],7.6],['Alerte',[2,3,4,5,6,7,8,13],13.74]]){
 plansSVG.push({name,ids,pic,d:round(1000*ids.reduce((r,k)=>r+plansSVG[k].d,0))/1000})
}
for(const [i,e] of scenesJeu.entries())plansSVG.push({i,name:e.nom,d:e.t,pic:e.affiche});
function frameSVG(id,t){
 const o=new Plume(null);let plan=plansSVG[id];
 if(plan.ids)for(const n of plan.ids){plan=plansSVG[n];if(t<plan.d)break;t-=plan.d}
 o.begin('oeil');o.cut(disque(233),'contour');
 if(plan.i!==undefined)jouerJeu(o,poseJeu(plan.i,t));
 else if(newNames.includes(plan.key))compose(o,bonusPose(plan.key,t));
 else {
  const seq=sequence(plan.key,t);
  if(seq.age!==null)transfoSVG(o,seq);
  else {compose(o,seq.p);if(plan.key==='tir')tirSVG(o,seq.t)}
 }
 o.uncut();o.end();return o;
}
function poseSVG(id,t){
 return frameSVG(id,t).svg(plansSVG[id].name,'Œil de tourelle · '+num(t)+' s · tracés et dégradés vectoriels')
}
