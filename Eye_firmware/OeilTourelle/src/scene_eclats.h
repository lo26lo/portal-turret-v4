#pragma once
// Scène d'essai du compositeur : la pose « pic » des éclats (clip 03 à 967 ms,
// 1 551 éclats), celle du banc vectoriel 03 (epreuve.h et poseBanc.h, repris
// tels quels du banc), composée par couches : l'anneau, le halo et le verre
// (le fond), puis chaque éclat, une traînée et un corps (deux polygones).
#include <string.h>
#include "compositeur.h"
#include "epreuve.h"

namespace compo {
struct Eclats {
 const epreuve::Trait *traits=epreuve::traces;
 int nombre=epreuve::nombre;
 bool formes=true;  // false : le fond seul (pour chronométrer les couches)
 Disque disque;
 Rangement rang;
 // Le verre et ce qui l'entoure (le carré [VERRE0, VERRE1)), calculé une fois :
 // c'est le fond le plus cher par pixel, et il ne bouge pas pendant la pose.
 static constexpr int VERRE0=194,VERRE1=272,COTE=VERRE1-VERRE0;
 uint16_t *verre=nullptr;
 // Tables lues à chaque pixel, recopiées en mémoire interne : la flash passe
 // par le cache que les deux cœurs se partagent.
 uint16_t bloom[1024];uint8_t rouge[1024];int16_t sinus[256];
 Teinte teintes[16];
 static constexpr uint8_t seuil[8]={0,4,1,5,6,2,7,3};

 // Tampons fournis par l'appelant : le cache du verre (COTE x COTE, ou nullptr
 // pour s'en passer), la liste des tranches, l'étendue de chaque éclat, et une
 // copie des éclats en mémoire interne (nombre entrées, ou nullptr : en flash).
 void init(uint16_t *cacheVerre,uint16_t *liste,int capacite,uint8_t (*etendue)[2],epreuve::Trait *copie=nullptr){
  memcpy(bloom,epreuve::bloom,sizeof bloom);memcpy(rouge,epreuve::fractionRouge,sizeof rouge);
  memcpy(sinus,epreuve::sinus,sizeof sinus);
  for(int t=0;t<16;t++)teintes[t].regler(epreuve::teintes[t]);
  if(copie){memcpy(copie,epreuve::traces,nombre*sizeof *copie);traits=copie;}
  rang.attacher(liste,capacite,etendue,nombre);
  verre=cacheVerre;
  if(verre)
   for(int y=VERRE0;y<VERRE1;y++)
    for(int x=VERRE0;x<VERRE1;x++)verre[(y-VERRE0)*COTE+x-VERRE0]=epreuve::Bande::couleur(x,y);
 }
 // Les lignes que l'éclat i peut toucher (sa traînée et son corps).
 void lignes(int i,int &haut,int &bas)const{
  const uint32_t xy=traits[i].position,f=traits[i].forme;
  const int y=((xy>>12)&4095)*2,a=f&255;
  const int h=(((f>>8)&255)*8+1)/3,r=(((f>>24)&63)*8+1)/3;
  const int ty=y+((sinus[(a+64)&255]*h)>>8),m=2*r+8;
  haut=petit(y-m,ty)>>4;bas=grand(y+m,ty)>>4;
 }
 // Une fois par image, avant la première bande.
 bool preparer(){return rang.ranger(nombre,[this](int i,int &h,int &b){lignes(i,h,b);});}

 // L'anneau hors du disque : `taille` pixels de la couronne en flash (RLE,
 // masque.S), depuis l'entrée `indice` moins `saut` pixels (epreuve::Bande::bord).
 static COMPO_DEV void bord(uint16_t *dst,int taille,int indice,int saut){
  const uint8_t *p=::masque+3*indice;
  while(taille>0){
   int n=p[0]-saut;
   if(n<=0){saut-=p[0];p+=3;continue;}
   n=petit(taille,n);taille-=n;
   const uint16_t c=uint16_t(p[1]|(p[2]<<8));
   while(n--)*dst++=c;
   saut=0;p+=3;
  }
 }
 // Le halo seul (table radiale et tramage du rouge), colonnes [xa, xb) de la ligne y.
 COMPO_DEV void table(uint16_t *ligne,int y,int xa,int xb)const{
  const int v=2*y-465;
  int u=2*xa-465,r2=u*u+v*v;
  const uint8_t *s=seuil+4*(y&1);
  for(int x=xa;x<xb;x++,r2+=4*u+4,u+=2){
   if(r2>=4*19456){ligne[x]=bloom[1023];continue;}
   const int i=r2<12288?r2>>4:768+((r2-12288)>>8);
   ligne[x]=uint16_t(bloom[i]+(((int(s[x&3])-int(rouge[i]))>>31)&0x800));
  }
 }
 // Le halo de la ligne y, colonnes [xa, xb) : ligne[x]. Le verre (rayon 38) et
 // le reflet au-dessus de lui passent par le calcul complet du banc, le reste par la table.
 COMPO_DEV void halo(uint16_t *ligne,int y,int xa,int xb)const{
  int s0=xb,s1=xb;
  if(y>=194&&y<272){s0=193;s1=273;}     // le verre, et le reflet sur ces lignes
  else if(y<=213){s0=197;s1=243;}        // le reflet seul
  const int a=petit(xb,grand(xa,s0)),b=petit(xb,grand(a,s1));
  table(ligne,y,xa,a);
  for(int x=a;x<b;x++)ligne[x]=epreuve::Bande::couleur(x,y);
  table(ligne,y,b,xb);
 }
 // Le fond des lignes [y0, y0+n), colonnes [x0, x1) : le même que celui
 // d'epreuve::Bande::tranche, pixel pour pixel.
 COMPO_DEV void fond(int y0,int n,uint16_t *sortie,int x0,int x1)const{
  const uint16_t loin=bloom[1023];
  for(int y=y0;y<y0+n;y++){
   const auto &l=epreuve::cadre[y];
   const int g=233-l.demi,d=233+l.demi;
   uint16_t *dst=sortie+(y-y0)*(x1-x0),*ligne=dst-x0;
   if(g>x0)bord(dst,petit(g,x1)-x0,l.g,l.sautG+x0);
   const int debutX=grand(x0,g),h=petit(x1,d);
   const int dy=2*y-465,bout=4*19456-dy*dy;
   const int demi=bout>0?int(sqrtf(float(bout))*.5f+1):0;
   const int xa=petit(h,233-demi),xb=petit(h,233+demi);
   int x=debutX;
   for(;x<xa;x++)ligne[x]=loin;
   if(x<xb){
    if(verre&&y>=VERRE0&&y<VERRE1&&x<VERRE1&&xb>VERRE0){
     const int a=grand(x,VERRE0),b=petit(xb,VERRE1);
     halo(ligne,y,x,a);
     memcpy(ligne+a,verre+(y-VERRE0)*COTE+(a-VERRE0),(b-a)*2);
     halo(ligne,y,b,xb);
    }else halo(ligne,y,x,xb);
    x=xb;
   }
   for(;x<h;x++)ligne[x]=loin;
   if(x1>d){const int xd=grand(x0,d);bord(dst+xd-x0,x1-xd,l.d,l.sautD+xd-d);}
  }
 }
 // L'éclat i sur les lignes [r0, r1) : sa traînée (ajoutée), puis son corps
 // (ajouté, ou posé dessus pour les teintes 8 à 15). P fournit le fond et les
 // polygones (Direct, ou une copie en IRAM pour le cœur 0).
 template<class P> COMPO_DEV void eclat(const Cible &c,int i,int r0,int r1)const{
  const uint32_t xy=traits[i].position,f=traits[i].forme;
  const int x=(xy&4095)*2,y=((xy>>12)&4095)*2;
  int a=f&255;
  const int h=(((f>>8)&255)*8+1)/3,r=(((f>>24)&63)*8+1)/3;
  int co=sinus[(a+64)&255],si=sinus[a];
  const int ty=y+((co*h)>>8);
  const int ton=(xy>>24)&15,k=((xy>>28)*32+7)/15;
  int w=(r*10)>>4;
  const Sommet trainee[3]={{x-((co*w-si*r)>>8),y-((si*w+co*r)>>8)},
                           {x+((co*w+si*r)>>8),y+((si*w-co*r)>>8)},
                           {x-((si*h)>>8),ty}};
  P::ajout(c,disque,r0,r1,trainee,3,teintes[ton<8?0:ton],(k*14+16)>>5);
  a=(f>>16)&255;co=sinus[(a+64)&255];si=sinus[a];
  w=(r*(15+int(f>>30)*16)+32)>>6;
  auto point=[&](int u,int v){return Sommet{x+((co*w*u-si*r*v+8192)>>14),y+((si*w*u+co*r*v+8192)>>14)};};
  const Sommet corps[4]={point(-58,-45),point(56,-93),point(34,37),point(-14,82)};
  if(ton<8)P::ajout(c,disque,r0,r1,corps,4,teintes[ton],k);
  else P::dessus(c,disque,r0,r1,corps,4,teintes[ton],k);
 }
 // Remplisseur de bandes : le fond, puis les éclats de chaque tranche touchée.
 template<class P> COMPO_DEV void remplir(int y0,int n,uint16_t *dst,int x0,int x1)const{
  if(n<=0||x1<=x0)return;
  P::fond(*this,y0,n,dst,x0,x1);
  if(!formes)return;
  const Cible c{dst,y0,n,x0,x1};
  for(int t=grand(0,tranche(y0));t<TRANCHES&&debutTranche(t)<y0+n;t++){
   const int r0=grand(y0,debutTranche(t)),r1=petit(y0+n,debutTranche(t+1));
   for(int k=rang.debut[t];k<rang.debut[t+1];k++)eclat<P>(c,rang.liste[k],r0,r1);
  }
 }
};
// Le fond et les polygones en fonctions à part, en flash (ou sur le PC). L'œil
// en fait une seconde copie en IRAM pour le cœur 0 (ecran.cpp).
struct Direct {
 static __attribute__((noinline)) void fond(const Eclats &e,int y0,int n,uint16_t *d,int x0,int x1){e.fond(y0,n,d,x0,x1);}
 static __attribute__((noinline)) void ajout(const Cible &c,const Disque &disque,int r0,int r1,const Sommet *p,int nb,
                                             const Teinte &t,int opacite){polygoneMode<true>(c,disque,r0,r1,p,nb,t,opacite);}
 static __attribute__((noinline)) void dessus(const Cible &c,const Disque &disque,int r0,int r1,const Sommet *p,int nb,
                                              const Teinte &t,int opacite){polygoneMode<false>(c,disque,r0,r1,p,nb,t,opacite);}
};
}
