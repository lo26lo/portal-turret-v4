#pragma once
#include <math.h>
#include "bus.h"
#include "catalogue.h"
#include "masque.h"
namespace oeil {
constexpr int W=466, N=192, M=432, marge=(W-M)/2;
constexpr size_t octets=W*W*sizeof(uint16_t);
inline uint16_t rgb(unsigned r,unsigned g,unsigned b){
  return uint16_t(((r>255?255:r)>>3)<<11 | ((g>255?255:g)>>2)<<5 | ((b>255?255:b)>>3));
}
inline unsigned secteur(unsigned fente){
 const unsigned i=(fente*8+15)/30;
 return (DEPART+8+(INVERSE?-int(i):int(i)))&7;
}
inline int indice(int id,uint32_t age){
 const auto &clip=catalogue[id];
 int i=clip.premier;
 while(i+1<clip.premier+clip.nombre&&photos[i+1].debut<=age)++i;
 return i;
}
inline bool fond(uint16_t *p){
 unsigned n=0;
 for(unsigned i=0;i<FIN_BASE;i+=3){
  const uint16_t x=masque[i+1]|(masque[i+2]<<8);
  if(n+masque[i]>W*W)return false;
  for(unsigned j=0;j<masque[i];j++)p[n++]=x;
 }
 return n==W*W;
}
inline void direct(uint16_t *dest,const uint16_t *base,const Trame &f,int type,uint32_t ms){
 if(type==0 && NOIR_TOTAL && f.noire()){memset(dest,0,octets);return;}
 memcpy(dest,base,octets);
 Couleur couleur[30];
 for(int s=0;s<30;s++){
  if(!type)couleur[s]=f.c[secteur(s)];
  else if(type==1){
   const float v=.93f+.07f*cosf(ms*0.00314159265f);
   couleur[s]={uint8_t(255*v),uint8_t(32*v),uint8_t(22*v)};
  }else{
   const float q=.5f+.5f*cosf(6.2831853f*(s/30.f-ms/2400.f));
   const float v=powf(q,14);
   couleur[s]={uint8_t(182+73*v),uint8_t(21+191*v),uint8_t(15+171*v)};
  }
 }
 for(unsigned n=FIN_BASE;n<FIN_MASQUE;){
  const uint8_t *m=masque+n;
  unsigned j=m[0]|(m[1]<<8)|((m[2]&3)<<16);
  const auto c=couleur[m[2]>>2];
  n+=4;for(int i=0;i<m[3];++i,++j){
  const unsigned h=masque[n++],b=dest[j];
  dest[j]=rgb(((b>>8)&248)+((c.r*h+128)>>8),((b>>3)&252)+((c.g*h+128)>>8),
              ((b<<3)&248)+((c.b*h+128)>>8));
  }
 }
}
// Interpolation bilinéaire RGB565 avec les trois canaux espacés sur 32 bits.
// Toujours développée : les copies en IRAM des rendus (ecran.cpp) l'embarquent.
inline __attribute__((always_inline)) uint16_t interp(uint32_t a,uint32_t b,unsigned w){
 constexpr uint32_t mask=0x07e0f81f;
 a=(a|(a<<16))&mask;b=(b|(b<<16))&mask;
 uint32_t v=(((32-w)*a+w*b)>>5)&mask;
 return uint16_t(v|(v>>16));
}
struct Agrandisseur {
 uint8_t coord[M],poids[M]; uint16_t bord[M],ligne[2][M];
 Agrandisseur(){
  for(int i=0;i<M;i++){
   int v=((2*i+1)*N*16+M/2)/M-16;
   if(v<0)v=0;
   if(v>=(N-1)*32){coord[i]=N-2;poids[i]=32;}
   else{coord[i]=v>>5;poids[i]=v&31;}
   int dy=2*i+1-M;
   bord[i]=uint16_t((M-int(sqrtf(float(426*426-dy*dy>0?426*426-dy*dy:0)))+1)/2);
  }
 }
 void agrandir(const uint16_t *src,uint16_t *dest){
  int last=-1;
  for(int y=0;y<M;++y){
   int i=coord[y],x0=bord[y];if(x0>=M/2)continue;
   while(last<i+1){
    ++last;const uint16_t *a=src+last*N;uint16_t *l=ligne[last&1];
    for(int x=0;x<M;++x){int u=coord[x];l[x]=interp(a[u],a[u+1],poids[x]);}
   }
   uint16_t *d=dest+(y+marge)*W+marge;
   const auto *l0=ligne[i&1],*l1=ligne[(i+1)&1];unsigned w=poids[y];
   for(int x=x0;x<M-x0;++x)d[x]=interp(l0[x],l1[x],w);
  }
 }
 // Comme agrandir(), mais pour les lignes y0..y0+n-1 de l'écran, colonnes
 // x0..x1-1, dans buf (x1-x0 pixels par ligne), le fond `base` autour du disque.
 // Sans état partagé : les deux cœurs dessinent chacun leur part en même temps.
 void lignes(const uint16_t *src,const uint16_t *base,uint16_t *buf,int y0,int n,int x0,int x1)const{
  lignesCorps(src,base,buf,y0,n,x0,x1);
 }
 // Le corps de lignes(), toujours développé : une seconde copie en IRAM pour le
 // cœur 0 (ecran.cpp), comme pour le suivi et les scènes.
 inline __attribute__((always_inline)) void lignesCorps(const uint16_t *src,const uint16_t *base,uint16_t *buf,
                                                        int y0,int n,int x0,int x1)const{
  uint16_t cache[2][M];int rang[2]={-1,-1};  // lignes source agrandies en largeur
  auto source=[&](int s) __attribute__((always_inline))->const uint16_t*{
   uint16_t *l=cache[s&1];
   if(rang[s&1]!=s){
    const uint16_t *a=src+s*N;
    for(int x=0;x<M;++x){int u=coord[x];l[x]=interp(a[u],a[u+1],poids[x]);}
    rang[s&1]=s;
   }
   return l;
  };
  for(int y=y0;y<y0+n;++y){
   uint16_t *dst=buf+(y-y0)*(x1-x0)-x0;  // dst[i] pour i de x0 à x1-1
   const uint16_t *fond=base+y*W;
   const int yy=y-marge,b=(yy>=0&&yy<M)?bord[yy]:M/2;
   if(b>=M/2){memcpy(dst+x0,fond+x0,(x1-x0)*2);continue;}
   const int xs=marge+b,xe=marge+M-b;
   if(xs>x0)memcpy(dst+x0,fond+x0,(xs-x0)*2);
   if(x1>xe)memcpy(dst+xe,fond+xe,(x1-xe)*2);
   const uint16_t *l0=source(coord[yy]),*l1=source(coord[yy]+1);
   const unsigned w=poids[yy];
   uint16_t *d=dst+marge;
   for(int x=b;x<M-b;++x)d[x]=interp(l0[x],l1[x],w);
  }
 }
};
}
