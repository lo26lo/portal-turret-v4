#pragma once
#include "rendu.h"
#include "poseBanc.h"

// Poses d'essai du clip 03. Les listes en .rodata sont lues en flash.
// Chaque appel possède uniquement sa destination et des variables automatiques.
// Aucun cache à initialiser, même lors de deux premiers appels concurrents.
namespace epreuve {
using oeil::interp;
inline int petit(int a,int b){return a<b?a:b;}
inline int grand(int a,int b){return a>b?a:b;}
inline int borne(int v){return v<0?0:v>32?32:v;}
struct Point {int x,y;};
struct Intervalle {int16_t g,d;};
struct Pose {
 const Trait *traits;
 const uint16_t *bornes,*series;
 int compte,instant;
 const char *nom;
};
inline constexpr Pose pic{traces,bornesPic,seriesPic,nombre,tempsMs,"pic"};
inline constexpr Pose moyen{tracesMoy,bornesMoy,seriesMoy,nombreMoyen,tempsMoyen,"moyenne"};
inline constexpr Pose leger{traces,bornesLeger,seriesLeger,nombreLeger,tempsMs,"leger"};
struct Bande {
 uint16_t *const sortie;
 const Pose &pose=pic;
 static void bord(uint16_t *dst,int taille,int indice,int saut){
  const auto *p=::masque+3*indice;
  while(taille>0){
   int n=p[0]-saut;
   if(n<=0){saut-=p[0];p+=3;continue;}
   n=petit(taille,n);taille-=n;
   uint16_t c=p[1]|(p[2]<<8);
   while(n--)*dst++=c;
   saut=0;p+=3;
  }
 }
 static inline __attribute__((always_inline)) uint16_t couleur(int x,int y,int radius=rayon32){
  // Géométrie évaluée au centre du pixel. Le pas radial est plus fin près du verre.
  int u=2*x-465,v=2*y-465,r2=u*u+v*v;
  if(r2>=4*19456)return bloom[1023];
  // Tramage fixe de la lueur rouge pour adoucir les paliers sur 5 bits.
  constexpr uint8_t seuil[8]={0,4,1,5,6,2,7,3};
  const int i=r2<12288?r2>>4:768+((r2-12288)>>8);
  uint16_t c=bloom[i];
  if(fractionRouge[i]>seuil[(x&3)+4*(y&1)])c+=0x800;
  if(r2>4*38*38){
   if(u<20&&u>-72&&v<-38){
    int e=abs(r2-7160);if(e<440)c=interp(c,0xfeb9,petit(19,(440-e)>>4));
   }
   return c;
  }
  // Couverture sur un pixel au bord de la pupille, comme pour le suivi.
  const int ri=(radius-16)*(radius-16),re=(radius+16)*(radius+16);
  const int d=r2*256;
  if(d>=re)return c;
  int gx=8*u-11,gy=8*v+73;
  constexpr int r=rayon32*59/100;
  int k=((gx*gx+gy*gy)*511)/(r*r);
  uint16_t a=verre[petit(k,511)];
  const int bande=radius-72;
  if(d>bande*bande)a=interp(a,0xfa48,petit(26,(d-bande*bande)/2048));
  // Arc spéculaire, petite réflexion blanche et contre-jour.
  if(u<11&&v<-11){
   int z=(u+7)*(u+7)+(v+2)*(v+2);
   int w=(u-8)*(u-8)+(v-14)*(v-14);
   int f=petit(borne((2780-z)>>3),borne((w-4140)>>3));
   f=petit(f,borne((-15-v)*16));
   if(f)a=interp(a,0xffde,(f*25)>>5);
   int l=(u+28)*(u+28)+(v+35)*(v+35);
   if(l<43)a=interp(a,0xffff,borne((43-l)*3));
  }
  if(v>23&&u>16&&r2>2750&&r2<3570)
   a=interp(a,0xffdb,petit(17,borne((413-abs(r2-3160))>>3)));
  return d<=ri?a:interp(c,a,((re-d)*32)/(re-ri));
 }
 // Addition saturée des 3 canaux sans les extraire pixel par pixel.
 static inline uint16_t lumiere(uint16_t fond,uint16_t c,int a,bool add){
  if(!add)return a>=32?teintes[c]:interp(fond,teintes[c],a);
  // Le vert est séparé pour éviter la propagation de la retenue du bleu.
  unsigned v=addition[c*33+a];
  unsigned rb=(fond&0xf81fu)+(v&0xf81fu),g=(fond&0x7e0u)+(v&0x7e0u);
  unsigned dep=rb&0x10020u;
  return uint16_t((rb&0xf81fu)|(dep-(dep>>5))|petit(g,0x7e0));
 }
 // Flancs d'un polygone convexe. Deux demi-lignes en Y, 16 fractions en X.
 // Chaque pente est déterminée depuis les sommets absolus, y compris au
 // milieu d'un éclat qui traverse la limite de deux tâches.
 void polygone(const Point *p,int nb,uint16_t col,int op,bool add,
               int y0,int n,int x0,int x1,int voie)const{
  int haut=p[0].y,bas=haut;
  for(int i=1;i<nb;i++){haut=petit(haut,p[i].y);bas=grand(bas,p[i].y);}
  const int pas=voie<0?1:2;
  int yA=grand(y0,haut>>4),yB=petit(y0+n,(bas+15)>>4);
  if(voie>=0)yA+=(yA^voie)&1;
  if(yA>=yB)return;
  int16_t bords[2][64];
  for(int j=0;j<2*(yB-yA);j+=2*pas){
   bords[0][j]=bords[0][j+1]=32767; bords[1][j]=bords[1][j+1]=-32767;
  }
  for(int i=0;i<nb;i++){
   Point a=p[i],b=p[i+1==nb?0:i+1];
   // Tracés convexes, enroulés dans le sens horaire dans les coordonnées écran.
   // Une arête descendante fixe la droite, une montante la gauche.
   const int cote=a.y<b.y;
   if(!cote){Point t=a;a=b;b=t;}
   int u=grand(yA*2,(a.y+3)>>3),fin=petit(yB*2,(b.y+3)>>3);
   if(pas==2&&(((u/2)^voie)&1))u+=2-(u&1);
   if(fin<=u)continue;
   int pente=(b.x-a.x)*4096/(b.y-a.y);
   int x=a.x*4096+(u*8+4-a.y)*pente+2048;
   int16_t *h=bords[cote];
   const int ds=pente*8,dy=pas*2;
   int j=u-yA*2,stop=fin-yA*2;
   // Écrire les deux sous-lignes ensemble. Aucun travail sur la parité voisine.
   if(j&1){h[j]=x>>12;j+=dy-1;x+=ds*(dy-1);}
   for(;j+1<stop;j+=dy,x+=ds*dy){
    h[j]=x>>12;h[j+1]=(x+ds)>>12;
   }
   if(j<stop)h[j]=x>>12;
  }
  for(int y=yA;y<yB;y+=pas){
   int j=2*(y-yA);
   Intervalle a{bords[0][j],bords[1][j]},b{bords[0][j+1],bords[1][j+1]};
   const int w=cadre[y].demi;
   int g=grand(grand(233-w,x0),petit(a.g,b.g)>>4);
   int d=petit(petit(233+w,x1),(grand(a.d,b.d)+15)>>4);
   uint16_t *dst=sortie+(y-y0)*(x1-x0);
   for(int x=g;x<d;x++){
    const int l=x*16;
    int couverture=grand(0,petit(a.d,l+16)-grand(a.g,l))
                  +grand(0,petit(b.d,l+16)-grand(b.g,l));
    if(x==233-w||x==232+w){
     int dx=2*x-465,dy=2*y-465;
     couverture=petit(couverture,borne((427*427-dx*dx-dy*dy)*32/(427*427-425*425)));
    }
    if(couverture)dst[x-x0]=lumiere(dst[x-x0],col,(op*couverture+16)>>5,add);
   }
  }
 }
 // Le générateur calcule ces séries une fois par pose. Un mot par
 // suite contiguë de 1 à 32 indices. L'ordre de superposition est conservé.
 void morceaux(int y0,int n,int x0,int x1,int voie)const{
  int bloc=(y0-20)/32;
  int premier=pose.bornes[bloc],fin=pose.bornes[bloc+1];
  for(int serie=premier;serie<fin;serie++){
   unsigned code=pose.series[serie];
   int debut=code&2047,limite=debut+1+(code>>11);
   for(int i=debut;i<limite;i++){
    const uint32_t xy=pose.traits[i].position,f=pose.traits[i].forme;
    int x=(xy&4095)*2,y=((xy>>12)&4095)*2;
    int a=f&255,h=(((f>>8)&255)*8+1)/3,r=(((f>>24)&63)*8+1)/3;
    int c=sinus[(a+64)&255],s=sinus[a];
    const int ty=y+((c*h)>>8),m=2*r+8;
    if(petit(y-m,ty)>=16*(y0+n)||grand(y+m,ty)<16*y0)continue;
    int ton=(xy>>24)&15,k=((xy>>28)*32+7)/15;
    int w=(r*10)>>4;
    Point p[4]={{x-((c*w-s*r)>>8),y-((s*w+c*r)>>8)},
                {x+((c*w+s*r)>>8),y+((s*w-c*r)>>8)},
                {x-((s*h)>>8),ty},{}};
    polygone(p,3,ton<8?0:ton,(k*14+16)>>5,true,y0,n,x0,x1,voie);
    a=(f>>16)&255;c=sinus[(a+64)&255];s=sinus[a];
    w=(r*(15+int(f>>30)*16)+32)>>6;
    auto point=[=](int u,int v)->Point{
     return {x+((c*w*u-s*r*v+8192)>>14),y+((s*w*u+c*r*v+8192)>>14)};
    };
    p[0]=point(-58,-45);p[1]=point(56,-93);p[2]=point(34,37);p[3]=point(-14,82);
    polygone(p,4,ton,k,ton<8,y0,n,x0,x1,voie);
   }
  }
 }
 // La pose intermédiaire retrouve ses paupières et la même lentille.
 static void volets(uint16_t *dst,int y,int x0,int l,int h){
  int dy=32*y+16-milieu32,dist=abs(dy),ky=(y-78)*(y-78);
  if(dist<ouverture[212]-592)return;
  for(int x=l;x<h;x++){
   int u=x>=233?x-233:232-x;
   int b=dist-ouverture[u];if(b<=-592)continue;
   uint16_t &v=dst[x-x0];
   int k=petit(255,((ky+(x-154)*(x-154))*255)/140625);
   uint16_t c=coque[k];
   if(b>=80){
    v=c;
    if(y>=50&&y<=65&&u<17){
     int z=(2*x-466+y-50+20)%20;
     if(z<0)z+=20;
     v=interp(c,0x8c91,borne((4-petit(z,20-z))*16));
    }else if(y>=408&&y<414&&u<12)v=0x31c7;
    continue;
   }
   if(b>-592)v=interp(v,0,petit(15,(b+592)>>1));
   if(b>-320)v=interp(v,0x1082,borne(b+320));
   if(b>-16)v=interp(v,c,borne(b+16));
   if(abs(b)<80)v=interp(v,dy<0?0xadb6:0xffff,borne(80-abs(b)));
   if(dy<0&&abs(b)<38)v=interp(v,0x31a7,borne(38-abs(b)));
  }
 }
 // Même intervalle DMA pour les deux tâches. Chaque tâche ne lit et n'écrit
 // que ses propres lignes. -1 parcourt toutes les lignes sur un seul cœur.
 void tranche(int y0,int n,int x0,int x1,int voie)const{
  const bool paupieres=pose.traits==tracesMoy;
  int y=y0+(voie<0?0:((y0^voie)&1));
  for(;y<y0+n;y+=(voie<0?1:2)){
   const auto &l=cadre[y];
   const int g=233-l.demi,d=233+l.demi;
   uint16_t *dst=sortie+(y-y0)*(x1-x0);
   if(g>x0)bord(dst,petit(g,x1)-x0,l.g,l.sautG+x0);
   const int debutX=grand(x0,g),h=petit(x1,d);
   // En dehors du halo, le fond du disque est uni.
   int dy=2*y-465;
   int bout=4*19456-dy*dy;
   int demi=bout>0?int(sqrtf(float(bout))*.5f+1):0;
   int x=debutX;
   for(;x<petit(h,233-demi);x++)dst[x-x0]=bloom[1023];
   for(;x<petit(h,233+demi);x++)dst[x-x0]=couleur(x,y,paupieres?rayonMoyen:rayon32);

   for(;x<h;x++)dst[x-x0]=bloom[1023];
   if(paupieres)volets(dst,y,x0,debutX,h);
   if(x1>d){int x=grand(x0,d);bord(dst+x-x0,x1-x,l.d,l.sautD+x-d);}
  }
  if(y0>=20&&y0<446)morceaux(y0,n,x0,x1,voie);
 }
 // Les limites physiques des bandes sont 20, 52, ..., 436, 446.
 // Scinder aussi les envois plein écran et les fenêtres arbitraires à ces limites.
 void lignes(int y0,int n,int x0,int x1,int voie=-1)const{
  if(n<=0||x1<=x0)return;
  for(int j=0;j<n;){
   int y=y0+j;
   int fin=y<20?20:y>=446?466:petit(446,20+((y-20)/32+1)*32);
   int nb=petit(fin-y,n-j);
   Bande{sortie+j*(x1-x0),pose}.tranche(y,nb,x0,x1,voie);
   j+=nb;
  }
 }
};
using Remplir=void(*)(int,int,uint16_t*,int,int);
template<const Pose &P>
inline void remplir(int y0,int n,uint16_t *dst,int x0,int x1){
 Bande{dst,P}.lignes(y0,n,x0,x1);
}
inline const Pose *identifier(Remplir f){
 if(f==remplir<pic>)return &pic;
 if(f==remplir<moyen>)return &moyen;
 if(f==remplir<leger>)return &leger;
 return nullptr;
}
}
