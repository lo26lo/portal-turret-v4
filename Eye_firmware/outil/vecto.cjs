// Enregistre les clips 01 à 37 en vectoriel, pour que l'œil les dessine en direct
// et en pleine définition (moteur : OeilTourelle/src/vecto.h).
//
// Le programme de dessin (Sources/vectoriel.js, celui des SVG) est exécuté tel
// quel, 60 fois par seconde de clip, avec une plume qui note au lieu de peindre :
// la pose de la base (iris, lentille, volets, que le moteur sait dessiner) et la
// liste des formes posées dessus (lueurs, disques, anneaux, traits, polygones).
//
// node outil/vecto.cjs                -> OeilTourelle/src/vecto_banque.h et catalogue.h
// node outil/vecto.cjs dossier        -> dossier/vecto.bin (tests, comparaisons)
// node outil/vecto.cjs dossier 22 24  -> ces clips seulement (les autres vides)
'use strict';
const fs=require('fs'),path=require('path');
const sortie=process.argv[2]&&path.resolve(process.argv[2]),firmware=path.join(__dirname,'../OeilTourelle/src');
const choix=process.argv.slice(3).map(Number);
const IPS=60,CLIPS=37;

// ---- le programme de dessin, avec une prise sur ses quatre pièces de base
let source=fs.readFileSync(path.join(__dirname,'../Sources/vectoriel.js'),'utf8');
for(const f of ['bezel(o)','rayons(o,p)','lens(o,p)','ceramic(o,p)']){
 const nom=f.slice(0,f.indexOf('('));
 if(!source.includes('function '+f+'{'))throw Error(nom);
 source=source.replace('function '+f+'{','function '+f+'{if(o.'+nom+')return o.'+nom+'('+(f.includes('p')?'p,cfg':'')+');');
}
const D=new Function('require',source+';return {S,tau,pi,sin,cos,pow,sat,sm,lerp,mix,line,plansSVG,newNames,compose,bonusPose,sequence,tirSVG,transfoSVG,dust,conf}')(require);
const {S,tau,pi,sin,cos,pow,sat,lerp,mix}=D;
const {abs,max,min,round,hypot,sqrt,ceil}=Math;
const hex=h=>[1,3,5].map(i=>parseInt(h.slice(i,i+2),16));

// ---- la plume qui note
// Matrices [a,b,c,d,e,f] : x'=a*x+c*y+e, y'=b*x+d*y+f.
const fois=(m,n)=>[m[0]*n[0]+m[2]*n[1],m[1]*n[0]+m[3]*n[1],m[0]*n[2]+m[2]*n[3],m[1]*n[2]+m[3]*n[3],
                   m[0]*n[4]+m[2]*n[5]+m[4],m[1]*n[4]+m[3]*n[5]+m[5]];
const vers=(m,x,y)=>[m[0]*x+m[2]*y+m[4],m[1]*x+m[3]*y+m[5]];
const TOLERANCE=.12;  // écart admis entre une courbe et sa ligne brisée, en pixels
const ovales=new Set();  // les clips où un disque aplati devient un polygone

class Greffier{
 constructor(){
  this.m=[1,0,0,1,0,0];this.a=1;this.add=false;this.pile=[];this.txt='';this.def='';
  this.formes=[[],[],[],[]];  // après l'iris, après la lentille, après les volets, après les éclats
  this.section=0;this.iris=null;this.lentille=null;this.seuils=null;this.coupes=[];
 }
 begin(id,tx=0,ty=0,sx=1,sy=1,a=0,opacity=1,extra=''){
  if(id==='eclats')this.section=3;  // les éclats eux-mêmes : eclats(), plus bas
  this.pile.push([this.m,this.a,this.add]);
  const r=a*pi/180,c=cos(r),s=sin(r);
  this.m=fois(this.m,[c*sx,s*sx,-s*sy,c*sy,tx,ty]);
  this.a*=opacity;
  if(extra.includes('plus-lighter'))this.add=true;
 }
 end(){[this.m,this.a,this.add]=this.pile.pop()}
 rad(x,y,r,items){return {t:'rad',x,y,r,items}}
 lin(a,b,c,d,items){return {t:'lin',p:[a,b,c,d],items}}
 // La fissure des clips 03 et 13 : l'iris et ses lueurs disparaissent à
 // l'intérieur d'un contour déchiré. Le moteur n'a pas de masque : il repeint le
 // fond dans ce contour, une fois dessiné tout ce que le masque devait couper.
 cut(d,nom){this.coupes.push(nom==='fissure'?{t:'poly',pts:this.aplatir(d).at(-1).pts,fond:true,a:1}:null)}
 uncut(){const f=this.coupes.pop();if(f)this.pousser(f)}
 pousser(f){f.add=this.add;this.formes[this.section].push(f)}
 echelle(){return sqrt(abs(this.m[0]*this.m[3]-this.m[1]*this.m[2]))}
 // L'ellipse que devient un cercle de rayon r : ses demi-axes et son inclinaison.
 ellipse(r){
  const [a,b,c,d]=this.m,xx=a*a+c*c,yy=b*b+d*d,xy=a*b+c*d,m=(xx+yy)/2,e=hypot((xx-yy)/2,xy);
  return {rx:r*sqrt(m+e),ry:r*sqrt(max(0,m-e)),rot:e<1e-4*m?0:.5*Math.atan2(2*xy,xx-yy)};
 }

 path(d,fill,id='',alpha=1,stroke='',width=0){
  const a=this.a*sat(alpha);
  if(a<=.004)return;
  const e=this.echelle(),rond=/^M(-?[\d.e-]+) (-?[\d.e-]+)a([\d.e-]+) \3 0 1 0 ([\d.e-]+) 0a\3 \3 0 1 0 -?[\d.e-]+ 0Z$/.exec(d);
  if(rond){
   const r=+rond[3],cx=+rond[1]+r,cy=+rond[2],[x,y]=vers(this.m,cx,cy);
   if(fill&&fill.t==='rad'){
    const g=fill,profil=g.items.length===3&&abs(g.items[1][0]-.5)<1e-6?0:1;
    const col=g.items[0][1],k=g.items[0][2]??1;
    this.pousser({t:'lueur',x,y,...this.ellipse(r),c:col,a:a*k,profil});
   }else if(fill||stroke){
    const {rx,ry}=this.ellipse(r);
    if(rx-ry>.15){ovales.add(this.clip);this.trace(d,fill,a,stroke,width*e);return}
    if(fill)this.pousser({t:'disque',x,y,r:r*e,c:fill,a});
    if(stroke)this.pousser({t:'anneau',x,y,r:r*e,w:width*e,c:stroke,a});
   }
   return;
  }
  this.trace(d,fill,a,stroke,width*e);
 }
 trace(d,fill,a,stroke,large){
  for(const s of this.aplatir(d)){
   if(fill&&s.pts.length>2)this.pousser({t:'poly',pts:s.pts,...this.encre(fill),a});
  }
  if(stroke)for(const s of this.aplatir(d)){
   const pts=s.ferme?[...s.pts,s.pts[0]]:s.pts;
   this.pousser({t:'trait',pts,w:large,c:stroke,a});
  }
 }
 encre(f){
  if(typeof f==='string')return {c:f};
  const [x0,y0,x1,y1]=f.p;  // dégradé linéaire : son axe suit la forme
  return {axe:[...vers(this.m,x0,y0),...vers(this.m,x1,y1)],arrets:f.items.map(([u,h])=>[u,h])};
 }
 // Un tracé SVG en lignes brisées, dans le repère de l'écran.
 aplatir(d){
  const j=d.match(/[a-zA-Z]|-?(?:\d+\.?\d*|\.\d+)(?:e-?\d+)?/g),out=[];
  let i=0,cmd='',x=0,y=0,x0=0,y0=0,s=null;
  const n=()=>+j[i++],pousse=(X,Y)=>{const p=vers(this.m,X,Y),q=s.pts.at(-1);if(!q||hypot(p[0]-q[0],p[1]-q[1])>.05)s.pts.push(p)};
  const courbe=(...P)=>{  // Bézier de degré 2 ou 3, P = points de contrôle dans le repère local
   const Q=P.map(p=>vers(this.m,...p)),g=Q.length-1;
   let fleche=0;for(let k=1;k<g;k++)fleche=max(fleche,hypot(Q[k-1][0]-2*Q[k][0]+Q[k+1][0],Q[k-1][1]-2*Q[k][1]+Q[k+1][1]));
   const N=max(1,ceil(sqrt(fleche*g*(g-1)/8/TOLERANCE)));
   for(let k=1;k<=N;k++){
    let R=P.map(p=>p.slice()),t=k/N;
    while(R.length>1)R=R.slice(1).map((p,q)=>[lerp(R[q][0],p[0],t),lerp(R[q][1],p[1],t)]);
    pousse(...R[0]);
   }
  };
  while(i<j.length){
   if(/[a-zA-Z]/.test(j[i]))cmd=j[i++];
   const rel=cmd===cmd.toLowerCase(),ox=rel?x:0,oy=rel?y:0;
   switch(cmd.toUpperCase()){
   case 'M':x=ox+n();y=oy+n();x0=x;y0=y;s={pts:[],ferme:false};out.push(s);pousse(x,y);cmd=rel?'l':'L';break;
   case 'L':x=ox+n();y=oy+n();pousse(x,y);break;
   case 'H':x=ox+n();pousse(x,y);break;
   case 'V':y=oy+n();pousse(x,y);break;
   case 'Q':{const a=[ox+n(),oy+n()],b=[ox+n(),oy+n()];courbe([x,y],a,b);[x,y]=b;break}
   case 'C':{const a=[ox+n(),oy+n()],b=[ox+n(),oy+n()],c=[ox+n(),oy+n()];courbe([x,y],a,b,c);[x,y]=c;break}
   case 'A':{
    const r=n();n();n();const grand=n(),sens=n(),X=ox+n(),Y=oy+n();
    const dx=(x-X)/2,dy=(y-Y)/2,q=dx*dx+dy*dy,R=max(r,sqrt(q));
    const k=(grand===sens?-1:1)*sqrt(max(0,R*R/q-1)),cx=(x+X)/2+k*dy,cy=(y+Y)/2-k*dx;
    let a0=Math.atan2(y-cy,x-cx),a1=Math.atan2(Y-cy,X-cx);
    if(sens&&a1<a0)a1+=tau;if(!sens&&a1>a0)a1-=tau;
    const N=max(1,ceil(abs(a1-a0)/(2*Math.acos(max(.2,1-TOLERANCE/max(.3,R*this.echelle()))))));
    for(let k=1;k<=N;k++){const a=lerp(a0,a1,k/N);pousse(cx+R*cos(a),cy+R*sin(a))}
    x=X;y=Y;break}
   case 'Z':s.ferme=true;x=x0;y=y0;break;
   default:throw Error('tracé '+cmd);
   }
  }
  for(const s of out)if(s.ferme&&s.pts.length>1&&hypot(s.pts[0][0]-s.pts.at(-1)[0],s.pts[0][1]-s.pts.at(-1)[1])<.05)s.pts.pop();
  return out.filter(s=>s.pts.length);
 }

 // ---- les pièces que le moteur dessine lui-même
 bezel(){}
 rayons(p,cfg){
  const k=p.alive,rOuter=lerp(13*S,174,k),opacite=this.a;
  const u=k>0?lerp(S*3.7,79-(p.wide-1)*26+p.anger*10,k):3.7*S;
  const fentes=[];
  for(let i=0;i<30;i++){
   const a=tau*i/30,cell=round(i*8/30)%8;
   const hi=pow(.5+.5*cos(a-p.spin*tau),15)*p.beam;
   const q=sat(.84-.22*p.beam+.36*hi+.14*p.charge+.1*p.anger)*p.light,voile=sat(.79*hi+.36*p.charge)*q;
   if(p.burst){
    const [ton,force,echelle=1]=p.burst(i,a,cfg.ring[cell]);
    fentes.push([hex(ton),sat(force),voile,echelle]);
   }else fentes.push([hex(mix(cfg.ring[cell],cfg.feu,p.anger*.68)),q,voile,1]);
  }
  const rot=Math.atan2(this.m[1],this.m[0]);
  this.iris={x:this.m[4],y:this.m[5],rot,u,r:rOuter,opacite,fentes,lueur:hex(cfg.led),la:.2*p.light*opacite};
  this.section=0;
  if(p.beam>0){
   const a=p.spin*tau,[x,y]=vers(this.m,150*sin(a),-150*cos(a));
   this.pousser({t:'lueur',x,y,rx:94,ry:94,rot:0,c:cfg.ring[round(p.spin*8+800)%8],a:.34*p.beam*p.light*opacite,profil:0});
  }
 }
 lens(p,cfg){
  const r=lerp(S*2.5,44.6,p.alive)*p.wide,k=p.light,[x,y]=vers(this.m,p.x*.2,p.y*.18);
  const color=mix(cfg.led,cfg.feu,sat(p.anger*.43+p.flare)),col=mix(color,'#ffede1',.48*sat(p.charge+p.flare));
  this.lentille={x,y,r,rot:Math.atan2(this.m[1],this.m[0]),c:hex(color),v:hex(col),k,
                 a1:min(1,(.63+p.anger*.22+p.joy*.08+p.charge*.35)*k),a2:.98*k};
  this.section=1;
 }
 ceramic(p,cfg){
  const {squint,anger,laugh,slack,blink,aperture}=p,h=aperture*(1-blink),lh=1-blink;
  const middle=slack*25-laugh*(22+22*p.joy)+blink*7,z=124*h,top=middle-z+65*anger*lh,bottom=middle+z;
  const bend=(33+27*squint-21*slack)*min(1,h*2.1),n=top+bend-152*anger*lh+145*(p.sad||0)*lh,b=bottom-bend;
  const bord=(u,v,haut)=>[lerp(u,v+82,laugh),lerp(u-(haut?25*anger*lh:0),v+27,laugh),lerp(v+(haut?-21*anger*lh:0),v,laugh),v];
  this.seuils={haut:bord(n,top,true),bas:bord(b,bottom,false),rot:Math.atan2(this.m[1],this.m[0]),
               lueur:!laugh&&z>4?.07+.12*anger+.23*p.flare:0,c:hex(cfg.led),opacite:this.a};
  this.section=2;
  // Les repères gravés, puis la ligne rouge du rire.
  const fonce=mix(cfg.lid,'#222e35',.47);
  for(let i=-1;i<2;i++)D.line(this,'M'+(i*10-4)+' -169 l7 -14',fonce,3,D.sm(-167,-144,top));
  D.line(this,'M-61 178H61',fonce,1.45,D.sm(159,134,bottom));D.line(this,'M-12 178H12','#303a3f',6,D.sm(159,134,bottom));
  if(laugh>.001){
   const [y,a,c,v]=bord((n+b)/2,middle,false);
   const d='M-270 '+y+' C-184 '+a+' -62 '+c+' 0 '+v+' C62 '+c+' 184 '+a+' 270 '+y;
   D.line(this,d,cfg.led,20,.33*laugh);D.line(this,d,cfg.led,9,laugh);D.line(this,d,mix(cfg.led,'#fffbd7',.6),3.5,laugh);
  }
 }
}
// Les éclats (clips 03 et 13), avec la même formule que etincellesSVG : un mot de
// position et un de forme par éclat, comme les lit Moteur::eclat (vecto.h).
function eclats(age,cfg){
 const out=[];
 if(age<=0||age>1.99)return out;
 for(const q of D.dust){
  const dt=age-q.delay;
  if(dt<0||dt>q.life)continue;
  const v=1.29*dt/(1+.74*dt),persp=1/(1-q.z*dt);
  const x=(q.x+q.vx*v)*persp,y=(q.y+q.vy*v+62*dt*dt)*persp,r=q.size*persp*(1-.58*dt/q.life);
  if(hypot(x,y)>213+2*r)continue;
  const h=r+q.v*.063*(1-D.sm(.06,.55,dt)),alpha=(1-D.sm(q.life*.33,q.life,dt))*(.83+.17*sin(dt*22+q.phase));
  const large=.24+.76*abs(cos(q.spin*dt)),teinte=q.k===2?8+round(q.shade*7):q.shade>.57?round((q.shade-.49)*12):0;
  const X=round((233+x)*8),Y=round((233+y)*8),A=round(alpha*15),R=round(r*6),H=min(255,round(h*6)),W=round((large-.24)/.76*3);
  if(A<1||R<1||X<0||Y<0||X>4095||Y>4095)continue;
  const octet=a=>round(256*a/tau)&255;
  out.push([(X|(Y<<12)|(teinte<<24)|(A<<28))>>>0,(octet(q.b)|(H<<8)|(octet(q.b+q.phase+q.spin*dt)<<16)|(min(63,R)<<24)|(W<<30))>>>0]);
 }
 return out;
}
function noter(n,t){
 const o=new Greffier(),plan=D.plansSVG[n];let poussiere=[];o.clip=n;
 if(D.newNames.includes(plan.key))D.compose(o,D.bonusPose(plan.key,t));
 else{
  const seq=D.sequence(plan.key,t);
  if(seq.age!==null){
   const txt=o.txt;D.transfoSVG(o,seq);o.txt=txt;
   poussiere=eclats(seq.age);
  }else{D.compose(o,seq.p);if(plan.key==='tir')D.tirSVG(o,seq.t)}
 }
 o.poussiere=poussiere;return o;
}

// ---- l'écriture : tout en petits-boutistes, aligné sur 2 octets (4 pour les éclats)
class Octets{
 constructor(){this.b=[]}
 u8(v){this.b.push(max(0,min(255,round(v))))}
 i16(v){v=max(-32768,min(32767,round(v)));this.b.push(v&255,(v>>8)&255)}
 u16(v){v=max(0,min(65535,round(v)));this.b.push(v&255,v>>8)}
 u32(v){this.b.push(v&255,(v>>>8)&255,(v>>>16)&255,v>>>24)}
 rgb(c){for(const v of c)this.u8(v)}
 pair(k){while(this.b.length%k)this.b.push(0)}
}
const c565=h=>{const [r,g,b]=hex(h);return (round(r*31/255)<<11)|(round(g*63/255)<<5)|round(b*31/255)};
const TYPES={lueur:1,disque:2,anneau:3,trait:4,poly:5,degrade:6,fond:7};
let plusDePoints=0;
// Un dégradé linéaire : 64 couleurs en fractions de niveau RGB565 (noyaux.h : 15 bits
// par canal), communes à tous ceux qui ont les mêmes arrêts.
const rampes=new Map();
const fine=([r,g,b])=>[round(r*31744/255),round(g*32256/255),round(b*31744/255),0];
function rampe(arrets){
 const cle=JSON.stringify(arrets);
 if(!rampes.has(cle)){
  const c=arrets.map(([u,h])=>[u,hex(h)]),out=[];
  for(let i=0;i<64;i++){
   const u=(i+.5)/64;let j=0;while(j<c.length-1&&c[j][0]<u)j++;
   const k=max(0,j-1),w=c[j][0]>c[k][0]?sat((u-c[k][0])/(c[j][0]-c[k][0])):1;
   out.push(fine(c[k][1].map((v,q)=>lerp(v,c[j][1][q],w))));
  }
  rampes.set(cle,{n:rampes.size,out});
 }
 return rampes.get(cle).n;
}
function forme(w,f){
 const type=f.t==='poly'?(f.fond?TYPES.fond:f.axe?TYPES.degrade:TYPES.poly):TYPES[f.t];
 const X=x=>w.i16((x+233)*16);
 w.u8(type|(f.add?16:0)|(f.profil?32:0));w.u8(f.a*255);
 if(f.axe){
  w.u16(rampe(f.arrets));f.axe.forEach(X);
 }else w.u16(f.fond?0:c565(f.c));
 if(f.t==='lueur'){X(f.x);X(f.y);w.u16(f.rx*16);w.u16(f.ry*16);w.i16(f.rot/tau*65536)}
 if(f.t==='disque'){X(f.x);X(f.y);w.u16(f.r*16)}
 if(f.t==='anneau'){X(f.x);X(f.y);w.u16(f.r*16);w.u16(f.w*16)}
 if(f.t==='trait')w.u16(f.w*16);
 if(f.pts){plusDePoints=max(plusDePoints,f.pts.length);w.u16(f.pts.length);for(const [x,y] of f.pts){X(x);X(y)}}
}
function trame(o){
 const w=new Octets(),i=o.iris,l=o.lentille,s=o.seuils;
 const unis=i&&i.fentes.every(f=>f[0].every((v,k)=>v===i.fentes[0][0][k])&&abs(f[1]-i.fentes[0][1])<.002&&abs(f[2]-i.fentes[0][2])<.002&&f[3]===1);
 w.u16((i?1:0)|(s?2:0)|(i&&!unis?4:0)|(o.poussiere.length?8:0));
 if(i){
  w.i16((i.x+233)*32);w.i16((i.y+233)*32);w.i16(i.rot/tau*65536);w.u16(i.u*32);w.u16(i.r*32);
  w.rgb(i.lueur);w.u8(i.la*255);w.u8(i.opacite*255);w.u8(0);
  for(const [c,q,v,e] of unis?i.fentes.slice(0,1):i.fentes){w.rgb(c);w.u8(q*255);w.u8(v*255);w.u8(e*255)}
 }
 w.i16((l.x+233)*32);w.i16((l.y+233)*32);w.i16(l.rot/tau*65536);w.u16(l.r*32);
 w.rgb(l.c);w.rgb(l.v);w.u8(l.k*255);w.u8(l.a1*255);w.u8(l.a2*255);w.u8(0);
 if(s){
  w.i16(s.rot/tau*65536);for(const v of [...s.haut,...s.bas])w.i16(v*16);
  w.rgb(s.c);w.u8(s.lueur*255);w.u8(s.opacite*255);w.u8(0);
 }
 for(const f of o.formes)w.u16(f.length);
 for(const liste of o.formes)for(const f of liste)forme(w,f);
 if(o.poussiere.length){w.pair(4);w.u32(o.poussiere.length);for(const [a,b] of o.poussiere){w.u32(a);w.u32(b)}}
 w.pair(4);
 return Buffer.from(w.b);
}

// ---- tous les clips
const clips=[],morceaux=[],dejaLa=new Map();let taille=0,communes=0;
for(let n=1;n<=CLIPS;n++){
 const plan=D.plansSVG[n],images=round(plan.d*IPS),debuts=[];
 if(choix.length&&!choix.includes(n)){clips.push({n,images:0,debuts:[]});continue}
 let formes=0,pire=0,octets=0;
 for(let k=0;k<images;k++){
  const o=noter(n,k/IPS),b=trame(o),nb=o.formes.reduce((a,f)=>a+f.length,0)+o.poussiere.length;
  formes+=nb;pire=max(pire,nb);
  // Une image déjà vue (un œil qui attend) ne s'écrit qu'une fois : même place, même empreinte.
  const cle=b.toString('latin1'),place=dejaLa.get(cle);
  if(place!==undefined){debuts.push(place);communes++;continue}
  dejaLa.set(cle,taille);debuts.push(taille);morceaux.push(b);taille+=b.length;octets+=b.length;
 }
 clips.push({n,images,debuts});
 console.log(String(n).padStart(2,'0'),plan.key.padEnd(10),images+' images',(octets/1024).toFixed(0).padStart(5)+' Ko',
             (formes/images).toFixed(0).padStart(5)+' formes par image (max '+pire+')');
}
// En tête : pour chaque clip 1 à 37, images et place de sa table des débuts, puis la
// place des rampes et leur nombre ; ensuite les rampes, les tables, les images.
const entete=CLIPS*8+8,octetsRampes=rampes.size*512,tables=clips.reduce((a,c)=>a+c.images*4,0);
const debutImages=entete+octetsRampes+tables,tete=Buffer.alloc(debutImages);
let p=entete;
tete.writeUInt32LE(p,CLIPS*8);tete.writeUInt32LE(rampes.size,CLIPS*8+4);
for(const {out} of rampes.values())for(const c of out)for(const v of c){tete.writeUInt16LE(v,p);p+=2}
clips.forEach((c,i)=>{
 tete.writeUInt32LE(c.images,8*i);tete.writeUInt32LE(p,8*i+4);
 for(const d of c.debuts){tete.writeUInt32LE(debutImages+d,p);p+=4}
});
const banque=Buffer.concat([tete,...morceaux]);
if(sortie){
 fs.mkdirSync(sortie,{recursive:true});
 fs.writeFileSync(path.join(sortie,'vecto.bin'),banque);
}else{
 // En assembleur, seize octets par nombre ; nommé .h pour qu'Arduino le recopie
 // dans le dossier de compilation, et inclus par banque.S.
 const lignes=['.section .rodata.vecto_banque,"a",@progbits','.balign 16','.global vecto_banque','vecto_banque:'];
 const pleine=Buffer.concat([banque,Buffer.alloc((16-banque.length%16)%16)]),seize=i=>'0x'+Buffer.from(pleine.subarray(i,i+16)).reverse().toString('hex');
 for(let i=0;i<pleine.length;i+=64)lignes.push('.octa '+[0,16,32,48].map(j=>i+j).filter(j=>j<pleine.length).map(seize).join(','));
 fs.writeFileSync(path.join(firmware,'vecto_banque.h'),lignes.join('\n')+'\n');
 const noms=D.plansSVG.slice(1,38).map(c=>'{'+round(c.d*1000)+',"'+c.key+'"}');
 fs.writeFileSync(path.join(firmware,'catalogue.h'),`#pragma once
#include <stdint.h>
// Les clips 1 à 37 : durée (ms) et nom. Écrit par outil/vecto.cjs.
struct Clip {uint16_t duree;const char *nom;};
constexpr Clip catalogue[]={{0,"direct"},\n${noms.join(',\n')}};
`);
}
console.log('Total',(banque.length/1048576).toFixed(2),'Mo, forme la plus longue',plusDePoints,'points,',rampes.size,'rampes,',
            communes,'images communes, disques aplatis dans les clips',[...ovales].join(' ')||'aucun');
