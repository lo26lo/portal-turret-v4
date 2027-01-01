// Le suivi et les scènes dessinés par pavés (dessin.h, acteur.h) face à leur
// version d'origine, décidée pixel par pixel (le témoin, ci-dessous) : la même
// image au pixel près, sur toutes les images des 15 scènes, des centaines de
// poses de suivi et des fenêtres au hasard. Et ce que l'écran montre : mis à jour
// comme le fait rafraichirDisque (ecran.cpp), par les seules colonnes que vue()
// dit changées, il doit montrer l'image témoin entière.
// g++ -std=c++17 -O2 tests/rapide.cpp OeilTourelle/src/{masque,couches}.S -o rapide
#include "../OeilTourelle/src/acteur.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
using Image=std::vector<uint16_t>;
constexpr int COTE=466;

// ---- témoins : les boucles d'origine (commit 432730e), telles quelles
void suiviTemoin(const regard::Calques &q,uint16_t *buf,const uint16_t *base,int y0,int n,int x0,int x1){
 using namespace regard;
 for(int y=y0;y<y0+n;y++){
  const int w=q.bord[y],g=C-w,d=C+w;
  uint16_t *dst=buf+(y-y0)*(x1-x0)-x0;
  const uint16_t *fond=base+y*W;
  if(g>x0)memcpy(dst+x0,fond+x0,(g-x0)*2);
  if(x1>d)memcpy(dst+d,fond+d,(x1-d)*2);
  if(!w)continue;
  const int ry=y-q.cy;
  const float dy2=float(ry)*ry,rDedans=q.rayonF-.5f,rDehors=q.rayonF+.5f;
  const float dedans2=rDedans>0?rDedans*rDedans:0,dehors2=rDehors*rDehors;
  int gL=1,dR=0;
  const uint16_t *lentille=q.verre;unsigned wv=0;
  if(dy2<dehors2){
   const float demi=sqrtf(dehors2-dy2);
   gL=int(floorf(q.cxF-demi));dR=int(ceilf(q.cxF+demi));
   const int32_t t=72*65536+ry*q.pas;
   lentille=q.verre+(t>>16)*V;wv=(t>>11)&31;
  }
  const int32_t u0=72*65536-int32_t(lroundf(q.cxF*q.pas));
  int sy=y+5-q.vertical;
  const auto *c=q.coque+y*W,*s=q.iris+(sy<0?0:sy>=W?W-1:sy)*W;
  const int dx=(q.decalage+32768)>>16;
  auto irisEn=[&](int i)->uint16_t{return unsigned(i-dx)<unsigned(W)?s[i-dx]:0x1082;};
  for(int i=g;i<d;i++){
   int h=y*32-q.haut[i],b=q.bas[i]-y*32;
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
    const float ddx=i-q.cxF,d2=ddx*ddx+dy2;
    if(d2>=dehors2){dst[i]=irisEn(i);continue;}
    const int32_t t=u0+i*q.pas;const unsigned u=(t>>11)&31;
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
void sceneTemoin(const jeu::Acteur &a,const regard::Calques &cal,uint16_t *buf,const uint16_t *base,int j0,int n,int x0,int x1){
 using namespace jeu;
 for(int j=j0;j<j0+n;j++){
  const int g=233-cal.bord[j],d=233+cal.bord[j],ligne=j*N;
  auto dst=buf+(j-j0)*(x1-x0)-x0;
  if(g>x0)memcpy(dst+x0,base+ligne+x0,2*(g-x0));
  if(x1>d)memcpy(dst+d,base+ligne+d,2*(x1-d));
  if(g>=d)continue;
  const int yy=233+(((j-233-a.dy)*a.ey+2048)>>12);
  int ligneI=unsigned(yy)<N?yy*N:-1;
  const int v=j-a.cy;
  const float dyL=j-a.cyF,dy2=dyL*dyL,rDedans=a.radF-.5f,rDehors=a.radF+.5f;
  const float dedans2=rDedans*rDedans,dehors2=rDehors*rDehors;
  int gL=1,dR=0;
  const uint16_t *lentille=cal.verre;unsigned wv=0;
  if(dy2<dehors2){
   const float demi=sqrtf(dehors2-dy2);
   gL=int(floorf(a.cxF-demi));dR=int(ceilf(a.cxF+demi));
   const int32_t t=72*65536+int32_t(lroundf(dyL*a.pasQ));
   lentille=cal.verre+(t>>16)*144;wv=(t>>11)&31;
  }
  const int32_t u0=72*65536-int32_t(lroundf(a.cxF*a.pasQ));
  int trait=a.pression>.25f?lroundf((1-fminf(1,abs(v)*.1f))*22*a.pression*a.pression):0;
  const int lspot=(j-a.spoty)*(j-a.spoty);
  auto co=cal.coque+ligne;
  auto irisPixel=[&](int i)->uint16_t{
   uint16_t c=0x1082;
   if(ligneI>=0&&unsigned(a.ix[i])<N){
    const int index=ligneI+a.ix[i];
    c=a.w==32?cal.iris[index]:!a.w?a.repos[index]:interp(a.repos[index],cal.iris[index],a.w);
    if((a.rehaut||a.puissance)&&(c>>11)>9){
     const int ds=lspot+(i-a.spotx)*(i-a.spotx);
     const int value=a.puissance/2+(ds<8100?((8100-ds)*a.rehaut)>>13:0);
     c=interp(c,0xff54,value);
    }
   }
   return c;
  };
  for(int i=g;i<d;i++){
   const int h=32*j-cal.haut[i],l=cal.bas[i]-j*32,z=h<l?h:l;
   int x=i-a.cx;
   if(z<0){
    uint16_t c=co[i];
    if(a.bordclair&&abs(v)<150&&abs(x)<150){
     int d2=v*v+x*x;
     if(d2<22500){
      int gain=((22500-d2)*a.bordclair)>>8;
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
   const float ddx=i-a.cxF,d2=(i>=gL&&i<=dR)?ddx*ddx+dy2:dehors2;
   if(d2<dehors2){
    const int32_t t=u0+i*a.pasQ;const unsigned u=(t>>11)&31;
    const auto *pix=lentille+(t>>16);
    uint16_t verreC=interp(interp(pix[0],pix[1],u),interp(pix[144],pix[145],u),wv);
    if(a.puissance)verreC=interp(verreC,0xffb6,a.puissance);
    if(d2<=dedans2)rgb=verreC;
    else{
     const int part=int((rDehors-sqrtf(d2))*32+.5f);
     rgb=interp(irisPixel(i),verreC,part<0?0:part>32?32:part);
    }
   }else rgb=irisPixel(i);
   if(trait&&abs(x)<177)rgb=interp(rgb,abs(x)<42?0xffdc:0xf984,trait*(177-abs(x))/177);
   if(a.ombre)rgb=interp(rgb,0x0800,a.ombre);
   if(z<320)rgb=z<288?0x4104:interp(0x4104,rgb,z-288);
   dst[i]=rgb;
  }
 }
}

// ---- comparaison
Image fond(COTE*COTE),iris(COTE*COTE),verre(144*144),coque(COTE*COTE),repos(COTE*COTE);
regard::Calques cal{iris.data(),verre.data(),coque.data()};
jeu::Acteur acteur;
std::mt19937 hasard(2027);
long long nbImages=0,fenetres=0;
Image temoinEntier(COTE*COTE);  // l'image témoin de la pose en cours
template<class R,class T> void comparer(const char *quoi,int numero,R rapide,T temoin,int auHasard){
 static Image a(COTE*COTE+32);
 temoin(temoinEntier.data(),0,COTE,0,COTE);
 auto fenetre=[&](int y,int n,int x0,int x1){
  const int large=x1-x0,k=n*large;
  for(int i=0;i<16;i++)a[i]=a[16+k+i]=0xbadb;
  rapide(a.data()+16,y,n,x0,x1);
  for(int i=0;i<16;i++)if(a[i]!=0xbadb||a[16+k+i]!=0xbadb){fprintf(stderr,"%s %d : debordement\n",quoi,numero);exit(1);}
  for(int i=0;i<k;i++){
   const int x=x0+i%large,l=y+i/large;
   if(a[16+i]!=temoinEntier[l*COTE+x]){
    fprintf(stderr,"%s %d : ecart en (%d,%d), %04x au lieu de %04x, fenetre [%d,%d) [%d,%d)\n",quoi,numero,
            x,l,a[16+i],temoinEntier[l*COTE+x],x0,x1,y,y+n);
    exit(1);
   }
  }
  ++fenetres;
 };
 fenetre(0,COTE,0,COTE);
 for(int i=0;i<auHasard;i++){
  const int y=hasard()%COTE,n=1+hasard()%std::min(40,COTE-y),x=hasard()%COTE;
  fenetre(y,n,x,x+1+hasard()%(COTE-x));
 }
 ++nbImages;
}
// L'écran, mis à jour par bandes et par colonnes comme dans rafraichirDisque.
Image ecran(COTE*COTE,0xdead);
regard::Vue montrees[14];
long long vues=0,sautees=0,pixels=0,entiers=0;
template<class E,class R> void afficher(const char *quoi,int numero,E voir,R rapide){
 static Image b(32*COTE);
 for(int k=0;k<14;k++){
  const int y=20+k*32,n=std::min(32,446-y);
  int demi=0;for(int r=y;r<y+n;r++)demi=std::max<int>(demi,cal.bord[r]);
  const regard::Vue v=voir(y,n),m=montrees[k];
  ++vues;entiers+=2*demi*n;
  if(v.marque&&v.marque==m.marque){++sautees;continue;}
  montrees[k]=v;
  int x0=233-demi,x1=233+demi;
  if(v.marque&&m.marque){x0=std::max(x0,std::min(v.g,m.g));x1=std::min(x1,std::max(v.d,m.d));}
  x0&=~1;x1=(x1+1)&~1;
  if(x0>=x1)continue;
  rapide(b.data(),y,n,x0,x1);pixels+=n*(x1-x0);
  for(int r=0;r<n;r++)std::copy_n(b.begin()+r*(x1-x0),x1-x0,ecran.begin()+(y+r)*COTE+x0);
 }
 for(int y=20;y<446;y++)for(int x=233-cal.bord[y];x<233+cal.bord[y];x++)if(ecran[y*COTE+x]!=temoinEntier[y*COTE+x]){
  fprintf(stderr,"%s %d : l'ecran montre %04x au lieu de %04x en (%d,%d)\n",quoi,numero,ecran[y*COTE+x],temoinEntier[y*COTE+x],x,y);
  exit(1);
 }
}
int main(){
 if(!oeil::fond(fond.data())||!cal.charger()){fprintf(stderr,"Ressources invalides\n");return 1;}
 acteur.repos=repos.data();acteur.init(cal,fond.data());
 auto suiviR=[](uint16_t *b,int y,int n,int x0,int x1){cal.lignes(b,fond.data(),y,n,x0,x1);};
 auto suiviT=[](uint16_t *b,int y,int n,int x0,int x1){suiviTemoin(cal,b,fond.data(),y,n,x0,x1);};
 auto sceneR=[](uint16_t *b,int y,int n,int x0,int x1){acteur.lignes(cal,b,fond.data(),y,n,x0,x1);};
 auto sceneT=[](uint16_t *b,int y,int n,int x0,int x1){sceneTemoin(acteur,cal,b,fond.data(),y,n,x0,x1);};
 auto suiviV=[](int y,int n){return cal.vue(y,n);};
 auto sceneV=[](int y,int n){return acteur.vue(cal,y,n);};
 // 1. Le suivi en mouvement : la démo de suivi.cpp, à 60 images/s, tous les visages.
 regard::Suivi demo;
 for(int i=0;i<1200;i++){
  const uint32_t t=i*1000/60;
  ld::Mesure f{};
  if(i<1000)f.p[0]={int16_t(2500*sin(i*.017)),int16_t(900+1500*(.5+.5*sin(i*.006)))};
  demo.observer(f,t);
  if(i%170==60)demo.expression(i/170%6);
  if(i==700)demo.regler(80,0);
  if(i==760)demo.regler(0,90);
  if(i%230==100)demo.clin(t);
  cal.preparer(demo.avancer(t));
  comparer("suivi",i,suiviR,suiviT,3);
  afficher("suivi",i,suiviV,suiviR);
 }
 // 2. Des poses au hasard, plus larges que le suivi n'en demande.
 auto reel=[](float a,float b){return std::uniform_real_distribution<float>(a,b)(hasard);};
 for(int i=0;i<1500;i++){
  regard::Pose p{};
  p.angle=reel(-1,1);p.proche=reel(0,1);p.ferme=i%3?0:reel(0,1);
  p.e={reel(-.25f,.95f),reel(-.25f,.95f),reel(-.25f,.25f),i%4?0:reel(0,1),i%5?0:reel(0,1)};
  p.vertical=int(reel(-40,40));p.taille=i%2?0:int(reel(-58,8));
  cal.preparer(p);
  comparer("pose",i,suiviR,suiviT,3);
  afficher("pose",i,suiviV,suiviR);
 }
 // 3. Les 15 scènes, chaque image à 60 images/s.
 int scene=0;
 for(int k=0;k<15;k++)for(unsigned ms=0;ms<jeu::durees[k];ms+=17){
  if(!acteur.preparer(cal,40+k,ms)){fprintf(stderr,"Scene %d refusee\n",40+k);return 1;}
  comparer("scene",++scene,sceneR,sceneT,2);
  afficher("scene",scene,sceneV,sceneR);
 }
 printf("Identique au temoin : %lld images, %lld fenetres. Ecran toujours juste : %lld%% des bandes sautees, %lld%% des pixels du disque envoyes.\n",
        nbImages,fenetres,100*sautees/vues,100*pixels/entiers);
 // 4. Le temps sur ce PC (indicatif), un fil, le disque en demi-bandes.
 auto chrono=[](auto f){
  static uint16_t bande[32*COTE];
  const auto t=std::chrono::steady_clock::now();
  for(int k=0;k<200;k++)for(int y=20;y<446;y+=16)f(bande,y,std::min(16,446-y),20,446);
  return std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-t).count()/200;
 };
 cal.preparer(regard::Pose{});
 const double s1=chrono(suiviR),s0=chrono(suiviT);
 acteur.preparer(cal,45,3000);
 const double a1=chrono(sceneR),a0=chrono(sceneT);
 printf("Sur ce PC, un fil : suivi %.0f us (temoin %.0f), scene %.0f us (temoin %.0f)\n",s1,s0,a1,a0);
}
