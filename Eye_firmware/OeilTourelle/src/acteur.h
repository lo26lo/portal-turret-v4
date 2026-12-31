#pragma once
#include "dessin.h"
#include "partitionJeu.h"
namespace jeu {
using oeil::interp;
constexpr int N=466;
struct Acteur {
 uint16_t *repos;
 int16_t ix[N];
 void init(regard::Calques &cal,const uint16_t *base){
  oeil::direct(repos,base,{},1,0);
  // Libérer la monture de la lentille fixe. La bordure physique reste immobile.
  for(int j=0;j<N;j++)for(int i=0;i<N;i++){
   const int x=i-233,y=j-233,d=x*x+y*y;
   if(d>=210*210)repos[j*N+i]=0x1082;
   else if(d<53*53)repos[j*N+i]=cal.iris[j*N+i];
  }
 }
 void dessiner(regard::Calques &cal,uint16_t *buf,const uint16_t *base,int id,unsigned ms){
  if(id<40||id>int(MAX_ID))return;
  int k=id-40;
  if(ms>=durees[k])ms=durees[k]-1;
  const int n=debut[k]+ms*30/1000;
  float f=(ms*30%1000)*.001f;
  auto p=[&](int j){
   float v=cles[n][j]+f*(cles[n+1][j]-cles[n][j]);
   return v*((j>=7&&j<=14)?1.f/1024:1.f/64);
  };
  const int cx=233+lroundf(p(0)),cy=233+lroundf(p(1));
  const float a=p(2),b=p(3),milieu=p(4),angle=tanf(p(5)*.01745329252f);
  const float arc=p(6),tension=p(7),transition=p(9),pression=p(10);
  const int rad=lroundf(58*(.78f+.22f*transition)*p(8));
  const int dx=lroundf(p(15)),dy=lroundf(p(16));
  const int w=lroundf(transition*32),ombre=lroundf(32*(1-p(11)));
  const int puissance=lroundf(pression*12);
  const int rehaut=lroundf(p(12)*17);
  const int spotx=233+dx+lroundf(150*p(13)),spoty=233+dy-lroundf(150*p(14));
  const int bordclair=lroundf((3+12*pression)*fminf(1,(a+b)/33.f));
  int echelle=(58<<12)/rad;
  int ex=4096+lroundf(4096*.055f*dx*dx/10000),ey=4096+lroundf(4096*.045f*dy*dy/8100);
  for(int i=20;i<446;i++){
   float x=i-232.5f,u=x/213.f,z=u*u;
   const float joint=233+milieu+angle*x+arc*z;
   const float haut=joint-a+fminf(29,.22f*a)*z+tension*(54-107*(sqrtf(z+.009f)-.095f));
   const float bas=joint+b-fminf(29,.22f*b)*z;
   cal.haut[i]=lroundf(32*haut);cal.bas[i]=lroundf(32*bas);
   ix[i]=233+(((i-233-dx)*ex+2048)>>12);
  }
  // Les volets, le verre et les secteurs utilisent les textures du suivi LD2450.
  for(int j=0;j<N;j++){
   const int g=233-cal.bord[j],d=233+cal.bord[j],ligne=j*N;
   auto dst=buf+ligne;
   memcpy(dst,base+ligne,2*g);memcpy(dst+d,base+ligne+d,2*g);
   if(g>=d)continue;
   const int yy=233+(((j-233-dy)*ey+2048)>>12);
   int ligneI=unsigned(yy)<N?yy*N:-1;
   int v=j-cy,ylerp=72*4096+v*echelle;
   int rayon2=rad*rad-v*v;
   int largeur=rayon2>=0?int(sqrtf(rayon2)):-1;
   int trait=pression>.25f?lroundf((1-fminf(1,abs(v)*.1f))*22*pression*pression):0;
   const int lspot=(j-spoty)*(j-spoty);
   auto co=cal.coque+ligne;
   for(int i=g;i<d;i++){
    const int h=32*j-cal.haut[i],l=cal.bas[i]-j*32,z=h<l?h:l;
    int x=i-cx;
    if(z<0){
     uint16_t c=co[i];
     if(bordclair&&abs(v)<150&&abs(x)<150){
      int d2=v*v+x*x;
      if(d2<22500){
       int gain=((22500-d2)*bordclair)>>8;
       // Trame ordonnée pour les nuances de lumière rasante sur le blanc.
       int influence=(gain+((i*37+j*17)&127))>>7;
       if(influence)c=interp(c,0xf943,influence);
      }
     }
     if(z>=-96){
      uint16_t filet=h<l?0x94b2:0xef3b;
      c=z<-64?interp(c,filet,z+96):z<-32?filet:interp(filet,0x1083,z+32);
     }
     dst[i]=c;continue;
    }
    if(z<224){dst[i]=0x1083;continue;}
    uint16_t rgb=0x1082;
    if(abs(x)<=largeur){
     int xlerp=72*4096+x*echelle;
     const auto *pix=cal.verre+(ylerp>>12)*144+(xlerp>>12);
     int u=(xlerp>>7)&31;
     rgb=interp(interp(pix[0],pix[1],u),interp(pix[144],pix[145],u),(ylerp>>7)&31);
     if(puissance)rgb=interp(rgb,0xffb6,puissance);
    }else if(ligneI>=0&&unsigned(ix[i])<N){
     int index=ligneI+ix[i];
     rgb=w==32?cal.iris[index]:!w?repos[index]:interp(repos[index],cal.iris[index],w);
     if((rehaut||puissance)&&(rgb>>11)>9){
      const int ds=lspot+(i-spotx)*(i-spotx);
      int value=puissance/2+(ds<8100?((8100-ds)*rehaut)>>13:0);
      rgb=interp(rgb,0xff54,value);
     }
    }
    if(trait&&abs(x)<177)rgb=interp(rgb,abs(x)<42?0xffdc:0xf984,trait*(177-abs(x))/177);
    if(ombre)rgb=interp(rgb,0x0800,ombre);
    if(z<320)rgb=z<288?0x4104:interp(0x4104,rgb,z-288);
    dst[i]=rgb;
   }
  }
 }
};
}
