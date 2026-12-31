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
function cadreJeu(canvas,n=2){
 const couche=document.createElement('canvas');couche.width=couche.height=466*n;
 const c=couche.getContext('2d',{alpha:false}),out=canvas.getContext('2d',{alpha:false});
 canvas.width=canvas.height=466;
 c.setTransform(n,0,0,n,233*n,233*n);
 return (i,t)=>{
  c.fillStyle='#000';c.fillRect(-233,-233,466,466);
  jouerJeu(new Plume(c),poseJeu(i,t));
  out.drawImage(couche,0,0,466,466)
 }
}
