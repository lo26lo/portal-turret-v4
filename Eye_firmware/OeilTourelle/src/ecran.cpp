// Le rendu est le goulot de l'œil : optimisé pour la vitesse même quand
// l'IDE compile le reste pour la taille (-Os). Avant les en-têtes, pour que
// les fonctions de dessin qu'ils définissent en profitent aussi.
#pragma GCC optimize("O2")
#include <Arduino.h>
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_rom_crc.h"
#include <algorithm>
#include <new>
#include <type_traits>
#ifdef FILM_ESSAI
#include "esp_jpeg_dec.h"  // esp_new_jpeg (libraries/), décodeur SIMD de l'ESP32-S3 : le lecteur de film
#endif
#include "ecran.h"
#include "raccord.h"
#include "pose.h"
#include "anneau.h"
#include "atelier.h"
#include "sens.h"

namespace {
using namespace oeil;
using regard::petit;
using regard::grand;
constexpr int LIGNES=32;
constexpr size_t BLOC=LIGNES*W*2;
static_assert(Raccord::BANDE<=LIGNES,"un fondu prend son départ dans un tampon");
// Le disque qui bouge (rayon 213 autour du centre, ou moins : cadrer) reste dans la boîte
// [20, 446) en x et en y, bornes paires comme le veut le CO5300. Hors de ce disque, l'œil
// montre toujours l'anneau `base`.
constexpr int DISQUE0=20,DISQUE1=446,BANDES=(DISQUE1-DISQUE0+LIGNES-1)/LIGNES;
static_assert(DISQUE1<=sens::portee(1)&&DISQUE1<=sens::portee(3),"seule une image entière va jusqu'au revers");
spi_device_handle_t lcd=nullptr;
uint16_t *dma[2],*base;
Raccord transition;
extern "C" const uint8_t vecto_banque[];  // banque.S
const vecto::Banque banque{vecto_banque};
vecto::Moteur *moteur=nullptr;  // le dessin de tout ce que montre l'œil et ses tables, en mémoire interne
enum {RIEN=-99,LACHEE=-98,NOIR=-2,ANNEAU_LED=-3,SUIVI=-4,SCENE=-5};
int derniere=RIEN;  // ce que montre la dernière image : l'un d'eux, ou un clip et le numéro de son image
unsigned mhz=40;
uint32_t dessinUs=0,envoiUs=0,mesures=0,debutDessin=0;  // pour etat
// L'écran, seul sur le bus SPI2. Une commande est une transaction : 02h, l'adresse 00 cmd 00,
// ses paramètres (quatre au plus), sur un fil. Un envoi de pixels aussi : 32h, 00 2C 00 depuis
// le coin de la fenêtre ou 00 3C 00 à la suite du précédent, puis les données sur quatre fils.
// Sans passer par esp_lcd, qui en fait deux à chaque fois : une bande coûte 77 µs de plus que
// ses pixels, au lieu de 130.
void param(unsigned cmd,const uint8_t *p,int n){
 spi_transaction_t t{};
 t.cmd=0x02;t.addr=cmd<<8;t.length=8*n;
 if(n){t.flags=SPI_TRANS_USE_TXDATA;memcpy(t.tx_data,p,n);}
 ESP_ERROR_CHECK(spi_device_polling_transmit(lcd,&t));
}
void pixels(bool suite,const uint16_t *d,size_t taille){
 static spi_transaction_t envois[4];static unsigned n=0;
 spi_transaction_t &t=envois[n++&3];
 t={};
 t.cmd=0x32;t.addr=suite?0x3C00:0x2C00;t.flags=SPI_TRANS_MODE_QIO;t.length=8*taille;t.tx_buffer=d;
 ESP_ERROR_CHECK(spi_device_queue_trans(lcd,&t,portMAX_DELAY));
}
void reg(unsigned cmd,uint8_t v){param(cmd,&v,1);}
void zone(unsigned cmd,unsigned a,unsigned b){
 uint8_t fen[4]={uint8_t(a>>8),uint8_t(a),uint8_t(b>>8),uint8_t(b)};
 param(cmd,fen,4);
}
// Où vont les pixels qui suivent : [x0, x1) x [y0, y1) de l'image, que l'écran tourne (sens.h).
int quart=0;
void ouvrir(const sens::Fenetre &f){zone(0x2A,f.a0,f.a1);zone(0x2B,f.b0,f.b1);}
void fenetre(int x0,int x1,int y0,int y1){ouvrir(sens::fenetre(quart,x0,x1,y0,y1));}
// La fin du plus ancien envoi de pixels.
void attendre(){spi_transaction_t *t;ESP_ERROR_CHECK(spi_device_get_trans_result(lcd,&t,pdMS_TO_TICKS(400)));}
// La dernière bande d'une image part pendant que la suivante se prépare (rafraichirDisque).
// À appeler avant de se servir autrement du bus ou des tampons.
bool enVol=false;
void finirEnvoi(){if(enVol)attendre();enVol=false;}

// ------------------------------------------------------------------ les deux cœurs
// Le second cœur (0) fait un calcul pendant que la boucle (cœur 1) fait le sien. La
// réception WS2812, sur le cœur 0 en priorité 17, passe toujours avant cette tâche de
// priorité 1.
struct {void(*calcul)(const void*);const void *objet;} tache;
SemaphoreHandle_t aFaire=nullptr,fait=nullptr;
TaskHandle_t second=nullptr;
void aide(void*){
 for(;;){
  xSemaphoreTake(aFaire,portMAX_DELAY);
  tache.calcul(tache.objet);
  xSemaphoreGive(fait);
 }
}
// Deux calculs qui n'écrivent rien en commun, chacun sur un cœur.
template<class F,class G> void ensemble(F &&f,G &&g){
 if(!aFaire){f();g();return;}
 tache={[](const void *p){(*static_cast<const std::remove_reference_t<G>*>(p))();},&g};
 xSemaphoreGive(aFaire);
 f();
 xSemaphoreTake(fait,portMAX_DELAY);
}
constexpr auto aDeux=[](auto &&f,auto &&g){ensemble(f,g);};
// Où couper une bande de n lignes entre les deux : le moteur dessine par rangées de quatre.
constexpr int moitie(int n){return n/2&~3;}

// ------------------------------------------------------------------ ce qui se dessine
// Dessine les lignes [y, y+n), colonnes [x0, x1), dans `lignes` (mémoire
// interne, x1-x0 pixels par ligne), sans inverser les octets.
using Remplir=void(*)(int y,int n,uint16_t *lignes,int x0,int x1);
void remplirOeil(int y,int n,uint16_t *l,int x0,int x1){moteur->lignes(l,base,y,n,x0,x1);}
void remplirNoir(int,int n,uint16_t *l,int x0,int x1){memset(l,0,n*(x1-x0)*2);}
// Ce qui a dessiné la dernière image, et la redessinerait : un fondu part d'elle.
Remplir dernier=remplirNoir;
// L'écran montre l'anneau `base` tout autour du disque.
bool anneauPropre=false;
// Les octets de chaque pixel dans l'ordre de l'écran, par les instructions
// vectorielles (PIE) de l'ESP32-S3 : 16 pixels à la fois, séparés en octets
// pairs et impairs puis entrelacés dans l'autre sens. Elles ne lisent et
// n'écrivent qu'à des adresses multiples de 16 : les bouts se font un par un.
void inverser(uint16_t *p,int n){
 for(;n>0&&(uintptr_t(p)&15);--n,++p)*p=__builtin_bswap16(*p);
 int blocs=n/16;
 if(blocs>0){
  const uint16_t *s=p;
  asm volatile("1:\n"
               "ee.vld.128.ip q0,%[s],16\n"
               "ee.vld.128.ip q1,%[s],16\n"
               "ee.vunzip.8 q0,q1\n"
               "ee.vzip.8 q1,q0\n"
               "ee.vst.128.ip q1,%[d],16\n"
               "ee.vst.128.ip q0,%[d],16\n"
               "addi %[n],%[n],-1\n"
               "bnez %[n],1b\n"
               :[s]"+r"(s),[d]"+r"(p),[n]"+r"(blocs)::"memory");
 }
 for(int i=0;i<n%16;i++)p[i]=__builtin_bswap16(p[i]);
}
// Le fondu en cours, sur des lignes qui viennent d'être dessinées.
void fondre(int y,int n,uint16_t *d,int x0,int x1){
 if(!transition.enCours())return;
 for(int r=y;r<y+n;r++)for(int i=r*W+x0;i<r*W+x1;i++,d++)*d=transition.pixel(i,*d);
}
// Une part de bande prête à partir : dessinée, fondue, octets inversés.
void demiBande(Remplir remplir,int y,int n,uint16_t *d,int x0,int x1){
 if(n<=0)return;
 remplir(y,n,d,x0,x1);
 fondre(y,n,d,x0,x1);
 inverser(d,n*(x1-x0));
}
// Les lignes [y, y+n), colonnes [x0, x1), dans `d`, prêtes à partir.
void preparerBande(Remplir remplir,int y,int n,uint16_t *d,int x0,int x1){
 const int m=moitie(n);
 ensemble([&]{demiBande(remplir,y,m,d,x0,x1);},[&]{demiBande(remplir,y+m,n-m,d+m*(x1-x0),x0,x1);});
}
// Une part de bande du disque, entre des colonnes de pixels multiples de huit : prête à
// partir, et où elle n'est plus ce que l'écran montre, d'après les empreintes `vues` de
// ses colonnes de huit pixels (partout, si l'on n'en sait rien), mises à jour.
struct Part {
 Remplir remplir;int y,n;uint16_t *d;int x0,x1;uint32_t *vues;bool tout;
 int g=W,f=0;  // ce qui a changé : les colonnes de pixels [g, f)
};
void demiDisque(Part &q){
 if(q.n<=0)return;
 q.remplir(q.y,q.n,q.d,q.x0,q.x1);
 fondre(q.y,q.n,q.d,q.x0,q.x1);
 vecto::expedier(q.d,q.n,q.x0,q.x1,q.vues,q.tout,q.g,q.f);
}
#ifdef VECTO_PROFIL
// temoin 1 : l'écran imité en PSRAM. Tout ce qui lui est envoyé y est recopié ; après chaque
// image, dans tous les modes, il doit être celle que l'on obtient en la dessinant en entier.
struct Temoin {uint16_t *ecran=nullptr;uint32_t images=0,fausses=0,pixels=0;int exemples=0;} temoin;
void temoigner(const uint16_t *d,int y,int n,int x0,int x1){
 if(temoin.ecran)for(int r=0;r<n;r++)memcpy(temoin.ecran+(y+r)*W+x0,d+r*(x1-x0),(x1-x0)*2);
}
void verifierEcran(Remplir remplir){
 if(!temoin.ecran)return;
 finirEnvoi();
 int faux=0,x0=W,x1=0,y0=W,y1=0;
 for(int y=0;y<W;y+=LIGNES){
  const int n=(W-y)<LIGNES?W-y:LIGNES;
  preparerBande(remplir,y,n,dma[0],0,W);
  const uint16_t *a=dma[0],*b=temoin.ecran+y*W;
  if(!memcmp(a,b,n*W*2))continue;
  for(int i=0;i<n*W;i++)if(a[i]!=b[i]){
   ++faux;x0=petit(x0,i%W);x1=grand(x1,i%W);y0=petit(y0,y+i/W);y1=grand(y1,y+i/W);
  }
 }
 ++temoin.images;temoin.pixels+=faux;temoin.fausses+=faux>0;
 if(faux&&temoin.exemples++<5)
  Serial.printf("TEMOIN image %lu (derniere %d, fondu %d) : %d pixels faux, x %d a %d, y %d a %d\n",(unsigned long)temoin.images,
                derniere,int(transition.enCours()),faux,x0,x1,y0,y1);
}
#else
inline void temoigner(const uint16_t*,int,int,int,int){}
inline void verifierEcran(Remplir){}
#endif

// ------------------------------------------------------------------ l'envoi
// La fin d'une image entière, d'un quart de tour : ses dernières lignes, prêtes dans la dernière
// bande `d`, s'écrivent par l'autre bout (sens.h), retournées sur place.
void envoyerRevers(uint16_t *d){
 const int portee=sens::portee(quart),n=W-portee;
 if(!n)return;
 d+=portee%LIGNES*W;
 for(int r=0;r<n/2;r++)std::swap_ranges(d+r*W,d+(r+1)*W,d+(n-1-r)*W);
 const sens::Fenetre f=sens::revers(quart);
 reg(0x36,f.reg);ouvrir(f);
 pixels(false,d,n*W*2);attendre();
 reg(0x36,sens::SENS[quart].reg);
}
// Envoi continu d'une image entière (par défaut) : la fenêtre une fois, puis les
// bandes s'enchaînent en "écriture continue" (0x3C) sans attendre l'écran ; la
// bande suivante se dessine pendant que deux bandes au plus sont en file.
bool continu=true;
void rafraichirContinu(Remplir remplir){
 finirEnvoi();
 const int portee=sens::portee(quart);
 fenetre(0,W,0,portee);
 int enFile=0;uint16_t *d=nullptr;
 for(int y=0;y<W;y+=LIGNES){
  const int lignes=(W-y)<LIGNES?W-y:LIGNES;
  d=dma[(y/LIGNES)&1];
  if(enFile==2){attendre();--enFile;}  // la bande d'avant-avant a quitté ce tampon
  preparerBande(remplir,y,lignes,d,0,W);
  pixels(y,d,petit(lignes,portee-y)*W*2);
  temoigner(d,y,lignes,0,W);
  ++enFile;
 }
 while(enFile--)attendre();
 envoyerRevers(d);
}
// Envoi par bandes (commande continu 0, secours) : la fenêtre à chaque bande.
void rafraichirBandes(Remplir remplir){
 finirEnvoi();
 uint16_t *d=nullptr;
 for(int y=0;y<W;y+=LIGNES){
  const int lignes=(W-y)<LIGNES?W-y:LIGNES,ici=petit(lignes,sens::portee(quart)-y);
  d=dma[(y/LIGNES)&1];
  preparerBande(remplir,y,lignes,d,0,W);
  if(y)attendre();
  fenetre(0,W,y,y+ici);
  pixels(false,d,ici*W*2);
  temoigner(d,y,lignes,0,W);
 }
 attendre();
 envoyerRevers(d);
}
// Le balayage de la dalle. Le CO5300 relit sa mémoire 59 fois par seconde, de la
// ligne 0 vers le bas, et le dit sur sa broche TE : haute pendant le retour
// vertical, elle retombe quand la relecture repart.
constexpr int TE_GPIO=9;
volatile uint32_t balayages=0,balayageDebut=0,retourDebut=0,balayagePeriode=16950,retourUs=0;  // µs
void IRAM_ATTR teChange(){
 const uint32_t t=micros();
 if((REG_READ(GPIO_IN_REG)>>TE_GPIO)&1){retourDebut=t;return;}
 const int32_t ecart=int32_t(t-balayageDebut)-int32_t(balayagePeriode);
 if(ecart>-3000&&ecart<3000)balayagePeriode=balayagePeriode+ecart/8;
 retourUs=t-retourDebut;
 balayageDebut=t;balayages=balayages+1;
}
struct Dalle {
 uint32_t n,debut,periode,ligne;  // balayage en cours, son début, sa durée (µs), une ligne (ns)
 bool vue;
 uint32_t passe(uint32_t depuis,int p)const{return depuis+uint32_t(p)*ligne/1000;}  // à la ligne p
};
Dalle lireDalle(){
 Dalle d;
 do{d.n=balayages;d.debut=balayageDebut;}while(d.n!=balayages);
 d.periode=balayagePeriode;
 d.ligne=(d.periode-(retourUs<3000?retourUs:0))*1000/W;
 d.vue=d.n&&micros()-d.debut<3*d.periode;
 return d;
}
// Attend l'instant `quand` (micros), en laissant la main tant qu'il est loin.
uint32_t attenteUs=0;
void patienter(uint32_t quand){
 const uint32_t debut=micros();
 for(int32_t reste;(reste=int32_t(quand-micros()))>0&&reste<60000;){
  if(reste>2000)delay(1);
  else esp_rom_delay_us(reste>50?50:reste);
 }
 attenteUs+=micros()-debut;
}
// Une image dont la bordure est déjà l'anneau à l'écran : le disque seul, bande
// par bande, et de chaque bande ce qui a changé seulement. Moteur::vue() dit ce que
// montre une bande (regard::Vue) : rien n'est dessiné si c'est ce que l'écran
// montre déjà, sinon les colonnes vivantes de l'image d'avant et de celle-ci. Un
// œil ouvert qui regarde ailleurs ne redessine que son ouverture, un œil immobile
// rien. Pendant un fondu, toute la corde du disque que la bande traverse.
//
// Une fois dessinée, elle ne part qu'entre la première et la dernière colonne de
// huit pixels qui ont changé (empreintes) : en moyenne, les trois quarts d'un clip.
//
// Elles partent derrière le balayage (commande synchro, 1 par défaut). Une image
// droite a son bas en ligne 0 de la dalle, relue la première : on écrit donc du
// bas vers le haut (l'inverse à 180°), jamais devant la relecture. La dalle montre
// l'image d'avant en entier, puis la nouvelle en entier au balayage suivant, sans
// couture là où les deux se croiseraient, à condition que l'écriture finisse
// avant d'être rattrapée : une image plus lente que ce délai part aussitôt
// (« libre »). Une image au plus par balayage : une de plus ne se verrait pas.
//
// Un quart de tour plus loin, nos bandes sont des colonnes de la dalle, que le balayage
// traverse d'un bout à l'autre. L'image part donc en deux moitiés, la droite et la
// gauche : toutes les bandes de celle que la dalle relit d'abord, dès qu'elle l'a relue,
// puis celles de l'autre. Chacune a ainsi plus d'une demi-période sans croiser personne.
// Une image où tout le disque change, comme au milieu d'un clignement, n'y tient pas (l'envoi
// seul prend une période) : elle part d'un seul tenant et aussitôt, comme un fondu.
regard::Vue montrees[BANDES];  // ce que montre chaque bande à l'écran (marque 0 : inconnu)
uint32_t empreintes[BANDES][2][W/8+1];  // les pixels qu'il montre, par colonnes de huit, sur chaque moitié de bande
struct {int g,d;} cordes[BANDES];  // les colonnes [g, d) que le disque touche dans chaque bande
uint32_t surface=0;            // pixels de ces cordes, pour etat
// Ce que montre la bande [y, y+n) de l'image : rang numérote celles d'un fondu, toutes différentes.
regard::Vue voir(Remplir remplir,int y,int n,uint32_t rang){
 if(remplir!=remplirOeil)return {};
 if(!transition.enCours())return moteur->vue(y,n);
 const uint32_t m=0x20000000u|(rang&0x1FFFFFFFu);  // ni une image (à partir de 0x40000000), ni des volets seuls
 return {m,0,W,m};
}
// Ce qui part d'un coup : les lignes [y, y+n) et les colonnes [x0, x1) de la bande k.
struct Bande {
 int k,y,n,x0,x1;bool tout;  // tout : on ne sait pas ce qu'elle montre
 // Les lignes de la dalle qu'elle couvre : la première, et combien.
 int p()const{return sens::premiere(quart,x0,x1,y,y+n);}
 int l()const{return sens::debout(quart)?x1-x0:n;}
 uint32_t envoi()const{return uint32_t(n)*(x1-x0)*4/mhz;}  // µs : 16 bits par pixel sur 4 fils
};
constexpr int MILIEU=W/2&~7;  // d'un quart de tour : où l'image se coupe en deux moitiés
// La dessine dans `d` à deux cœurs, puis la serre sur les colonnes qui ont changé : [x0, x1)
// en ressort réduit à elles. Faux s'il n'y en a pas.
bool preparerDisque(Remplir remplir,Bande &b,uint16_t *d){
 const int large=b.x1-b.x0,m=moitie(b.n);
 Part haut{remplir,b.y,m,d,b.x0,b.x1,empreintes[b.k][0],b.tout};
 Part bas{remplir,b.y+m,b.n-m,d+m*large,b.x0,b.x1,empreintes[b.k][1],b.tout};
 ensemble([&]{demiDisque(haut);},[&]{demiDisque(bas);});
 const int g=petit(haut.g,bas.g),f=grand(haut.f,bas.f);
 if(g>=f)return false;
 if(f-g<large)for(int r=0;r<b.n;r++)noyaux::carte::reculer(d+r*(f-g),d+r*large+g-b.x0,(f-g)/8);
 b.x0=g;b.x1=f;
 return true;
}
int synchro=1;
uint32_t dernierBalayage=0;
struct Compte {uint32_t images,envoyees,libres,coutures,bandes,ecriture,pixels;} compte={};  // pour etat
void rafraichirDisque(Remplir remplir){
 Bande b[BANDES*2];
 int nb=0,i=0;uint32_t bus=0;  // µs, l'envoi seul de tout ce qui se dessine, fenêtres comprises
 const bool debout=sens::debout(quart),basDAbord=sens::basDAbord(quart),fondu=transition.enCours();
 ++compte.images;
 // Par précaution, une bande est renvoyée de temps en temps même inchangée :
 // toutes les 16 images, soit le disque entier en 4 s environ.
 static uint32_t tour=0;
 if(++tour%16==0)montrees[(tour/16)%BANDES].marque=0;
 Bande vues[BANDES];  // ce qui a pu changer dans chaque bande
 for(int k=0;k<BANDES;k++){
  const int y=DISQUE0+k*LIGNES,n=(DISQUE1-y)<LIGNES?DISQUE1-y:LIGNES;
  const regard::Vue v=voir(remplir,y,n,tour),m=montrees[k];
  vues[k]={k,y,n,0,0,!m.marque};
  if(v.marque&&v.marque==m.marque)continue;
  montrees[k]=v;
  int x0=cordes[k].g,x1=cordes[k].d;
  if(v.marque&&m.marque&&v.decor==m.decor){x0=grand(x0,petit(v.g,m.g));x1=petit(x1,grand(v.d,m.d));}
  vues[k].x0=x0&~7;vues[k].x1=(x1+7)&~7;
 }
 // Ce qui part : d'un seul tenant, ou la moitié que la dalle relit d'abord, puis l'autre.
 auto lister=[&](bool moities){
  nb=0;bus=0;
  for(int r=0;r<1+moities;r++){
   const bool droite=moities&&r!=sens::droiteDAbord(quart);
   for(int j=0;j<BANDES;j++){
    Bande &c=b[nb];c=vues[basDAbord?BANDES-1-j:j];
    if(moities){if(droite)c.x0=grand(c.x0,MILIEU);else c.x1=petit(c.x1,MILIEU);}
    if(c.x0<c.x1){++nb;bus+=c.envoi()+80;}
   }
  }
 };
 // Ce que l'écriture va durer : l'envoi seul, allongé comme pour les dernières
 // images s'il est plus lent que le bus (en 256es, 2,5 fois au plus : un à-coup
 // isolé ne doit pas faire renoncer à suivre la dalle). Les fondus, bien plus lents, à part,
 // et les moitiés aussi.
 static uint32_t couts[3]={320,320,256};
 uint32_t &cout=couts[fondu?1:debout?2:0];
 Dalle dalle=lireDalle();
 // Le retard permis au départ de la bande i sur le balayage suivi avant que le prochain ne rattrape l'écriture.
 auto permis=[&]()->int32_t{
  const int32_t periode=dalle.periode;
  if(!debout)return int32_t(dalle.passe(periode,b[nb-1].p()+b[nb-1].l()-b[i].p()))-int32_t(bus*cout/256)-1000;
  // Chaque part attend que la dalle l'ait relue en entier, et doit finir avant qu'elle y revienne.
  int32_t marge=periode,fin=0;
  for(int j=i;j<nb;j++){
   fin=grand(fin,int32_t(dalle.passe(0,b[j].p()+b[j].l())))+int32_t((b[j].envoi()+80)*cout/256);
   marge=petit(marge,int32_t(dalle.passe(periode,b[j].p()))-fin-300);
  }
  return marge;
 };
 // Le premier balayage derrière lequel elle peut partir, si elle est prête à l'instant `prete`.
 int32_t retard=0;  // à ce départ ; négatif : ce qu'il faudra l'attendre
 auto viser=[&](uint32_t prete,int32_t marge){
  // Debout, la première moitié attend le milieu d'un balayage : celui d'avant peut encore servir.
  uint32_t n=dalle.n-debout;
  if(int32_t(dernierBalayage-n)>=0)n=dernierBalayage+1;
  retard=int32_t(prete-dalle.debut)-int32_t(n-dalle.n)*int32_t(dalle.periode)-int32_t(dalle.passe(0,b[i].p()+(debout?b[i].l():0)));
  for(;retard>marge;retard-=int32_t(dalle.periode))++n;
  return n;
 };
 // Debout : en moitiés, si elle peut finir à temps ainsi. Celle qui a besoin de presque toute une
 // période n'attend pas pour autant le balayage suivant : son animation perdrait un tiers de ses images.
 bool moities=debout&&!fondu&&synchro&&dalle.vue;
 lister(moities);
 if(moities&&nb){
  const int32_t marge=permis();
  viser(micros()+300,marge);
  const bool lourde=bus*cout/256+3000>dalle.periode;
  if(marge<0||(lourde&&retard<-2000)){moities=false;lister(false);}
 }
 // La prochaine bande où quelque chose a changé, à partir de la i-ème, dans `d`.
 auto preparer=[&](uint16_t *d){while(i<nb&&!preparerDisque(remplir,b[i],d))++i;return i<nb;};
 static int libre=0;  // le tampon qui n'est pas en vol
 if(!preparer(dma[libre]))return;
 const uint32_t ici=micros();
 dalle=lireDalle();
 const int32_t marge=permis();
 const bool suivre=synchro&&dalle.vue&&marge>=0&&moities==debout;
 uint32_t debut=0;  // le début du balayage suivi
 if(suivre){dernierBalayage=viser(ici,marge);debut=dalle.debut+(dernierBalayage-dalle.n)*dalle.periode;}
 bool couture=false;
 uint32_t depart=0,attendu=0,fini=0;
 do{
  finirEnvoi();
  const Bande &c=b[i];
  const int large=c.x1-c.x0,p=c.p(),l=c.l();
  const uint32_t ecrire=c.envoi();
  if(suivre){
   // Une bande étroite s'écrit plus vite que la dalle ne la relit : partir plus tard. Debout,
   // elle s'écrit tout le long de ses lignes à la fois : il faut qu'elles soient toutes relues.
   const uint32_t relire=uint32_t(l)*dalle.ligne/1000;
   patienter(dalle.passe(debut,p)+(debout?relire:relire>ecrire?relire-ecrire:0)+40);
   const uint32_t t=micros(),rattrape=debut+dalle.periode;
   couture|=int32_t(t-dalle.passe(rattrape,p))>0||int32_t(t+ecrire-dalle.passe(rattrape,debout?p:p+l))>0;
  }
  if(!depart){depart=micros()|1;attendu=attenteUs;}
  fenetre(c.x0,c.x1,c.y,c.y+c.n);
  pixels(false,dma[libre],c.n*large*2);enVol=true;
  fini=micros()+ecrire;
  ++compte.bandes;compte.pixels+=c.n*large;
  temoigner(dma[libre],c.y,c.n,c.x0,c.x1);
  ++i;libre^=1;
 }while(preparer(dma[libre]));
 const uint32_t la=micros(),duree=(int32_t(fini-la)>0?fini:la)-depart-(attenteUs-attendu),mesuree=duree*256/bus;
 // En moitiés, une fin un peu trop tardive ne se verrait qu'en bas du milieu : la moyenne suffit.
 // D'un seul tenant, plus court, n'en dit pas autant : il ne la change que peu à peu.
 if(debout&&!fondu)cout+=(int32_t(mesuree<640?mesuree:640)-int32_t(cout))/(moities?4:32);
 else cout=mesuree>cout?(mesuree<640?mesuree:640):cout-(cout-mesuree)/16;
 compte.ecriture+=duree;
 ++compte.envoyees;compte.libres+=!suivre;compte.coutures+=couture;
}
// Dessine et envoie une image. Tout sauf le noir se montre dans l'anneau : une fois
// qu'il est à l'écran, le disque suffit, même pendant un fondu d'un dessin à l'autre.
void rafraichir(Remplir remplir){
 const uint32_t debut=micros(),attendu=attenteUs;
 if(debutDessin){dessinUs+=debut-debutDessin;debutDessin=0;}
 dernier=remplir;
 if(continu&&anneauPropre&&remplir!=remplirNoir)rafraichirDisque(remplir);
 else{
  for(auto &m:montrees)m.marque=0;
  if(continu)rafraichirContinu(remplir);else rafraichirBandes(remplir);
  anneauPropre=remplir!=remplirNoir&&!transition.enCours();
 }
 envoiUs+=micros()-debut-(attenteUs-attendu);++mesures;
 verifierEcran(remplir);
}
// ------------------------------------------------------------------ la place de l'image
Cadre cadre;bool repere=false,cadreChange=true;
// Avant de préparer une image : ce que cadrer() et tourner() ont demandé depuis la dernière. Un
// fondu en cours part de l'ancienne place, l'image suivante est à la nouvelle.
int quartVoulu=0;
void poserCadre(){
 if(!cadreChange)return;
 cadreChange=false;finirEnvoi();
 quart=quartVoulu;if(lcd)reg(0x36,sens::SENS[quart].reg);
 const float ox=233+cadre.x,oy=233+cadre.y;
 moteur->cadrer(cadre.taille,ox,oy);
 ensemble([&]{vecto::anneau(base,cadre.taille,ox,oy,repere,0,W/2);},[&]{vecto::anneau(base,cadre.taille,ox,oy,repere,W/2,W);});
 surface=0;
 for(int k=0;k<BANDES;k++){
  const int y=DISQUE0+k*LIGNES,n=petit(LIGNES,DISQUE1-y);auto &c=cordes[k];
  moteur->corde(y,n,c.g,c.d);
  surface+=n*grand(0,c.d-c.g);
 }
 anneauPropre=false;derniere=RIEN;
}
// Le rang d'une image, ms après le début, à 60 par seconde.
int rangImage(uint32_t ms,int images){return petit(int(ms*60/1000),images-1);}
// L'image d'une animation reçue, d'un clip (1 à 37) ou d'une scène (40 à 54), ms après son début.
void preparerAnimation(int id,uint32_t ms){
 if(const vecto::Perso *a=atelier::trouver(id))moteur->preparer(*a,rangImage(ms,a->images()),aDeux);
 else if(vecto::poserScene(moteur->pose,id,ms))moteur->preparer(aDeux);
 else{
  const int clip=id>=1&&id<=vecto::CLIPS?id:1;  // une animation qui n'est plus là : la veille
  moteur->preparer(banque,clip,rangImage(ms,banque.images(clip)),aDeux);
 }
}
}
bool fonduEnCours(){return transition.enCours();}
// À chaque image, avant de la dessiner : ce qu'elle montre (cle). Si c'est autre chose, un fondu
// part de la dernière, redessinée une fois, avec les réglages encore en place. Faux : il part à
// l'instant, l'écran montre déjà son début, il n'y a rien à dessiner cette fois.
bool preparerImage(int cle,uint32_t t){
 const bool nouveau=transition.avancer(cle,t,[](int y,int n){
  finirEnvoi();
  uint16_t *d=dma[0];const int m=moitie(n);
  ensemble([&]{dernier(y,m,d,0,W);},[&]{dernier(y+m,n-m,d+m*W,0,W);});
  return d;
 });
 return !nouveau;
}
void lacher(const void *debut,size_t taille){
 const auto *d=static_cast<const uint8_t*>(debut);
 if(!taille||dernier!=remplirOeil||moteur->image<d||moteur->image>=d+taille)return;
 // La prochaine image partira en fondu de ce que montre l'écran, copié à l'instant. Jusque-là
 // ce fondu reste à son début : ce que dessine `dernier` ne s'y voit pas.
 preparerImage(LACHEE,millis());dernier=remplirNoir;derniere=RIEN;
}
void luminosite(uint8_t valeur){reg(0x51,valeur);}
Cadre cadrer(Cadre c,bool r){
 auto borne=[](float v,float bas,float haut){return v>=bas?v>haut?haut:v:bas;};  // ce qui n'est pas un nombre : bas
 c.taille=borne(c.taille,.6f,1);
 const float jeu=grand(0,int((212.9f-213.5f*c.taille)*10))/10.f;  // le disque reste dans sa boîte
 c.x=borne(c.x,-jeu,jeu);c.y=borne(c.y,-jeu,jeu);
 cadre=c;repere=r;cadreChange=true;
 return c;
}
void tourner(int quarts){quartVoulu=quarts&3;cadreChange=true;}
void ecranInit(unsigned horloge){
 mhz=horloge==80?80:40;
 if(!psramFound()){Serial.println("PSRAM introuvable : choisir OPI PSRAM.");ESP_ERROR_CHECK(ESP_ERR_NO_MEM);}
 // En mémoire interne, les plus gros d'abord : il leur faut de la place d'un seul tenant.
 // Le moteur : ses tables et ses formes, ce dont chaque cœur se sert à chaque pixel, et
 // le classement des éclats des clips 03 et 13. Alignés sur 16 octets : les noyaux ne
 // lisent et n'écrivent que là.
 constexpr int ECLATS=vecto::ECLATS_MAX,PLACES=3*ECLATS;
 auto interne=[](size_t n){
  void *p=heap_caps_aligned_alloc(16,n,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  return p?p:heap_caps_aligned_alloc(16,n,MALLOC_CAP_SPIRAM);
 };
 void *m=interne(sizeof(vecto::Moteur));
 auto *brouillons=static_cast<vecto::Brouillon*>(interne(2*sizeof(vecto::Brouillon)));
 auto *liste=static_cast<uint16_t*>(interne(PLACES*2));
 auto *etendue=static_cast<uint8_t(*)[2]>(interne(ECLATS*2));
 for(auto &p:dma)p=static_cast<uint16_t*>(heap_caps_aligned_alloc(16,BLOC,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA));
 base=static_cast<uint16_t*>(ps_malloc(octets));
 transition.depart=static_cast<uint16_t*>(ps_malloc(octets));
 if(!m||!brouillons||!liste||!etendue||!dma[0]||!dma[1]||!base||!transition.depart)ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
 moteur=new(m) vecto::Moteur;
 moteur->init(banque,brouillons,liste,PLACES,etendue,ECLATS);
 aFaire=xSemaphoreCreateBinary();fait=xSemaphoreCreateBinary();
 if(!aFaire||!fait||xTaskCreatePinnedToCore(aide,"Rendu",6144,nullptr,1,&second,0)!=pdPASS)
  aFaire=nullptr;  // sans second cœur, la boucle dessine tout
 poserCadre();

 // CO5300 Waveshare, QSPI 40 MHz (80 MHz en essai, commande horloge). Les broches
 // passent par la matrice GPIO de l'ESP32-S3.
 spi_bus_config_t b{};b.sclk_io_num=11;b.data0_io_num=12;b.data1_io_num=13;
 b.data2_io_num=14;b.data3_io_num=15;
 b.data4_io_num=b.data5_io_num=b.data6_io_num=b.data7_io_num=-1;
 b.max_transfer_sz=BLOC;
 ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST,&b,SPI_DMA_CH_AUTO));
 spi_device_interface_config_t c{};
 c.command_bits=8;c.address_bits=24;c.clock_speed_hz=mhz*1000000;c.spics_io_num=10;
 c.flags=SPI_DEVICE_HALFDUPLEX;c.queue_size=4;
 ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST,&c,&lcd));
 ESP_ERROR_CHECK(spi_device_acquire_bus(lcd,portMAX_DELAY));  // une fois pour toutes
 pinMode(8,OUTPUT);digitalWrite(8,LOW);delay(12);digitalWrite(8,HIGH);delay(155);
 reg(0x36,0);reg(0x3A,0x55);reg(0xfe,0);reg(0xc4,0x80);reg(0x3a,0x55);
 reg(0x35,0);reg(0x53,0x20);luminosite(LUMIERE_INIT);reg(0x63,255);
 param(0x11,nullptr,0);delay(120);
 // Toute sa mémoire en noir avant de l'allumer : l'image n'en couvre pas les bords.
 memset(dma[0],0,BLOC);zone(0x2A,0,sens::COLONNES-1);zone(0x2B,0,W-1);
 for(int k=0;k<sens::COLONNES/LIGNES;k++){pixels(k,dma[0],BLOC);attendre();}
 param(0x29,nullptr,0);delay(10);reg(0x36,sens::SENS[quart].reg);
 // La broche TE (reg 35h à 0 plus haut : haute pendant le retour vertical).
 pinMode(TE_GPIO,INPUT);
 attachInterrupt(TE_GPIO,teChange,CHANGE);
 rafraichir(remplirNoir);
}
void envoiContinu(bool oui){continu=oui;anneauPropre=false;}
void envoiSynchro(bool oui){synchro=oui;anneauPropre=false;}
void infoEcran(){
 // Depuis le dernier etat : les images du disque et les balayages de la dalle
 // écoulés ; les images identiques à la précédente (rien envoyé), celles trop
 // lentes pour suivre le balayage (libres), celles qu'il a rattrapées (coutures).
 static uint32_t avant=0;
 const Dalle d=lireDalle();
 const uint32_t n=compte.images?compte.images:1,e=compte.envoyees?compte.envoyees:1;
 Serial.printf("Ecran QSPI %u MHz, envoi %s, dalle %.1f Hz, synchro %d : %lu images en %lu balayages"
               " (%lu identiques, %lu libres, %lu coutures), %.1f bandes sur %d, ecriture %lu us, %lu%% des pixels\n",
               mhz,continu?"continu":"par bandes",d.vue?1e6f/d.periode:0.f,synchro,(unsigned long)compte.images,
               (unsigned long)(d.n-avant),(unsigned long)(compte.images-compte.envoyees),(unsigned long)compte.libres,
               (unsigned long)compte.coutures,float(compte.bandes)/n,BANDES,(unsigned long)(compte.ecriture/e),
               (unsigned long)(uint64_t(compte.pixels)*100/(uint64_t(n)*surface)));
 compte={};avant=d.n;
 Serial.printf("Memoire interne libre %u o (plus grand bloc %u), moteur %s (%u o) et brouillons %s (%u o), pile du second coeur %u o libres\n",
               heap_caps_get_free_size(MALLOC_CAP_INTERNAL),heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
               esp_ptr_external_ram(moteur)?"PSRAM":"interne",sizeof(vecto::Moteur),
               esp_ptr_external_ram(moteur->brouillons)?"PSRAM":"interne",2*sizeof(vecto::Brouillon),
               second?unsigned(uxTaskGetStackHighWaterMark(second)):0);
}
// Le disque entier de l'image préparée, octets inversés, sans envoi : sur un cœur ou à deux.
void dessinerDisque(Remplir remplir,bool deux){
 for(int y=DISQUE0;y<DISQUE1;y+=LIGNES){
  const int n=(DISQUE1-y)<LIGNES?DISQUE1-y:LIGNES;
  if(deux)preparerBande(remplir,y,n,dma[1],DISQUE0,DISQUE1);
  else demiBande(remplir,y,n,dma[1],DISQUE0,DISQUE1);
 }
}
// Banc d'essai (commande banc) : chaque étape seule, en µs pour une image entière.
void banc(){
 finirEnvoi();
 auto chrono=[](auto &&etape){const uint32_t t=micros();for(int k=0;k<5;k++)etape();return (unsigned long)(micros()-t)/5;};
 // 1. L'envoi seul : l'image entière depuis la mémoire interne, en continu. Puis ce que
 // coûte une bande en plus de ses pixels : sa fenêtre, le départ et la fin de l'envoi.
 const auto envoi=chrono([]{
  fenetre(0,W,0,W);
  int enFile=0;
  for(int y=0;y<W;y+=LIGNES){
   const int lignes=(W-y)<LIGNES?W-y:LIGNES;
   if(enFile==2){attendre();--enFile;}
   pixels(y,dma[0],lignes*W*2);
   ++enFile;
  }
  while(enFile--)attendre();
 });
 const auto bande=chrono([]{for(int k=0;k<20;k++){fenetre(0,16,0,2);pixels(false,dma[0],64);attendre();}})/20;
 Serial.printf("Banc : envoi %lu us par image, %lu us de plus par bande\n",envoi,bande);
 // 2. Le moteur : ce qui se calcule une fois par image, puis le disque sur un cœur et à deux.
 auto moteurSeul=[&](const char *nom,auto &&poser){
  const auto p=chrono(poser),un=chrono([]{dessinerDisque(remplirOeil,false);}),deux=chrono([]{dessinerDisque(remplirOeil,true);});
  Serial.printf("Banc disque seul, %s : preparer %lu us, un coeur %lu us, deux coeurs %lu us\n",nom,p,un,deux);
 };
 moteurSeul("suivi",[]{vecto::poserSuivi(moteur->pose,regard::Pose{});moteur->preparer(aDeux);});
 moteurSeul("scene 45",[]{preparerAnimation(45,3000);});
 moteurSeul("clip 20",[]{preparerAnimation(20,1500);});
 // 3. L'inversion vectorielle des octets face à l'ordinaire, à tous les départs.
 int ecarts=0;
 for(int k=0;k<40;k++){
  const int n=1000+k*7;
  for(int i=0;i<n+16;i++)dma[0][i]=dma[1][i]=uint16_t(i*40503u+k);
  inverser(dma[1]+k%9,n);
  for(int i=0;i<n+16;i++){
   const uint16_t v=dma[0][i];
   ecarts+=dma[1][i]!=(i>=k%9&&i<k%9+n?__builtin_bswap16(v):v);
  }
 }
 Serial.printf("Banc inversion vectorielle : %d ecarts\n",ecarts);
 anneauPropre=false;derniere=RIEN;  // l'écran a reçu n'importe quoi : image entière à la prochaine
}
#ifdef VECTO_PROFIL
// profil N ms : le temps de chaque étape du dessin d'une image, sur un cœur.
void profil(int id,int ms){
 finirEnvoi();
 const uint32_t t=micros();
 for(int i=0;i<8;i++)preparerAnimation(id,ms);
 const uint32_t u=micros();
 memset(vecto::cyclesEtape,0,sizeof vecto::cyclesEtape);
 for(int i=0;i<4;i++)dessinerDisque(remplirOeil,false);
 const uint32_t v=micros();
 uint32_t cycles[vecto::ETAPES];memcpy(cycles,vecto::cyclesEtape,sizeof cycles);  // avant que le second cœur n'y ajoute les siens
 const uint32_t x=micros();
 for(int i=0;i<4;i++)dessinerDisque(remplirOeil,true);
 const uint32_t w=micros();
 const char *noms[]={"cadre","fond","fentes","+iris","lentille","+lentille","volets","+volets","rendu","eclats","bord"};
 Serial.printf("PROFIL %02d a %d ms, %d formes, %d eclats : preparer %lu us, un coeur %lu us, deux coeurs %lu us |",id,ms,
               moteur->nb,moteur->nbEclats,(unsigned long)(u-t)/8,(unsigned long)(v-u)/4,(unsigned long)(w-x)/4);
 for(int e=0;e<vecto::ETAPES;e++)Serial.printf(" %s %lu",noms[e],(unsigned long)(cycles[e]/4/240));
 Serial.println();
 anneauPropre=false;derniere=RIEN;
}
// Des octets par l'USB, à son rythme.
void envoyerOctets(const void *o,size_t reste){
 for(const auto *p=static_cast<const uint8_t*>(o);reste;){const size_t k=Serial.write(p,reste<1024?reste:1024);p+=k;reste-=k;if(!k)delay(1);}
}
// image N ms : une image telle que la carte la dessine, pour la comparer à celle du même
// moteur sur PC. En binaire : le CRC-32 de chacune des 466 lignes (brut N ms : leurs
// pixels), octets dans l'ordre de l'écran.
void image(int id,int ms,bool brut){
 finirEnvoi();
 preparerAnimation(id,ms);
 Serial.printf("IMAGE %u\n",unsigned(brut?octets:W*4));
 for(int y=0;y<W;y+=LIGNES){
  const int n=(W-y)<LIGNES?W-y:LIGNES;
  remplirOeil(y,n,dma[1],0,W);inverser(dma[1],n*W);  // sans le fondu qui peut être en cours
  uint32_t crc[LIGNES];
  for(int r=0;r<n;r++)crc[r]=esp_rom_crc32_le(0,reinterpret_cast<const uint8_t*>(dma[1]+r*W),W*2);
  if(brut)envoyerOctets(dma[1],n*W*2);else envoyerOctets(crc,n*4);
 }
 Serial.flush();
 anneauPropre=false;derniere=RIEN;
}
void temoinEcran(bool oui){
 if(oui){
  if(!temoin.ecran)temoin.ecran=static_cast<uint16_t*>(ps_malloc(octets));
  if(!temoin.ecran){Serial.println("TEMOIN memoire insuffisante");return;}
  temoin.images=temoin.fausses=temoin.pixels=0;temoin.exemples=0;
  anneauPropre=false;  // une image entière d'abord
  return;
 }
 Serial.printf("TEMOIN : %lu images, %lu fausses, %lu pixels faux\n",
               (unsigned long)temoin.images,(unsigned long)temoin.fausses,(unsigned long)temoin.pixels);
 free(temoin.ecran);temoin.ecran=nullptr;
}
// photo : ce que montre l'écran imité (temoin 1), en binaire, octets dans l'ordre de l'écran.
void photo(){
 if(!temoin.ecran){Serial.println("PHOTO : temoin 1 d'abord");return;}
 Serial.printf("IMAGE %u\n",unsigned(octets));
 envoyerOctets(temoin.ecran,octets);Serial.flush();
}
#endif
// ------------------------------------------------------------------ lecteur de film
#ifndef FILM_ESSAI
// Firmware normal : sans le décodeur.
bool filmRecevoir(size_t){Serial.println("FILM : variante d'essai seulement (-DFILM_ESSAI)");return false;}
void filmJouer(uint32_t,bool){Serial.println("FILM : variante d'essai seulement (-DFILM_ESSAI)");}
#else
// Essai du moteur « film » (branche claude/oeil-moteur-film) : des images
// JPEG 432 x 432 dessinées d'avance à la qualité maximale, posées sur le
// disque [17, 449) et décodées par esp_new_jpeg bloc par bloc (8 ou 16 lignes)
// directement dans les tampons DMA, en RGB565 dans l'ordre de l'écran, pendant
// que la bande précédente part : ni image entière, ni PSRAM, sauf le film
// compressé lui-même. Le coût ne dépend plus de ce que montre l'image.
//
// Conteneur (outil/film.py) : "OFLM", largeur, hauteur, images, ips (uint16),
// puis images+1 débuts (uint32, depuis le début des JPEG), puis les JPEG.
namespace {
constexpr int FILM=432,FILM0=17;
struct Film {uint8_t *octets=nullptr;size_t taille=0;uint16_t images=0,ips=30;const uint32_t *debuts=nullptr;const uint8_t *jpeg=nullptr;};
Film film;
jpeg_dec_handle_t decodeurFilm=nullptr;
uint16_t lire16(const uint8_t *p){return p[0]|(p[1]<<8);}
// L'image k du film, décodée et envoyée ; decodeUs reçoit le temps de décodage.
bool envoyerImageFilm(int k,uint32_t &decodeUs){
 finirEnvoi();
 if(!decodeurFilm){
  jpeg_dec_config_t c=DEFAULT_JPEG_DEC_CONFIG();
  c.output_type=JPEG_PIXEL_FORMAT_RGB565_BE;c.block_enable=true;
  if(jpeg_dec_open(&c,&decodeurFilm)!=JPEG_ERR_OK){decodeurFilm=nullptr;return false;}
 }
 jpeg_dec_io_t io{};
 io.inbuf=const_cast<uint8_t*>(film.jpeg+film.debuts[k]);io.inbuf_len=int(film.debuts[k+1]-film.debuts[k]);
 jpeg_dec_header_info_t info{};
 if(jpeg_dec_parse_header(decodeurFilm,&io,&info)!=JPEG_ERR_OK||info.width!=FILM||info.height!=FILM)return false;
 fenetre(FILM0,FILM0+FILM,FILM0,FILM0+FILM);
 bool ok=true;int enFile=0,bande=0;
 for(int y=0;y<FILM&&ok;y+=LIGNES,++bande){
  const int lignes=(FILM-y)<LIGNES?FILM-y:LIGNES;
  uint16_t *d=dma[bande&1];
  if(enFile==2){attendre();--enFile;}
  const uint32_t t=micros();
  for(int b=0;b<lignes&&ok;){
   io.outbuf=reinterpret_cast<uint8_t*>(d+b*FILM);
   ok=jpeg_dec_process(decodeurFilm,&io)==JPEG_ERR_OK&&io.out_size>0;
   b+=io.out_size/(FILM*2);
  }
  decodeUs+=micros()-t;
  if(!ok)break;
  pixels(y,d,lignes*FILM*2);
  ++enFile;
 }
 while(enFile--)attendre();
 return ok;
}
// L'anneau `base` sur tout l'écran, une fois avant le film.
void fondFilm(){
 rafraichir([](int y,int n,uint16_t *l,int x0,int x1){
  for(int r=0;r<n;r++)memcpy(l+r*(x1-x0),base+(y+r)*W+x0,(x1-x0)*2);
 });
}
}
bool filmRecevoir(size_t taille){
 if(taille<16||taille>6*1024*1024){Serial.println("FILM taille refusee");return false;}
 free(film.octets);film={};
 uint8_t *p=(uint8_t*)ps_malloc(taille);
 if(!p){Serial.printf("FILM pas de place en PSRAM (%u o libres)\n",heap_caps_get_free_size(MALLOC_CAP_SPIRAM));return false;}
 Serial.println("FILM PRET");Serial.flush();
 // Par blocs de 4 Ko, chacun acquitté par un « + » : le pilote USB série de
 // l'ESP32-S3 jette ce qui déborde de son tampon au lieu de faire attendre le PC.
 size_t lu=0;uint32_t dernier=millis();
 while(lu<taille&&millis()-dernier<5000){
  const size_t bloc=taille-lu<4096?taille-lu:4096;
  size_t recu=0;
  while(recu<bloc&&millis()-dernier<5000){
   const int n=Serial.available();
   if(n>0){recu+=Serial.readBytes(p+lu+recu,bloc-recu<size_t(n)?bloc-recu:size_t(n));dernier=millis();}
   else delay(1);
  }
  lu+=recu;
  if(recu==bloc){Serial.write('+');Serial.flush();}
 }
 if(lu<taille||memcmp(p,"OFLM",4)){free(p);Serial.printf("FILM echec : %u/%u octets\n",unsigned(lu),unsigned(taille));return false;}
 film.octets=p;film.taille=taille;film.images=lire16(p+8);film.ips=lire16(p+10);
 film.debuts=reinterpret_cast<const uint32_t*>(p+12);film.jpeg=p+12+4*(film.images+1);
 if(lire16(p+4)!=FILM||lire16(p+6)!=FILM||film.images==0||film.jpeg+film.debuts[film.images]>p+taille){
  free(p);film={};Serial.println("FILM conteneur invalide (432 x 432 attendu)");return false;
 }
 Serial.printf("FILM OK %u images, %u o, %u i/s\n",film.images,unsigned(taille),film.ips);
 return true;
}
// Joue le film en boucle pendant `ms` : à sa cadence (ips), ou au plus vite (libre).
void filmJouer(uint32_t ms,bool libre){
 if(!film.octets){Serial.println("FILM aucun film charge");return;}
 fondFilm();
 const uint32_t debut=millis();uint32_t images=0,decode=0,pire=0,ratees=0;int k=0;
 while(millis()-debut<ms){
  const uint32_t t=micros();
  uint32_t dec=0;
  if(!envoyerImageFilm(k,dec)){++ratees;break;}
  const uint32_t duree=micros()-t;
  decode+=dec;pire=duree>pire?duree:pire;++images;
  if(libre)k=(k+1)%film.images;
  else{  // l'image du film qui correspond au temps écoulé
   k=int(uint64_t(millis()-debut)*film.ips/1000%film.images);
  }
 }
 const uint32_t total=millis()-debut;
 Serial.printf("FILM images=%lu ms=%lu ips=%.1f decodage_moy_us=%lu image_max_us=%lu echecs=%lu\n",
               (unsigned long)images,(unsigned long)total,images*1000.f/(total?total:1),
               (unsigned long)(images?decode/images:0),(unsigned long)pire,(unsigned long)ratees);
 Serial.flush();  // sinon la ligne attend dans le tampon de l'USB jusqu'à la sortie suivante
 anneauPropre=false;derniere=RIEN;  // l'image normale repart entière
}
#endif  // FILM_ESSAI
void tempsRendu(uint32_t &dessin,uint32_t &envoi,uint32_t &images){
 images=mesures;dessin=mesures?dessinUs/mesures:0;envoi=mesures?envoiUs/mesures:0;
 dessinUs=envoiUs=mesures=0;
}
// Tout sauf le suivi : du noir, les couleurs de l'anneau de LED (id 0), un clip, une scène ou
// une animation reçue.
// `force` : la même image qu'avant, à redessiner quand même (ses couleurs ont changé, un fondu finit).
void publier(int id,uint32_t age,const Trame &f,bool noir,bool force){
 debutDessin=micros();
 poserCadre();
 int quoi=SCENE;
 if(noir||(!id&&NOIR_TOTAL&&f.noire()))quoi=NOIR;
 else if(!id)quoi=ANNEAU_LED;
 else if(const vecto::Perso *a=atelier::trouver(id))quoi=10000*id+rangImage(age,a->images());
 else if(id<=vecto::CLIPS)quoi=10000*id+rangImage(age,banque.images(id));
 if(quoi!=derniere||force||quoi==SCENE){
  derniere=quoi;
  if(quoi==ANNEAU_LED){vecto::poserAnneau(moteur->pose,f);moteur->preparer(aDeux);}
  else if(quoi!=NOIR)preparerAnimation(id,age);
 }else if(!transition.enCours())return;  // elle est à l'écran
 rafraichir(quoi==NOIR?remplirNoir:remplirOeil);
}
void regard::dessiner(const Pose &p){
 debutDessin=micros();
 poserCadre();derniere=SUIVI;
 vecto::poserSuivi(moteur->pose,p);moteur->preparer(aDeux);
 rafraichir(remplirOeil);
}
