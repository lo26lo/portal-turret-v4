#pragma once
#include <initializer_list>
#include "dessin.h"
#include "partitionJeu.h"
namespace jeu {
using oeil::interp;
using regard::Calques;
using regard::LigneLentille;
using regard::marquer;
using regard::petit;
using regard::grand;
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
 int cx=233,cy=233,rad=58,dx=0,dy=0,w=0,ombre=0,puissance=0,rehaut=0,spotx=233,spoty=233,bordclair=0,ex=4096,ey=4096;
 int ixA=20,ixB=446;  // colonnes [ixA, ixB) où ix[] tombe dans la texture de l'iris
 float pression=0,cxF=233,cyF=233,radF=58;
 int32_t pasQ=1<<16;
 uint32_t marque=0;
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
  dx=lroundf(p(15));
  dy=lroundf(p(16));
  w=lroundf(transition*32);ombre=lroundf(32*(1-p(11)));
  puissance=lroundf(pression*12);
  rehaut=lroundf(p(12)*17);
  spotx=233+dx+lroundf(150*p(13));spoty=233+dy-lroundf(150*p(14));
  bordclair=lroundf((3+12*pression)*fminf(1,(a+b)/33.f));
  ex=4096+lroundf(4096*.055f*dx*dx/10000);
  ey=4096+lroundf(4096*.045f*dy*dy/8100);
  for(int i=20;i<446;i++){
   float x=i-232.5f,u=x/213.f,z=u*u;
   const float joint=233+milieu+angle*x+arc*z;
   const float haut=joint-a+fminf(29,.22f*a)*z+tension*(54-107*(sqrtf(z+.009f)-.095f));
   const float bas=joint+b-fminf(29,.22f*b)*z;
   cal.haut[i]=lroundf(32*haut);cal.bas[i]=lroundf(32*bas);
   ix[i]=233+(((i-233-dx)*ex+2048)>>12);
  }
  // ix[] croît avec i : il sort de la texture par les deux bouts seulement.
  for(ixA=20;ixA<446&&unsigned(ix[ixA])>=N;)++ixA;
  for(ixB=446;ixB>ixA&&unsigned(ix[ixB-1])>=N;)--ixB;
  cal.bornerPaves();
  marque=cal.marqueVolets;
  for(int v:{dx,dy,w,ombre,puissance,rehaut,spotx,spoty,bordclair,ex,ey})marque=marquer(marque,uint32_t(v));
  for(float v:{cxF,cyF,radF,pression})marque=marquer(marque,v);
  return true;
 }
 // Ce que montrent les lignes [y, y+n) : voir Calques::vue. La lumière rasante
 // déborde sur les volets, dans un rond de rayon 150.
 regard::Vue vue(const regard::Calques &cal,int y,int n)const{
  regard::Vue v=cal.volets(y,n);
  const int ecart=y>cy?y-cy:y+n<=cy?cy-(y+n-1):0;  // de la ligne la plus proche du centre
  if(bordclair&&ecart<150){
   const int r=int(sqrtf(float(22500-ecart*ecart)))+1;
   v.g=petit(v.g,cx-r);v.d=grand(v.d,cx+r+1);
  }
  if(v.g<v.d)v.marque=marque>regard::VOLETS?marque:regard::VOLETS+1;
  return v;
 }
 // Les lignes j0..j0+n-1, colonnes x0..x1-1, de l'image préparée, dans buf
 // (x1-x0 pixels par ligne). Comme le suivi, chaque ligne se dessine par pavés
 // de 16 colonnes ; les effets passent ensuite, chacun sur les seules colonnes
 // qu'il touche, dans l'ordre : reflet de l'iris, lentille, trait, ombre.
 void lignes(const regard::Calques &cal,uint16_t *buf,const uint16_t *base,int j0,int n,int x0=0,int x1=N)const{
  // Les volets, le verre et les secteurs utilisent les textures du suivi LD2450.
  for(int j=j0;j<j0+n;j++){
   const int w213=cal.bord[j],ligne=j*N,y32=j*32;
   auto dst=buf+(j-j0)*(x1-x0)-x0;  // dst[i] pour i de x0 à x1-1
   if(233-w213>x0)memcpy(dst+x0,base+ligne+x0,2*(petit(233-w213,x1)-x0));
   if(x1>233+w213){const int i=grand(233+w213,x0);memcpy(dst+i,base+ligne+i,2*(x1-i));}
   const int g=grand(233-w213,x0),d=petit(233+w213,x1);
   if(g>=d)continue;
   const int yy=233+(((j-233-dy)*ey+2048)>>12);
   const int ligneI=unsigned(yy)<N?yy*N:-1;
   const int v=j-cy;
   const float dyL=j-cyF;
   const LigneLentille lentille(cal.verre,cxF,dyL,radF,pasQ,72*65536+int32_t(lroundf(dyL*pasQ)));
   const int trait=pression>.25f?lroundf((1-fminf(1,abs(v)*.1f))*22*pression*pression):0;
   const int lspot=(j-spoty)*(j-spoty);
   const auto co=cal.coque+ligne;
   // Le reflet sur un pixel d'iris assez rouge.
   auto reflet=[&](uint16_t c,int i) __attribute__((always_inline))->uint16_t{
    if((c>>11)<=9)return c;
    const int ds=lspot+(i-spotx)*(i-spotx);
    return interp(c,0xff54,puissance/2+(ds<8100?((8100-ds)*rehaut)>>13:0));
   };
   // L'iris (et son reflet) derrière la lentille, un pixel...
   auto irisPixel=[&](int i) __attribute__((always_inline))->uint16_t{
    if(ligneI<0||unsigned(ix[i])>=N)return 0x1082;
    const int index=ligneI+ix[i];
    const uint16_t c=w==32?cal.iris[index]:!w?repos[index]:interp(repos[index],cal.iris[index],w);
    return rehaut||puissance?reflet(c,i):c;
   };
   // ... ou les colonnes [a, b) d'un coup.
   auto irisVers=[&](int a,int b) __attribute__((always_inline)){
    const int p=ligneI<0?b:grand(a,petit(b,ixA)),q=ligneI<0?b:petit(b,grand(p,ixB));
    for(int i=a;i<p;i++)dst[i]=0x1082;
    for(int i=q;i<b;i++)dst[i]=0x1082;
    if(p>=q)return;
    if(w==32||!w){
     const uint16_t *s=(w?cal.iris:repos)+ligneI;
     if(ex==4096)memcpy(dst+p,s+(p-dx),(q-p)*2);
     else for(int i=p;i<q;i++)dst[i]=s[ix[i]];
    }else{
     const uint16_t *s=repos+ligneI,*t=cal.iris+ligneI;
     for(int i=p;i<q;i++)dst[i]=interp(s[ix[i]],t[ix[i]],w);
    }
    if(!rehaut&&!puissance)return;
    int u=p,t=q;
    if(puissance<2){  // rien hors du rond de lumière
     if(lspot>=8100)return;
     const int r=int(sqrtf(float(8100-lspot)))+1;
     u=grand(p,spotx-r);t=petit(q,spotx+r+1);
    }
    for(int i=u;i<t;i++)dst[i]=reflet(dst[i],i);
   };
   auto verrePixel=[&](int i) __attribute__((always_inline))->uint16_t{
    const uint16_t c=lentille.verre(i);
    return puissance?interp(c,0xffb6,puissance):c;
   };
   // Le trait horizontal de la pression sur le pixel i.
   auto traitSur=[&](uint16_t c,int i) __attribute__((always_inline))->uint16_t{
    const int x=abs(i-cx);
    return x<177?interp(c,x<42?0xffdc:0xf984,trait*(177-x)/177):c;
   };
   // La lumière rasante sur un pixel de volet.
   auto lueurSur=[&](uint16_t c,int i) __attribute__((always_inline))->uint16_t{
    const int x=i-cx,d2=v*v+x*x;
    if(d2>=22500)return c;
    const int gain=((22500-d2)*bordclair)>>8;
    // Trame ordonnée pour les nuances de lumière rasante sur le blanc.
    const int influence=(gain+((i*37+j*17)&127))>>7;
    return influence?interp(c,0xf943,influence):c;
   };
   const bool lueur=bordclair&&abs(v)<150;
   for(int i=g;i<d;){
    const int sorte=cal.nature(i>>4,y32);
    int fin=((i>>4)+1)<<4;
    while(fin<d&&cal.nature(fin>>4,y32)==sorte)fin+=16;
    if(fin>d)fin=d;
    if(sorte==Calques::VOLET){
     memcpy(dst+i,co+i,(fin-i)*2);
     if(lueur){
      const int r=int(sqrtf(float(22500-v*v)))+1;
      for(int k=grand(i,cx-r),t=petit(fin,cx+r+1);k<t;k++)dst[k]=lueurSur(dst[k],k);
     }
     i=fin;continue;
    }
    if(sorte==Calques::OUVERT){
     const int a=grand(i,petit(fin,lentille.g)),b=grand(a,petit(fin,lentille.d));
     const int ai=grand(a,petit(b,lentille.gi)),bi=grand(ai,petit(b,lentille.di));
     irisVers(i,ai);irisVers(bi,fin);
     for(int k=a;k<ai;k++){const int part=lentille.part(k);if(part>=0)dst[k]=interp(dst[k],verrePixel(k),part);}
     lentille.remplir(dst,ai,bi);
     if(puissance)for(int k=ai;k<bi;k++)dst[k]=interp(dst[k],0xffb6,puissance);
     for(int k=bi;k<b;k++){const int part=lentille.part(k);if(part>=0)dst[k]=interp(dst[k],verrePixel(k),part);}
     if(trait)for(int k=grand(i,cx-176),t=petit(fin,cx+177);k<t;k++)dst[k]=traitSur(dst[k],k);
     if(ombre)for(int k=i;k<fin;k++)dst[k]=interp(dst[k],0x0800,ombre);
     i=fin;continue;
    }
    for(;i<fin;i++){
     const int h=y32-cal.haut[i],l=cal.bas[i]-y32,z=h<l?h:l;
     if(z<0){
      uint16_t c=lueur?lueurSur(co[i],i):co[i];
      if(z>=-96){
       uint16_t filet=h<l?0x94b2:0xef3b;
       c=z<-64?interp(c,filet,z+96):z<-32?filet:interp(filet,0x1083,z+32);
      }
      dst[i]=c;continue;
     }
     if(z<224){dst[i]=0x1083;continue;}
     if(z<288){dst[i]=0x4104;continue;}
     // Dans la lentille : la texture du verre ; sur son bord, mélangée à
     // l'iris selon la part du pixel couverte (bord lissé).
     uint16_t rgb;
     if(i>=lentille.gi&&i<lentille.di)rgb=verrePixel(i);
     else{
      const int part=i>=lentille.g&&i<lentille.d?lentille.part(i):-1;
      rgb=part<0?irisPixel(i):interp(irisPixel(i),verrePixel(i),part);
     }
     if(trait)rgb=traitSur(rgb,i);
     if(ombre)rgb=interp(rgb,0x0800,ombre);
     if(z<320)rgb=interp(0x4104,rgb,z-288);
     dst[i]=rgb;
    }
   }
  }
 }
};
}
