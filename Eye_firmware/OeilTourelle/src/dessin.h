#pragma once
#include "animation.h"
#include "couches.h"
#include "rendu.h"
#define OEIL_DEV inline __attribute__((always_inline))
namespace regard {
constexpr int W=466,C=233,V=144,rayon=213;
OEIL_DEV int petit(int a,int b){return a<b?a:b;}
OEIL_DEV int grand(int a,int b){return a>b?a:b;}
// Ce que montre une bande de l'écran, pour ne renvoyer que ce qui change
// (rafraichirDisque, ecran.cpp) : une empreinte, la même voulant dire les mêmes
// pixels (0 : inconnue), et les colonnes [g, d) où il y a autre chose que les
// volets et le cadre, qui ne bougent jamais.
struct Vue {uint32_t marque=0;int g=0,d=W;};
constexpr uint32_t VOLETS=1;  // l'empreinte d'une bande de volets seuls
// Empreinte d'une suite de mots (FNV-1a par mot).
OEIL_DEV uint32_t marquer(uint32_t h,uint32_t v){return (h^v)*16777619u;}
OEIL_DEV uint32_t marquer(uint32_t h,float v){uint32_t u;memcpy(&u,&v,4);return marquer(h,u);}

// Une ligne de la lentille (la pupille) : la texture du verre (V x V, à pas
// constant, interpolée au 1/32) centrée au sous-pixel, son bord lissé.
struct LigneLentille {
 const uint16_t *texture;
 unsigned wv=0;
 int32_t u0,pas;
 float cx,dy2,dedans2,dehors2,rDehors;
 int g=1,d=0;    // colonnes [g, d) où elle peut couvrir un pixel
 int gi=0,di=0;  // colonnes [gi, di) où elle le couvre en entier
 // t : la ligne de texture en virgule fixe 16.16 ; dy : l'écart au centre en pixels.
 OEIL_DEV LigneLentille(const uint16_t *verre,float cx,float dy,float r,int32_t pas,int32_t t)
  :texture(verre),pas(pas),cx(cx),dy2(dy*dy),rDehors(r+.5f){
  const float rDedans=r-.5f;
  dedans2=rDedans*rDedans;dehors2=rDehors*rDehors;
  u0=72*65536-int32_t(lroundf(cx*pas));
  if(dy2>=dehors2)return;
  const float demi=sqrtf(dehors2-dy2);
  g=int(floorf(cx-demi));d=int(ceilf(cx+demi))+1;
  texture=verre+(t>>16)*V;wv=(t>>11)&31;
  gi=di=d;
  if(dy2>dedans2)return;
  // L'intérieur, ajusté au pixel par le même test que le bord.
  const float dans=sqrtf(dedans2-dy2);
  gi=grand(g,int(ceilf(cx-dans)));di=petit(d,int(floorf(cx+dans))+1);
  while(gi>g&&interieur(gi-1))--gi;
  while(gi<di&&!interieur(gi))++gi;
  while(di<d&&interieur(di))++di;
  while(di>gi&&!interieur(di-1))--di;
  if(gi>=di)gi=di=d;
 }
 OEIL_DEV bool interieur(int i)const{const float ddx=i-cx;return ddx*ddx+dy2<=dedans2;}
 static constexpr uint32_t CANAUX=0x07e0f81f;  // les trois canaux espacés (oeil::interp)
 static OEIL_DEV uint32_t etaler(uint32_t c){return (c|(c<<16))&CANAUX;}
 static OEIL_DEV uint32_t entre(uint32_t a,uint32_t b,unsigned w){return (((a<<5)+w*(b-a))>>5)&CANAUX;}
 OEIL_DEV uint16_t verre(int i)const{
  const int32_t t=u0+i*pas;const unsigned u=(t>>11)&31;
  const uint16_t *p=texture+(t>>16);
  return oeil::interp(oeil::interp(p[0],p[1],u),oeil::interp(p[V],p[V+1],u),wv);
 }
 // dst[i] pour [a, b) dans l'intérieur : comme verre(i), les canaux restant
 // espacés d'une interpolation à l'autre et les texels d'un pixel au suivant.
 OEIL_DEV void remplir(uint16_t *dst,int a,int b)const{
  int32_t t=u0+a*pas;int j=-2;
  uint32_t a0=0,a1=0,b0=0,b1=0;
  for(int i=a;i<b;i++,t+=pas){
   const int k=t>>16;const unsigned u=(t>>11)&31;
   if(k!=j){
    const uint16_t *p=texture+k;
    if(k==j+1){a0=a1;b0=b1;}else{a0=etaler(p[0]);b0=etaler(p[V]);}
    a1=etaler(p[1]);b1=etaler(p[V+1]);j=k;
   }
   const uint32_t c=entre(entre(a0,a1,u),entre(b0,b1,u),wv);
   dst[i]=uint16_t(c|(c>>16));
  }
 }
 // La part du pixel i couverte, de 0 à 32 ; négatif si le pixel est dehors.
 OEIL_DEV int part(int i)const{
  const float ddx=i-cx,d2=ddx*ddx+dy2;
  if(d2>=dehors2)return -1;
  const int p=int((rDehors-sqrtf(d2))*32+.5f);
  return p<0?0:p>32?32:p;
 }
};

struct Calques {
 uint16_t *iris,*verre,*coque;
 int16_t bord[W]{},haut[W]{},bas[W]{};
 bool charger(){
  const uint8_t *s=couches;
  for(int k=0;k<3;k++){
   uint16_t *d=k==0?iris:k==1?verre:coque;
   int libres=k==1?V*V:W*W;
   const uint8_t *fin=s+TAILLES[k];
   while(s<fin){
    int n=*s++;const uint16_t rgb=s[0]|(s[1]<<8);s+=2;
    if(n>libres)return false;
    libres-=n;while(n--)*d++=rgb;
   }
   if(libres)return false;
  }
  for(int y=0;y<W;y++){
   float v=y-C+.5f;
   bord[y]=fabsf(v)>=rayon?0:int(.5f+sqrtf(rayon*rayon-v*v));
  }
  return true;
 }
 // Les extrêmes des bords des volets (haut, bas) par pavé de 16 colonnes. Sur
 // une ligne, un pavé est presque toujours tout volet ou tout ouvert : il se
 // copie d'un coup, au lieu d'être décidé pixel par pixel. Seuls les pavés que
 // le bord d'un volet traverse se dessinent encore au pixel.
 static constexpr int PAVES=(W+15)/16;
 enum Nature {BORD,VOLET,OUVERT};
 int16_t hautMin[PAVES]{},hautMax[PAVES]{},basMin[PAVES]{},basMax[PAVES]{};
 uint32_t marqueVolets=0;
 void bornerPaves(){
  for(int k=0;k<PAVES;k++){hautMin[k]=basMin[k]=32767;hautMax[k]=basMax[k]=-32768;}
  uint32_t m=2166136261u;
  for(int i=C-rayon;i<C+rayon;i++){
   const int k=i>>4,h=haut[i],b=bas[i];
   if(h<hautMin[k])hautMin[k]=h;
   if(h>hautMax[k])hautMax[k]=h;
   if(b<basMin[k])basMin[k]=b;
   if(b>basMax[k])basMax[k]=b;
   m=marquer(m,(uint32_t(h)<<16)|uint16_t(b));
  }
  marqueVolets=m;
 }
 // Ce que montre le pavé k sur la ligne y (y32 = 32y) : tout volet (à plus de
 // 3 pixels du bord), tout ouvert (à 10 pixels au moins), ou un bord.
 OEIL_DEV int nature(int k,int y32)const{
  if(y32-hautMin[k]<-96||basMax[k]-y32<-96)return VOLET;
  if(y32-hautMax[k]>=320&&basMin[k]-y32>=320)return OUVERT;
  return BORD;
 }
 // Les lignes [y, y+n) vues par pavés : les colonnes où un volet n'occupe pas
 // toute la hauteur (aucune : g > d).
 Vue volets(int y,int n)const{
  Vue v{VOLETS,W,0};
  for(int k=(C-rayon)>>4;k<=(C+rayon-1)>>4;k++)
   if((y+n-1)*32-hautMin[k]>=-96&&basMax[k]-y*32>=-96){v.g=petit(v.g,k*16);v.d=k*16+16;}
  return v;
 }

 // Ce que preparer() calcule une fois par image pour lignes(). La lentille
 // (la pupille) et l'iris se placent au sous-pixel, pour un regard fluide :
 // centre cxF et rayon rayonF en pixels, décalage de l'iris et pas de la
 // texture du verre (texels par pixel) en virgule fixe 16.16.
 int cy=C,vertical=0;
 float cxF=C,rayonF=58;
 int32_t decalage=0,pas=1<<16;
 void image(uint16_t *buf,const uint16_t *base,const Pose &p){
  preparer(p);lignes(buf,base,0,W);
 }
 void preparer(const Pose &p){
  const float a=p.angle,ouvert=1-p.ferme;
  const auto &e=p.e;
  cxF=C+77*a;cy=C-5+p.vertical;vertical=p.vertical;
  rayonF=58+p.proche*6+p.taille;
  if(rayonF<4)rayonF=4;
  pas=lroundf(65536.f*58/rayonF);
  decalage=lroundf(66*a*65536.f);
  for(int i=C-rayon;i<C+rayon;i++){
   float x=i-C+.5f,u=x/rayon;
   float hub=(e.inclinaison+.068f*a)*x+e.joie*(-19+61*u*u);
   const float h=124-27*u*u;
   float y1=hub-(1-e.haut)*h+e.colere*(69-107*fabsf(u));
   float y2=hub+(1-e.bas)*h;
   float ligne=hub+5;
   if(y2<y1)y2=y1;
   haut[i]=lroundf(32*(C+ligne+(y1-ligne)*ouvert));
   bas[i]=lroundf(32*(C+ligne+(y2-ligne)*ouvert));
  }
  bornerPaves();
 }
 // Ce que montrent les lignes [y, y+n) de l'image préparée (tests/rapide.cpp).
 Vue vue(int y,int n)const{
  Vue v=volets(y,n);
  if(v.g>v.d)return v;
  uint32_t m=marquer(marquer(marqueVolets,uint32_t((decalage+32768)>>16)),uint32_t(vertical));
  if(y<cy+rayonF+1&&y+n>cy-rayonF-1)m=marquer(marquer(marquer(m,cxF),rayonF),uint32_t(cy));
  v.marque=m>VOLETS?m:VOLETS+1;
  return v;
 }
 // Les lignes y0..y0+n-1, colonnes x0..x1-1, de l'image préparée, dans buf
 // (x1-x0 pixels par ligne). Sans état partagé : les deux cœurs dessinent
 // chacun leur part en même temps.
 void lignes(uint16_t *buf,const uint16_t *base,int y0,int n,int x0=0,int x1=W)const{
  // Le cadre reste fixe. Les paupières masquent les deux parties de l'iris.
  for(int y=y0;y<y0+n;y++){
   const int w=bord[y],y32=y*32;
   uint16_t *dst=buf+(y-y0)*(x1-x0)-x0;  // dst[i] pour i de x0 à x1-1
   const uint16_t *fond=base+y*W;
   if(C-w>x0)memcpy(dst+x0,fond+x0,(petit(C-w,x1)-x0)*2);
   if(x1>C+w){const int i=grand(C+w,x0);memcpy(dst+i,fond+i,(x1-i)*2);}
   const int g=grand(C-w,x0),d=petit(C+w,x1);
   if(g>=d)continue;
   const int ry=y-cy;
   const LigneLentille lentille(verre,cxF,float(ry),rayonF,pas,72*65536+ry*pas);
   int sy=y+5-vertical;
   const auto *c=coque+y*W,*s=iris+(sy<0?0:sy>=W?W-1:sy)*W;
   // L'iris décalé du regard, au pixel près : sur cet écran très fin, un pas
   // d'un pixel de l'iris ne se voit pas ; l'interpoler coûtait 20 % du rendu.
   const int dx=(decalage+32768)>>16;
   auto irisEn=[&](int i) __attribute__((always_inline))->uint16_t{return unsigned(i-dx)<unsigned(W)?s[i-dx]:0x1082;};
   // L'iris sur les colonnes [a, b) : une copie, et 0x1082 hors de sa texture.
   auto irisVers=[&](int a,int b) __attribute__((always_inline)){
    const int p=grand(a,petit(b,dx)),q=petit(b,grand(p,W+dx));
    for(int i=a;i<p;i++)dst[i]=0x1082;
    if(q>p)memcpy(dst+p,s+(p-dx),(q-p)*2);
    for(int i=grand(p,q);i<b;i++)dst[i]=0x1082;
   };
   for(int i=g;i<d;){
    const int sorte=nature(i>>4,y32);
    int fin=((i>>4)+1)<<4;
    while(fin<d&&nature(fin>>4,y32)==sorte)fin+=16;
    if(fin>d)fin=d;
    if(sorte==VOLET){memcpy(dst+i,c+i,(fin-i)*2);i=fin;continue;}
    if(sorte==OUVERT){
     // L'iris partout sauf sous le cœur de la lentille, puis la lentille.
     const int a=grand(i,petit(fin,lentille.g)),b=grand(a,petit(fin,lentille.d));
     const int ai=grand(a,petit(b,lentille.gi)),bi=grand(ai,petit(b,lentille.di));
     irisVers(i,ai);irisVers(bi,fin);
     for(int k=a;k<ai;k++){const int part=lentille.part(k);if(part>=0)dst[k]=oeil::interp(dst[k],lentille.verre(k),part);}
     lentille.remplir(dst,ai,bi);
     for(int k=bi;k<b;k++){const int part=lentille.part(k);if(part>=0)dst[k]=oeil::interp(dst[k],lentille.verre(k),part);}
     i=fin;continue;
    }
    for(;i<fin;i++){
     int h=y32-haut[i],b=bas[i]-y32;
     int v=h<b?h:b;
     if(v<-96){dst[i]=c[i];continue;}
     if(v<320){
      const uint16_t bordure=h<b?0x94b2:0xef3b;
      if(v<-64)dst[i]=oeil::interp(c[i],bordure,v+96);
      else if(v<-32)dst[i]=bordure;
      else if(v<0)dst[i]=oeil::interp(bordure,0x1083,v+32);
      else if(v<192)dst[i]=0x1083;
      else if(v<224)dst[i]=oeil::interp(0x1083,0x4904,v-192);
      else if(v<288)dst[i]=0x4904;
      else dst[i]=oeil::interp(0x4904,irisEn(i),v-288);
     }else if(i>=lentille.gi&&i<lentille.di)dst[i]=lentille.verre(i);
     else{
      // Sur le bord de la lentille : le verre mélangé à l'iris selon la part
      // du pixel couverte (bord lissé).
      const int part=i>=lentille.g&&i<lentille.d?lentille.part(i):-1;
      dst[i]=part<0?irisEn(i):oeil::interp(irisEn(i),lentille.verre(i),part);
     }
    }
   }
  }
 }
};
}
