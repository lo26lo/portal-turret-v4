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
  o.path(d,active[cell],'fente-'+(i+1),q);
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
 const n=top+bend-152*anger*lh,b=bottom-bend;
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
 bezel(o);
 o.begin('mecanisme');o.cut(disque(213),'zone-utile');
 o.begin('axe',0,0,1,1,p.tilt);
 o.begin('regard',p.x,p.y);
 rayons(o,p);lens(o,p);o.end();
 if(p.alive>0)ceramic(o,p);
 o.end();o.uncut();o.end();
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
