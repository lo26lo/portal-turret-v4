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

namespace {
using namespace oeil;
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
// Les octets de chaque pixel dans l'ordre de l'écran, deux pixels à la fois.
inline void inverser(uint16_t *p,int n){
 auto *q=reinterpret_cast<uint32_t*>(p);
 for(int j=0;j<n/2;j++){const uint32_t v=q[j];q[j]=((v&0x00ff00ffu)<<8)|((v>>8)&0x00ff00ffu);}
 if(n&1)p[n-1]=__builtin_bswap16(p[n-1]);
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
   for(int i=0;i<large;i++)o[i]=__builtin_bswap16(transition.pixel(k+i,o[i]));
  }
 }else inverser(d,n*large);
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
  const uint16_t *s=cadre+(y+r)*W+x0;uint16_t *o=d+r*large;
  if(transition.enCours()){
   const int k=(y+r)*W+x0;
   for(int i=0;i<large;i++)o[i]=__builtin_bswap16(transition.pixel(k+i,s[i]));
  }else for(int i=0;i<large;i++)o[i]=__builtin_bswap16(s[i]);
 }
}
// Envoi continu (par défaut) : la fenêtre une fois par image, puis les bandes
// s'enchaînent en "écriture continue" (0x3C) sans attendre l'écran ; la bande
// suivante se dessine pendant que deux bandes au plus sont en file. Quand le
// bord est déjà le fond à l'écran et le reste, seul le disque part.
bool continu=true;
uint32_t imagesDisque=0;  // pour etat
void rafraichirContinu(Remplir remplir,bool anneauBase){
 const bool disque=anneauBase&&anneauPropre&&!transition.enCours();
 imagesDisque+=disque;
 const int x0=disque?DISQUE0:0,x1=disque?DISQUE1:W,y0=disque?DISQUE0:0,y1=disque?DISQUE1:W;
 zone(0x2A,6+x0,6+x1-1);zone(0x2B,y0,y1-1);
 int enFile=0,bande=0;
 for(int y=y0;y<y1;y+=LIGNES,++bande){
  const int lignes=(y1-y)<LIGNES?y1-y:LIGNES;
  auto *d=dma[bande&1];
  if(enFile==2){attendre();--enFile;}  // la bande d'avant-avant a quitté ce tampon
  preparerBande(remplir,y,lignes,d,x0,x1);
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_color(lcd,y==y0?0x32002C00u:0x32003C00u,d,lignes*(x1-x0)*2));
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
// Envoie l'image : dessinée par `remplir` bande par bande, ou prise dans `cadre`.
void rafraichir(Remplir remplir=nullptr){
 const uint32_t debut=micros();
 if(debutDessin){dessinUs+=debut-debutDessin;debutDessin=0;}
 dernier=remplir;  // sans remplisseur, `cadre` est l'image envoyée
 const bool anneauBase=remplir?true:cadreAnneau;
 if(continu)rafraichirContinu(remplir,anneauBase);
 else rafraichirBandes(remplir);
 anneauPropre=anneauBase&&!transition.enCours();
 envoiUs+=micros()-debut;++mesures;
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
// Un clip : l'image décodée (`mini`, N x N) agrandie dans le disque, le fond autour.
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
 transition.depart=(uint16_t*)ps_malloc(octets);
 if(!transition.depart)ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
 base=(uint16_t*)ps_malloc(octets);cadre=(uint16_t*)ps_malloc(octets);
 // L'image décodée d'un clip (74 Ko) est relue à chaque bande : en mémoire interne si possible.
 mini=(uint16_t*)heap_caps_malloc(N*N*2,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
 if(!mini)mini=(uint16_t*)ps_malloc(N*N*2);
 fin=xSemaphoreCreateCounting(4,0);  // une par bande transmise, deux en file au plus
 if(!base||!cadre||!dma[0]||!dma[1]||!mini||!fin)ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
 // Le second tampon du décodage d'avance (sinon, chaque image se décode à son tour).
 minis[0]=mini;
 minis[1]=(uint16_t*)heap_caps_malloc(N*N*2,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
 if(!minis[1])minis[1]=(uint16_t*)ps_malloc(N*N*2);
 aDecoder=xSemaphoreCreateBinary();decodee=xSemaphoreCreateBinary();
 if(!minis[1]||!aDecoder||!decodee||xTaskCreatePinnedToCore(decodeur,"JPEG",4096,nullptr,1,nullptr,0)!=pdPASS)
  aDecoder=nullptr;
 aFaire=xSemaphoreCreateBinary();fait=xSemaphoreCreateBinary();
 if(!aFaire||!fait||xTaskCreatePinnedToCore(aide,"Rendu",6144,nullptr,1,nullptr,0)!=pdPASS)
  aFaire=nullptr;  // sans second cœur, la boucle dessine tout

 couchesMobiles.iris=(uint16_t*)ps_malloc(octets);
 // Le verre (41 Ko) est lu quatre fois par pixel de lentille : en mémoire
 // interne si elle a la place, sinon en PSRAM comme le reste.
 couchesMobiles.verre=(uint16_t*)heap_caps_malloc(144*144*2,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
 if(!couchesMobiles.verre)couchesMobiles.verre=(uint16_t*)ps_malloc(144*144*2);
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
 memset(cadre,0,octets);rafraichir();
}
void envoiContinu(bool oui){continu=oui;anneauPropre=false;}
void infoEcran(){
 Serial.printf("Ecran QSPI %u MHz, envoi %s, disque seul %lu images\n",mhz,continu?"continu":"par bandes",
               (unsigned long)imagesDisque);
 Serial.printf("Memoire interne libre %u o (plus grand bloc %u), clips %s%s, verre %s\n",
               heap_caps_get_free_size(MALLOC_CAP_INTERNAL),heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
               esp_ptr_external_ram(minis[0])?"PSRAM":"interne",
               !aDecoder?" sans decodage d'avance":esp_ptr_external_ram(minis[1])?" + avance PSRAM":" + avance interne",
               esp_ptr_external_ram(couchesMobiles.verre)?"PSRAM":"interne");
 imagesDisque=0;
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
 // 5. Le dessin du suivi à deux cœurs, dans le disque seulement, sans envoi.
 const uint32_t deux=chrono([]{
  int bande=0;
  for(int y=DISQUE0;y<DISQUE1;y+=LIGNES,++bande)
   preparerBande([](int y,int n,uint16_t *l,int x0,int x1){couchesMobiles.lignes(l,base,y,n,x0,x1);},
                 y,(DISQUE1-y)<LIGNES?DISQUE1-y:LIGNES,dma[1],DISQUE0,DISQUE1);
 });
 const uint32_t un=chrono([]{
  for(int y=DISQUE0;y<DISQUE1;y+=LIGNES)
   couchesMobiles.lignes(dma[1],base,y,(DISQUE1-y)<LIGNES?DISQUE1-y:LIGNES,DISQUE0,DISQUE1);
 });
 Serial.printf("Banc (us par image, un coeur) : envoi %lu, dessin suivi %lu, dessin scene %lu, copie PSRAM %lu\n",
               (unsigned long)envoi,(unsigned long)suivi,(unsigned long)scene,(unsigned long)copie);
 Serial.printf("Banc disque seul, suivi : un coeur %lu us, deux coeurs %lu us\n",(unsigned long)un,(unsigned long)deux);
 anneauPropre=false;  // l'écran a reçu n'importe quoi : image entière à la prochaine
}
// ------------------------------------------------------------------ lecteur de film
#ifndef FILM_ESSAI
// Firmware normal : la banque des clips occupe la flash, pas de place pour le décodeur.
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
   rafraichir([](int y,int n,uint16_t *l,int x0,int x1){acteur.lignes(couchesMobiles,l,base,y,n,x0,x1);});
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
 rafraichir([](int y,int n,uint16_t *l,int x0,int x1){couchesMobiles.lignes(l,base,y,n,x0,x1);});
}
