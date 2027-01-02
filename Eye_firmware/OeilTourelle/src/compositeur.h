#pragma once
// Les éclats des clips 03 et 13 (jusqu'à 1 600 par image) : des polygones convexes lissés,
// une couleur, une opacité, ajoutés ou posés dessus.
//
// Une fois par image, Rangement::ranger classe les formes par tranche de 16
// lignes (un tri par comptage qui garde l'ordre de superposition). Les tranches
// tombent sur les demi-bandes du disque (20, 36, 52...) : chaque cœur compose la
// sienne sans rien partager, et une forme ne se met en place deux fois que si
// elle est à cheval sur deux tranches.
//
// Le lissage : deux sous-lignes par ligne, couverture au seizième de pixel en
// largeur. Histoire et mesures : docs/oeil-compositeur.md.
#include <stdint.h>
#include <math.h>
#include "rendu.h"

#define COMPO_DEV inline __attribute__((always_inline))
namespace compo {
using oeil::W;
COMPO_DEV int petit(int a,int b){return a<b?a:b;}
COMPO_DEV int grand(int a,int b){return a>b?a:b;}
COMPO_DEV int borne(int v){return v<0?0:v>32?32:v;}

// Les tranches de 16 lignes [16t-12, 16t+4) : la tranche 2 est [20, 36).
constexpr int DECALAGE=12,TRANCHES=(W+DECALAGE+15)>>4;
COMPO_DEV int tranche(int y){return (y+DECALAGE)>>4;}
COMPO_DEV int debutTranche(int t){return 16*t-DECALAGE;}

// Le disque visible : sur chaque ligne, ses premier et dernier pixels. Les formes
// s'arrêtent à son bord, lissé sur un pixel.
struct Disque {
 int16_t g[W],d[W];
 float x2=0,y2=0,R2=0,pas=1;  // en demi-pixels : son centre, le carré de son rayon un demi-pixel plus loin
 void regler(float x,float y,float r){
  x2=2*x;y2=2*y;R2=(2*r+1)*(2*r+1);pas=8*r;
  for(int l=0;l<W;l++){
   const float h=r*r-(l+.5f-y)*(l+.5f-y),demi=h>0?sqrtf(h):0;
   g[l]=int16_t(h>0?grand(0,int(ceilf(x-demi-.5f))):W);d[l]=int16_t(h>0?petit(W-1,int(floorf(x+demi-.5f))):-1);
  }
 }
 // La part couverte d'un pixel de ce bord, de 0 à 32 : tout à un demi-pixel dedans, rien à un demi-pixel dehors.
 COMPO_DEV int part(int c,int l)const{
  const float dx=2*c+1-x2,dy=2*l+1-y2;
  return borne(int((R2-dx*dx-dy*dy)*32/pas));
 }
};

// Couleur RGB565 multipliée par a/32 (0 à 32), canal par canal, arrondie.
COMPO_DEV uint16_t attenuer(uint32_t c,unsigned a){
 uint32_t s=(c|(c<<16))&0x07e0f81fu;
 s=((s*a+0x02008010u)>>5)&0x07e0f81fu;
 return uint16_t(s|(s>>16));
}
// Somme saturée de deux couleurs RGB565, sans extraire les canaux un à un.
COMPO_DEV uint16_t ajouter(uint32_t fond,uint32_t v){
 const uint32_t rb=(fond&0xf81fu)+(v&0xf81fu),g=(fond&0x7e0u)+(v&0x7e0u),dep=rb&0x10020u;
 return uint16_t((rb&0xf81fu)|(dep-(dep>>5))|(g<0x7e0u?g:0x7e0u));
}
// Mélange RGB565 de a et b à w/32, les trois canaux espacés sur 32 bits (oeil::interp).
COMPO_DEV uint16_t melanger(uint32_t a,uint32_t b,unsigned w){
 constexpr uint32_t masque=0x07e0f81f;
 a=(a|(a<<16))&masque;b=(b|(b<<16))&masque;
 const uint32_t v=(((32-w)*a+w*b)>>5)&masque;
 return uint16_t(v|(v>>16));
}
// Une couleur et ses 33 niveaux atténués (0 à 32/32), calculés une fois : la
// boucle des pixels ajoutés lit le sien au lieu de le calculer.
struct Teinte {
 uint16_t couleur,niveaux[33];
 void regler(uint16_t c){couleur=c;for(int a=0;a<=32;a++)niveaux[a]=attenuer(c,a);}
};
struct Sommet {int x,y;};  // au seizième de pixel, sens horaire à l'écran
// Où composer : les lignes [y0, y0+n) de l'écran, colonnes [x0, x1), dans dst
// (x1-x0 pixels par ligne).
struct Cible {uint16_t *dst;int y0,n,x0,x1;};

// Un pixel recouvert à a/32 (a de 0 à 32).
template<bool AJOUT>
COMPO_DEV void peindre(uint16_t &v,const Teinte &t,int a){
 if(AJOUT)v=ajouter(v,t.niveaux[a]);
 else v=a>=32?t.couleur:melanger(v,t.couleur,a);
}
// Couverture d'un pixel (l = 16x) par les deux sous-lignes [ag, ad) et [bg, bd), de 0 à 32.
COMPO_DEV int couverture(int l,int ag,int ad,int bg,int bd){
 return grand(0,petit(ad,l+16)-grand(ag,l))+grand(0,petit(bd,l+16)-grand(bg,l));
}
// Les pixels [xa, xb) d'une ligne, couverts en partie, sans branchement : une
// couverture nulle peint au niveau 0, qui ne change rien.
template<bool AJOUT>
COMPO_DEV void partiels(uint16_t *ligne,int xa,int xb,int ag,int ad,int bg,int bd,const Teinte &t,int opacite){
 for(int x=xa;x<xb;x++)peindre<AJOUT>(ligne[x],t,(opacite*couverture(x*16,ag,ad,bg,bd)+16)>>5);
}
// Le pixel du bord du disque.
template<bool AJOUT>
COMPO_DEV void bordDisque(uint16_t *ligne,const Disque &disque,int x,int y,int ag,int ad,int bg,int bd,const Teinte &t,int opacite){
 const int cv=petit(couverture(x*16,ag,ad,bg,bd),disque.part(x,y));
 if(cv)peindre<AJOUT>(ligne[x],t,(opacite*cv+16)>>5);
}

// Un polygone convexe (nb <= 4 sommets) sur les lignes [r0, r1) de la cible,
// seize lignes à la fois (les bornes des sous-lignes tiennent dans la pile).
template<bool AJOUT>
COMPO_DEV void polygoneMode(const Cible &c,const Disque &disque,int r0,int r1,const Sommet *p,int nb,
                            const Teinte &t,int opacite){
 int haut=p[0].y,bas=haut;
 for(int i=1;i<nb;i++){haut=petit(haut,p[i].y);bas=grand(bas,p[i].y);}
 const int large=c.x1-c.x0;
 const uint16_t couleur=t.couleur,plein=AJOUT?t.niveaux[opacite]:couleur;  // à pleine couverture
 for(int yA=grand(r0,haut>>4),fin=petit(r1,(bas+15)>>4);yA<fin;yA+=16){
  const int yB=petit(fin,yA+16);
  // Bornes gauche et droite de chaque sous-ligne (y = 8u+4), au seizième de pixel.
  int16_t gauche[32],droite[32];
  for(int j=0;j<2*(yB-yA);j++){gauche[j]=32767;droite[j]=-32767;}
  for(int i=0;i<nb;i++){
   Sommet a=p[i],b=p[i+1==nb?0:i+1];
   // Une arête qui descend borne la droite, une qui monte la gauche.
   const bool descend=a.y<b.y;
   if(!descend){const Sommet s=a;a=b;b=s;}
   const int u=grand(2*yA,(a.y+3)>>3),stop=petit(2*yB,(b.y+3)>>3);
   if(stop<=u)continue;
   const int pente=(b.x-a.x)*4096/(b.y-a.y);
   int x=a.x*4096+(u*8+4-a.y)*pente+2048;
   int16_t *bord=descend?droite:gauche;
   for(int j=u-2*yA;j<stop-2*yA;j++,x+=8*pente)bord[j]=int16_t(x>>12);
  }
  for(int y=yA;y<yB;y++){
   const int j=2*(y-yA),ag=gauche[j],ad=droite[j],bg=gauche[j+1],bd=droite[j+1];
   const int bordG=disque.g[y],bordD=disque.d[y];
   int g=grand(grand(bordG,c.x0),petit(ag,bg)>>4);
   int d=petit(petit(bordD+1,c.x1),(grand(ad,bd)+15)>>4);
   if(g>=d)continue;
   uint16_t *ligne=c.dst+(y-c.y0)*large-c.x0;  // ligne[x] pour x de x0 à x1-1
   // Les deux pixels du bord du disque à part : la boucle n'a plus à les guetter.
   if(g==bordG)bordDisque<AJOUT>(ligne,disque,g++,y,ag,ad,bg,bd,t,opacite);
   if(d-1==bordD&&d-1>=g)bordDisque<AJOUT>(ligne,disque,--d,y,ag,ad,bg,bd,t,opacite);
   // Couvert par les deux sous-lignes : opacité constante.
   int pg=grand((grand(ag,bg)+15)>>4,g),pd=petit(petit(ad,bd)>>4,d);
   if(pg>=pd)pg=pd=d;
   partiels<AJOUT>(ligne,g,pg,ag,ad,bg,bd,t,opacite);
   if(AJOUT)for(int x=pg;x<pd;x++)ligne[x]=ajouter(ligne[x],plein);
   else if(opacite>=32)for(int x=pg;x<pd;x++)ligne[x]=couleur;
   else for(int x=pg;x<pd;x++)ligne[x]=melanger(ligne[x],couleur,opacite);
   partiels<AJOUT>(ligne,pd,d,ag,ad,bg,bd,t,opacite);
  }
 }
}

// Le classement des formes d'une image par tranche, refait à chaque image.
struct Rangement {
 uint16_t debut[TRANCHES+1]={};
 uint16_t *liste=nullptr;    // indices des formes, tranche après tranche
 uint8_t (*etendue)[2]=nullptr;  // première et dernière tranche de chaque forme
 int formes=0,capacite=0,places=0;  // places : entrées de la dernière image
 // Les tampons, en mémoire interne si possible (fournis par l'appelant).
 void attacher(uint16_t *l,int cap,uint8_t (*e)[2],int nb){liste=l;capacite=cap;etendue=e;formes=nb;}
 // etendue(i, haut, bas) : la forme i touche au plus les lignes [haut, bas].
 // false si la liste déborde : aucune forme cette fois (le fond seul).
 template<class F> bool ranger(int n,F lignes){
  if(n>formes)n=formes;
  int compte[TRANCHES]={};
  for(int i=0;i<n;i++){
   int haut,bas;lignes(i,haut,bas);
   int t0=grand(0,tranche(haut)),t1=petit(TRANCHES-1,tranche(bas));
   if(t0>t1){t0=1;t1=0;}  // hors de l'écran : nulle part
   etendue[i][0]=uint8_t(t0);etendue[i][1]=uint8_t(t1);
   for(int t=t0;t<=t1;t++)++compte[t];
  }
  int total=0;
  for(int t=0;t<TRANCHES;t++){const int k=compte[t];compte[t]=total;total+=k;}
  places=total;
  if(total>capacite){for(auto &d:debut)d=0;return false;}
  for(int t=0;t<TRANCHES;t++)debut[t]=uint16_t(compte[t]);
  debut[TRANCHES]=uint16_t(total);
  for(int i=0;i<n;i++)
   for(int t=etendue[i][0];t<=etendue[i][1];t++)liste[compte[t]++]=uint16_t(i);
  return true;
 }
};
}
