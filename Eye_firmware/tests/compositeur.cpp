// Le compositeur (scene_eclats.h) face au banc vectoriel 03 (epreuve.h) : la
// même image au pixel près, pour toutes les fenêtres que l'écran demande, avec
// ou sans le verre en cache. Puis le temps des deux moteurs sur ce PC (indicatif).
// g++ -std=c++17 -O2 tests/compositeur.cpp OeilTourelle/src/masque.S -o compositeur
// ./compositeur [image.rgb565]
#include "../OeilTourelle/src/scene_eclats.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
using V=std::vector<uint16_t>;
constexpr int W=466;
uint16_t liste[8192],verre[compo::Eclats::COTE*compo::Eclats::COTE];
uint8_t etendue[2048][2];
compo::Eclats scene;

void remplirCompo(int y,int n,uint16_t *l,int x0,int x1){scene.remplir<compo::Direct>(y,n,l,x0,x1);}
void remplirRef(int y,int n,uint16_t *l,int x0,int x1){epreuve::Bande{l,epreuve::pic}.lignes(y,n,x0,x1);}

// La fenêtre [y0, y0+n) x [x0, x1) composée par f, comparée à l'image témoin.
int comparer(void (*f)(int,int,uint16_t*,int,int),const V &temoin,int y0,int n,int x0,int x1){
 const int large=x1-x0;
 V a(n*large+32,0xbadb);
 f(y0,n,a.data()+16,x0,x1);
 for(int k=0;k<16;k++)if(a[k]!=0xbadb||a[a.size()-1-k]!=0xbadb){fprintf(stderr,"Debordement\n");abort();}
 int ecarts=0;
 for(int y=y0;y<y0+n;y++)for(int x=x0;x<x1;x++)
  if(a[16+(y-y0)*large+x-x0]!=temoin[y*W+x]){
   if(!ecarts)fprintf(stderr,"Ecart en (%d,%d), fenetre [%d,%d) [%d,%d) : %04x au lieu de %04x\n",
                      x,y,x0,x1,y0,y0+n,a[16+(y-y0)*large+x-x0],temoin[y*W+x]);
   ++ecarts;
  }
 return ecarts;
}
// Les fenêtres de l'écran : le disque [20, 446) en demi-bandes, l'écran entier
// en bandes de 32 et leurs moitiés, une image d'un coup, et des fenêtres au hasard.
int toutesLesFenetres(const V &temoin){
 int ecarts=comparer(remplirCompo,temoin,0,W,0,W);
 for(int y=20;y<446;y+=32){
  const int n=std::min(32,446-y),m=n/2;
  ecarts+=comparer(remplirCompo,temoin,y,m,20,446)+comparer(remplirCompo,temoin,y+m,n-m,20,446);
 }
 for(int y=0;y<W;y+=32){
  const int n=std::min(32,W-y),m=n/2;
  ecarts+=comparer(remplirCompo,temoin,y,n,0,W)+comparer(remplirCompo,temoin,y,m,0,W)
         +comparer(remplirCompo,temoin,y+m,n-m,0,W);
 }
 std::mt19937 hasard(2027);
 for(int i=0;i<1500;i++){
  const int x=hasard()%W,y=hasard()%W;
  ecarts+=comparer(remplirCompo,temoin,y,1+hasard()%std::min(70,W-y),x,x+1+hasard()%(W-x));
 }
 return ecarts;
}
// Le disque entier en demi-bandes sur un seul fil, `images` fois : µs par image.
double chrono(void (*f)(int,int,uint16_t*,int,int),bool preparer,int images){
 static uint16_t bande[32*W];
 const auto t=std::chrono::steady_clock::now();
 for(int k=0;k<images;k++){
  if(preparer)scene.preparer();
  for(int y=20;y<446;y+=32){
   const int n=std::min(32,446-y),m=n/2;
   f(y,m,bande,20,446);f(y+m,n-m,bande+m*426,20,446);
  }
 }
 return std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-t).count()/images;
}
int main(int argc,char **argv){
 scene.init(verre,liste,8192,etendue);
 for(int y=0;y<W;y++)assert(scene.disque.demi[y]==epreuve::cadre[y].demi);
 // L'atténuation en une multiplication, canal par canal, sur les 65 536 couleurs.
 for(unsigned c=0;c<65536;c++)for(unsigned a=0;a<=32;a++){
  const unsigned r=((c>>11)*a+16)>>5,g=(((c>>5)&63)*a+16)>>5,b=((c&31)*a+16)>>5;
  assert(compo::attenuer(c,a)==((r<<11)|(g<<5)|b));
 }
 // La somme saturée, comme lumiere() du banc, sur les 65 536 fonds.
 for(int t=0;t<16;t++)for(int a=0;a<=32;a+=4)for(unsigned f=0;f<65536;f++)
  assert(compo::ajouter(f,compo::attenuer(epreuve::teintes[t],a))==epreuve::Bande::lumiere(f,t,a,true));
 if(!scene.preparer()){fprintf(stderr,"Rangement : %d entrees pour %d places\n",scene.rang.places,8192);return 1;}
 printf("Rangement : %d entrees pour %d eclats\n",scene.rang.places,scene.nombre);
 V temoin(W*W);
 remplirRef(0,W,temoin.data(),0,W);
 int ecarts=toutesLesFenetres(temoin);
 scene.verre=nullptr;  // sans le cache du verre
 ecarts+=toutesLesFenetres(temoin);
 scene.verre=verre;
 if(ecarts){fprintf(stderr,"%d pixels differents\n",ecarts);return 1;}
 puts("Identique au banc vectoriel : image entiere, disque en demi-bandes, bandes, 1500 fenetres, avec et sans cache du verre.");
 if(argc==2){
  FILE *f=fopen(argv[1],"wb");
  assert(f&&fwrite(temoin.data(),2,temoin.size(),f)==temoin.size());
  fclose(f);
 }
 const int images=30;
 const double ref=chrono(remplirRef,false,images),comp=chrono(remplirCompo,true,images);
 scene.formes=false;const double fond=chrono(remplirCompo,false,images);scene.formes=true;
 scene.verre=nullptr;const double sansCache=chrono(remplirCompo,true,images);scene.verre=verre;
 printf("Sur ce PC, un fil, disque en demi-bandes : vectoriel %.0f us, compositeur %.0f us (fond seul %.0f us, sans cache du verre %.0f us)\n",
        ref,comp,fond,sansCache);
}
