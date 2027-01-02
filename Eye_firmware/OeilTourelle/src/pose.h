#pragma once
// Les images que le moteur vectoriel (vecto.h) dessine sans la banque des clips : le suivi du
// regard, les quinze scènes de jeu et les couleurs de l'anneau de LED. Chacune n'est qu'une
// pose, décrite par les réglages du dessin d'origine (Sources/vectoriel.js : rayons, lens,
// volets), calculée une fois par image.
#include "vecto.h"
#include "animation.h"
#include "partitionJeu.h"
namespace vecto {
constexpr float MM=13.8988f;  // pixels par millimètre (S)
inline float marche(float a,float b,float t){const float u=sature((t-a)/(b-a));return u*u*(3-2*u);}
// Ce que rayons() et lens() lisent dans une pose, et où : l'iris, la lentille.
struct Reglages {
 float x=0,y=0,lx=0,ly=0,vie=1,large=1,colere=0,joie=0,charge=0,eclair=0,lumiere=1;
 float secteur=0,sinus=0,cosinus=1;  // le secteur éclairé : sa force, sa direction
};
// Écrit une pose dans l'ordre où Moteur::lire la relit.
struct Ecrivain {
 uint8_t *debut,*o,*comptes=nullptr;
 explicit Ecrivain(Pose &p):debut(p.o),o(p.o+2){}
 void u8(float v){*o++=uint8_t(v<0?0:v>255?255:int(v+.5f));}
 void i16(float v){const int n=arrondi(v<-32768?-32768:v>32767?32767:v);*o++=uint8_t(n);*o++=uint8_t(n>>8);}
 void u16(int n){*o++=uint8_t(n);*o++=uint8_t(n>>8);}
 void rgb(const Rvb &c){u8(c.r);u8(c.v);u8(c.b);}
 void ici(float x,float y,float k){i16((x+C)*k);i16((y+C)*k);}
 // L'iris ; fente(i, couleur, force, voile) : ses trente fentes, ou une pour toutes.
 template<class F> void iris(const Reglages &r,bool chacune,F &&fente){
  const float u=mix1(3.7f*MM,79-(r.large-1)*26+r.colere*10,r.vie),bout=mix1(13*MM,174,r.vie);
  ici(r.x,r.y,32);i16(0);u16(arrondi(u*32));u16(arrondi(bout*32));
  rgb(rvb(0xff2515));u8(51*r.lumiere);u8(255);u8(0);
  for(int i=0;i<(chacune?30:1);i++){
   Rvb c{0,0,0};float force=0,voilee=0;
   fente(i,c,force,voilee);
   rgb(c);u8(255*force);u8(255*voilee);u8(255);
  }
 }
 void lentille(const Reglages &r){
  const Rvb c=mix(rvb(0xff2515),rvb(0xff4719),r.colere*.43f+r.eclair);
  ici(r.lx,r.ly,32);i16(0);u16(arrondi(mix1(2.5f*MM,44.6f,r.vie)*r.large*32));
  rgb(c);rgb(mix(c,rvb(0xffede1),.48f*sature(r.charge+r.eclair)));
  u8(255*r.lumiere);u8(255*petitF(1,(.63f+r.colere*.22f+r.joie*.08f+r.charge*.35f)*r.lumiere));u8(249.9f*r.lumiere);u8(0);
  comptes=o;o+=8;memset(comptes,0,8);
 }
 static float mix1(float a,float b,float t){return a+(b-a)*t;}
 // Une forme de plus dans la section s : après l'iris, la lentille, les volets.
 void forme(int s,int type,float alpha){comptes[2*s]++;*o++=uint8_t(type);u8(255*sature(alpha));}
 void points(const float (*p)[2],int n){u16(n);for(int i=0;i<n;i++)ici(p[i][0],p[i][1],16);}
 void trait(int s,float alpha,uint32_t couleur,float epais,float x0,float y0,float x1,float y1){
  if(alpha<=.004f)return;
  const float p[2][2]={{x0,y0},{x1,y1}};
  forme(s,TRAIT,alpha);u16(rgb565(rvb(couleur)));u16(arrondi(epais*16));points(p,2);
 }
 // Les repères gravés dans la porcelaine, tant qu'elle est là.
 void reperes(float haut,float bas,uint32_t fonce){
  for(int i=-1;i<2;i++)trait(2,haut,fonce,3,i*10-4,-169,i*10+3,-183);
  trait(2,bas,fonce,1.45f,-61,178,61,178);trait(2,bas,0x303a3f,6,-12,178,12,178);
 }
 // Les sections de l'image, et l'empreinte de tout ce qu'elle montre.
 void finir(Pose &p,unsigned drapeaux){
  debut[0]=uint8_t(drapeaux);debut[1]=0;
  while((o-debut)&3)*o++=0;
  uint32_t m=0;
  auto mots=[&m](const void *q,const void *fin){for(auto *w=static_cast<const uint32_t*>(q);w<fin;w++)m=brasser(m,*w);};
  mots(debut,o);mots(&p.sx,&p.sy+1);
  if(drapeaux&2)mots(&p.volets,&p.volets+1);
  p.marque=(m>>2)|0x40000000u;  // ni celle d'un clip, ni celle de volets seuls
 }
};
// rayons() : la même lumière pour toutes les fentes, sauf autour du secteur éclairé.
inline void poserIris(Ecrivain &e,const Reglages &r){
 const Rvb rouge=mix(rvb(0xff2016),rvb(0xff4719),r.colere*.68f);
 e.iris(r,r.secteur>0,[&](int i,Rvb &c,float &force,float &voilee){
  float pic=0;
  if(r.secteur>0){
   const float a=TAU*i/30,u=grandF(0,.5f+.5f*(cosf(a)*r.cosinus+sinf(a)*r.sinus)),u2=u*u,u4=u2*u2;
   pic=u4*u4*u4*u2*u*r.secteur;  // puissance 15
  }
  c=rouge;
  force=sature(.84f-.22f*r.secteur+.36f*pic+.14f*r.charge+.1f*r.colere)*r.lumiere;
  voilee=sature(.79f*pic+.36f*r.charge)*force;
 });
}
// La lueur du secteur éclairé, sur l'iris.
inline void poserSecteur(Ecrivain &e,const Reglages &r,float sx,float sy){
 if(r.secteur<=0)return;
 e.forme(0,LUEUR,.34f*r.secteur*r.lumiere);e.u16(rgb565(rvb(0xff2016)));
 e.ici(r.x+150*r.sinus*sx,r.y-150*r.cosinus*sy,16);e.u16(arrondi(94*16*sx));e.u16(arrondi(94*16*sy));e.u16(0);
}
// Le suivi : le regard va vers quelqu'un, les volets disent l'humeur.
inline void poserSuivi(Pose &p,const regard::Pose &q){
 const auto &h=q.e;
 Reglages r;
 r.x=66*q.angle;r.lx=77*q.angle;r.y=r.ly=q.vertical-5;
 r.large=grandF(4,58+q.proche*6+q.taille)/58;r.colere=sature(h.colere);r.joie=sature(h.joie);
 p.sx=p.sy=1;
 Pose::Volets &v=p.volets;
 v.ordinaires();
 const float ouvert=1-q.ferme;
 for(int i=0;i<274;i++){
  const float u=i/213.f,u2=u*u,demi=124-27*u2,pli=h.joie*(-19+61*u2)+5;
  const float a=-(1-h.haut)*demi+h.colere*(69-107*u),b=grandF(a,(1-h.bas)*demi);
  v.courbe[0][i]=pli+(a-5)*ouvert;v.courbe[1][i]=pli+(b-5)*ouvert;
 }
 v.pente=h.inclinaison+.068f*q.angle;
 v.lueur=(.07f+.12f*r.colere)*marche(0,35,v.courbe[1][0]-v.courbe[0][0]);v.lueurX=0;v.lueurR=210;v.ombre=-1;
 v.rase[0]=v.rase[1]=v.raseX=v.raseY=0;
 Ecrivain e(p);
 poserIris(e,r);e.lentille(r);
 e.reperes(marche(-167,-144,v.courbe[0][0]),marche(159,134,v.courbe[1][0]),0x919798);
 e.finir(p,3);
}
// Une scène de jeu, à ms de son début : dix-sept réglages notés soixante fois par seconde
// (Sources/partition.cjs), tirés droit entre deux. Faux s'il n'y en a pas de ce numéro.
inline bool poserScene(Pose &p,int id,unsigned ms){
 const int k=id-40;
 if(k<0||k>=int(sizeof jeu::durees/sizeof *jeu::durees))return false;
 if(ms>=jeu::durees[k])ms=jeu::durees[k]-1;
 const int n=jeu::debut[k]+ms*jeu::IPS/1000;
 const float f=(ms*jeu::IPS%1000)*.001f;
 auto q=[&](int j){const float a=jeu::cles[n][j],b=jeu::cles[n+1][j];return (a+f*(b-a))*((j>=7&&j<=14)?1.f/1024:1.f/64);};
 const float a=q(2),b=q(3),milieu=q(4),arc=q(6),tension=q(7),charge=q(10),pente=tanf(q(5)*(TAU/360));
 Reglages r;
 r.lx=q(0);r.ly=q(1);r.x=q(15);r.y=q(16);r.large=q(8);r.vie=sature(q(9));r.lumiere=sature(q(11));
 r.colere=tension*.55f;r.charge=charge*.75f;r.eclair=charge*.26f;
 r.secteur=q(12)>.002f?q(12):0;r.sinus=q(13);r.cosinus=q(14);
 Moteur::aplatir(r.x,r.y,p.sx,p.sy);
 const bool volets=a<226||b<226;
 Pose::Volets &v=p.volets;
 v.ordinaires();
 float haut=0,bas=0;
 if(volets){
  const float pa=petitF(29,a*.22f),pb=petitF(29,b*.22f);
  for(int i=0;i<274;i++){
   const float u2=i*i*(1/45369.f),joint=milieu+arc*u2;
   v.courbe[0][i]=joint-a+pa*u2+(tension?tension*(54-107*(sqrtf(u2+.009f)-.095f)):0);
   v.courbe[1][i]=joint+b-pb*u2;
  }
  v.pente=pente;
  const float contour=marche(0,35,a+b);v.ombre=contour;
  v.lueur=(.12f+.49f*charge)*contour;v.lueurX=r.lx;v.lueurR=168;
  v.raseX=r.lx;v.raseY=r.ly;
  for(int i=0;i<2;i++){  // plus fort si le bord est près de la lentille
   const float x=petitF(fabsf(r.lx),272),y=v.courbe[i][int(x)]+pente*r.lx;
   const float force=(.13f+.33f*charge)*(1-marche(20,139,fabsf(y-r.ly)))*contour*r.lumiere;
   v.rase[i]=force>.002f?force:0;
  }
  haut=marche(-165,-137,v.courbe[0][0]);bas=marche(166,139,v.courbe[1][0]);
 }
 Ecrivain e(p);
 poserIris(e,r);e.lentille(r);
 poserSecteur(e,r,p.sx,p.sy);
 if(charge>.25f){  // un éclat rase la lentille : trois losanges très plats
  const float g=marche(.25f,1,charge),w=25+170*g,t=q(5)*(TAU/360),c=cosf(t),s=sinf(t);
  for(int j=0;j<3;j++){
   const float u=(j+1)*3.5f*g,x=r.lx,y=r.ly;
   const float l[4][2]={{x-w*c,y-w*s},{x+u*s,y-u*c},{x+w*c,y+w*s},{x-u*s,y+u*c}};
   e.forme(1,DEGRADE,(j?.31f:.93f)*g);e.u16(0xFFFF);  // REFLET
   e.ici(l[0][0],l[0][1],16);e.ici(l[2][0],l[2][1],16);e.points(l,4);
  }
 }
 if(volets)e.reperes(haut,bas,0x909699);
 e.finir(p,1|(volets?2:0)|(r.secteur>0?4:0));
 return true;
}
// L'œil au repos, ses fentes éclairées par les huit LED de l'anneau.
inline void poserAnneau(Pose &p,const Trame &t){
 Reglages r;
 r.vie=0;
 p.sx=p.sy=1;
 Ecrivain e(p);
 e.iris(r,true,[&](int i,Rvb &c,float &force,float &voilee){
  const auto &led=t.c[oeil::secteur(i)];
  c={float(led.r),float(led.g),float(led.b)};force=.84f;voilee=0;
 });
 e.lentille(r);
 e.finir(p,1|4|16);
}
}
