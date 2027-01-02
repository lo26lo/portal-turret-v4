// Commande noyaux : chaque noyau de noyaux.S face à sa définition de noyaux.h, sur des
// nombres tirés au hasard et pour toutes les longueurs, puis son coût.
#include <Arduino.h>
#include "esp_cpu.h"
#include "esp_heap_caps.h"
#include "noyaux.h"
#include "ecran.h"

namespace {
using noyaux::Pave;
constexpr int COLS=10,PAVES=4*COLS,ESSAIS=200;
// Tout ce qu'un noyau lit ou écrit, avec deux colonnes de trop : une écriture égarée se voit.
struct alignas(16) Tampon {
 Pave p[PAVES+8],s[PAVES+8];
 int16_t o[(PAVES+8)*8],a[(PAVES+8)*8],b[(PAVES+8)*8];
 uint16_t d[(COLS+2)*8];
};
struct alignas(16) Reglage {
 int16_t t[16],huit[8];
 noyaux::Champ rond,axe,disque;noyaux::Losange losange;noyaux::Segment segment;
 int16_t c[3],e0[5],pas[5][3],lignes[4];
 int saut,sar,y32,base,force;
 uint32_t rv[512],bleu[512],creux[497];
};
uint32_t graine=2463534242u;
uint32_t tirer(){graine^=graine<<13;graine^=graine>>17;graine^=graine<<5;return graine;}
int entre(int a,int b){return a+int(tirer()%uint32_t(b-a+1));}
int16_t mot(){return int16_t(entre(-32767,32767));}
// Chacun dans les bornes que noyaux.h donne.
void regler(Reglage &r,Tampon &t){
 for(auto &v:t.p)for(auto &q:v.c)for(auto &x:q)x=int16_t(entre(0,32767));
 for(auto &v:t.s)for(auto &q:v.c)for(auto &x:q)x=int16_t(entre(0,32767));
 for(auto &x:t.o)x=mot();
 for(auto &x:t.a)x=mot();
 for(auto &x:t.b)x=mot();
 for(auto &x:t.d)x=uint16_t(tirer());
 for(auto &x:r.c)x=int16_t(entre(0,32767));
 for(auto &x:r.huit)x=int16_t(entre(0,32767));
 for(auto &x:r.lignes)x=mot();
 for(int i=0;i<8;i++){r.t[i]=int16_t(-1-32*entre(0,31));r.t[8+i]=int16_t(-1-16*entre(0,31));}
 r.saut=tirer()&1?16:0;r.sar=entre(7,15);r.y32=entre(-2000,16000);r.base=entre(0,600);r.force=entre(0,1023);
 // Un champ : un écart qui croît le long de la ligne, comme vecto::Cercle le règle.
 const int pas=entre(1,4000);
 for(auto g:{&r.rond,&r.axe,&r.disque}){
  for(int i=0;i<8;i++)g->rampe[i]=int16_t(i*pas/8);
  g->pas=int16_t(pas);g->d0=int16_t(entre(-29000,32767));  // un écart n'atteint jamais -32768, même décalé
  g->fin=int16_t(-entre(1,512));g->k=int16_t(entre(1,32767));
  for(int l=0;l<4;l++){g->q0[l]=int16_t(-entre(1,32767));g->decale[l]=int16_t(entre(-3000,3000));}
  g->alpha=int16_t(-entre(1,32768));
 }
 r.axe.q0[0]=int16_t(entre(-500,500));
 for(auto &x:r.disque.q0)x=mot();
 for(int j=0;j<5;j++){r.e0[j]=mot();r.pas[j][0]=int16_t(entre(-1024,1024));r.pas[j][1]=int16_t(entre(-128,128));r.pas[j][2]=int16_t(r.pas[j][0]-3*r.pas[j][1]);}
 auto &g=r.segment;
 const int U=entre(-1024,1024),V=entre(-120,120);
 g.t0=int16_t(entre(-15000,15000));g.tx=int16_t(V);g.tl=int16_t(entre(-1024,1024));g.tc=int16_t(8*V-3*g.tl);
 g.u0=int16_t(entre(-15000,15000));g.ux=int16_t(U);g.ul=int16_t(entre(-128,128));g.uc=int16_t(U-3*g.ul);
 g.demi=int16_t(entre(0,20000));g.H=int16_t(entre(1024,15*1024+512));
}
Tampon *carte=nullptr,*modele=nullptr;
Reglage *r=nullptr;
int faux=0;
// n : de 0 à `max`, en pavés ou en colonnes de `unite` pavés.
template<class A,class B> void essayer(const char *nom,int unite,A &&a,B &&b){
 int ecarts=0;uint32_t cout=~0u,un=~0u;
 char detail[160]="";
 const int max=PAVES/unite;
 for(int k=0;k<ESSAIS;k++){
  regler(*r,*carte);memcpy(modele,carte,sizeof *modele);
  const int n=k<=max?k:k&1?max:entre(1,max);
  const uint32_t t=esp_cpu_get_cycle_count();
  a(*carte,n);
  const uint32_t u=esp_cpu_get_cycle_count()-t;
  if(n==max&&u<cout)cout=u;
  if(n==1&&u<un)un=u;
  b(*modele,n);
  if(!memcmp(carte,modele,sizeof *modele)||ecarts++)continue;
  // Le premier écart, en détail : place dans le tampon, obtenu, attendu.
  const auto *x=reinterpret_cast<const int16_t*>(carte),*y=reinterpret_cast<const int16_t*>(modele);
  int ecrit=snprintf(detail,sizeof detail,"n=%d",n);
  for(size_t i=0,vus=0;i<sizeof *modele/2&&vus<4;i++)if(x[i]!=y[i]){++vus;ecrit+=snprintf(detail+ecrit,sizeof detail-ecrit," [%u] %d pour %d",unsigned(i),x[i],y[i]);}
 }
 faux+=ecarts;
 const float suivant=float(cout-un)/(max-1);
 Serial.printf("NOYAU %-15s %5.1f cycles par %s, %3.0f de mise en route, ",nom,suivant,unite>1?"colonne":"pave",un-suivant);
 if(ecarts)Serial.printf("FAUX %d fois sur %d : %s\n",ecarts,ESSAIS,detail);else Serial.println("juste");
}
}
#define ESSAI(unite,nom,...) essayer(#nom,unite,[](Tampon &t,int n){namespace K=noyaux::carte;K::nom(__VA_ARGS__);},\
                                          [](Tampon &t,int n){namespace K=noyaux::ordinaire;K::nom(__VA_ARGS__);})
void essaiNoyaux(){
 auto place=[](size_t n){return heap_caps_aligned_alloc(16,n,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);};
 carte=static_cast<Tampon*>(place(sizeof(Tampon)));modele=static_cast<Tampon*>(place(sizeof(Tampon)));
 void *m=place(sizeof(Reglage));
 if(carte&&modele&&m){
  r=new(m) Reglage;faux=0;
  for(auto &x:r->rv)x=tirer();
  for(auto &x:r->bleu)x=tirer();
  for(auto &x:r->creux)x=uint16_t(-entre(0,32767));
  const uint32_t *rv=r->rv+512,*bleu=r->bleu+512,*creux=r->creux+497;
  static const uint32_t *tables[3];tables[0]=rv;tables[1]=bleu;tables[2]=creux;
  ESSAI(1,remplir,t.p,n,r->c);
  ESSAI(1,meler,t.p,n,r->c,t.o,r->saut,r->sar);
  ESSAI(1,ajouter,t.p,n,r->c,t.o,r->saut,r->sar);
  ESSAI(1,melerSource,t.p,n,t.s,t.o,r->saut,r->sar);
  ESSAI(1,ajouterSource,t.p,n,t.s,t.o,r->saut,r->sar);
  ESSAI(1,poser,t.p,n,t.s,t.o);
  ESSAI(1,produit,t.o,n,t.a,r->saut,r->sar);
  ESSAI(4,produit,t.o,n,t.a,48,r->sar);  // un canal sur trois d'une suite de pavés
  ESSAI(4,radial,t.p,n,&r->rond,tables[0],tables[1]);
  ESSAI(4,radialReste,t.p,n,&r->rond,tables[0],tables[1],t.o);
  ESSAI(4,radialPaires,t.p,n,&r->rond,tables[0],tables[1]);
  ESSAI(4,aplats,t.p,n,&r->rond,tables[0],tables[1]);
  ESSAI(4,lineaire,t.p,n,&r->axe,tables[0],tables[1]);
  ESSAI(4,opacites,t.o,n,&r->rond,tables[0]);
  ESSAI(4,lueur,t.o,n,&r->rond,tables[2]);
  ESSAI(4,lueurPaires,t.o,n,&r->rond,tables[2]);
  ESSAI(4,disque,t.o,n,&r->disque);
  ESSAI(4,evider,t.o,n,&r->disque);
  ESSAI(4,losange,t.a,t.b,n,r->e0,r->pas,&r->losange);
  ESSAI(4,segment,t.o,n,&r->segment);
  ESSAI(4,distance,t.o,n,t.a,t.b,r->y32);
  ESSAI(1,seuil,t.o,n,t.a,r->base,r->force);
  ESSAI(1,masque,t.o,n,t.a,t.b);
  ESSAI(4,produitColonnes,t.o,n,t.a,r->sar);
  ESSAI(4,unies,t.o,n,r->lignes);
  ESSAI(4,emballer,t.d,t.p,n,r->t);
  ESSAI(4,deballer,t.p,t.d,n);
  ESSAI(4,expedier,t.d,n,t.o);
  ESSAI(4,reculer,t.d,t.d+16,n);
  Serial.printf("NOYAUX : %d ecarts\n",faux);
 }else Serial.println("NOYAUX memoire insuffisante");
 heap_caps_free(carte);heap_caps_free(modele);heap_caps_free(m);
}
