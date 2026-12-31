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
 void image(uint16_t *buf,const uint16_t *base,const Pose &p){
  const float a=p.angle,ouvert=1-p.ferme;
  const auto &e=p.e;
  const int dx=lroundf(66*a),cx=C+lroundf(77*a),cy=C-5+p.vertical;
  const int r=58+int(p.proche*6+.5f)+p.taille;
  const int scale=(58<<12)/r;
  int16_t coord[170],poids[170];
  for(int x=-r;x<=r;x++){coord[x+r]=72+((x*scale)>>12);poids[x+r]=((x*scale)>>7)&31;}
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
  // Le cadre reste fixe. Les paupières masquent les deux parties de l'iris.
  for(int y=0;y<W;y++){
   const int w=bord[y],g=C-w,d=C+w;
   uint16_t *dst=buf+y*W;
   const uint16_t *fond=base+y*W;
   memcpy(dst,fond,g*2);memcpy(dst+d,fond+d,(W-d)*2);
   if(!w)continue;
   int ry=y-cy,rr=r*r-ry*ry;
   const int largeur=rr>0?int(sqrtf(rr)):-1;
   const uint16_t *lentille=largeur>=0?verre+coord[ry+r]*V:verre;
   int sy=y+5-p.vertical;
   const auto *c=coque+y*W,*s=iris+(sy<0?0:sy>=W?W-1:sy)*W;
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
     else dst[i]=oeil::interp(0x4904,unsigned(i-dx)<W?s[i-dx]:0x1082,v-288);
    }else if(abs(i-cx)<=largeur){
     const int k=i-cx+r,j=coord[k],u=poids[k];
     const uint16_t *pixel=lentille+j;
     dst[i]=oeil::interp(oeil::interp(pixel[0],pixel[1],u),
                         oeil::interp(pixel[V],pixel[V+1],u),poids[ry+r]);
    }else dst[i]=unsigned(i-dx)<W?s[i-dx]:0x1082;
   }
  }
 }
};
}
