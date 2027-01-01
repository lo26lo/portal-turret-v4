// Le rendu est le goulot de l'œil : optimisé pour la vitesse même quand
// l'IDE compile le reste pour la taille (-Os). Avant les en-têtes, pour que
// les fonctions de dessin qu'ils définissent en profitent aussi.
#pragma GCC optimize("O2")
#include <Arduino.h>
#include "driver/spi_master.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "esp_heap_caps.h"
#include "tjpgd.h"
#ifdef FILM_ESSAI
#include "esp_jpeg_dec.h"  // esp_new_jpeg (libraries/), décodeur SIMD de l'ESP32-S3 : le lecteur de film
#endif
#include "ecran.h"
#include "rendu.h"
#include "dessin.h"
#include "raccord.h"
#include "acteur.h"
#ifdef FILM_ESSAI
#include <new>
#include "scene_eclats.h"  // le compositeur, et la pose d'essai du banc vectoriel 03 (epreuve.h)
#endif

namespace {
using namespace oeil;
using regard::petit;
using regard::grand;
constexpr int LIGNES=32;
constexpr size_t BLOC=LIGNES*W*2;
// Le disque qui bouge (rayon 213 autour du centre) dans sa boîte [20, 446) en x
// et en y, bornes paires comme le veut le CO5300. Hors de ce disque, le suivi,
// les scènes et les clips montrent toujours le fond `base`.
constexpr int DISQUE0=20,DISQUE1=446;
esp_lcd_panel_io_handle_t lcd=nullptr;
SemaphoreHandle_t fin;
uint16_t *dma[2],*base,*cadre,*mini;
Agrandisseur moteur;
Raccord transition;
regard::Calques couchesMobiles;
jeu::Acteur acteur;
int derniere=-1;
unsigned mhz=40;
uint32_t dessinUs=0,envoiUs=0,mesures=0,debutDessin=0;  // pour etat
bool IRAM_ATTR transmis(esp_lcd_panel_io_handle_t,esp_lcd_panel_io_event_data_t*,void*ctx){
 BaseType_t reveil=pdFALSE;
 xSemaphoreGiveFromISR(static_cast<SemaphoreHandle_t>(ctx),&reveil);
 // esp_lcd ignore la valeur rendue : sans ce réveil demandé ici, la boucle ne
 // repartait qu'au tic suivant de FreeRTOS, 0,5 ms perdue en moyenne par bande.
 portYIELD_FROM_ISR(reveil);
 return reveil==pdTRUE;
}
void param(unsigned cmd,const uint8_t *p,int n){
 ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(lcd,0x02000000u|(cmd<<8),p,n));
}
void reg(unsigned cmd,uint8_t v){param(cmd,&v,1);}
void zone(unsigned cmd,unsigned a,unsigned b){
 uint8_t fen[4]={uint8_t(a>>8),uint8_t(a),uint8_t(b>>8),uint8_t(b)};
 param(cmd,fen,4);
}
void attendre(){if(xSemaphoreTake(fin,pdMS_TO_TICKS(400))!=pdTRUE)ESP_ERROR_CHECK(ESP_ERR_TIMEOUT);}
// Dessine les lignes [y, y+n), colonnes [x0, x1), dans `lignes` (mémoire
// interne, x1-x0 pixels par ligne), sans inverser les octets.
using Remplir=void(*)(int y,int n,uint16_t *lignes,int x0,int x1);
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
// Les images dessinées par bandes ne passent pas par `cadre` (434 Ko de PSRAM de
// moins par image) : `dernier` redessine la dernière d'entre elles dans `cadre`
// quand un fondu en a besoin (preparerImage), avec les réglages encore en place.
Remplir dernier=nullptr;
// Ce que l'écran montre hors du disque : le fond `base` (anneauPropre), et ce
// que `cadre` contient hors du disque : le fond aussi (cadreAnneau, après un clip).
bool anneauPropre=false,cadreAnneau=false;
// Une part de bande : dessin et octets inversés (ou fondu).
void demiBande(Remplir remplir,int y,int n,uint16_t *d,int x0,int x1){
 if(n<=0)return;
 remplir(y,n,d,x0,x1);
 const int large=x1-x0;
 if(transition.enCours()){
  for(int r=0;r<n;r++){
   uint16_t *o=d+r*large;const int k=(y+r)*W+x0;
   for(int i=0;i<large;i++)o[i]=transition.pixel(k+i,o[i]);
  }
 }
 inverser(d,n*large);
}
// Le second cœur (0) fait la seconde moitié de chaque bande pendant que la
// boucle (cœur 1) fait la première. La réception WS2812, sur le cœur 0 en
// priorité 17, passe toujours avant cette tâche de priorité 1.
struct Part {Remplir remplir;int y,n;uint16_t *d;int x0,x1;};
Part part;
SemaphoreHandle_t aFaire=nullptr,fait=nullptr;
bool seul=false;  // le cœur 0 décode un clip : la boucle dessine seule
void aide(void*){
 for(;;){
  xSemaphoreTake(aFaire,portMAX_DELAY);
  demiBande(part.remplir,part.y,part.n,part.d,part.x0,part.x1);
  xSemaphoreGive(fait);
 }
}
// Les lignes [y, y+lignes), colonnes [x0, x1), dans `d`, prêtes à partir
// (octets de l'écran) : dessinées à deux cœurs, ou recopiées de `cadre`.
void preparerBande(Remplir remplir,int y,int lignes,uint16_t *d,int x0,int x1){
 const int large=x1-x0;
 if(remplir&&aFaire&&!seul){
  const int moitie=lignes/2;
  part={remplir,y+moitie,lignes-moitie,d+moitie*large,x0,x1};
  xSemaphoreGive(aFaire);
  demiBande(remplir,y,moitie,d,x0,x1);
  xSemaphoreTake(fait,portMAX_DELAY);
  return;
 }
 if(remplir){demiBande(remplir,y,lignes,d,x0,x1);return;}
 for(int r=0;r<lignes;r++){
  const int k=(y+r)*W+x0;
  const uint16_t *s=cadre+k;uint16_t *o=d+r*large;
  if(transition.enCours())for(int i=0;i<large;i++)o[i]=transition.pixel(k+i,s[i]);
  else memcpy(o,s,large*2);
 }
 inverser(d,lignes*large);
}
// Envoi continu d'une image entière (par défaut) : la fenêtre une fois, puis les
// bandes s'enchaînent en "écriture continue" (0x3C) sans attendre l'écran ; la
// bande suivante se dessine pendant que deux bandes au plus sont en file.
bool continu=true;
void rafraichirContinu(Remplir remplir){
 zone(0x2A,6,W+5);zone(0x2B,0,W-1);
 int enFile=0,bande=0;
 for(int y=0;y<W;y+=LIGNES,++bande){
  const int lignes=(W-y)<LIGNES?W-y:LIGNES;
  auto *d=dma[bande&1];
  if(enFile==2){attendre();--enFile;}  // la bande d'avant-avant a quitté ce tampon
  preparerBande(remplir,y,lignes,d,0,W);
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_color(lcd,y?0x32003C00u:0x32002C00u,d,lignes*W*2));
  ++enFile;
 }
 while(enFile--)attendre();
}
// Envoi par bandes (commande continu 0, secours) : la fenêtre à chaque bande.
void rafraichirBandes(Remplir remplir){
 bool envoi=false;
 for(int y=0;y<W;y+=LIGNES){
  const int lignes=(W-y)<LIGNES?W-y:LIGNES;
  auto *d=dma[(y/LIGNES)&1];
  preparerBande(remplir,y,lignes,d,0,W);
  if(envoi)attendre();
  zone(0x2A,6,W+5);zone(0x2B,y,y+lignes-1);
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_color(lcd,0x32002C00u,d,lignes*W*2));
  envoi=true;
 }
 attendre();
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
// Une image dont la bordure est déjà le fond à l'écran : le disque seul, bande
// par bande, et de chaque bande ce qui a changé seulement. `voir` dit ce que
// montre une bande (regard::Vue) : rien ne part si c'est ce que l'écran montre
// déjà, sinon les colonnes vivantes de l'image d'avant et de celle-ci. Un œil
// ouvert qui regarde ailleurs n'envoie que son ouverture, un œil immobile rien.
// Sans `voir` (clips), la corde du disque que la bande traverse.
//
// Elles partent derrière le balayage (commande synchro, 1 par défaut).
// L'orientation 0xC0 (MY : lignes décroissantes) met le bas de notre image en
// ligne 0 de la dalle, relue la première : on écrit donc du bas vers le haut
// (l'inverse pour 0x00), jamais devant la relecture. La dalle montre l'image
// d'avant en entier, puis la nouvelle en entier au balayage suivant, sans
// couture là où les deux se croiseraient, à condition que l'écriture finisse
// avant d'être rattrapée : une image plus lente que ce délai part aussitôt
// (« libre »). Une image au plus par balayage : une de plus ne se verrait pas.
constexpr int BANDES=(DISQUE1-DISQUE0+LIGNES-1)/LIGNES;
using Voir=regard::Vue(*)(int y,int n);
regard::Vue montrees[BANDES];  // ce que montre chaque bande à l'écran (marque 0 : inconnu)
uint8_t demiBandes[BANDES];    // demi-largeur du disque (rayon 213) dans chaque bande
int synchro=1;
uint32_t dernierBalayage=0;
struct Compte {uint32_t images,envoyees,libres,coutures,bandes,ecriture;} compte={};  // pour etat
void rafraichirDisque(Remplir remplir,Voir voir){
 struct Bande {int y,n,x0,x1,p;} b[BANDES];  // p : sa première ligne sur la dalle
 int nb=0;uint32_t bus=0;  // µs, l'envoi seul
 ++compte.images;
 // Par précaution, une bande est renvoyée de temps en temps même inchangée :
 // toutes les 16 images, soit le disque entier en 4 s environ.
 static unsigned tour=0;
 if(++tour%16==0)montrees[(tour/16)%BANDES].marque=0;
 constexpr bool BAS=ORIENTATION&0x80;  // MY : le bas de l'image est en haut de la dalle
 for(int j=0;j<BANDES;j++){
  const int k=BAS?BANDES-1-j:j;
  const int y=DISQUE0+k*LIGNES,n=(DISQUE1-y)<LIGNES?DISQUE1-y:LIGNES;
  const regard::Vue v=voir?voir(y,n):regard::Vue{},m=montrees[k];
  if(v.marque&&v.marque==m.marque)continue;
  montrees[k]=v;
  int x0=233-demiBandes[k],x1=233+demiBandes[k];
  if(v.marque&&m.marque){x0=grand(x0,petit(v.g,m.g));x1=petit(x1,grand(v.d,m.d));}
  x0&=~1;x1=(x1+1)&~1;  // bornes paires, comme le veut le CO5300
  if(x0>=x1)continue;
  b[nb++]={y,n,x0,x1,BAS?W-y-n:y};
  bus+=uint32_t(n)*(x1-x0)*4/mhz+130;  // 16 bits par pixel sur 4 fils, et deux commandes de fenêtre
 }
 compte.bandes+=nb;
 if(!nb)return;
 // Ce que l'écriture va durer : l'envoi seul, allongé comme pour les dernières
 // images de ce dessin s'il est plus lent que le bus (en 256es, 2,5 fois au
 // plus : un à-coup isolé ne doit pas faire renoncer à suivre la dalle).
 static Remplir mesure=nullptr;static uint32_t cout=0;
 if(mesure!=remplir){mesure=remplir;cout=320;}
 preparerBande(remplir,b[0].y,b[0].n,dma[0],b[0].x0,b[0].x1);
 const Dalle dalle=lireDalle();
 const int fin=b[nb-1].p+b[nb-1].n;
 // Le retard permis sur le balayage suivi avant que le prochain ne rattrape l'écriture.
 const int32_t marge=int32_t(dalle.passe(dalle.periode,fin-b[0].p))-int32_t(bus*cout/256)-1000;
 const bool suivre=synchro&&dalle.vue&&marge>=0;
 uint32_t debut=0;  // le début du balayage suivi
 if(suivre){
  uint32_t n=dalle.n;
  if(int32_t(dernierBalayage-n)>=0)n=dernierBalayage+1;
  else if(int32_t(micros()-dalle.passe(dalle.debut,b[0].p))>marge)++n;
  dernierBalayage=n;
  debut=dalle.debut+(n-dalle.n)*dalle.periode;
 }
 bool couture=false;
 uint32_t depart=0,attendu=0;
 for(int i=0;i<nb;i++){
  if(i)attendre();
  const int large=b[i].x1-b[i].x0;
  const uint32_t ecrire=uint32_t(b[i].n)*large*4/mhz;  // µs : 16 bits par pixel sur 4 fils
  if(suivre){
   // Une bande étroite s'écrit plus vite que la dalle ne la relit : partir plus tard.
   const uint32_t relire=uint32_t(b[i].n)*dalle.ligne/1000;
   const uint32_t pret=dalle.passe(debut,b[i].p)+(relire>ecrire?relire-ecrire:0)+40;
   patienter(pret);
   const uint32_t t=micros(),rattrape=debut+dalle.periode;
   couture|=int32_t(t-dalle.passe(rattrape,b[i].p))>0||int32_t(t+ecrire-dalle.passe(rattrape,b[i].p+b[i].n))>0;
  }
  if(!i){depart=micros();attendu=attenteUs;}
  zone(0x2A,6+b[i].x0,6+b[i].x1-1);zone(0x2B,b[i].y,b[i].y+b[i].n-1);
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_color(lcd,0x32002C00u,dma[i&1],b[i].n*large*2));
  if(i+1<nb)preparerBande(remplir,b[i+1].y,b[i+1].n,dma[(i+1)&1],b[i+1].x0,b[i+1].x1);
 }
 attendre();
 const uint32_t duree=micros()-depart-(attenteUs-attendu),mesuree=duree*256/bus;
 cout=mesuree>cout?(mesuree<640?mesuree:640):cout-(cout-mesuree)/16;
 compte.ecriture+=duree;
 ++compte.envoyees;compte.libres+=!suivre;compte.coutures+=couture;
}
// Envoie l'image : dessinée par `remplir` bande par bande, ou prise dans `cadre`.
void rafraichir(Remplir remplir=nullptr,Voir voir=nullptr){
 const uint32_t debut=micros(),attendu=attenteUs;
 if(debutDessin){dessinUs+=debut-debutDessin;debutDessin=0;}
 dernier=remplir;  // sans remplisseur, `cadre` est l'image envoyée
 const bool anneauBase=remplir?true:cadreAnneau;
 if(continu&&remplir&&anneauPropre&&!transition.enCours())rafraichirDisque(remplir,voir);
 else{
  for(auto &m:montrees)m.marque=0;
  if(continu)rafraichirContinu(remplir);else rafraichirBandes(remplir);
 }
 anneauPropre=anneauBase&&!transition.enCours();
 envoiUs+=micros()-debut-(attenteUs-attendu);++mesures;
}
// Décodage JPEG (TJpgDec R0.03, tjpgdcnf.h) : un clip est l'en-tête commun
// (ENTETE octets au début de `images`) suivi des données de l'image, lus
// directement en flash.
struct Flux {const uint8_t *entete,*donnees;size_t tailleEntete,taille,pos;uint16_t *dest;};
uint8_t travailJpeg[12*1024];  // mémoire de travail du décodeur (tables rapides comprises)
size_t lireJpeg(JDEC *jd,uint8_t *buf,size_t n){
 auto *f=static_cast<Flux*>(jd->device);
 size_t lu=0;
 while(lu<n&&f->pos<f->tailleEntete+f->taille){
  const bool entete=f->pos<f->tailleEntete;
  const uint8_t *src=entete?f->entete+f->pos:f->donnees+(f->pos-f->tailleEntete);
  const size_t reste=entete?f->tailleEntete-f->pos:f->tailleEntete+f->taille-f->pos;
  const size_t k=n-lu<reste?n-lu:reste;
  if(buf)memcpy(buf+lu,src,k);
  lu+=k;f->pos+=k;
 }
 return lu;
}
int ecrireJpeg(JDEC *jd,void *bitmap,JRECT *r){  // un bloc RGB565 dans l'image N x N
 uint16_t *dest=static_cast<Flux*>(jd->device)->dest;
 const auto *p=static_cast<const uint16_t*>(bitmap);
 const int large=r->right-r->left+1;
 for(int y=r->top;y<=r->bottom;y++,p+=large)memcpy(dest+y*N+r->left,p,large*2);
 return 1;
}
// L'image n d'un clip dans `dest` (N x N). Un seul décodage à la fois (travailJpeg).
bool decoderDans(uint16_t *dest,int n){
#ifdef FILM_ESSAI
 (void)dest;(void)n;return false;  // variante d'essai : pas de banque de clips (images.S)
#endif
 const Plan &v=photos[n];
 Flux f{images,images+v.offset,ENTETE,v.taille,0,dest};
 JDEC jd;
 JRESULT r=jd_prepare(&jd,lireJpeg,travailJpeg,sizeof travailJpeg,&f);
 if(r==JDR_OK&&(jd.width!=N||jd.height!=N))r=JDR_FMT1;
 if(r==JDR_OK)r=jd_decomp(&jd,ecrireJpeg,0);
 if(r!=JDR_OK){Serial.printf("Erreur JPEG %d : %d\n",n,int(r));return false;}
 return true;
}
// Décodage d'avance : pendant que la boucle (cœur 1) agrandit et envoie une
// image de clip, le cœur 0 décode la suivante dans l'autre tampon. `mini` est
// toujours l'image montrée ; `minis[1-montre]` reçoit la suivante.
uint16_t *minis[2]={nullptr,nullptr};
int montre=0;
struct Avance {int id=-1,n=-1;bool ok=false,enCours=false;} avance;
SemaphoreHandle_t aDecoder=nullptr,decodee=nullptr;
void decodeur(void*){
 for(;;){
  xSemaphoreTake(aDecoder,portMAX_DELAY);
  avance.ok=decoderDans(minis[1-montre],avance.n);
  xSemaphoreGive(decodee);
 }
}
// L'image décodée d'avance, si elle est de ce clip (sinon false, et le tampon est libre).
bool recupererAvance(int id,int &n){
 if(!avance.enCours)return false;
 xSemaphoreTake(decodee,portMAX_DELAY);
 avance.enCours=false;
 if(!avance.ok||avance.id!=id)return false;
 montre=1-montre;mini=minis[montre];n=avance.n;
 return true;
}
void lancerAvance(int id,int n){
 if(!aDecoder||!minis[1])return;
 avance.id=id;avance.n=n;avance.enCours=true;
 xSemaphoreGive(aDecoder);
}
// Ce que les deux cœurs dessinent, chacun sa part : le suivi, une scène, ou un
// clip (l'image décodée `mini`, N x N, agrandie dans le disque).
void remplirSuivi(int y,int n,uint16_t *l,int x0,int x1){couchesMobiles.lignes(l,base,y,n,x0,x1);}
void remplirScene(int y,int n,uint16_t *l,int x0,int x1){acteur.lignes(couchesMobiles,l,base,y,n,x0,x1);}
void remplirClip(int y,int n,uint16_t *l,int x0,int x1){moteur.lignes(mini,base,l,y,n,x0,x1);}
}
bool fonduEnCours(){return transition.enCours();}
void preparerImage(int cle,uint32_t t){
 // Un fondu va partir de la dernière image : la redessiner dans `cadre` si elle
 // a été dessinée par bandes (une fois par fondu, pas à chaque image).
 if(dernier&&cle!=transition.scene&&transition.scene!=Raccord::VIDE&&cle!=Raccord::ETEINT){
  for(int y=0;y<W;y+=LIGNES)dernier(y,(W-y)<LIGNES?W-y:LIGNES,cadre+y*W,0,W);
  dernier=nullptr;
 }
 transition.avancer(cle,t,cadre);
}
void luminosite(uint8_t valeur){reg(0x51,valeur);}
void ecranInit(unsigned horloge){
 mhz=horloge==80?80:40;
 if(!psramFound()){Serial.println("PSRAM introuvable : choisir OPI PSRAM.");ESP_ERROR_CHECK(ESP_ERR_NO_MEM);}
 // Alignés sur 16 octets : le décodeur de film y écrit directement ses blocs.
 for(auto &p:dma)p=(uint16_t*)heap_caps_aligned_alloc(16,BLOC,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
 // Le verre (41 Ko) est lu quatre fois par pixel de lentille, 59 fois par
 // seconde : il passe avant les images de clips, qui n'en changent qu'une
 // quinzaine de fois, pour la mémoire interne.
 couchesMobiles.verre=(uint16_t*)heap_caps_malloc(144*144*2,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
 if(!couchesMobiles.verre)couchesMobiles.verre=(uint16_t*)ps_malloc(144*144*2);
 transition.depart=(uint16_t*)ps_malloc(octets);
 if(!transition.depart)ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
 base=(uint16_t*)ps_malloc(octets);cadre=(uint16_t*)ps_malloc(octets);
 for(int k=0;k<BANDES;k++){
  // La ligne de la bande la plus proche du centre a la corde la plus large.
  const int haut=DISQUE0+k*LIGNES,bas=(haut+LIGNES<DISQUE1?haut+LIGNES:DISQUE1)-1;
  const float y=haut>232?haut-232.5f:bas<233?232.5f-bas:.5f;
  demiBandes[k]=uint8_t(sqrtf(213.f*213.f-y*y)+.5f);
 }
#ifdef FILM_ESSAI
 // Pas de clips dans la variante d'essai : la mémoire interne va au compositeur.
 mini=(uint16_t*)ps_malloc(N*N*2);
#else
 // L'image décodée d'un clip (74 Ko) est relue à chaque bande : en mémoire interne si possible.
 mini=(uint16_t*)heap_caps_malloc(N*N*2,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
 if(!mini)mini=(uint16_t*)ps_malloc(N*N*2);
#endif
 fin=xSemaphoreCreateCounting(4,0);  // une par bande transmise, deux en file au plus
 if(!base||!cadre||!dma[0]||!dma[1]||!mini||!fin)ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
 // Le second tampon du décodage d'avance (sinon, chaque image se décode à son tour).
 minis[0]=mini;
#ifdef FILM_ESSAI
 minis[1]=(uint16_t*)ps_malloc(N*N*2);
#else
 minis[1]=(uint16_t*)heap_caps_malloc(N*N*2,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
 if(!minis[1])minis[1]=(uint16_t*)ps_malloc(N*N*2);
#endif
 aDecoder=xSemaphoreCreateBinary();decodee=xSemaphoreCreateBinary();
 if(!minis[1]||!aDecoder||!decodee||xTaskCreatePinnedToCore(decodeur,"JPEG",4096,nullptr,1,nullptr,0)!=pdPASS)
  aDecoder=nullptr;
 aFaire=xSemaphoreCreateBinary();fait=xSemaphoreCreateBinary();
 if(!aFaire||!fait||xTaskCreatePinnedToCore(aide,"Rendu",6144,nullptr,1,nullptr,0)!=pdPASS)
  aFaire=nullptr;  // sans second cœur, la boucle dessine tout

 couchesMobiles.iris=(uint16_t*)ps_malloc(octets);
 couchesMobiles.coque=(uint16_t*)ps_malloc(octets);
 if(!couchesMobiles.coque||!couchesMobiles.verre||!couchesMobiles.iris)ESP_ERROR_CHECK(ESP_ERR_NO_MEM);

 if(!couchesMobiles.charger())ESP_ERROR_CHECK(ESP_ERR_INVALID_SIZE);
 if(!fond(base))ESP_ERROR_CHECK(ESP_ERR_INVALID_SIZE);
 acteur.repos=(uint16_t*)ps_malloc(octets);
 if(!acteur.repos)ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
 acteur.init(couchesMobiles,base);
 // CO5300 Waveshare, QSPI 40 MHz (80 MHz en essai, commande horloge), première
 // colonne physique 6. Les broches passent par la matrice GPIO de l'ESP32-S3.
 spi_bus_config_t b{};b.sclk_io_num=11;b.data0_io_num=12;b.data1_io_num=13;
 b.data2_io_num=14;b.data3_io_num=15;
 b.data4_io_num=b.data5_io_num=b.data6_io_num=b.data7_io_num=-1;
 b.max_transfer_sz=BLOC;
 ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST,&b,SPI_DMA_CH_AUTO));
 esp_lcd_panel_io_spi_config_t io{};
 io.cs_gpio_num=10;io.dc_gpio_num=-1;io.spi_mode=0;io.pclk_hz=mhz*1000000;
 io.trans_queue_depth=4;io.on_color_trans_done=transmis;io.user_ctx=fin;
 io.lcd_cmd_bits=32;io.lcd_param_bits=8;io.flags.quad_mode=true;
 ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI2_HOST,&io,&lcd));
 pinMode(8,OUTPUT);digitalWrite(8,LOW);delay(12);digitalWrite(8,HIGH);delay(155);
 reg(0x36,0);reg(0x3A,0x55);reg(0xfe,0);reg(0xc4,0x80);reg(0x3a,0x55);
 reg(0x35,0);reg(0x53,0x20);luminosite(LUMIERE_INIT);reg(0x63,255);
 zone(0x2a,6,471);zone(0x2b,0,465);
 param(0x11,nullptr,0);delay(120);param(0x29,nullptr,0);delay(10);reg(0x36,ORIENTATION);
 // La broche TE (reg 35h à 0 plus haut : haute pendant le retour vertical).
 pinMode(TE_GPIO,INPUT);
 attachInterrupt(TE_GPIO,teChange,CHANGE);
 memset(cadre,0,octets);rafraichir();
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
               " (%lu identiques, %lu libres, %lu coutures), %.1f bandes sur %d, ecriture %lu us\n",
               mhz,continu?"continu":"par bandes",d.vue?1e6f/d.periode:0.f,synchro,(unsigned long)compte.images,
               (unsigned long)(d.n-avant),(unsigned long)(compte.images-compte.envoyees),(unsigned long)compte.libres,
               (unsigned long)compte.coutures,float(compte.bandes)/n,BANDES,(unsigned long)(compte.ecriture/e));
 compte={};avant=d.n;
 Serial.printf("Memoire interne libre %u o (plus grand bloc %u), clips %s%s, verre %s\n",
               heap_caps_get_free_size(MALLOC_CAP_INTERNAL),heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
               esp_ptr_external_ram(minis[0])?"PSRAM":"interne",
               !aDecoder?" sans decodage d'avance":esp_ptr_external_ram(minis[1])?" + avance PSRAM":" + avance interne",
               esp_ptr_external_ram(couchesMobiles.verre)?"PSRAM":"interne");
}
// Banc d'essai (commande banc) : chaque étape seule, en µs pour une image entière.
void banc(){
 auto chrono=[](auto &&etape){const uint32_t t=micros();for(int k=0;k<5;k++)etape();return (micros()-t)/5;};
 // 1. L'envoi seul : l'image entière depuis la mémoire interne, en continu.
 const uint32_t envoi=chrono([]{
  zone(0x2A,6,W+5);zone(0x2B,0,W-1);
  int enFile=0;
  for(int y=0;y<W;y+=LIGNES){
   const int lignes=(W-y)<LIGNES?W-y:LIGNES;
   if(enFile==2){attendre();--enFile;}
   ESP_ERROR_CHECK(esp_lcd_panel_io_tx_color(lcd,y?0x32003C00u:0x32002C00u,dma[0],lignes*W*2));
   ++enFile;
  }
  while(enFile--)attendre();
 });
 // 2. Le dessin du suivi, un seul cœur, bande par bande dans la mémoire interne.
 const uint32_t suivi=chrono([]{
  for(int y=0;y<W;y+=LIGNES)couchesMobiles.lignes(dma[1],base,y,(W-y)<LIGNES?W-y:LIGNES);
 });
 // 3. Le dessin d'une scène 40..54 (la dernière préparée), un seul cœur.
 const uint32_t scene=chrono([]{
  for(int y=0;y<W;y+=LIGNES)acteur.lignes(couchesMobiles,dma[1],base,y,(W-y)<LIGNES?W-y:LIGNES);
 });
 // 4. La recopie de l'image PSRAM vers les tampons, octets inversés (clips).
 const uint32_t copie=chrono([]{
  for(int y=0;y<W;y+=LIGNES){
   const int lignes=(W-y)<LIGNES?W-y:LIGNES;
   auto *d=dma[1];const auto *s=cadre+y*W;
   for(int j=0;j<lignes*W;j++)d[j]=__builtin_bswap16(s[j]);
  }
 });
 // 5. Le suivi et la scène dans le disque seulement, sans envoi, octets inversés
 // compris : sur un cœur, puis à deux.
 auto disque=[](Remplir f,bool deux){
  for(int y=DISQUE0;y<DISQUE1;y+=LIGNES){
   const int n=(DISQUE1-y)<LIGNES?DISQUE1-y:LIGNES;
   if(deux)preparerBande(f,y,n,dma[1],DISQUE0,DISQUE1);
   else demiBande(f,y,n,dma[1],DISQUE0,DISQUE1);
  }
 };
 const uint32_t suivi1=chrono([&]{disque(remplirSuivi,false);}),suivi2=chrono([&]{disque(remplirSuivi,true);});
 const uint32_t scene1=chrono([&]{disque(remplirScene,false);}),scene2=chrono([&]{disque(remplirScene,true);});
 Serial.printf("Banc (us par image, un coeur) : envoi %lu, dessin suivi %lu, dessin scene %lu, copie PSRAM %lu\n",
               (unsigned long)envoi,(unsigned long)suivi,(unsigned long)scene,(unsigned long)copie);
 Serial.printf("Banc disque seul, suivi : un coeur %lu us, deux coeurs %lu us\n",(unsigned long)suivi1,(unsigned long)suivi2);
 Serial.printf("Banc disque seul, scene : un coeur %lu us, deux coeurs %lu us\n",(unsigned long)scene1,(unsigned long)scene2);
 // 6. L'inversion vectorielle des octets face à l'ordinaire, à tous les départs.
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
 anneauPropre=false;  // l'écran a reçu n'importe quoi : image entière à la prochaine
}
// ------------------------------------------------------------------ lecteur de film
#ifndef FILM_ESSAI
// Firmware normal : la banque des clips occupe la flash, pas de place pour le décodeur.
bool filmRecevoir(size_t){Serial.println("FILM : variante d'essai seulement (-DFILM_ESSAI)");return false;}
void filmJouer(uint32_t,bool){Serial.println("FILM : variante d'essai seulement (-DFILM_ESSAI)");}
void compoBanc(){Serial.println("COMPO : variante d'essai seulement (-DFILM_ESSAI)");}
void compoVoir(uint32_t,bool){compoBanc();}
void compoEssai(){compoBanc();}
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
 if(!decodeurFilm){
  jpeg_dec_config_t c=DEFAULT_JPEG_DEC_CONFIG();
  c.output_type=JPEG_PIXEL_FORMAT_RGB565_BE;c.block_enable=true;
  if(jpeg_dec_open(&c,&decodeurFilm)!=JPEG_ERR_OK){decodeurFilm=nullptr;return false;}
 }
 jpeg_dec_io_t io{};
 io.inbuf=const_cast<uint8_t*>(film.jpeg+film.debuts[k]);io.inbuf_len=int(film.debuts[k+1]-film.debuts[k]);
 jpeg_dec_header_info_t info{};
 if(jpeg_dec_parse_header(decodeurFilm,&io,&info)!=JPEG_ERR_OK||info.width!=FILM||info.height!=FILM)return false;
 zone(0x2A,6+FILM0,6+FILM0+FILM-1);zone(0x2B,FILM0,FILM0+FILM-1);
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
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_color(lcd,y?0x32003C00u:0x32002C00u,d,lignes*FILM*2));
  ++enFile;
 }
 while(enFile--)attendre();
 return ok;
}
// Le fond `base` sur tout l'écran, une fois avant le film (la bordure hors du film).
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
 anneauPropre=false;derniere=-99;  // l'image normale repart entière
}
// ------------------------------------------------------------------ compositeur
// Essai du compositeur (compositeur.h, scene_eclats.h) face au banc vectoriel 03
// (epreuve.h) sur la même pose, la même image au pixel près : compo banc.
namespace {
compo::Eclats *eclats=nullptr;
void *interne(size_t n){void *p=heap_caps_malloc(n,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);return p?p:ps_malloc(n);}
const char *ou(const void *p){return esp_ptr_external_ram(p)?"PSRAM":"interne";}
bool compoPret(){
 if(eclats)return true;
 constexpr int CAPACITE=4096;
 void *m=heap_caps_malloc(sizeof(compo::Eclats),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
 auto *liste=static_cast<uint16_t*>(interne(CAPACITE*2));
 auto *etendue=static_cast<uint8_t(*)[2]>(interne(epreuve::nombre*2));
 auto *verre=static_cast<uint16_t*>(interne(compo::Eclats::COTE*compo::Eclats::COTE*2));
 auto *copie=static_cast<epreuve::Trait*>(interne(epreuve::nombre*sizeof(epreuve::Trait)));
 if(!m||!liste||!etendue||!verre||!copie){Serial.println("COMPO memoire insuffisante");return false;}
 eclats=new(m) compo::Eclats;
 eclats->init(verre,liste,CAPACITE,etendue,copie);
 Serial.printf("COMPO tampons : liste %s, etendues %s, verre %s, eclats %s, memoire interne libre %u o\n",
               ou(liste),ou(etendue),ou(verre),ou(copie),heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
 return true;
}
// Le compositeur en deux copies : en flash pour le cœur 1 (compo::Direct), en
// IRAM pour le cœur 0 (PolyIram). Dessinant ensemble depuis la flash, les deux
// cœurs se disputaient le cache d'instructions : chacun allait un quart moins
// vite (compositeur.h). Définies hors de la classe : pas de fonction « inline »
// en IRAM, dont les constantes resteraient en flash.
struct PolyIram {
 static void fond(const compo::Eclats &e,int y0,int n,uint16_t *d,int x0,int x1);
 static void ajout(const compo::Cible &c,const compo::Disque &disque,int r0,int r1,const compo::Sommet *p,int nb,
                   const compo::Teinte &t,int opacite);
 static void dessus(const compo::Cible &c,const compo::Disque &disque,int r0,int r1,const compo::Sommet *p,int nb,
                    const compo::Teinte &t,int opacite);
};
IRAM_ATTR __attribute__((noinline)) void PolyIram::fond(const compo::Eclats &e,int y0,int n,uint16_t *d,int x0,int x1){
 e.fond(y0,n,d,x0,x1);
}
IRAM_ATTR __attribute__((noinline)) void PolyIram::ajout(const compo::Cible &c,const compo::Disque &disque,int r0,int r1,
                                                         const compo::Sommet *p,int nb,const compo::Teinte &t,int opacite){
 compo::polygoneMode<true>(c,disque,r0,r1,p,nb,t,opacite);
}
IRAM_ATTR __attribute__((noinline)) void PolyIram::dessus(const compo::Cible &c,const compo::Disque &disque,int r0,int r1,
                                                          const compo::Sommet *p,int nb,const compo::Teinte &t,int opacite){
 compo::polygoneMode<false>(c,disque,r0,r1,p,nb,t,opacite);
}
__attribute__((noinline)) void remplirCompoFlash(int y,int n,uint16_t *l,int x0,int x1){eclats->remplir<compo::Direct>(y,n,l,x0,x1);}
IRAM_ATTR __attribute__((noinline)) void remplirCompoIram(int y,int n,uint16_t *l,int x0,int x1){eclats->remplir<PolyIram>(y,n,l,x0,x1);}
void remplirCompo(int y,int n,uint16_t *l,int x0,int x1){
 if(xPortGetCoreID()==0)remplirCompoIram(y,n,l,x0,x1);
 else remplirCompoFlash(y,n,l,x0,x1);
}
void remplirVecto(int y,int n,uint16_t *l,int x0,int x1){epreuve::Bande{l,epreuve::pic}.lignes(y,n,x0,x1);}
// Le banc vectoriel sans ses éclats : son fond seul.
const uint16_t bornesVides[15]={};
const epreuve::Pose sansEclats{epreuve::traces,bornesVides,epreuve::seriesPic,0,epreuve::tempsMs,"fond"};
void remplirVectoFond(int y,int n,uint16_t *l,int x0,int x1){epreuve::Bande{l,sansEclats}.lignes(y,n,x0,x1);}
// Empreinte (FNV-1a) du disque entier composé par f sur un cœur, tranche par tranche.
uint32_t empreinte(Remplir f){
 uint32_t h=2166136261u;
 for(int y=DISQUE0;y<DISQUE1;y+=16){
  const int n=DISQUE1-y<16?DISQUE1-y:16;
  f(y,n,dma[1],DISQUE0,DISQUE1);
  const auto *p=reinterpret_cast<const uint8_t*>(dma[1]);
  for(int k=0;k<n*(DISQUE1-DISQUE0)*2;k++)h=(h^p[k])*16777619u;
 }
 return h;
}
// Le disque dessiné bande par bande, octets inversés, sans envoi : sur un cœur,
// ou à deux comme le fait l'écran (preparerBande).
void disqueUnCoeur(Remplir f){
 for(int y=DISQUE0;y<DISQUE1;y+=LIGNES){
  const int n=DISQUE1-y<LIGNES?DISQUE1-y:LIGNES;
  f(y,n,dma[1],DISQUE0,DISQUE1);inverser(dma[1],n*(DISQUE1-DISQUE0));
 }
}
void disqueDeuxCoeurs(Remplir f){
 for(int y=DISQUE0;y<DISQUE1;y+=LIGNES)preparerBande(f,y,DISQUE1-y<LIGNES?DISQUE1-y:LIGNES,dma[1],DISQUE0,DISQUE1);
}
template<class F> uint32_t chrono(int images,F &&etape){
 const uint32_t t=micros();
 for(int k=0;k<images;k++)etape();
 const uint32_t us=(micros()-t)/images;
 delay(2);  // les tâches de fond du cœur 0
 return us;
}
}
void compoBanc(){
 if(!compoPret())return;
 const bool range=eclats->preparer();
 const uint32_t hv=empreinte(remplirVecto),hc=empreinte(remplirCompo);
 Serial.printf("COMPO pose=pic ms=%d eclats=%d rangement=%d/%d empreinte_vectoriel=%08lx empreinte_compositeur=%08lx identique=%s\n",
               epreuve::tempsMs,eclats->nombre,eclats->rang.places,eclats->rang.capacite,(unsigned long)hv,(unsigned long)hc,
               range&&hv==hc?"oui":"NON");
 // Chaque image du compositeur refait son rangement, comme en animation.
 auto compo1=[]{eclats->preparer();disqueUnCoeur(remplirCompo);};
 auto compo2=[]{eclats->preparer();disqueDeuxCoeurs(remplirCompo);};
 const uint32_t v1=chrono(8,[]{disqueUnCoeur(remplirVecto);}),v2=chrono(8,[]{disqueDeuxCoeurs(remplirVecto);});
 const uint32_t vf=chrono(8,[]{disqueUnCoeur(remplirVectoFond);});
 const uint32_t c1=chrono(8,compo1),c2=chrono(8,compo2);
 const uint32_t rang=chrono(32,[]{eclats->preparer();});
 eclats->formes=false;
 const uint32_t cf=chrono(8,[]{disqueUnCoeur(remplirCompo);}),cf2=chrono(8,[]{disqueDeuxCoeurs(remplirCompo);});
 eclats->formes=true;
 uint16_t *verre=eclats->verre;eclats->verre=nullptr;
 const uint32_t cs=chrono(8,compo1);
 eclats->verre=verre;
 // L'image complète à l'écran : dessin à deux cœurs pendant l'envoi des bandes,
 // sans attendre la dalle.
 const int avant=synchro;
 synchro=0;
 rafraichir(remplirVecto);  // une image entière d'abord, le disque seul ensuite
 const uint32_t ve=chrono(16,[]{rafraichir(remplirVecto);});
 const uint32_t ce=chrono(32,[]{eclats->preparer();rafraichir(remplirCompo);});
 synchro=avant;
 Serial.printf("COMPO moteur=vectoriel mhz=%u dessin1_us=%lu dessin2_us=%lu fond1_us=%lu image_us=%lu ips=%.2f\n",mhz,
               (unsigned long)v1,(unsigned long)v2,(unsigned long)vf,(unsigned long)ve,1e6f/ve);
 Serial.printf("COMPO moteur=compositeur mhz=%u dessin1_us=%lu dessin2_us=%lu fond1_us=%lu fond2_us=%lu sans_cache_verre1_us=%lu rangement_us=%lu image_us=%lu ips=%.2f\n",
               mhz,(unsigned long)c1,(unsigned long)c2,(unsigned long)cf,(unsigned long)cf2,(unsigned long)cs,(unsigned long)rang,
               (unsigned long)ce,1e6f/ce);
 Serial.flush();
 anneauPropre=false;derniere=-99;dernier=nullptr;  // l'image normale repart entière
}
// Une longue boucle de calcul pur (plus de 100 octets de code, aucune donnée en
// mémoire), en flash et en IRAM : le seul chargement des instructions.
#define ETAPES(a,b) a=(a^(b<<3))+(a>>7);b=(b^(a<<5))+(b>>3);a=(a^(b<<11))+(a>>13);b=(b^(a<<2))+(b>>9);
__attribute__((noinline)) uint32_t boucleFlash(uint32_t a,uint32_t b,int n){
 for(int i=0;i<n;i++){ETAPES(a,b)ETAPES(b,a)ETAPES(a,b)ETAPES(b,a)ETAPES(a,b)ETAPES(b,a)}
 return a^b;
}
IRAM_ATTR __attribute__((noinline)) uint32_t boucleIram(uint32_t a,uint32_t b,int n){
 for(int i=0;i<n;i++){ETAPES(a,b)ETAPES(b,a)ETAPES(a,b)ETAPES(b,a)ETAPES(a,b)ETAPES(b,a)}
 return a^b;
}
volatile uint32_t puits;
// compo essai : le partage entre les deux cœurs. Le temps du cœur 1 sur ses
// demi-bandes seul, puis pendant que le cœur 0 dessine les siennes (et l'attente
// de la fin du cœur 0), puis pendant qu'il tourne une boucle depuis la flash ou
// depuis l'IRAM. Mesuré : la flash ralentit l'autre cœur (cache d'instructions
// partagé), l'IRAM non ; d'où la copie du compositeur en IRAM pour le cœur 0.
void compoEssai(){
 if(!compoPret())return;
 eclats->preparer();
 const int large=DISQUE1-DISQUE0;
 uint32_t seul=0;
 for(int y=DISQUE0;y<DISQUE1;y+=LIGNES){
  const uint32_t a=micros();demiBande(remplirCompo,y,(DISQUE1-y<LIGNES?DISQUE1-y:LIGNES)/2,dma[1],DISQUE0,DISQUE1);
  seul+=micros()-a;
 }
 auto avec=[&](Remplir coeur0,uint32_t &attente){
  uint32_t propre=0;attente=0;
  for(int y=DISQUE0;y<DISQUE1;y+=LIGNES){
   const int n=DISQUE1-y<LIGNES?DISQUE1-y:LIGNES,m=n/2;
   part={coeur0,y+m,n-m,dma[1]+m*large,DISQUE0,DISQUE1};
   xSemaphoreGive(aFaire);
   const uint32_t a=micros();
   demiBande(remplirCompo,y,m,dma[1],DISQUE0,DISQUE1);
   const uint32_t b=micros();
   xSemaphoreTake(fait,portMAX_DELAY);
   propre+=b-a;attente+=micros()-b;
  }
  delay(2);
  return propre;
 };
 uint32_t attente,rien;
 const uint32_t deux=avec(remplirCompo,attente);
 const uint32_t flash=avec([](int,int,uint16_t*,int,int){puits=boucleFlash(puits|1,12345,3000);},rien);
 const uint32_t iram=avec([](int,int,uint16_t*,int,int){puits=boucleIram(puits|1,12345,3000);},rien);
 Serial.printf("COMPO essai coeur1_seul_us=%lu coeur1_avec_coeur0_us=%lu attente_coeur0_us=%lu"
               " coeur1_boucle_flash_us=%lu coeur1_boucle_iram_us=%lu\n",(unsigned long)seul,(unsigned long)deux,
               (unsigned long)attente,(unsigned long)flash,(unsigned long)iram);
 Serial.flush();
 anneauPropre=false;derniere=-99;dernier=nullptr;
}
// La pose à l'écran pendant `ms`, par le compositeur ou par le banc vectoriel.
void compoVoir(uint32_t ms,bool vectoriel){
 if(!compoPret())return;
 const uint32_t debut=millis();uint32_t images=0;
 anneauPropre=false;
 while(millis()-debut<ms){
  if(vectoriel)rafraichir(remplirVecto);
  else{eclats->preparer();rafraichir(remplirCompo);}
  ++images;
 }
 const uint32_t total=millis()-debut;
 Serial.printf("COMPO voir moteur=%s images=%lu ms=%lu ips=%.2f\n",vectoriel?"vectoriel":"compositeur",
               (unsigned long)images,(unsigned long)total,images*1000.f/(total?total:1));
 Serial.flush();
 anneauPropre=false;derniere=-99;dernier=nullptr;
}
#endif  // FILM_ESSAI
void tempsRendu(uint32_t &dessin,uint32_t &envoi,uint32_t &images){
 images=mesures;dessin=mesures?dessinUs/mesures:0;envoi=mesures?envoiUs/mesures:0;
 dessinUs=envoiUs=mesures=0;
}
void publier(int id,uint32_t age,const Trame &f,bool noir,bool force){
 debutDessin=micros();
 if(noir){if(derniere==-2&&!force)return;memset(cadre,0,octets);derniere=-2;cadreAnneau=false;}
 else if(id>=40&&id<=int(MAX_ID)){
  derniere=-5;
  if(acteur.preparer(couchesMobiles,id,age))
   rafraichir(remplirScene,[](int y,int n){return acteur.vue(couchesMobiles,y,n);});
  return;
 }
 else if(id<=2){
  if(id==0&&!force&&derniere==-3){if(transition.enCours())rafraichir();return;}
  direct(cadre,base,f,id,age);derniere=id?-1:-3;cadreAnneau=false;
 }else{
  int n=indice(id,age);if(derniere==n&&!force){if(transition.enCours())rafraichir(remplirClip);return;}
  // La durée de la dernière image prédit laquelle décoder d'avance pour la prochaine.
  static uint32_t dernierClip=0;
  const uint32_t maintenant=millis(),pas=maintenant-dernierClip<60?maintenant-dernierClip:33;
  dernierClip=maintenant;
  if(recupererAvance(id,n)||decoderDans(mini,n)){
   derniere=n;
   const int suivante=indice(id,age+pas);
   if(suivante!=n)lancerAvance(id,suivante);
   seul=avance.enCours;
   rafraichir(remplirClip);
   seul=false;
   return;
  }
  direct(cadre,base,f,1,age);derniere=-1;cadreAnneau=false;
 }
 rafraichir();
}

void regard::dessiner(const Pose &p){
 derniere=-4;debutDessin=micros();
 couchesMobiles.preparer(p);
 rafraichir(remplirSuivi,[](int y,int n){return couchesMobiles.vue(y,n);});
}
