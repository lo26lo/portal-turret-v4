#pragma once
#include "animation.h"
#include "couches.h"
#include "rendu.h"
namespace regard {
constexpr int W=466,C=233,V=144,rayon=213;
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
   bord[y]=abs(v)>=rayon?0:int(.5f+sqrtf(rayon*rayon-v*v));
  }
  return true;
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
 }
 // Les lignes y0..y0+n-1, colonnes x0..x1-1, de l'image préparée, dans buf
 // (x1-x0 pixels par ligne). La fenêtre doit contenir le disque de ces lignes.
 void lignes(uint16_t *buf,const uint16_t *base,int y0,int n,int x0=0,int x1=W){lignesCorps(buf,base,y0,n,x0,x1);}
 // Le corps de lignes(), toujours développé là où on l'appelle : l'écran en
 // fait une seconde copie en IRAM pour le cœur 0 (ecran.cpp). Dessinant
 // ensemble depuis la flash, les deux cœurs se disputaient son cache d'instructions.
 inline __attribute__((always_inline)) void lignesCorps(uint16_t *buf,const uint16_t *base,int y0,int n,int x0,int x1){
  // Le cadre reste fixe. Les paupières masquent les deux parties de l'iris.
  for(int y=y0;y<y0+n;y++){
   const int w=bord[y],g=C-w,d=C+w;
   uint16_t *dst=buf+(y-y0)*(x1-x0)-x0;  // dst[i] pour i de x0 à x1-1
   const uint16_t *fond=base+y*W;
   if(g>x0)memcpy(dst+x0,fond+x0,(g-x0)*2);
   if(x1>d)memcpy(dst+d,fond+d,(x1-d)*2);
   if(!w)continue;
   // La lentille sur cette ligne : les colonnes [gL, dR] où elle peut couvrir
   // un pixel, et sa ligne de texture (virgule fixe, interpolée sur 1/32).
   const int ry=y-cy;
   const float dy2=float(ry)*ry,rDedans=rayonF-.5f,rDehors=rayonF+.5f;
   const float dedans2=rDedans>0?rDedans*rDedans:0,dehors2=rDehors*rDehors;
   int gL=1,dR=0;
   const uint16_t *lentille=verre;unsigned wv=0;
   if(dy2<dehors2){
    const float demi=sqrtf(dehors2-dy2);
    gL=int(floorf(cxF-demi));dR=int(ceilf(cxF+demi));
    const int32_t t=72*65536+ry*pas;
    lentille=verre+(t>>16)*V;wv=(t>>11)&31;
   }
   const int32_t u0=72*65536-int32_t(lroundf(cxF*pas));
   int sy=y+5-vertical;
   const auto *c=coque+y*W,*s=iris+(sy<0?0:sy>=W?W-1:sy)*W;
   // L'iris décalé du regard, au pixel près : sur cet écran très fin, un pas
   // d'un pixel de l'iris ne se voit pas ; l'interpoler coûtait 20 % du rendu.
   const int dx=(decalage+32768)>>16;
   auto irisEn=[&](int i) __attribute__((always_inline))->uint16_t{return unsigned(i-dx)<unsigned(W)?s[i-dx]:0x1082;};
   for(int i=g;i<d;i++){
    int h=y*32-haut[i],b=bas[i]-y*32;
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
    }else if(i>=gL&&i<=dR){
     // Dans la lentille : la texture du verre ; sur son bord, mélangée à
     // l'iris selon la part du pixel couverte (bord lissé).
     const float ddx=i-cxF,d2=ddx*ddx+dy2;
     if(d2>=dehors2){dst[i]=irisEn(i);continue;}
     const int32_t t=u0+i*pas;const unsigned u=(t>>11)&31;
     const uint16_t *pixel=lentille+(t>>16);
     const uint16_t verreC=oeil::interp(oeil::interp(pixel[0],pixel[1],u),
                                        oeil::interp(pixel[V],pixel[V+1],u),wv);
     if(d2<=dedans2)dst[i]=verreC;
     else{
      const int part=int((rDehors-sqrtf(d2))*32+.5f);
      dst[i]=oeil::interp(irisEn(i),verreC,part<0?0:part>32?32:part);
     }
    }else dst[i]=irisEn(i);
   }
  }
 }
};
}
