// Node.js 18+, sans bibliothèque. Construit les poses de mesure et rien d'autre.
// La géométrie et la chronologie de l'œil viennent de Sources/original.js.
// Le nuage déterministe reprend les trajectoires de l'animation vectorielle Éclats.
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const source=fs.readFileSync(path.join(__dirname,'../Sources/original.js'),'utf8');
const cible=path.join(__dirname,'../OeilTourelle/src');
const {S,pi,tau,sat,sm,gate,lerp,cfg,sequence,fade,sleep,shut,ceramic}=new Function(source+
 ';return {S,pi,tau,sat,sm,gate,lerp,cfg,sequence,fade,sleep,shut,ceramic}')();
const {sin,cos,pow,sqrt,abs,max,min,round,floor,hypot}=Math;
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
function nuage(t){
 const age=sequence('eclats',t).age,points=[];
 for(const q of dust){
  const dt=age-q.delay;
  if(dt<0||dt>q.life)continue;
  const v=1.29*dt/(1+.74*dt),persp=1/(1-q.z*dt);
  const x=(q.x+q.vx*v)*persp,y=(q.y+q.vy*v+62*dt*dt)*persp;
  const r=q.size*persp*(1-.58*dt/q.life);
  // Le rendu optimisé s'arrête au rayon 213 (anneau immobile).
  if(hypot(x,y)>213+2*r)continue;
  const h=r+q.v*.063*(1-sm(.06,.55,dt));
  const alpha=(1-sm(q.life*.33,q.life,dt))*(.83+.17*sin(dt*22+q.phase));
  const largeur=.24+.76*abs(cos(q.spin*dt));
  const teinte=q.k===2?8+round(q.shade*7):q.shade>.57?round((q.shade-.49)*12):0;
  points.push({x:233+x,y:233+y,r,h,b:q.b,angle:q.b+q.phase+q.spin*dt,alpha,largeur,teinte})
 }
 return points
}
// Critère explicite avant tout essai matériel : le maximum de fragments
// candidats dans le disque sur la grille 30 Hz. Ce n'est pas une mesure de débit.
const poses=Array.from({length:51},(_,i)=>({t:i/30,points:nuage(i/30)}));
const {t,points}=poses.reduce((a,b)=>a.points.length>=b.points.length?a:b);
// Moyenne de la phase active, sans les positions précédant la première particule.
const actives=poses.filter(p=>p.points.length);
const charge=actives.reduce((s,p)=>s+p.points.length,0)/actives.length;
const moyenne=actives.reduce((a,b)=>abs(a.points.length-charge)<abs(b.points.length-charge)?a:b);
function verreA(t){
 const age=sequence('eclats',t).age,rotor=sleep();
 rotor.charge=gate(age,-.495,-.03,.07,.52);rotor.wide+=.15*rotor.charge;
 const oeil=fade(rotor,shut(),sm(.26,.92,age));
 return {R:lerp(S*2.5,44.6,oeil.alive)*oeil.wide,oeil}
}
const {R,oeil}=verreA(t),moyen=verreA(moyenne.t);
const octet=a=>round(256*a/tau)&255;
const sinus=Array.from({length:256},(_,i)=>round(256*sin(tau*i/256)));
function paquet(p){
 const x=round(p.x*8),y=round(p.y*8),a=round(p.alpha*15);
 const r=round(p.r*6),l=round(p.h*6),w=round((p.largeur-.24)/.76*3);
 assert(x>=0&&x<4096&&y>=0&&y<4096&&r>0&&r<64&&l<256);
 return [(x|(y<<12)|(p.teinte<<24)|(a<<28))>>>0,
  (octet(p.b)|(l<<8)|(octet(p.angle)<<16)|(r<<24)|(w<<30))>>>0]
}
// Projeter les sommets quantifiés exactement comme le moteur. Une entrée par
// bande de 32 lignes touchée. La dernière bande ne fait que 10 lignes.
function echantillons([xy,f]){
 const y=((xy>>>12)&4095)*2, r=floor((((f>>>24)&63)*8+1)/3),h=floor((((f>>>8)&255)*8+1)/3);
 const a=f&255,c=sinus[(a+64)&255],s=sinus[a],w=(r*10)>>4;
 const queue=[y-((s*w+c*r)>>8),y+((s*w-c*r)>>8),y+((c*h)>>8)];
 const j=(f>>>16)&255,v=(r*(15+(f>>>30)*16)+32)>>6;
 const corps=[[-58,-45],[56,-93],[34,37],[-14,82]].map(([a,b])=>
    y+((sinus[j]*v*a+sinus[(j+64)&255]*r*b+8192)>>14));
 return [queue,corps].map(q=>[(min(...q)+3)>>3,(max(...q)+3)>>3])
}
function preparer(points){
 // L'ordre de superposition reste celui du banc initial.
 for(const p of points)p.ordre=floor(p.y+min(-2*p.r-2,p.h*cos(p.b)-2));
 points.sort((a,b)=>a.ordre-b.ordre);
 for(const p of points){p.paq=paquet(p);p.ext=echantillons(p.paq)}
}
preparer(points);preparer(moyenne.points);
// Si le pic complet est trop lent, garder en priorité les éclats qui couvrent
// une grande surface ou brillent. Répartir le quota entre 24 secteurs.
const maxLeger=800;
let groupes=Array.from({length:24},()=>[]);
for(const p of points){
 const a=Math.atan2(p.y-233,p.x-233);
 p.score=p.alpha*p.r*(1+.25*p.largeur+.035*min(p.teinte,7));
 groupes[floor((a+pi)/tau*24)%24].push(p)
}
let cumul=0,choisis=0;
for(const g of groupes){
 cumul+=g.length;let fin=round(cumul*maxLeger/points.length);
 g.sort((a,b)=>b.score-a.score);
 for(const p of g.slice(0,fin-choisis))p.garder=true;
 choisis=fin;
}
assert.equal(points.filter(p=>p.garder).length,maxLeger);
function indexer(points,leger=false){
 const bornes=[],series=[];
 let visites=0;
 for(let i=0;i<14;i++){
  bornes.push(series.length);
  const y0=20+32*i,y1=min(y0+32,446);
  let debut=-1,nb=0;
  function fermer(){if(nb)series.push(debut|((nb-1)<<11));nb=0}
  points.forEach((p,j)=>{
   if((!leger||p.garder)&&p.ext.some(([lo,hi])=>lo<hi&&lo<2*y1&&hi>2*y0)){
    if(!nb)debut=j;
    visites++;if(++nb===32)fermer()
   }else fermer()
  });
  fermer()
 }
 bornes.push(series.length);
 console.log('Visites pour 14 bandes',visites,'séries',series.length);
 return {bornes,series}
}
// La pose moyenne se situe pendant la fermeture des paupières. Échantillonner
// les cubiques du projet à l'abscisse de chaque centre de pixel, au 1/32.
const pose=sequence('eclats',moyenne.t);
const apparition=sm(.35,1.04,pose.age);
pose.p.blink*=apparition;pose.p.aperture=lerp(2.1,pose.p.aperture,apparition);
let seam,shell;
ceramic({rad:(x,y,r,l)=>l,lin:()=>'',path(d,f,id){if(id==='volet-haut'){seam=d;shell=f}}},pose.p);
const coords=seam.split('V')[0].match(/-?[\d.]+/g).map(Number).slice(-8);
function bezier(t,i){
 const u=1-t;
 return u*u*u*coords[i]+3*t*u*u*coords[i+2]+3*t*t*u*coords[i+4]+t*t*t*coords[i+6]
}
const volets=Array.from({length:213},(_,x)=>{
 let a=0,b=1;
 for(let i=0;i<20;i++){let m=(a+b)/2;if(bezier(m,0)<x+.5)a=m;else b=m}
 return round((7*pose.p.blink-bezier((a+b)/2,1))*32)
});
// La couronne hors disque est déjà en flash sous forme RLE. Deux accès
// directs par ligne évitent de lire le fond dans la PSRAM.
const rle=fs.readFileSync(path.join(cible,'masque.S'),'utf8').split('\n').filter(l=>l.startsWith('.byte ')).flatMap(l=>l.slice(6).split(',').map(Number));
let idx=0,k=0;
function debut(j){while(k+rle[3*idx]<=j){k+=rle[3*idx];++idx}assert(idx<65536);return [idx,j-k]}
const cadre=Array.from({length:466},(_,y)=>{
 const w=round(sqrt(max(0,213**2-(y-232.5)**2)));
 const [a,x]=debut(y*466),[b,z]=debut(y*466+233+w);
 return '{'+[a,b,x,z,w]+'}'
});
const rgb=h=>[1,3,5].map(i=>parseInt(h.slice(i,i+2),16));
function fond(a,b,t){return a.map((v,i)=>lerp(v,b[i],sat(t)))}
function mot(c){let [r,g,b]=c.map(v=>round(255*sat(v/255)));return ((r>>3)<<11)|((g>>2)<<5)|(b>>3)}
function ramp(l,t){
 for(let j=1;j<l.length;j++)if(t<=l[j][0])return fond(l[j-1][1],l[j][1],(t-l[j-1][0])/(l[j][0]-l[j-1][0]));
 return l.at(-1)[1]
}
const led=rgb(cfg.led),color=fond(led,rgb('#ffede1'),.48*oeil.charge);
const halo=r=>{
 let base=rgb('#0d1015');
 if(r<R+13)base=rgb('#050709');
 for(const [d,l,c] of [[R+12,1.2,'#535153'],[R+7,3,'#1c252d']])
  base=fond(base,rgb(c),l/2+.5-abs(r-d));
 for(const [taille,intensite] of [[3.45,.63+.35*oeil.charge],[1.63,.98]]){
  let x=r/(R*taille);
  base=fond(base,led,intensite*(x<.5?1-1.24*x:.76*(1-x)));
 }
 return base
};
const lentille=[[0,rgb('#fffce8')],[.18,fond(color,rgb('#fffde0'),.87)],[.35,fond(color,rgb('#fff9e7'),.53)],[.56,color],[.79,fond(color,rgb('#170000'),.22)],[1,fond(color,rgb('#09070b'),.76)]];
const table=(n,fn)=>Array.from({length:n},(_,i)=>fn(i));
const emit=(type,nom,arr,num=10)=>'constexpr '+type+' '+nom+'[]={\n'+arr.map((a,i)=>a+(i%num===num-1?',\n':',')).join('')+'\n};\n';
const enc=p=>'{'+p.paq.map(v=>'0x'+v.toString(16)+'u')+'}';
function liste(nom,p,leger=false){
 const {bornes,series}=indexer(p,leger);
 return emit('uint16_t','bornes'+nom,bornes)+emit('uint16_t','series'+nom,series);
}
const teintes=table(16,i=>mot(i<8?fond(led,rgb('#fffdec'),i/7):fond(rgb(cfg.face),rgb('#cde4f7'),.7*(i-8)/7)));
const titre='// Produit par outil/pose-banc.cjs. Coordonnées et dégradés en flash.\n#pragma once\n#include <stdint.h>\nnamespace epreuve {\n';
const texte=titre+
 'constexpr int tempsMs='+round(t*1000)+',rayon32='+round(32*R)+',nombre='+points.length+';\n'+
 'constexpr int tempsMoyen='+round(moyenne.t*1000)+',rayonMoyen='+round(moyen.R*32)+',nombreMoyen='+moyenne.points.length+',nombreLeger='+maxLeger+',milieu32='+round((233+pose.p.blink*7)*32)+';\n'+
 'struct Trait {uint32_t position,forme;};\nstruct Ligne {uint16_t g,d;uint8_t sautG,sautD,demi;};\n'+
 emit('Trait','traces',points.map(enc),3)+emit('Trait','tracesMoy',moyenne.points.map(enc),3)+
 liste('Pic',points)+liste('Leger',points,true)+liste('Moy',moyenne.points)+
 emit('Ligne','cadre',cadre,4)+emit('int16_t','sinus',sinus)+
 emit('uint16_t','ouverture',volets)+
 emit('uint16_t','coque',table(256,i=>mot(ramp(shell.map(([t,h])=>[t,rgb(h)]),sqrt(i/255)))))+
 emit('uint16_t','bloom',table(1024,i=>mot(halo(sqrt(i<768?4*i+2:3072+64*(i-768)+32)))))+
 emit('uint8_t','fractionRouge',table(1024,i=>round(halo(sqrt(i<768?4*i+2:3072+64*(i-768)+32))[0])&7))+
 emit('uint16_t','verre',table(512,i=>mot(ramp(lentille,sqrt(i/511)))))+
 emit('uint16_t','teintes',teintes)+
 emit('uint16_t','addition',teintes.flatMap(c=>table(33,a=>
   ((((c>>11)*a+16)>>5)<<11)|(((((c>>5)&63)*a+16)>>5)<<5)|(((c&31)*a+16)>>5))))+'}\n';
fs.writeFileSync(path.join(cible,'poseBanc.h'),texte);
console.log('03 Éclats',t,'s',points.length,'fragments candidats, rayon',R);
console.log('Moyenne active',charge,'pose',moyenne.t,'s',moyenne.points.length,'fragments',moyen.R,volets[0],volets[212]);
