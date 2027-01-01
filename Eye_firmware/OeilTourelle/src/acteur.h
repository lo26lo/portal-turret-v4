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
 // Ce que preparer() calcule une fois par image pour lignes(). La lentille (la
 // pupille) se place au sous-pixel, comme dans le suivi : centre (cxF, cyF) et
 // rayon radF en pixels, pas de la texture du verre en virgule fixe 16.16.
 int cx=233,cy=233,rad=58,dy=0,w=0,ombre=0,puissance=0,rehaut=0,spotx=233,spoty=233,bordclair=0,ey=4096;
 float pression=0,cxF=233,cyF=233,radF=58;
 int32_t pasQ=1<<16;
 void dessiner(regard::Calques &cal,uint16_t *buf,const uint16_t *base,int id,unsigned ms){
  if(!preparer(cal,id,ms))return;
  lignes(cal,buf,base,0,N);
 }
 bool preparer(regard::Calques &cal,int id,unsigned ms){
  if(id<40||id>int(MAX_ID))return false;
  int k=id-40;
  if(ms>=durees[k])ms=durees[k]-1;
  const int n=debut[k]+ms*30/1000;
  float f=(ms*30%1000)*.001f;
  auto p=[&](int j){
   float v=cles[n][j]+f*(cles[n+1][j]-cles[n][j]);
   return v*((j>=7&&j<=14)?1.f/1024:1.f/64);
  };
  cxF=233+p(0);cyF=233+p(1);
  cx=lroundf(cxF);cy=lroundf(cyF);
  const float a=p(2),b=p(3),milieu=p(4),angle=tanf(p(5)*.01745329252f);
  const float arc=p(6),tension=p(7),transition=p(9);
  pression=p(10);
  radF=58*(.78f+.22f*transition)*p(8);
  if(radF<4)radF=4;  // la texture du verre reste dans ses bornes
  rad=lroundf(radF);
  pasQ=lroundf(65536.f*58/radF);
  const int dx=lroundf(p(15));
  dy=lroundf(p(16));
  w=lroundf(transition*32);ombre=lroundf(32*(1-p(11)));
  puissance=lroundf(pression*12);
  rehaut=lroundf(p(12)*17);
  spotx=233+dx+lroundf(150*p(13));spoty=233+dy-lroundf(150*p(14));
  bordclair=lroundf((3+12*pression)*fminf(1,(a+b)/33.f));
  const int ex=4096+lroundf(4096*.055f*dx*dx/10000);
  ey=4096+lroundf(4096*.045f*dy*dy/8100);
  for(int i=20;i<446;i++){
   float x=i-232.5f,u=x/213.f,z=u*u;
   const float joint=233+milieu+angle*x+arc*z;
   const float haut=joint-a+fminf(29,.22f*a)*z+tension*(54-107*(sqrtf(z+.009f)-.095f));
   const float bas=joint+b-fminf(29,.22f*b)*z;
   cal.haut[i]=lroundf(32*haut);cal.bas[i]=lroundf(32*bas);
   ix[i]=233+(((i-233-dx)*ex+2048)>>12);
  }
  return true;
 }
 // Les lignes j0..j0+n-1, colonnes x0..x1-1, de l'image préparée, dans buf
 // (x1-x0 pixels par ligne). La fenêtre doit contenir le disque de ces lignes.
 void lignes(regard::Calques &cal,uint16_t *buf,const uint16_t *base,int j0,int n,int x0=0,int x1=N){
  lignesCorps(cal,buf,base,j0,n,x0,x1);
 }
 // Le corps de lignes(), toujours développé : une seconde copie en IRAM pour
 // le cœur 0 (ecran.cpp), comme pour le suivi.
 inline __attribute__((always_inline)) void lignesCorps(regard::Calques &cal,uint16_t *buf,const uint16_t *base,
                                                        int j0,int n,int x0,int x1){
  // Les volets, le verre et les secteurs utilisent les textures du suivi LD2450.
  for(int j=j0;j<j0+n;j++){
   const int g=233-cal.bord[j],d=233+cal.bord[j],ligne=j*N;
   auto dst=buf+(j-j0)*(x1-x0)-x0;  // dst[i] pour i de x0 à x1-1
   if(g>x0)memcpy(dst+x0,base+ligne+x0,2*(g-x0));
   if(x1>d)memcpy(dst+d,base+ligne+d,2*(x1-d));
   if(g>=d)continue;
   const int yy=233+(((j-233-dy)*ey+2048)>>12);
   int ligneI=unsigned(yy)<N?yy*N:-1;
   const int v=j-cy;
   // La lentille sur cette ligne : les colonnes [gL, dR] où elle peut couvrir
   // un pixel, et sa ligne de texture (virgule fixe, interpolée sur 1/32).
   const float dyL=j-cyF,dy2=dyL*dyL,rDedans=radF-.5f,rDehors=radF+.5f;
   const float dedans2=rDedans*rDedans,dehors2=rDehors*rDehors;
   int gL=1,dR=0;
   const uint16_t *lentille=cal.verre;unsigned wv=0;
   if(dy2<dehors2){
    const float demi=sqrtf(dehors2-dy2);
    gL=int(floorf(cxF-demi));dR=int(ceilf(cxF+demi));
    const int32_t t=72*65536+int32_t(lroundf(dyL*pasQ));
    lentille=cal.verre+(t>>16)*144;wv=(t>>11)&31;
   }
   const int32_t u0=72*65536-int32_t(lroundf(cxF*pasQ));
   int trait=pression>.25f?lroundf((1-fminf(1,abs(v)*.1f))*22*pression*pression):0;
   const int lspot=(j-spoty)*(j-spoty);
   auto co=cal.coque+ligne;
   // L'iris (et son reflet) derrière la lentille.
   auto irisPixel=[&](int i) __attribute__((always_inline))->uint16_t{
    uint16_t c=0x1082;
    if(ligneI>=0&&unsigned(ix[i])<N){
     const int index=ligneI+ix[i];
     c=w==32?cal.iris[index]:!w?repos[index]:interp(repos[index],cal.iris[index],w);
     if((rehaut||puissance)&&(c>>11)>9){
      const int ds=lspot+(i-spotx)*(i-spotx);
      const int value=puissance/2+(ds<8100?((8100-ds)*rehaut)>>13:0);
      c=interp(c,0xff54,value);
     }
    }
    return c;
   };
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
    uint16_t rgb;
    const float ddx=i-cxF,d2=(i>=gL&&i<=dR)?ddx*ddx+dy2:dehors2;
    if(d2<dehors2){
     // Dans la lentille : la texture du verre ; sur son bord, mélangée à
     // l'iris selon la part du pixel couverte (bord lissé).
     const int32_t t=u0+i*pasQ;const unsigned u=(t>>11)&31;
     const auto *pix=lentille+(t>>16);
     uint16_t verreC=interp(interp(pix[0],pix[1],u),interp(pix[144],pix[145],u),wv);
     if(puissance)verreC=interp(verreC,0xffb6,puissance);
     if(d2<=dedans2)rgb=verreC;
     else{
      const int part=int((rDehors-sqrtf(d2))*32+.5f);
      rgb=interp(irisPixel(i),verreC,part<0?0:part>32?32:part);
     }
    }else rgb=irisPixel(i);
    if(trait&&abs(x)<177)rgb=interp(rgb,abs(x)<42?0xffdc:0xf984,trait*(177-abs(x))/177);
    if(ombre)rgb=interp(rgb,0x0800,ombre);
    if(z<320)rgb=z<288?0x4104:interp(0x4104,rgb,z-288);
    dst[i]=rgb;
   }
  }
 }
};
}
