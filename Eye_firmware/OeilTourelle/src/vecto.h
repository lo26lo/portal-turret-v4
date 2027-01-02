#pragma once
// Moteur vectoriel : dessine tout ce que montre l'œil, en direct et en pleine définition.
// Les clips 01 à 37 d'après ce qu'outil/vecto.cjs a noté en exécutant leur programme de
// dessin ; le suivi, les scènes et l'anneau de LED d'après une pose (pose.h).
//
// Une image, c'est une base que le moteur sait dessiner (le fond, l'iris à 30
// fentes, la lentille, les deux volets), décrite par quelques nombres, et une
// liste de formes posées dessus en quatre couches : après l'iris, après la
// lentille, après les volets, après les éclats. Rien n'est une photo : pas de
// texture, pas de PSRAM, seulement des formules et de petites tables de couleurs.
//
// preparer() lit l'image et calcule ce qui vaut pour toutes les lignes ;
// lignes() dessine n'importe quelle fenêtre, sans état partagé entre les cœurs,
// qui dessinent chacun leur part en même temps. Par rangées de quatre lignes, une
// couche après l'autre, en 15 bits par canal (noyaux.h) : tout ce qui se fait au
// pixel y est, ce fichier ne fait que décider où chaque couche commence et s'arrête.
//
// Les rangées et leurs colonnes sont toujours les mêmes, quelle que soit la fenêtre, et
// ce qui avance d'une colonne à l'autre est entier : un pixel redessiné seul est le même.
//
// Les bords sont lissés (part du pixel couverte). La trame ordonnée 4 x 4, qui
// répartit ce que le RGB565 ne peut pas montrer, n'est posée qu'une fois, à la fin.
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <new>
#include "dessin.h"
#include "compositeur.h"
#include "noyaux.h"
#include "format.h"
// Le dessin est en mémoire interne : depuis la flash, ses 20 Ko ne tiennent pas dans
// le cache d'instructions (16 Ko), que les deux cœurs se partagent. D'où des fonctions
// définies hors de la classe et non « inline », dont les constantes resteraient en
// flash : sur la carte, un seul fichier (ecran.cpp) inclut celui-ci.
#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "esp_attr.h"
#define VECTO_COEUR() xPortGetCoreID()
#define VECTO_RAM IRAM_ATTR
#else
#define VECTO_COEUR() 0
#define VECTO_RAM inline
#endif
#define VECTO_ICI __attribute__((always_inline))  // une lambda, développée sur place

#ifdef VECTO_PROFIL
#include "esp_cpu.h"
// Mesure (variante -DVECTO_PROFIL) : les cycles passés dans chaque étape du dessin.
namespace vecto {
enum Etape {CADRE,FOND_,FENTES,IRIS_,LENTILLE,LENTILLE_,VOLETS_,DESSUS,RENDU,ECLATS_,BORD_,ETAPES};
inline uint32_t cyclesEtape[ETAPES];
struct Chrono {
 uint32_t t=esp_cpu_get_cycle_count();
 void fin(Etape e){const uint32_t u=esp_cpu_get_cycle_count();cyclesEtape[e]+=u-t;t=esp_cpu_get_cycle_count();}
};
}
#define VECTO_CHRONO Chrono chrono_;
#define VECTO_ETAPE(e) chrono_.fin(e);
#else
#define VECTO_CHRONO
#define VECTO_ETAPE(e)
#endif

namespace vecto {
using regard::petit;
using regard::grand;
using regard::Vue;
using noyaux::Pave;
using noyaux::Champ;
#ifdef ESP_PLATFORM
namespace N=noyaux::carte;
#else
namespace N=noyaux::ordinaire;
#endif
constexpr int W=466,RANGS=noyaux::RANGS,RANGEES=(W+RANGS-1)/RANGS;
constexpr int COLONNES=60;     // de huit pixels, une de plus que l'écran
constexpr int MORCEAU=20;      // colonnes d'une couche colorée à la fois, moins de 32
constexpr float C=233,TAU=6.28318530718f;
constexpr int NB_PAQUETS=256;  // huit arêtes ou segments à la suite (Moteur::paquets)
constexpr float VOLETS_MAX=.9f;  // ce que tournent les volets au plus (52 degrés) : leurs bords se calculent par colonne

// ---------------------------------------------------------------- couleurs
OEIL_DEV float sature(float x){return x<0?0:x>1?1:x;}
OEIL_DEV float grandF(float a,float b){return a>b?a:b;}
OEIL_DEV float petitF(float a,float b){return a<b?a:b;}
// 1/x et 1/√x par les instructions de la carte, sans appel (deux pas de Newton).
#ifdef ESP_PLATFORM
OEIL_DEV float inverse(float x){float y;asm("recip0.s %0,%1":"=f"(y):"f"(x));y+=y*(1-x*y);return y+y*(1-x*y);}
OEIL_DEV float inverseRacine(float x){
 float y;asm("rsqrt0.s %0,%1":"=f"(y):"f"(x));
 const float h=.5f*x;y+=y*(.5f-h*y*y);return y+y*(.5f-h*y*y);
}
#else
inline float inverse(float x){return 1/x;}
inline float inverseRacine(float x){return 1/sqrtf(x);}
#endif
OEIL_DEV float racine(float x){return x*inverseRacine(x);}  // x > 0
struct Rvb {float r,v,b;};
inline Rvb rvb(uint32_t h){return {float((h>>16)&255),float((h>>8)&255),float(h&255)};}
inline Rvb rvb(const uint8_t *p){return {float(p[0]),float(p[1]),float(p[2])};}
inline Rvb mix(const Rvb &a,const Rvb &b,float t){t=sature(t);return {a.r+(b.r-a.r)*t,a.v+(b.v-a.v)*t,a.b+(b.b-a.b)*t};}
// De 0 à 255 aux fractions de niveau des noyaux : rouge et bleu, vert.
constexpr float NIVEAU=31744.f/255,NIVEAU_V=32256.f/255;
struct Couleur {int16_t c[3]={0,0,0};};  // rouge, bleu, vert
inline Couleur teinte(const Rvb &q){return {{int16_t(q.r*NIVEAU+.5f),int16_t(q.b*NIVEAU+.5f),int16_t(q.v*NIVEAU_V+.5f)}};}
inline Couleur teinte(uint16_t c){return {{int16_t((c>>11)<<10),int16_t((c&31)<<10),int16_t(((c>>5)&63)<<9)}};}
inline uint16_t rgb565(const Rvb &q){return uint16_t((int(q.r*(31.f/255)+.5f)<<11)|(int(q.v*(63.f/255)+.5f)<<5)|int(q.b*(31.f/255)+.5f));}
// Des tables comme les lisent les noyaux : à l'envers, l'entrée i à fin()[-1-i].
template<int M> struct Echelle {
 uint32_t t[M];
 void poser(int i,int v){t[M-1-i]=uint16_t(v);}
 int lire(int i)const{return int16_t(t[M-1-i]);}
 const uint32_t *fin()const{return t+M;}
};
// Des couleurs ; en haut du bleu, ce qui reste du dessous.
template<int M> struct Table {
 uint32_t rv[M],b[M];
 void poser(int i,const Rvb &q,float reste=0){
  const Couleur t=teinte(q);
  poser(i,t.c[0],t.c[2],uint16_t(t.c[1])|(uint32_t(reste*32767+.5f)<<16));
 }
 OEIL_DEV void poser(int i,uint32_t r,uint32_t v,uint32_t bleu){rv[M-1-i]=r|(v<<16);b[M-1-i]=bleu;}
 const uint32_t *finRv()const{return rv+M;}
 const uint32_t *finB()const{return b+M;}
};
constexpr uint8_t TRAME[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};

// ---------------------------------------------------------------- empreintes et arrondis
// L'empreinte d'une suite de mots : chaque bit en change d'autres, au-dessus puis au-dessous de lui.
OEIL_DEV uint32_t brasser(uint32_t h,uint32_t v){h=(h^v)*0x9E3779B1u;return h^(h>>15);}
// n lignes dessinées dans d, colonnes [x0, x1) multiples de huit, prêtes à partir : octets
// échangés. Ce qui n'est plus ce que l'écran montre (partout, si tout) étend [g, f) ; `vues`,
// l'empreinte de ce qu'il montre par colonne de huit pixels, est mise à jour.
inline void expedier(uint16_t *d,int n,int x0,int x1,uint32_t *vues,bool tout,int &g,int &f){
 const int large=x1-x0;
 alignas(16) int16_t marques[COLONNES][8];
 memset(marques,0,large*2);
 for(int r=0;r<n;r++)N::expedier(d+r*large,large/8,marques[0]);
 for(int x=x0;x<x1;x+=8){
  uint32_t m[4],h=0;memcpy(m,marques[(x-x0)/8],sizeof m);
  for(uint32_t v:m)h=brasser(h,v);
  if(h==vues[x/8]&&!tout)continue;
  vues[x/8]=h;g=petit(g,x);f=grand(f,x+8);
 }
}
OEIL_DEV int plancher(float x){const int i=int(x);return i-(x<i);}
OEIL_DEV int plafond(float x){const int i=int(x);return i+(x>i);}
OEIL_DEV int arrondi(float x){return x<0?-int(.5f-x):int(x+.5f);}
OEIL_DEV int16_t court(float x){return int16_t(x<-32767?-32767:x>32767?32767:arrondi(x));}
// L'abscisse d'une colonne, d'après celle de la colonne 0. Jamais -32768, dont le carré déborde.
OEIL_DEV int16_t borner(int v){return int16_t(v<-32767?-32767:v>32767?32767:v);}
OEIL_DEV int16_t place(int debut,int colonne,int pas){return borner(debut+colonne*pas);}

inline float pente(float r,float milieu,float k){return r>=1?0:r<milieu?1-(1-k)*r/milieu:k*(1-r)/(1-milieu);}

struct Forme {
 uint8_t type,profil;bool ajout;
 int16_t alpha;               // son opacité, de 0 à 256
 Couleur couleur;
 int16_t n;                   // points d'un trait ou d'un polygone
 int16_t g,d,h,b;             // la boîte [g, d) x [h, b)
 const int16_t *points,*axe;  // n paires au 1/16 de pixel ; l'axe d'un dégradé, 4 nombres
 const Table<64> *rampe;
 int16_t paquet;              // ses arêtes par huit dans Moteur::paquets, -1 : aucun
 float x,y,rx,ry;             // centre et rayons (anneau : rayon et largeur ; trait : rx = largeur)
 float R2,inc,reste;          // une lueur : sur une ligne à dy du centre, (dx + inc dy)² + reste dy² vaut R2 au bord
};
// Une fente de l'iris : un losange allongé, dont les bords (noyaux::losange) sont autant
// de demi-plans. La distance de son pixel (x, y) au bord k est (px x + py y + c) / 1024,
// positive dedans, en pixels du dessin, plus un demi.
struct Fente {
 int32_t py[5],c[5],marge[5];  // marge : ce qui peut s'y ajouter dans une colonne, jusqu'où va le contour
 float inv[5];                 // 1/px
 int16_t pas[5][3];            // au 1/128 : par colonne (px), par ligne, de la quatrième à la colonne suivante
 const Table<64> *couleurs;    // selon le carré de la distance au centre de l'iris
 bool contour;                 // un filet sombre autour (pas sur la lumière d'une fente raccourcie)
 int16_t fin0,fin1;            // les rangées de sa pointe, où la couleur change vite : à voir ligne par ligne
};

// Une image qui ne vient pas de la banque (pose.h). Écrite comme les autres, sauf ses
// volets : leurs bords suivent n'importe quelle courbe de la distance au centre, penchée. Ceux
// d'une animation reçue aussi, s'ils viennent d'une scène (Moteur::lireVolets).
struct Pose {
 alignas(4) uint8_t o[480];
 uint32_t marque=0;           // la même : la même image
 float sx=1,sy=1;             // l'iris, aplati
 struct Volets {
  float courbe[2][274];       // l'ordonnée du bord du haut et de celui du bas, à chaque pixel du centre
  float pente;                // ce qu'ils descendent par pixel, vers la droite
  float ombre;                // de 0 à 1, celle des scènes ; négative : celle des clips
  float lueur,lueurX,lueurR;  // la lueur rouge de ces bords : au plus fort, où, et sur quelle largeur
  float rase[2],raseX,raseY;  // la lumière rouge qui rase chacun des deux, autour d'un point (qui tourne avec eux)
  float rot,opacite;uint32_t teinte,rasante;  // tournés, transparents, et la couleur de ces deux lumières
  void ordinaires(){rot=0;opacite=1;teinte=0xff2515;rasante=0xfb3b1a;}
 } volets;
};

// Un cercle où lire une table selon le carré de la distance, mis à l'échelle des
// noyaux : ce qui vaut pour toutes les rangées. Le pas d'une colonne à la suivante est
// entier : aucune dérive.
struct Cercle {
 Champ g;float cy=0,S2=0;int debut=0,colonnes=0;
 // rayon : où la table de n entrées s'arrête ; portee : le plus grand écart en x à couvrir.
 void regler(float x,float y,float rayon,int n,float portee){
  colonnes=int(8*32760*inverse(grandF(rayon,portee)));const float S=colonnes*.125f;
  cy=y;S2=S*S*(1/32768.f);debut=arrondi((.5f-x)*S);
  for(int i=0;i<8;i++)g.rampe[i]=int16_t(i*S+.5f);
  g.pas=int16_t(colonnes);g.fin=int16_t(-n);g.k=int16_t(petitF(32768.f*n*inverse(rayon*rayon*S2)+.5f,32767));
 }
 // Pour noyaux::aplats, une valeur par colonne : celle de son milieu.
 void reglerAplats(float x,float y,float rayon,int n,float portee){
  regler(x,y,rayon,n,portee);
  debut=arrondi((4-x)*colonnes*.125f);g.pas=int16_t(8*colonnes);
  for(int i=0;i<8;i++)g.rampe[i]=int16_t(i*colonnes);
 }
 OEIL_DEV int16_t carre(float Y)const{return int16_t(-1-int(petitF((Y-cy)*(Y-cy)*S2,32767)));}
 OEIL_DEV void lignes(Champ &l,int y)const{for(int r=0;r<RANGS;r++)l.q0[r]=carre(y+r+.5f);}
 OEIL_DEV void paires(Champ &l,int y)const{l.q0[0]=carre(y+1);l.q0[1]=carre(y+3);}
 OEIL_DEV void colonne(Champ &l,int a)const{l.d0=place(debut,a,colonnes);}
};

// Ce dont un cœur se sert pendant qu'il dessine une rangée.
struct alignas(16) Brouillon {
 Pave pix[COLONNES][RANGS];            // la rangée en cours
 int16_t o[COLONNES][RANGS*8];         // des opacités, ou la surface déposée par les arêtes d'un polygone
 Pave src[MORCEAU][RANGS];             // une couche colorée avant de la poser
 int16_t v[3][MORCEAU][RANGS*8];       // une fente et son contour ; les distances à deux volets et une bande
 uint16_t rendu[COLONNES*8];           // une ligne finie
 uint8_t touche[COLONNES+4];           // les colonnes de o qui servent
 noyaux::Losange losange;noyaux::Segment segment;
};
struct Rangee {
 Pave (*p)[RANGS];int y;  // ses colonnes ; sa première ligne, multiple de quatre
 int a,b;                 // colonnes à dessiner, [a, b) : l'ouverture entre les volets, puis tout le disque
 int pa,pb;               // colonnes du disque dans la fenêtre demandée
};
// Où passent, parmi les quatre lignes d'une rangée, la plus proche et la plus loin d'un centre (écarts en y).
struct Ecart {
 float pres,loin;
 OEIL_DEV Ecart(const Rangee &c,float y){const float h=c.y+.5f-y,b=h+RANGS-1;pres=h>0?h:b<0?-b:0;loin=grandF(-h,b);}
};

struct Moteur {
 Brouillon *brouillons=nullptr;  // un par cœur, en mémoire interne
 // ---- l'image sur l'écran : son échelle, son centre (1 et 233, 233 : comme elle est dessinée)
 float ech=1,ox=C,oy=C;
 int echEclats=1<<14,oxEclats=0,oyEclats=0;  // pour les éclats : sur 2^14, et où va le coin du dessin, au 1/16 de pixel
 int16_t gauche[W],droite[W],pleinG[W],pleinD[W];  // le disque sur chaque ligne : touché, couvert en entier
 int colG=2,colD=56;                 // ses colonnes, [colG, colD)
 uint8_t rangG[RANGEES],rangD[RANGEES];  // et celles de chaque rangée
 // ---- tables fixes
 alignas(16) int16_t trames[4][16];
 Echelle<497> profils[2];       // lueur : 1, .38 à mi-rayon, 0 ; halo additif : 1, .4 à .44, 0 (noyaux::lueur)
 Table<528> fond;               // le fond du disque, par carré de distance (1/256)
 Table<592> porcelaine;         // les volets, de même
 Table<64> rampes[NB_RAMPES],voile;  // voile : l'opacité du REFLET, dans chaque canal
 float poids[273][4];           // la courbe d'un volet : poids de ses quatre ordonnées, par pixel
 float halo1[256],halo2[256];   // les deux lueurs de la lentille, sur le rayon de la grande
 float verreVif[256][4];        // le verre : la part de sa couleur, et le reste
 float fenteP[257][2];          // une fente selon la distance : la part de sa couleur, et de crème
 float arcs[25][2];             // les reflets de la monture : des directions
 int16_t sinus[256];
 compo::Disque disque;
 Couleur couleurContour,couleurSombre,couleurFilet[2];  // le tour d'une fente ; les bords des volets
 compo::Teinte teintes[16];     // les éclats
 float croissant[16][2];        // le reflet de la lentille
 Cercle cercleFond,cerclePorcelaine,cercleIris,cercleLueur,cercleHalo,cercleMonture,cercleVerre;
 // ---- l'image préparée
 const uint8_t *image=nullptr;   // où elle est écrite : ses points y restent
 bool iris=false,volets=false,lentilleLa=false;
 float ix=C,iy=C;Couleur lueurIris;int iopa=128;bool luit=false;
 int nbFentes=0;Fente fentes[60];Table<64> lut[31];float irisSx=1,irisSy=1;
 uint32_t fentesDe[RANGEES][2];  // celles qui passent dans chaque rangée
 float lx=C,ly=C,lr=44.6f;      // la lentille sur l'écran, son rayon dans le dessin
 float rHalo=154,rMonture=58,rPlein=56;
 Couleur chalo;
 Echelle<256> halo;Echelle<512> verrePart;uint32_t cleVerre=~0u;
 Table<512> monture;Table<256> verre;
 alignas(16) int16_t bords[2][COLONNES*8],cosinus[2][COLONNES*8],lumiere[2][COLONNES*8];  // les volets, par colonne
 int vopa=128;
 struct {int16_t base,force;Couleur c;} ombres[3];int nbOmbres=2;  // devant les volets : leur portée (1/32), leur force (sur 1023)
 // Par double colonne (16 pixels), jusqu'où va (1/32 de pixel) ce que dessinent les bords
 // des deux volets : leurs filets d'un côté, leur ombre de l'autre.
 int16_t h0[COLONNES/2],h1[COLONNES/2],b0[COLONNES/2],b1[COLONNES/2];
 uint32_t decor=3;              // la place de la lumière des volets, qui tourne avec eux
 bool eclaire=false;Couleur cled;  // la lueur rouge de leurs bords
 bool rase=false;Cercle cercleRase;Couleur crase;int16_t alphaRase[2];float raseX=C,raseY=C,raseR=154;  // celle qui rase leur surface
 Forme formes[NB_FORMES];int nb=0,finIris=0,finLentille=0,finVolets=0;
 uint32_t formesDe[RANGEES][NB_FORMES/32];  // celles qui passent dans chaque rangée
 uint8_t paquets[NB_PAQUETS][2];int nbPaquets=0;  // les rangées où passent huit arêtes à la suite
 int16_t deco[3][20],reflet[30];  // les reflets de la lentille
 const uint8_t *eclats=nullptr;int nbEclats=0;
 compo::Rangement rangement;
 uint32_t marque=0;              // la même : la même image (à partir de 0x40000000)
 uint32_t rampesDe=~0u;          // d'où viennent les rampes en place (degrades)
 Pose pose;                      // à écrire (pose.h), puis preparer(ensemble)

 // ================================================================ au démarrage
 static Rvb degrade(float r,const float *u,const Rvb *c,int n){
  if(r<=u[0])return c[0];
  for(int i=1;i<n;i++)if(r<=u[i])return mix(c[i-1],c[i],(r-u[i-1])/(u[i]-u[i-1]));
  return c[n-1];
 }
 // La place de deux brouillons, alignée sur 16 octets : ils y sont construits ici, avec
 // les constantes de leurs noyaux. liste, etendue : le classement des éclats
 // (compo::Rangement). Le tout en mémoire interne si possible.
 void init(const Banque &banque,Brouillon *deux,uint16_t *liste,int capacite,uint8_t (*etendue)[2],int eclatsMax){
  brouillons=deux;for(int i=0;i<2;i++)new(deux+i) Brouillon;
  rangement.attacher(liste,capacite,etendue,eclatsMax);
  for(int y=0;y<4;y++)for(int i=0;i<8;i++){const int t=2*TRAME[y*4+(i&3)]+1;trames[y][i]=int16_t(-1-32*t);trames[y][8+i]=int16_t(-1-16*t);}
  for(int i=0;i<497;i++){
   const float r=i==496?1:sqrtf(i<256?(i+.5f)/4096:(i-239.5f)/256);
   profils[0].poser(i,-int(32767*pente(r,.5f,.38f)+.5f));profils[1].poser(i,-int(32767*pente(r,.44f,.4f)+.5f));
  }
  const Rvb face=rvb(0x15191e),blanc=rvb(0xffffff),noir{0,0,0},email=rvb(0xf4f4ef);
  const float uf[]={0,.51f,1};const Rvb cf[]={mix(face,blanc,.063f),mix(face,noir,.57f),mix(face,noir,.14f)};
  for(int i=0;i<528;i++)fond.poser(i,degrade(sqrtf((i+.5f)*256)/365,uf,cf,3));
  const float up[]={0,.25f,.53f,.83f,.98f,1};
  const Rvb cp[]={mix(email,blanc,.7f),mix(email,rvb(0xfffefb),.5f),mix(email,rvb(0x252629),.035f),
                  mix(email,rvb(0x34383e),.17f),mix(email,rvb(0x2f3b49),.51f),mix(email,rvb(0x2f3947),.67f)};
  for(int i=0;i<592;i++)porcelaine.poser(i,degrade(sqrtf((i+.5f)*256)/375,up,cp,6));
  couleurContour=teinte(rvb(0x060409));couleurSombre=teinte(rvb(0x33353b));
  couleurFilet[0]=teinte(mix(email,rvb(0x202d39),.32f));couleurFilet[1]=teinte(mix(email,blanc,.68f));
  degrades(banque.rampe(0),banque.rampes(),0);
  for(int k=0;k<64;k++){  // orange, blanc au milieu, rien aux deux bouts
   const float ur[]={0,.38f,.5f,.62f,1},ar[]={0,.78f,1,.78f,0},u=(k+.5f)/64;
   const Rvb cr[]={rvb(0xff4220),rvb(0xff4620),rvb(0xfffce7),rvb(0xff4620),rvb(0xff4220)};
   rampes[REFLET].poser(k,degrade(u,ur,cr,5));
   const int a=int(32767*courbe(u,ur,ar,5));voile.poser(k,a,a,a);
  }
  // Le bord d'un volet de clip est une Bézier cubique dont les abscisses (0, 62, 184,
  // 270) ne changent jamais : à chaque distance du centre ses quatre poids.
  for(int i=0;i<273;i++){
   float a=0,b=1;const float x=petit(i,270);
   for(int k=0;k<24;k++){const float t=(a+b)/2,u=1-t;if(186*u*u*t+552*u*t*t+270*t*t*t<x)a=t;else b=t;}
   const float t=(a+b)/2,u=1-t;
   poids[i][0]=u*u*u;poids[i][1]=3*u*u*t;poids[i][2]=3*u*t*t;poids[i][3]=t*t*t;
  }
  for(int i=0;i<256;i++){
   sinus[i]=int16_t(lroundf(256*sinf(TAU*i/256)));
   const float r=sqrtf((i+.5f)/256);
   halo1[i]=pente(r,.5f,.38f);halo2[i]=pente(r*(3.45f/1.63f),.5f,.38f);
   // Le verre : sa couleur vive, mêlée à d'autres selon la distance.
   const float uv[]={0,.18f,.35f,.56f,.79f,1},part[]={0,.13f,.47f,1,.78f,.24f};
   const Rvb cv[]={rvb(0xfffce8),mix(noir,rvb(0xfffde0),.87f),mix(noir,rvb(0xfff9e7),.53f),noir,mix(noir,rvb(0x170000),.22f),mix(noir,rvb(0x09070b),.76f)};
   const Rvb w=degrade(r*1.15f,uv,cv,6);
   verreVif[i][0]=courbe(r*1.15f,uv,part,6);verreVif[i][1]=w.r;verreVif[i][2]=w.v;verreVif[i][3]=w.b;
  }
  for(int i=0;i<257;i++){
   const float ur[]={0,.36f,.65f,.84f,.985f,1},pr[]={.15f,.38f,.88f,1,.69f,1},qr[]={0,0,0,0,.31f,0},d=i<256?sqrtf((i+.5f)/256):1;
   fenteP[i][0]=courbe(d,ur,pr,6);fenteP[i][1]=courbe(d,ur,qr,6);
  }
  for(int i=0;i<25;i++){
   const float a=(i<10?-57+71.f*i/9:i<17?120+36.f*(i-10)/6:115+47.f*(i-17)/7)*(TAU/360);
   arcs[i][0]=sinf(a);arcs[i][1]=-cosf(a);
  }
  const Rvb led=rvb(0xff2515);
  for(int i=0;i<16;i++){  // huit éclats de lumière, du rouge au blanc, puis huit éclats de plaque, les plus clairs avec un reflet
   const float u=(i-8)/7.f;const Rvb reflet=rvb(0xfffdec);
   teintes[i].regler(rgb565(i<8?mix(led,reflet,i/7.f):mix(mix(face,rvb(0xcde4f7),.7f*u),reflet,u>.57f?(u-.49f)*1.6f:0)));
  }
  // Le croissant du reflet : trois courbes quadratiques, cinq pas chacune.
  const float q[7][2]={{-32,-10},{-22,-36},{6,-32},{-20,-25},{-23,-11},{-27,-5},{-32,-10}};
  for(int s=0;s<3;s++)for(int k=0;k<5;k++){
   const float t=k/5.f,u=1-t;
   for(int j=0;j<2;j++)croissant[s*5+k][j]=u*u*q[2*s][j]+2*u*t*q[2*s+1][j]+t*t*q[2*s+2][j];
  }
  cadrer(1,C,C);
 }
 static float courbe(float r,const float *u,const float *v,int n){
  if(r<=u[0])return v[0];
  for(int i=1;i<n;i++)if(r<=u[i])return v[i-1]+(v[i]-v[i-1])*(r-u[i-1])/(u[i]-u[i-1]);
  return v[n-1];
 }
 // Les rampes de ce qui va se dessiner : n fois 64 couleurs. cle : la même, les mêmes rampes.
 void degrades(const uint16_t *q,int n,uint32_t cle){
  if(cle==rampesDe)return;
  rampesDe=cle;
  for(int i=0;i<petit(n,REFLET);i++)for(int k=0;k<64;k++,q+=4)rampes[i].poser(k,q[0],q[1],q[2]);
 }
 // L'échelle de l'image et son centre sur l'écran. À rappeler avant preparer().
 void cadrer(float echelle,float x,float y){
  ech=echelle;ox=x;oy=y;
  const float R=regard::rayon*ech;int g=W,d=0;
  for(int k=0;k<W;k++){
   const float v=(k+.5f-oy)*(k+.5f-oy),e=(R+.5f)*(R+.5f)-v,i=(R-.5f)*(R-.5f)-v;
   const float s=e>0?sqrtf(e):0,t=i>0?sqrtf(i):0;
   auto dans=[](int c){return int16_t(c<0?0:c>W?W:c);};
   gauche[k]=dans(e>0?plancher(ox-s-.5f)+1:int(ox));droite[k]=dans(e>0?plafond(ox+s-.5f):int(ox));
   pleinG[k]=dans(i>0?plafond(ox-t-.5f):int(ox));pleinD[k]=dans(i>0?plancher(ox+t-.5f)+1:int(ox));
   if(gauche[k]>=droite[k])gauche[k]=droite[k];else{g=petit(g,gauche[k]);d=grand(d,droite[k]);}
   if(pleinG[k]>pleinD[k])pleinG[k]=pleinD[k];
  }
  colG=g>>3;colD=(d+7)>>3;
  for(int t=0;t<RANGEES;t++){
   int a=COLONNES,b=0;
   for(int y=t*RANGS;y<petit(W,t*RANGS+RANGS);y++)if(gauche[y]<droite[y]){a=petit(a,gauche[y]>>3);b=grand(b,(droite[y]+7)>>3);}
   rangG[t]=uint8_t(a);rangD[t]=uint8_t(b);
  }
  cercleFond.reglerAplats(ox,oy-164*ech,367.651f*ech,528,R+9);
  disque.regler(ox,oy,R);
  echEclats=arrondi(ech*(1<<14));oxEclats=arrondi((ox-C*ech)*16);oyEclats=arrondi((oy-C*ech)*16);
  marque=0;
 }
 // Les colonnes [g, d) que le disque touche dans les lignes [y, y+n). g >= d : aucune.
 void corde(int y,int n,int &g,int &d)const{
  g=W;d=0;
  for(int r=y;r<y+n;r++)if(gauche[r]<droite[r]){g=petit(g,gauche[r]);d=grand(d,droite[r]);}
 }
 // D'un point du dessin (au pixel, de 0 à 466) à l'écran.
 OEIL_DEV float ecranX(float x)const{return ox+(x-C)*ech;}
 OEIL_DEV float ecranY(float y)const{return oy+(y-C)*ech;}

 // ================================================================ une fois par image
 void preparer(const Banque &banque,int clip,int k){preparer(banque,clip,k,[](auto &&f,auto &&g){f();g();});}
 // En deux parts qui n'écrivent rien en commun : ensemble(f, g) joue les deux, chacune sur
 // un cœur s'il le peut.
 template<class Deux> void preparer(const Banque &banque,int clip,int k,Deux &&ensemble){
  // Deux images identiques sont à la même place dans la banque : même empreinte.
  const uint32_t place=banque.place(clip,k);
  degrades(banque.rampe(0),banque.rampes(),0);
  lire(banque.o+place,place|0x80000000u,nullptr,ensemble);
 }
 // L'image k d'une animation reçue.
 template<class Deux> void preparer(const Perso &a,int k,Deux &&ensemble){
  const uint32_t place=a.place(k);
  degrades(a.rampe(0),a.rampes(),0x10000u|a.tour);
  lire(a.o+place,0xC0000000u|(uint32_t(a.tour&511)<<21)|(place>>2&0x1FFFFF),nullptr,ensemble);
 }
 // L'image écrite dans `pose`.
 template<class Deux> void preparer(Deux &&ensemble){lire(pose.o,pose.marque,&pose,ensemble);}
 template<class Deux> void lire(const uint8_t *debut,uint32_t m,const Pose *p,Deux &&ensemble){
  marque=m;image=debut;
  const unsigned drapeaux=lireU16(debut);
  iris=drapeaux&1;volets=drapeaux&2;lentilleLa=!(drapeaux&64);
  const bool libres=drapeaux&32;  // des volets de scène
  // L'iris, la lentille, les volets, puis les formes, chacun à sa place.
  const uint8_t *l=debut+2+(iris?16+6*(drapeaux&4?30:1):0),*v=l+18,*f=v+(volets&&!p?libres?40:24:0);
  irisSx=p?p->sx:1;irisSy=p?p->sy:1;
  if(iris&&drapeaux&128)aplatir(lire16(debut+2)/32.f-C,lire16(debut+4)/32.f-C,irisSx,irisSy);
  ensemble([&]{
   memset(fentesDe,0,sizeof fentesDe);
   if(iris)preparerIris(debut+2,drapeaux&4,!(drapeaux&16));
   nb=0;nbPaquets=0;nbEclats=0;eclats=nullptr;
   memset(formesDe,0,sizeof formesDe);
   const int n0=lireU16(f),n1=lireU16(f+2),n2=lireU16(f+4),n3=lireU16(f+6);const uint8_t *b=f+8;
   b=lireFormes(b,n0);finIris=nb;
   if(lentilleLa)decorer(l);
   b=lireFormes(b,n1);finLentille=nb;
   b=lireFormes(b,n2);finVolets=nb;
   b=lireFormes(b,n3);
   if(drapeaux&8)preparerEclats(debut+((b-debut+3)&~3));  // alignés sur 4 octets dans l'image
  },[&]{
   if(lentilleLa)preparerLentille(l);
   rase=false;
   if(!volets)return;
   if(p)preparerVolets(p->volets);
   else if(libres){lireVolets(v,pose.volets);preparerVolets(pose.volets);}
   else preparerVolets(v);
  });
 }
 // L'iris des scènes, un peu aplati quand il regarde de côté.
 static void aplatir(float x,float y,float &sx,float &sy){sx=1-.055e-4f*x*x;sy=1-.045f/8100*y*y;}
 void preparerIris(const uint8_t *b,bool chacune,bool creme){
  ix=ecranX(lire16(b)/32.f);iy=ecranY(lire16(b+2)/32.f);
  const float rot=lire16(b+4)*(TAU/65536),u=lireU16(b+6)/32.f,r=lireU16(b+8)/32.f;
  lueurIris=teinte(rvb(b+10));luit=b[13]>0;
  iopa=int(b[14]*(128/255.f)+.5f);
  cercleIris.regler(ix,iy,(r+2)*ech,64,(r+2)*ech+9);
  cercleLueur.regler(ix,iy,204*ech,4096,204*ech+9);cercleLueur.g.alpha=int16_t(-(b[13]*32768/255));
  b+=16;
  const Rvb claire=rvb(0xfff1e5),sombre=rvb(0x0e0808),voileC=rvb(0xfff4df);
  nbFentes=0;bool dessous=false;float faite=-1,P[64][2];
  for(int i=0;i<30;i++){
   const uint8_t *e=b+6*(chacune?i:0);
   const float echelle=e[5]/255.f,a=rot+TAU*i/30,s=sinf(a),c=cosf(a);
   if(echelle<.995f){  // la lumière d'une fente raccourcie, posée sur la fente entière éteinte
    if(!dessous){dessous=true;for(int k=0;k<64;k++)lut[30].poser(k,sombre);}
    fente(s,c,u,r,1,lut[30],true);
   }
   const int j=chacune?i:0;
   if(chacune||i==0){
    // Ses 64 couleurs sont sa teinte, du crème et un fond, en parts qui ne dépendent que de la distance.
    if(faite!=echelle){
     faite=echelle;
     const float q=(r+2)/(r*grandF(echelle,.05f)),k=4*q*q;
     for(int m=0;m<64;m++){const float *p=fenteP[int(petitF((m+.5f)*k,256))];P[m][0]=creme?p[0]:p[0]+p[1];P[m][1]=creme?p[1]:0;}
    }
    const float q=e[3]/255.f,v=e[4]/255.f,w=q*(1-v);
    const Rvb base=rvb(e);
    auto part=[&](const Rvb &c,float k){return Rvb{c.r*k*NIVEAU,c.v*k*NIVEAU_V,c.b*k*NIVEAU};};
    const Rvb A=part(base,w),B=part(claire,w),s=part(sombre,(1-v)*(1-q)),o=part(voileC,v);
    const Rvb D{s.r+o.r+.5f,s.v+o.v+.5f,s.b+o.b+.5f};
    Table<64> &l=lut[j];
    for(int m=0;m<64;m++){
     const float p=P[m][0],c2=P[m][1];
     l.poser(m,uint32_t(A.r*p+B.r*c2+D.r),uint32_t(A.v*p+B.v*c2+D.v),uint32_t(A.b*p+B.b*c2+D.b));
    }
   }
   fente(s,c,u,r,echelle,lut[j],echelle>=.995f);
  }
 }
 void fente(float s,float c,float u,float r,float e,const Table<64> &couleurs,bool contour){
  if(nbFentes>=60||e<.02f)return;
  Fente &f=fentes[nbFentes];
  f.couleurs=&couleurs;f.contour=contour;
  const float S=13.8988f,q=e*ech,l[4]={u*q,(r-.7f*S)*q,r*q,(r-.7f*S)*q},h[4]={0,.7f*S*q,0,-.7f*S*q};
  float x[4],y[4],haut=1e9f,bas=-1e9f;
  for(int i=0;i<4;i++){
   x[i]=ix+(l[i]*s+h[i]*c)*irisSx;y[i]=iy+(h[i]*s-l[i]*c)*irisSy;
   haut=petitF(haut,y[i]);bas=grandF(bas,y[i]);
  }
  // Les sommets tournent dans le sens antihoraire à l'écran : l'intérieur est à gauche de chaque bord.
  static constexpr uint8_t ordre[5][2]={{1,2},{2,3},{0,0},{0,1},{3,0}};
  const float ie=inverse(ech);
  for(int i=0;i<5;i++){
   float nx=s*ie,ny=-c*ie;const int a=ordre[i][0],z=ordre[i][1];
   if(a!=z){  // sinon la perpendiculaire à la pointe
    nx=y[z]-y[a];ny=x[a]-x[z];const float k=inverseRacine(nx*nx+ny*ny+1e-9f)*ie;nx*=k;ny*=k;
   }
   const int px=arrondi(nx*1024),py=arrondi(ny*1024),ligne=(py+4)>>3;
   f.py[i]=py;f.c[i]=arrondi(-px*(.5f*(x[a]+x[z])-.5f)-py*(.5f*(y[a]+y[z])-.5f))+512;  // juste au milieu du bord
   f.pas[i][0]=int16_t(px);f.pas[i][1]=int16_t(ligne);f.pas[i][2]=int16_t(px-3*ligne);
   f.marge[i]=191+grand(0,3*ligne)+grand(0,px*7>>3);f.inv[i]=px?inverse(float(px)):0;
  }
  // Couchée, sa pointe se lit d'une colonne à l'autre : deux lignes à la fois suffisent.
  f.fin0=int16_t(plancher(y[2]-9*ech)>>2);f.fin1=int16_t(fabsf(c)>.5f?plancher(y[2]+9*ech)>>2:f.fin0-1);
  // Son contour va à un pixel et demi, jusque dans un angle droit.
  const float m=3*ech+.5f;
  const int t0=grand(0,plancher(haut-m)>>2),t1=petit(RANGEES-1,plancher(bas+m)>>2);
  for(int t=t0;t<=t1;t++)fentesDe[t][nbFentes>>5]|=1u<<(nbFentes&31);
  nbFentes++;
 }
 // Une couche à l'opacité a sur une couleur prémultipliée (c, reste o).
 static void couche(Rvb &c,float &o,const Rvb &s,float a){
  c.r+=(s.r-c.r)*a;c.v+=(s.v-c.v)*a;c.b+=(s.b-c.b)*a;o*=1-a;
  // c porte la couleur déjà multipliée : ce qui précède vaut c*(1-a)+s*a.
 }
 static float couvre(float demi,float d){return sature(demi+.5f-fabsf(d));}
 void preparerLentille(const uint8_t *b){
  lx=ecranX(lire16(b)/32.f);ly=ecranY(lire16(b+2)/32.f);
  const float rot=lire16(b+4)*(TAU/65536),r=lireU16(b+6)/32.f;lr=r;
  const Rvb couleur=rvb(b+8),vif=rvb(b+11);
  const float k=b[14]/255.f,a1=b[15]/255.f,a2=b[16]/255.f;
  rMonture=(r+14)*ech;rHalo=3.45f*r*ech;rPlein=(r+12)*ech;chalo=teinte(couleur);
  cercleHalo.regler(lx,ly,rHalo,256,rHalo+9);cercleMonture.regler(lx,ly,rMonture,512,rMonture+9);
  for(int i=0;i<256;i++)halo.poser(i,i<255?int((1-(1-a1*halo1[i])*(1-a2*halo2[i]))*32767):0);  // rien au-delà
  // La monture, ce qui brille dessus, et le verre, dont le bord se fond dedans : pour
  // chaque distance ce qui reste du dessous, ce qu'il reçoit, et la part du verre.
  const float i1=1/(3.45f*r),i2=1/(1.63f*r);
  const Rvb cercle=mix(couleur,rvb(0xfff6ee),.2f);
  for(int i=0;i<512;i++){
   const float d2=(i+.5f)/512*(r+14)*(r+14);
   if(k>.998f&&d2<(r-3)*(r-3)){monture.poser(i,0,0,0);verrePart.poser(i,32767);continue;}  // du verre seul
   const float d=sqrtf(d2);
   Rvb c{0,0,0};float o=1;
   couche(c,o,rvb(0x050709),sature(r+13.5f-d));
   couche(c,o,rvb(0x535153),couvre(.6f,d-r-12));
   couche(c,o,rvb(0x1c252d),couvre(1.5f,d-r-7));
   // Les lueurs, sur ce que la monture couvre seulement : à côté d'elle, c'est déjà fait.
   const float h=1-(1-a1*pente(d*i1,.5f,.38f))*(1-a2*pente(d*i2,.5f,.38f)),p=h*(1-o);
   c={c.r*(1-h)+couleur.r*p,c.v*(1-h)+couleur.v*p,c.b*(1-h)+couleur.b*p};
   const float v=k*sature((r*r+r-d2)/(2*r)),z=.85f*k*couvre(1.1f,d-r+1);
   o*=(1-v)*(1-z);
   c={(c.r*(1-v))*(1-z)+cercle.r*z,(c.v*(1-v))*(1-z)+cercle.v*z,(c.b*(1-v))*(1-z)+cercle.b*z};
   monture.poser(i,c,o);verrePart.poser(i,int(v*(1-z)*32767));
  }
  // Le verre : la même chose tant que sa couleur ne change pas.
  const uint32_t cle=b[11]|(b[12]<<8)|(b[13]<<16);
  if(cle!=cleVerre){
   cleVerre=cle;
   for(int i=0;i<256;i++){const float *q=verreVif[i];verre.poser(i,{vif.r*q[0]+q[1],vif.v*q[0]+q[2],vif.b*q[0]+q[3]});}
  }
  const float s=sinf(rot)*ech,c=cosf(rot)*ech,dx=.02f*r,dy=-.13f*r,R=1.18f*1.15f*r*ech;
  cercleVerre.regler(lx+dx*c-dy*s,ly+dx*s+dy*c,R,256,R+9);
 }
 // Les reflets de la lentille : deux arcs sur la monture, un croissant, un point, un arc.
 void decorer(const uint8_t *b){
  const float x0=lire16(b)/32.f,y0=lire16(b+2)/32.f;
  const float rot=lire16(b+4)*(TAU/65536),s=sinf(rot),c=cosf(rot),r=lireU16(b+6)/32.f,e=r/40,k=b[14]/255.f,a1=b[15]/255.f,a2=b[16]/255.f;
  const Rvb couleur=rvb(b+8);
  auto point=[&](int16_t *d,int i,float x,float y){d[2*i]=int16_t(arrondi((x0+x*c-y*s)*16));d[2*i+1]=int16_t(arrondi((y0+x*s+y*c)*16));};
  auto arc=[&](int16_t *d,float R,int de,int n){for(int i=0;i<n;i++)point(d,i,R*arcs[de+i][0],R*arcs[de+i][1]);return n;};
  auto poser=[&](Type t,int16_t *d,int n,const Rvb &q,float a,float large){
   const int alpha=int(255*sature(a)+.5f);
   Forme f{};
   f.type=t;f.alpha=int16_t(alpha+(alpha>>7));f.couleur=teinte(q);f.n=int16_t(n);f.points=d;f.rx=large*ech;
   inscrire(f);
  };
  // Sous les lueurs dans le dessin d'origine : la même couleur, teintée par elles.
  const float voile=1-(1-a1*pente((r+7)/(3.45f*r),.5f,.38f))*(1-a2*pente((r+7)/(1.63f*r),.5f,.38f));
  poser(TRAIT,deco[0],arc(deco[0],r+7,0,10),mix(rvb(0xc6c9ca),couleur,voile),.7f,1.7f);
  poser(TRAIT,deco[1],arc(deco[1],r+7,10,7),mix(rvb(0x6f5b5f),couleur,voile),1,1.3f);
  int16_t *d=reflet;
  for(int i=0;i<15;i++)point(d,i,croissant[i][0]*e,croissant[i][1]*e);
  poser(POLY,d,15,rvb(0xfff6ec),.78f*k,0);
  const int a=int(255*k+.5f);
  Forme f{};
  f.type=DISQUE;f.alpha=int16_t(a+(a>>7));f.couleur=teinte(rvb(0xffffff));
  f.x=ecranX(x0+(-16*c+20*s)*e);f.y=ecranY(y0+(-16*s-20*c)*e);f.rx=3.2f*e*ech;
  inscrire(f);
  poser(TRAIT,deco[2],arc(deco[2],32*e,17,8),mix(couleur,rvb(0xffffdb),.55f),.64f*k,2.8f*e);
 }
 // Les volets, colonne par colonne : l'ordonnée de leur bord, et le cosinus de sa pente,
 // qui change une hauteur en distance. Calculés toutes les huit colonnes, tirés droit
 // entre deux, sauf autour de la pointe du milieu.
 // Chaque bord passe, à U du centre le long des volets, à la hauteur courbe(|U|) + pente U,
 // le tout tourné de rot.
 void preparerVolets(const uint8_t *b){  // ceux d'un clip
  cled=teinte(rvb(b+18));vopa=int(b[22]*(128/255.f)+.5f);ombrer(-1);
  courber(lire16(b)*(TAU/65536),0,b[21]/255.f,0,210,[&](int q,float *f){
   // Dans l'ordre : au bord (270), à 184, à 62, au centre.
   float v[4];
   for(int i=0;i<4;i++)v[i]=lire16(b+2+8*q+2*i)/16.f;
   for(int i=0;i<273;i++)f[i]=v[3]*poids[i][0]+v[2]*poids[i][1]+v[1]*poids[i][2]+v[0]*poids[i][3];
  });
 }
 // Ceux d'une scène dans une animation reçue. À la distance u du centre (en rayons) chaque bord
 // est à a + bu + cu² + d√(u² + 0,009).
 static void lireVolets(const uint8_t *b,Pose::Volets &v){
  v.rot=lire16(b)*(TAU/65536);
  for(int q=0;q<2;q++){
   float c[4];
   for(int i=0;i<4;i++)c[i]=lire16(b+2+8*q+2*i)/16.f;
   for(int i=0;i<274;i++){const float u=i*(1.f/regard::rayon),u2=u*u;v.courbe[q][i]=c[0]+c[1]*u+c[2]*u2+(c[3]!=0?c[3]*racine(u2+.009f):0);}
   v.rase[q]=b[30+q]/255.f;
  }
  v.pente=lire16(b+18)/8192.f;v.lueurX=lire16(b+20)/16.f;v.lueurR=grandF(1,lireU16(b+22)/16.f);
  v.raseX=lire16(b+24)/16.f;v.raseY=lire16(b+26)/16.f;v.lueur=b[28]/255.f;v.ombre=b[29]/255.f;
  auto couleur=[](const uint8_t *p){return uint32_t(p[0])<<16|p[1]<<8|p[2];};
  v.teinte=couleur(b+32);v.rasante=couleur(b+35);v.opacite=b[38]/255.f;
 }
 void preparerVolets(const Pose::Volets &v){
  cled=teinte(rvb(v.teinte));vopa=int(v.opacite*128+.5f);ombrer(v.ombre);
  courber(v.rot,v.pente,v.lueur,v.lueurX,v.lueurR,[&](int q,float *f){memcpy(f,v.courbe[q],273*sizeof *f);});
  rase=v.rase[0]>0||v.rase[1]>0;
  if(!rase)return;
  const float s=sinf(v.rot),c=cosf(v.rot);
  raseX=ecranX(C+v.raseX*c-v.raseY*s);raseY=ecranY(C+v.raseX*s+v.raseY*c);raseR=154*ech;crase=teinte(rvb(v.rasante));
  cercleRase.regler(raseX,raseY,raseR,4096,raseR+9);
  for(int q=0;q<2;q++)alphaRase[q]=int16_t(-int(32767*sature(v.rase[q])));
 }
 // L'ombre des volets sur ce qui est derrière eux, puis leur joint : de la plus large à la plus étroite.
 void ombrer(float k){
  const Couleur noir=teinte(Rvb{0,0,0}),joint=teinte(rvb(0x101215));
  if(k<0){nbOmbres=2;ombres[0]={592,471,noir};ombres[1]={320,1023,joint};return;}
  nbOmbres=3;ombres[0]={640,int16_t(307*k),noir};ombres[1]={480,int16_t(614*k),teinte(rvb(0x040408))};ombres[2]={320,982,joint};
 }
 template<class Courbe> void courber(float rot,float pente,float lueur,float lueurX,float lueurR,Courbe &&courbe){
  rot=petitF(grandF(rot,-VOLETS_MAX),VOLETS_MAX);
  const float s=sinf(rot),c=cosf(rot),ic=1/c;
  // Le centre de leur lumière tourne avec eux, au 1/8 de pixel.
  const int px=arrondi((ox+(-79*c+155*s)*ech)*8),py=arrondi((oy+(-79*s-155*c)*ech)*8);
  cerclePorcelaine.regler(px/8.f,py/8.f,389.3f*ech,592,387*ech+9);
  decor=3+uint32_t((px+8192)*32768+py+8192);  // jamais 0, et moins de 0x20000000
  eclaire=lueur>0;
  float minCos=1;
  const int P0=colG,P1=colD;  // un nœud toutes les huit colonnes, de la première du disque à la fin de la dernière
  for(int q=0;q<2;q++){
   float f[274];courbe(q,f);f[273]=f[272];
   auto hauteur=[&](float x){const float a=petitF(fabsf(x),271.9f);const int i=int(a);return f[i]+(f[i+1]-f[i])*(a-i)+pente*x;};
   // L'ordonnée où le bord incliné passe à l'abscisse X (repère du dessin, centré).
   auto bordEn=[&](float X,float Y,int tours){while(tours--)Y=(hauteur(X*c+Y*s)+X*s)*ic;return Y;};
   const float ie=1/ech;
   float X[COLONNES+1],Y[COLONNES+1],U[COLONNES+1],K[COLONNES+1];
   for(int k=P0;k<=P1;k++){
    X[k]=(8*k+.5f-ox)*ie;
    Y[k]=k==P0?bordEn(X[k],hauteur(X[k]*c),8):bordEn(X[k],k==P0+1?Y[k-1]:2*Y[k-1]-Y[k-2],3);
    U[k]=X[k]*c+Y[k]*s;  // l'avance le long du volet : la pointe est à 0
   }
   int pointe=-1;
   for(int k=P0;k<P1;k++)if((U[k]<0)!=(U[k+1]<0)){pointe=k;break;}
   for(int k=P0;k<=P1;k++){
    const int a=k==P0||k==pointe+1?k:k-1,z=k==P1||k==pointe?k:k+1;
    const float p=a<z?(Y[z]-Y[a])/(X[z]-X[a]):0;
    K[k]=1/sqrtf(1+p*p);minCos=petitF(minCos,K[k]);
   }
   const float co=q?-256*ie:256*ie;
   int16_t *mn=q?b0:h0,*mx=q?b1:h1;
   for(int k=0;k<COLONNES/2;k++){mn[k]=32767;mx[k]=-32768;}
   for(int k=P0;k<P1;k++){
    int16_t *o=bords[q]+8*k,*w=cosinus[q]+8*k;
    float y=Y[k],g=K[k]*co;const float dy=(Y[k+1]-y)/8,dg=(K[k+1]*co-g)/8;
    for(int i=0;i<8;i++,y+=dy,g+=dg){
     float Yi=y,Gi=g;
     if(k==pointe){const float x=X[k]+i*ie;Yi=bordEn(x,y,4);Gi=(x*c+Yi*s<0?K[k]:K[k+1])*co;}
     o[i]=int16_t(arrondi(32*(oy+petitF(grandF(Yi,-500),500)*ech)));w[i]=int16_t(Gi);
     if(o[i]<mn[k>>1])mn[k>>1]=o[i];
     if(o[i]>mx[k>>1])mx[k>>1]=o[i];
    }
    if(eclaire){
     int16_t *l=lumiere[q]+8*k;
     float a=255*lueur*sature(1-fabsf(U[k]-lueurX)/lueurR);const float da=(255*lueur*sature(1-fabsf(U[k+1]-lueurX)/lueurR)-a)/8;
     for(int i=0;i<8;i++,a+=da)l[i]=int16_t(a);
    }
   }
  }
  minCos=grandF(minCos,.3f);
  const int filets=int(32*(eclaire?4:2.5f)*ech/minCos)+2,portee=int(ombres[0].base*ech/minCos)+1;
  auto borne=[](int v){return int16_t(v<-32000?-32000:v>32000?32000:v);};
  for(int k=0;k<COLONNES/2;k++){h0[k]=borne(h0[k]-filets);h1[k]=borne(h1[k]+portee);b0[k]=borne(b0[k]-portee);b1[k]=borne(b1[k]+filets);}
 }
 // La double colonne k dans la rangée dont y32 (1/32) est la première ligne : un bord, tout
 // volet, ou tout ouvert. Fermés de travers, les volets se croisent : chacun montre encore
 // son bord sur l'autre.
 enum Nature {BORDURE,VOLET,OUVERT};
 OEIL_DEV int nature(int k,int y32)const{
  const int z=y32+32*(RANGS-1);
  if((z>=h0[k]&&y32<=h1[k])||(z>=b0[k]&&y32<=b1[k]))return BORDURE;
  return z<h0[k]||y32>b1[k]?VOLET:OUVERT;
 }
 // Les colonnes de pixels où les lignes [y, y+n) ne sont pas toutes du volet nu.
 Vue ouverture(int y,int n)const{
  Vue v{0,W,0,decor};
  const int t1=(y+n-1)>>2;
  for(int k=colG>>1;k<=(colD-1)>>1;k++)for(int t=y>>2;t<=t1;t++)
   if(nature(k,t*32*RANGS+16)!=VOLET){v.g=petit(v.g,k*16);v.d=k*16+16;break;}
  return v;
 }
 // La boîte d'une forme sur l'écran.
 void encadrer(Forme &f){
  float x0,x1,y0,y1;
  if(f.type<=ANNEAU){
   const float m=f.type==ANNEAU?f.rx+f.ry*.5f+1:f.rx+(f.type==DISQUE),n=f.type==LUEUR?f.ry:m;
   x0=f.x-m;x1=f.x+m;y0=f.y-n;y1=f.y+n;
  }else{
   int a=32767,b=-32768,c=32767,d=-32768;
   for(int i=0;i<f.n;i++){const int x=f.points[2*i],y=f.points[2*i+1];a=petit(a,x);b=grand(b,x);c=petit(c,y);d=grand(d,y);}
   const float m=f.type==TRAIT?f.rx/2+1:0;
   x0=ecranX(a/16.f)-m;x1=ecranX(b/16.f)+m;y0=ecranY(c/16.f)-m;y1=ecranY(d/16.f)+m;
  }
  auto dans=[](int v){return int16_t(v<0?0:v>W?W:v);};
  f.g=dans(plancher(x0));f.d=dans(plafond(x1));f.h=dans(plancher(y0));f.b=dans(plafond(y1));
 }
 // Range une forme parmi celles de l'image et de chaque rangée qu'elle traverse.
 void inscrire(Forme &f){
  if(nb>=NB_FORMES||f.alpha<=0||f.n>NB_POINTS)return;
  encadrer(f);
  if(f.g>=f.d||f.h>=f.b)return;
  for(int t=f.h>>2;t<=(f.b-1)>>2;t++)formesDe[t][nb>>5]|=1u<<(nb&31);
  f.paquet=-1;
  if(f.type>=TRAIT&&f.n>12&&nbPaquets+(f.n>>3)<NB_PAQUETS){  // longue : où passent ses arêtes, huit par huit
   f.paquet=int16_t(nbPaquets);
   const float m=f.type==TRAIT?grandF(f.rx*.5f,.5f)+1:0;
   for(int j=0;j<f.n;j+=8){
    // Un trait va d'un point au suivant, un polygone arrive à chaque point du précédent.
    const int z=f.type==TRAIT?petit(j+8,f.n-1):petit(j+7,f.n-1);
    int a=f.points[2*(f.type==TRAIT?j:j?j-1:f.n-1)+1],b=a;
    for(int i=j;i<=z;i++){const int y=f.points[2*i+1];a=petit(a,y);b=grand(b,y);}
    uint8_t *p=paquets[nbPaquets++];
    p[0]=uint8_t(grand(0,plancher(ecranY(a/16.f)-m))>>2);p[1]=uint8_t(petit(W-1,grand(0,plancher(ecranY(b/16.f)+m)))>>2);
   }
  }
  formes[nb++]=f;
 }
 const uint8_t *lireFormes(const uint8_t *b,int n){
  while(n--){
   Forme f{};
   f.type=b[0]&15;f.ajout=b[0]&16;f.profil=(b[0]>>5)&1;f.alpha=int16_t(b[1]+(b[1]>>7));
   if(f.type==DEGRADE){f.rampe=&rampes[petit(lireU16(b+2),NB_RAMPES-1)];f.axe=reinterpret_cast<const int16_t*>(b+4);b+=12;}
   else{f.couleur=teinte(lireU16(b+2));b+=4;}
   if(f.type<=ANNEAU){
    f.x=ecranX(lire16(b)/16.f);f.y=ecranY(lire16(b+2)/16.f);f.rx=lireU16(b+4)/16.f*ech;b+=6;
    if(f.type!=DISQUE){f.ry=lireU16(b)/16.f*ech;b+=2;}
    if(f.type==LUEUR){
     // A dx² + 2B dx dy + D dy² vaut 1 au bord de l'ellipse.
     const float a=inverse(grandF(f.rx*f.rx,1e-3f)),c=inverse(grandF(f.ry*f.ry,1e-3f));
     float A=a,B=0,D=c;
     if(const int r=lire16(b)){  // inclinée : les deux axes tournés ensemble
      const float si=sinf(r*(TAU/65536)),co=cosf(r*(TAU/65536)),rx=f.rx,ry=f.ry;
      A=co*co*a+si*si*c;B=co*si*(a-c);D=si*si*a+co*co*c;
      f.rx=racine(rx*rx*co*co+ry*ry*si*si+1e-6f);f.ry=racine(rx*rx*si*si+ry*ry*co*co+1e-6f);  // la demi-boîte
     }
     f.R2=inverse(A);f.inc=B*f.R2;f.reste=(D-B*f.inc)*f.R2;
     b+=2;
    }
   }else{
    if(f.type==TRAIT){f.rx=lireU16(b)/16.f*ech;b+=2;}
    f.n=lire16(b);f.points=reinterpret_cast<const int16_t*>(b+2);b+=2+4*f.n;
   }
   inscrire(f);
  }
  return b;
 }
 void preparerEclats(const uint8_t *b){
  nbEclats=int(lire32(b));eclats=b+4;
  if(!rangement.ranger(nbEclats,[this](int i,int &h,int &bas){
   const uint32_t xy=lire32(eclats+8*i),f=lire32(eclats+8*i+4);
   const int y=((xy>>12)&4095)*2,a=f&255,lg=(((f>>8)&255)*8+1)/3,r=(((f>>24)&63)*8+1)/3;
   const int ty=y+((sinus[(a+64)&255]*lg)>>8),m=2*r+8;
   h=int(ecranY(petit(y-m,ty)/16.f));bas=int(ecranY(grand(y+m,ty)/16.f));
  }))nbEclats=0;
 }

 // Ce que montrent les lignes [y, y+n) (regard::Vue) : hors de ces colonnes, le
 // volet nu, qui ne bouge pas.
 Vue vue(int y,int n)const{
  Vue v;
  if(volets&&vopa==128){
   v=ouverture(y,n);
   for(int i=finLentille;i<nb;i++){  // celles d'après les volets et les éclats
    const Forme &f=formes[i];
    if(f.h<y+n&&f.b>y){v.g=petit(v.g,f.g);v.d=grand(v.d,f.d);}
   }
   if(rase){
    const float h=y>raseY?y-raseY:y+n<raseY?raseY-y-n:0,e=raseR*raseR-h*h;
    if(e>0){const float r=racine(e)+1;v.g=petit(v.g,grand(0,int(raseX-r)));v.d=grand(v.d,petit(W,int(raseX+r)+1));}
   }
   if(nbEclats){v.g=0;v.d=W;}
   if(v.g>v.d){v.marque=decor;return v;}
  }
  v.marque=marque;
  return v;
 }

 // ================================================================ le dessin
 // La rangée où tombe la ligne y, et ses colonnes dans la fenêtre [x0, x1).
 OEIL_DEV Rangee placer(int y,int x0,int x1,Brouillon &br)const{
  const int t=y>>2,a=grand(rangG[t],x0>>3),b=petit(rangD[t],(x1+7)>>3);
  return a<b?Rangee{br.pix,t*RANGS,a,b,a,b}:Rangee{br.pix,t*RANGS,0,0,0,0};
 }
 // Les lignes [y0, y0+n) d'une rangée finie, en RGB565.
 OEIL_DEV void rendre(uint16_t *buf,const Rangee &c,int y0,int n,int x0,int x1,Brouillon &br)const{
  for(int r=0;r<n;r++){
   const int y=y0+r,g=grand(gauche[y],x0),d=petit(droite[y],x1);
   if(g>=d)continue;
   const int a=g>>3;
   N::emballer(br.rendu,c.p[a]+(y&3),((d+7)>>3)-a,trames[y&3]);
   memcpy(buf+r*(x1-x0)+g-x0,br.rendu+g-8*a,(d-g)*2);
  }
 }
 // Les formes [i0, i1) qui passent dans la rangée, dans l'ordre.
 OEIL_DEV void superposer(int i0,int i1,const Rangee &c,Brouillon &br)const{
  if(i0>=i1)return;
  const uint32_t *qui=formesDe[c.y>>2];
  for(int m=i0>>5;m<=(i1-1)>>5;m++){
   uint32_t q=qui[m];
   if(m==i0>>5)q&=~0u<<(i0&31);
   if(m==(i1-1)>>5)q&=~0u>>(31-((i1-1)&31));
   for(;q;q&=q-1)forme(formes[32*m+__builtin_ctz(q)],c,br);
  }
 }
 // n pavés couverts chacun selon o, sur 2^sar (7 à 10), à l'opacité alpha (sur 256).
 OEIL_DEV void couvrir(const Forme &f,int alpha,Pave *p,int n,int16_t *o,int sar)const{
  if(alpha<256){alignas(16) int16_t a[8];for(auto &v:a)v=int16_t(alpha);N::produit(o,n,a,0,sar-7);sar=15;}
  if(f.ajout)N::ajouter(p,n,f.couleur.c,o,16,sar);else N::meler(p,n,f.couleur.c,o,16,sar);
 }
 // n pavés couverts en entier.
 OEIL_DEV void emplir(const Forme &f,Pave *p,int n)const{
  if(f.alpha==256&&!f.ajout){N::remplir(p,n,f.couleur.c);return;}
  alignas(16) int16_t o[8];for(auto &v:o)v=int16_t(f.alpha<256?f.alpha*128:32767);
  if(f.ajout)N::ajouter(p,n,f.couleur.c,o,0,15);else N::meler(p,n,f.couleur.c,o,0,15);
 }
 // Des colonnes de br.o à zéro, la première fois qu'une arête ou un segment y touche.
 OEIL_DEV static void toucher(Brouillon &br,int a,int b){
  static constexpr int16_t rien[RANGS]={0,0,0,0};
  while(a<b){
   if(br.touche[a]){++a;continue;}
   const int k=a;
   while(a<b&&!br.touche[a])br.touche[a++]=1;
   N::unies(br.o[k],a-k,rien);
  }
 }
 // Un morceau d'arête de x0 à x1 dans la ligne r de la rangée, sur une hauteur d (signée, sur 4096).
 static OEIL_DEV void deposer(Brouillon &br,int r,int &mn,int &mx,float x0,float x1,float d){
  if(x0>x1){const float z=x0;x0=x1;x1=z;}
  const int i=int(x0),j=plafond(x1),a=i>>3,b=(grand(j,i+1)>>3)+1;
  toucher(br,a,b);
  if(a<mn)mn=a;
  if(b>mx)mx=b;
  int16_t *ligne=br.o[0]+8*r;
  auto o=[ligne](int x)VECTO_ICI->int16_t&{return ligne[(x&~7)*RANGS+(x&7)];};
  const int tout=arrondi(d);  // ce qui reste va au dernier : la somme tombe juste
  if(j<=i+1){const int q=arrondi(d*(.5f*(x0+x1)-i));o(i)=int16_t(o(i)+tout-q);o(i+1)=int16_t(o(i+1)+q);return;}
  const float s=inverse(x1-x0),f0=x0-i,a0=.5f*s*(1-f0)*(1-f0),f1=x1-j+1,am=.5f*s*f1*f1;
  const int p=arrondi(d*a0),z=arrondi(d*am);
  o(i)=int16_t(o(i)+p);o(j)=int16_t(o(j)+z);
  int reste=tout-p-z;
  if(j>i+2){
   const int q=arrondi(d*(s*(1.5f-f0)-a0)),m=arrondi(d*s);
   o(i+1)=int16_t(o(i+1)+q);reste-=q;
   for(int x=i+2;x<j-1;x++){o(x)=int16_t(o(x)+m);reste-=m;}
  }
  o(j-1)=int16_t(o(j-1)+reste);
 }
 // ---- plus bas
 void lignes(uint16_t *buf,const uint16_t *base,int y0,int n,int x0,int x1)const;
 void tranche(uint16_t *buf,const uint16_t *base,int y0,int n,int x0,int x1,int t)const;
 void border(uint16_t *p,const uint16_t *base,int y,int x0,int x1)const;
 void rangee(uint16_t *buf,const uint16_t *base,int y0,int n,int x0,int x1,Brouillon &br,bool tout)const;
 void recouvrir(uint16_t *buf,int y0,int n,int x0,int x1,Brouillon &br)const;
 void fonds(const Rangee &c,Brouillon &br)const;
 void fentesSur(const Rangee &c,Brouillon &br)const;
 void lentille(const Rangee &c,Brouillon &br)const;
 void volet(const Rangee &c,Brouillon &br)const;
 void raser(const Rangee &c,int a,int n,Pave *p,Brouillon &br)const;
 void bordure(const Rangee &c,int a,int n,const Champ &g,Brouillon &br)const;
 void forme(const Forme &f,const Rangee &c,Brouillon &br)const;
 void lueur(const Forme &f,const Rangee &c,Brouillon &br)const;
 void rond(const Forme &f,const Rangee &c,Brouillon &br)const;
 void traits(const Forme &f,const Rangee &c,Brouillon &br)const;
 void polygone(const Forme &f,const Rangee &c,Brouillon &br)const;
 void eclat(const compo::Cible &c,int i,int r0,int r1)const;
};
static_assert(sizeof(Brouillon::o)>=MORCEAU*RANGS*sizeof(Pave)&&sizeof(Brouillon::v)>=MORCEAU*RANGS*sizeof(Pave),"o et v servent aussi de pavés");

// ================================================================ le dessin
VECTO_RAM void Moteur::lignes(uint16_t *buf,const uint16_t *base,int y0,int n,int x0,int x1)const{
 for(int t=compo::tranche(y0);compo::debutTranche(t)<y0+n;t++){
  const int r0=grand(y0,compo::debutTranche(t)),r1=petit(y0+n,compo::debutTranche(t+1));
  tranche(buf+(r0-y0)*(x1-x0),base,r0,r1-r0,x0,x1,t);
 }
}
// Seize lignes au plus : par rangées, puis les éclats, et ce qui les recouvre.
VECTO_RAM void Moteur::tranche(uint16_t *buf,const uint16_t *base,int y0,int n,int x0,int x1,int t)const{
 const int large=x1-x0;
 Brouillon &br=brouillons[VECTO_COEUR()];
 const int eclatsIci=nbEclats?rangement.debut[t+1]-rangement.debut[t]:0;
 for(int y=y0;y<y0+n;){
  const int suite=petit(y0+n,(y&~(RANGS-1))+RANGS);
  rangee(buf+(y-y0)*large,base,y,suite-y,x0,x1,br,!eclatsIci);
  y=suite;
 }
 if(eclatsIci){
  VECTO_CHRONO
  const compo::Cible c{buf,y0,n,x0,x1};
  for(int k=rangement.debut[t];k<rangement.debut[t+1];k++)eclat(c,rangement.liste[k],y0,y0+n);
  if(finVolets<nb)for(int y=y0;y<y0+n;){
   const int suite=petit(y0+n,(y&~(RANGS-1))+RANGS);
   recouvrir(buf+(y-y0)*large,y,suite-y,x0,x1,br);
   y=suite;
  }
  VECTO_ETAPE(ECLATS_)
 }
 VECTO_CHRONO
 for(int r=0;r<n;r++)border(buf+r*large-x0,base,y0+r,x0,x1);
 VECTO_ETAPE(BORD_)
}
// Le bord du disque, fondu dans l'anneau selon la part du pixel couverte.
VECTO_RAM void Moteur::border(uint16_t *p,const uint16_t *base,int y,int x0,int x1)const{
 const uint16_t *fond=base+y*W;const float dy=y+.5f-oy,R=regard::rayon*ech,k=.5f*inverse(R),q=.5f+(dy*dy-R*R)*k;
 auto fondre=[&](int a,int b)VECTO_ICI{
  a=grand(a,x0);b=petit(b,x1);
  for(int x=a;x<b;x++){const float dx=x+.5f-ox;p[x]=compo::melanger(p[x],fond[x],unsigned(32*sature(q+dx*dx*k)+.5f));}
 };
 fondre(gauche[y],pleinG[y]);fondre(pleinD[y],droite[y]);
}
// Quatre lignes au plus, d'une même rangée : couche après couche.
VECTO_RAM void Moteur::rangee(uint16_t *buf,const uint16_t *base,int y0,int n,int x0,int x1,Brouillon &br,bool tout)const{
 VECTO_CHRONO
 for(int r=0;r<n;r++){  // hors du disque, l'anneau
  const int y=y0+r,g=petit(grand(gauche[y],x0),x1),d=grand(petit(droite[y],x1),g);
  uint16_t *p=buf+r*(x1-x0)-x0;const uint16_t *q=base+y*W;
  if(g>x0)memcpy(p+x0,q+x0,(g-x0)*2);
  if(x1>d)memcpy(p+d,q+d,(x1-d)*2);
 }
 Rangee c=placer(y0,x0,x1,br);
 if(c.a>=c.b)return;
 if(volets&&vopa==128){  // l'ouverture : de la première à la dernière double colonne qui n'est pas tout volet
  int k=c.a>>1,z=(c.b-1)>>1;const int y32=c.y*32+16;
  while(k<=z&&nature(k,y32)==VOLET)++k;
  while(z>=k&&nature(z,y32)==VOLET)--z;
  c.a=grand(c.a,2*k);c.b=petit(c.b,2*z+2);
 }
 VECTO_ETAPE(CADRE)
 if(c.a<c.b){
  fonds(c,br);
  VECTO_ETAPE(FOND_)
  if(iris)fentesSur(c,br);
  VECTO_ETAPE(FENTES)
  superposer(0,finIris,c,br);
  VECTO_ETAPE(IRIS_)
  if(lentilleLa)lentille(c,br);
  VECTO_ETAPE(LENTILLE)
  superposer(finIris,finLentille,c,br);
  VECTO_ETAPE(LENTILLE_)
 }
 c.a=c.pa;c.b=c.pb;
 if(volets)volet(c,br);
 VECTO_ETAPE(VOLETS_)
 superposer(finLentille,tout?nb:finVolets,c,br);
 VECTO_ETAPE(DESSUS)
 rendre(buf,c,y0,n,x0,x1,br);
 VECTO_ETAPE(RENDU)
}
// Les formes posées sur les éclats, déjà dessinés en RGB565.
VECTO_RAM void Moteur::recouvrir(uint16_t *buf,int y0,int n,int x0,int x1,Brouillon &br)const{
 const Rangee c=placer(y0,x0,x1,br);
 if(c.a>=c.b)return;
 for(int r=0;r<n;r++){
  const int y=y0+r,g=grand(gauche[y],x0),d=petit(droite[y],x1);
  if(g>=d)continue;
  const int a=g>>3;
  memcpy(br.rendu+g-8*a,buf+r*(x1-x0)+g-x0,(d-g)*2);
  N::deballer(c.p[a]+(y&3),br.rendu,((d+7)>>3)-a);
 }
 superposer(finVolets,nb,c,br);
 rendre(buf,c,y0,n,x0,x1,br);
}
// Le fond change à peine d'un pixel à l'autre : une couleur par colonne. La lueur de
// l'iris est plus vive : une valeur pour deux lignes.
VECTO_RAM void Moteur::fonds(const Rangee &c,Brouillon &br)const{
 Champ g=cercleFond.g;g.q0[0]=cercleFond.carre(c.y+RANGS/2);cercleFond.colonne(g,c.a);
 N::aplats(c.p[c.a],c.b-c.a,&g,fond.finRv(),fond.finB());
 if(!iris||!luit)return;
 const float R=204*ech,h=Ecart(c,iy).pres,e=R*R-h*h;
 if(e<=0)return;
 const float demi=racine(e);
 const int a=grand(c.a,plancher(ix-demi)>>3),b=petit(c.b,(plancher(ix+demi)>>3)+1);
 if(a>=b)return;
 g=cercleLueur.g;cercleLueur.paires(g,c.y);cercleLueur.colonne(g,a);
 N::lueurPaires(br.o[a],b-a,&g,profils[0].fin());
 N::meler(c.p[a],RANGS*(b-a),lueurIris.c,br.o[a],16,15);
}
VECTO_RAM void Moteur::fentesSur(const Rangee &c,Brouillon &br)const{
 const uint32_t *qui=fentesDe[c.y>>2];
 if(!(qui[0]|qui[1]))return;
 Champ fin=cercleIris.g,doux=cercleIris.g;  // leurs couleurs, à chaque ligne ou toutes les deux lignes
 cercleIris.lignes(fin,c.y);cercleIris.paires(doux,c.y);
 const int sar=iopa<128?14:7,t=c.y>>2;
 int16_t *contour=br.v[0][0],*dedans=br.v[1][0];
 for(int m=0;m<2;m++)for(uint32_t q=qui[m];q;q&=q-1){
  const Fente &f=fentes[32*m+__builtin_ctz(q)];
  // Les colonnes que touche son contour : du côté intérieur de ses cinq bords, à deux pixels près.
  int e[5];float x0=c.a,x1=c.b-1;bool dehors=false;
  for(int k=0;k<5;k++){
   e[k]=(f.py[k]*c.y+f.c[k])>>3;
   const int m=e[k]+f.marge[k];const float x=-float(m)*f.inv[k];
   if(f.inv[k]>0)x0=grandF(x0,x);
   else if(f.inv[k]<0)x1=petitF(x1,x);
   else if(m<0)dehors=true;
  }
  if(dehors||x0>x1)continue;
  for(int a=plafond(x0),b=int(x1)+1;a<b;a+=MORCEAU){
   const int n=petit(MORCEAU,b-a);
   int16_t e0[5];for(int k=0;k<5;k++)e0[k]=borner(e[k]+a*f.pas[k][0]);
   N::losange(contour,dedans,n,e0,f.pas,&br.losange);
   if(iopa<128){
    alignas(16) int16_t o[8];for(auto &v:o)v=int16_t(iopa);
    N::produit(contour,RANGS*n,o,0,0);N::produit(dedans,RANGS*n,o,0,0);
   }
   if(f.contour)N::meler(c.p[a],RANGS*n,couleurContour.c,contour,16,sar);
   if(t>=f.fin0&&t<=f.fin1){cercleIris.colonne(fin,a);N::radial(br.src[0],n,&fin,f.couleurs->finRv(),f.couleurs->finB());}
   else{cercleIris.colonne(doux,a);N::radialPaires(br.src[0],n,&doux,f.couleurs->finRv(),f.couleurs->finB());}
   N::melerSource(c.p[a],RANGS*n,br.src[0],dedans,16,sar);
  }
 }
}
VECTO_RAM void Moteur::lentille(const Rangee &c,Brouillon &br)const{
 const Ecart e(c,ly);const float p2=e.pres*e.pres,h2=rHalo*rHalo-p2,m2=rMonture*rMonture-p2,R=(lr+1)*ech,v2=R*R-p2;
 if(h2<=0)return;
 Champ g=cercleHalo.g;cercleHalo.lignes(g,c.y);
 auto lueurs=[&](int a,int b)VECTO_ICI{
  a=grand(a,c.a);b=petit(b,c.b);
  if(a>=b)return;
  cercleHalo.colonne(g,a);
  N::opacites(br.o[a],b-a,&g,halo.fin());N::meler(c.p[a],RANGS*(b-a),chalo.c,br.o[a],16,15);
 };
 const float d=racine(h2),q2=rPlein*rPlein-e.loin*e.loin;
 const int a=plancher(lx-d)>>3,b=(plancher(lx+d)>>3)+1;
 if(q2>0){  // rien derrière la monture
  const float p=racine(q2);const int z=(plancher(lx-p)>>3)+1;
  lueurs(a,petit(z,b));lueurs(grand(z,plancher(lx+p)>>3),b);
 }else lueurs(a,b);
 if(m2<=0)return;
 const float dm=racine(m2);
 g=cercleMonture.g;cercleMonture.lignes(g,c.y);
 for(int i=grand(c.a,plancher(lx-dm)>>3),z=petit(c.b,(plancher(lx+dm)>>3)+1);i<z;i+=MORCEAU){
  const int n=petit(MORCEAU,z-i);
  cercleMonture.colonne(g,i);
  N::radialReste(br.src[0],n,&g,monture.finRv(),monture.finB(),br.o[i]);N::poser(c.p[i],RANGS*n,br.src[0],br.o[i]);
 }
 if(v2<=0)return;
 const float dv=racine(v2);
 Champ v=cercleVerre.g;cercleVerre.lignes(v,c.y);
 for(int i=grand(c.a,plancher(lx-dv)>>3),z=petit(c.b,(plancher(lx+dv)>>3)+1);i<z;i+=MORCEAU){
  const int n=petit(MORCEAU,z-i);
  cercleMonture.colonne(g,i);N::opacites(br.o[i],n,&g,verrePart.fin());
  cercleVerre.colonne(v,i);N::radial(br.src[0],n,&v,verre.finRv(),verre.finB());
  N::ajouterSource(c.p[i],RANGS*n,br.src[0],br.o[i],16,15);
 }
}
// Les volets, par suites de doubles colonnes de même nature.
VECTO_RAM void Moteur::volet(const Rangee &c,Brouillon &br)const{
 const int y32=c.y*32+16,fin=(c.b-1)>>1;
 Champ g=cerclePorcelaine.g;cerclePorcelaine.paires(g,c.y);
 for(int k=c.a>>1;k<=fin;){
  const int genre=nature(k,y32);int z=k+1;
  while(z<=fin&&nature(z,y32)==genre)++z;
  if(genre!=OUVERT)for(int a=grand(2*k,c.a),b=petit(2*z,c.b);a<b;a+=MORCEAU){
   const int n=petit(MORCEAU,b-a);Pave *p=c.p[a],*avant=reinterpret_cast<Pave*>(br.o);
   if(vopa<128)memcpy(avant,p,n*sizeof c.p[0]);  // à demi transparents : ce qu'ils couvrent, gardé pour le mélange
   cerclePorcelaine.colonne(g,a);
   if(genre==VOLET){N::radialPaires(p,n,&g,porcelaine.finRv(),porcelaine.finB());if(rase)raser(c,a,n,p,br);}
   else bordure(c,a,n,g,br);
   if(vopa<128){alignas(16) int16_t o[8];for(auto &v:o)v=int16_t(128-vopa);N::melerSource(p,RANGS*n,avant,o,0,7);}
  }
  k=z;
 }
}
// La lumière rouge qui rase les volets, sur les colonnes [a, a+n) dans p. Chaque colonne est à
// celui du haut ou à celui du bas, le plus proche : elle est plus ou moins forte sur chacun.
VECTO_RAM void Moteur::raser(const Rangee &c,int a,int n,Pave *p,Brouillon &br)const{
 const float h=Ecart(c,raseY).pres,e=raseR*raseR-h*h;
 if(e<=0)return;
 const float demi=racine(e);
 const int z=petit(a+n,(plancher(raseX+demi)>>3)+1),milieu=2*32*(c.y+RANGS/2);
 auto duBas=[&](int k)VECTO_ICI{return milieu>bords[0][8*k+4]+bords[1][8*k+4];};
 Champ g=cercleRase.g;cercleRase.paires(g,c.y);
 for(int i=grand(a,plancher(raseX-demi)>>3);i<z;){
  const bool bas=duBas(i);int k=i+1;
  while(k<z&&duBas(k)==bas)++k;
  g.alpha=alphaRase[bas];cercleRase.colonne(g,i);
  int16_t *o=br.v[2][i-a];  // br.o garde peut-être ce que couvrent des volets transparents
  N::lueurPaires(o,k-i,&g,profils[0].fin());
  N::meler(p+RANGS*(i-a),RANGS*(k-i),crase.c,o,16,15);
  i=k;
 }
}
// Autour des bords : devant l'ouverture, chaque volet jette une ombre puis son joint ;
// sur lui court un filet clair, sombre au milieu pour celui du haut, puis les lueurs.
VECTO_RAM void Moteur::bordure(const Rangee &c,int a,int n,const Champ &g,Brouillon &br)const{
 const int y32=c.y*32+16,z32=y32+32*(RANGS-1);
 Pave *p=c.p[a];
 int16_t *v[2]={br.v[0][0],br.v[1][0]},*o=br.v[2][0];
 // Les colonnes où chaque volet compte encore, un bit chacune : loin d'un bord, une colonne
 // n'a rien à en recevoir. Décidé pour chacune, pour ne pas dépendre de la fenêtre.
 uint32_t pres[2]={0,0};
 for(int q=0;q<2;q++){
  N::distance(v[q],n,bords[q]+8*a,cosinus[q]+8*a,y32);
  const int16_t *mn=q?b0:h0,*mx=q?b1:h1;
  for(int i=0;i<n;i++)if(z32>=mn[(a+i)>>1]&&y32<=mx[(a+i)>>1])pres[q]|=1u<<i;
 }
 // poser(i, m) : chaque suite de m de ces colonnes, à partir de la i-ème.
 auto suites=[&](int q,auto &&poser)VECTO_ICI{
  for(uint32_t r=pres[q];r;){const int i=__builtin_ctz(r),m=__builtin_ctz(~(r>>i));poser(i,m);r&=~0u<<(i+m);}
 };
 auto bande=[&](int q,int base,int force,const int16_t *couleur){
  suites(q,[&](int i,int m)VECTO_ICI{
   N::seuil(o,RANGS*m,v[q]+RANGS*8*i,base,force);N::meler(p+RANGS*i,RANGS*m,couleur,o,16,15);
  });
 };
 for(int q=0;q<2;q++)for(int i=0;i<nbOmbres;i++)bande(q,ombres[i].base,ombres[i].force,ombres[i].c.c);
 N::radialPaires(br.src[0],n,&g,porcelaine.finRv(),porcelaine.finB());
 if(rase)raser(c,a,n,br.src[0],br);
 N::masque(o,RANGS*n,v[0],v[1]);N::melerSource(p,RANGS*n,br.src[0],o,16,15);
 bande(0,80,1023,couleurFilet[0].c);bande(1,80,1023,couleurFilet[1].c);bande(0,38,1023,couleurSombre.c);
 if(eclaire)for(int q=0;q<2;q++)suites(q,[&](int i,int m)VECTO_ICI{
  N::seuil(o,RANGS*m,v[q]+RANGS*8*i,128,1);N::produitColonnes(o,m,lumiere[q]+8*(a+i),0);
  N::meler(p+RANGS*i,RANGS*m,cled.c,o,16,13);
 });
}

// ---------------------------------------------------------------- les formes, rangée par rangée
VECTO_RAM void Moteur::forme(const Forme &f,const Rangee &c,Brouillon &br)const{
 switch(f.type){
 case LUEUR:lueur(f,c,br);return;
 case DISQUE:case ANNEAU:rond(f,c,br);return;
 case TRAIT:traits(f,c,br);return;
 default:polygone(f,c,br);
 }
}
VECTO_RAM void Moteur::lueur(const Forme &f,const Rangee &c,Brouillon &br)const{
 // Sur une ligne, une ellipse même inclinée est un cercle décalé (Forme::R2).
 const float h=Ecart(c,f.y).pres,e=f.R2-f.reste*h*h,Y=c.y+.5f-f.y,x=f.x-f.inc*Y;  // x : son centre sur la première ligne
 if(e<=0)return;
 const float demi=racine(e),z=x-(RANGS-1)*f.inc;
 const int a=grand(c.a,plancher(petitF(x,z)-demi)>>3),b=petit(c.b,(plancher(grandF(x,z)+demi)>>3)+1);
 if(a>=b)return;
 int16_t *o=br.o[a];
 if(f.R2<5.5f*5.5f){  // trop étroite pour le noyau : au pixel
  const float A=inverse(f.R2);
  for(int k=a;k<b;k++)for(int r=0;r<RANGS;r++)for(int i=0;i<8;i++){
   const float u=8*k+i+.5f-x+r*f.inc,q=(u*u+f.reste*(Y+r)*(Y+r))*A;
   br.o[k][8*r+i]=int16_t(q>=1?0:-profils[f.profil].lire(q<1/16.f?int(q*4096):240+int(q*256))*f.alpha>>8);
  }
 }else{
  Cercle k;const float R=racine(f.R2);k.regler(0,0,R,4096,R+9+(RANGS-1)*fabsf(f.inc));
  const float S=k.colonnes*.125f;Champ &g=k.g;
  g.alpha=int16_t(f.alpha==256?-32768:-f.alpha*128);
  g.d0=place(arrondi((.5f-x)*S),a,k.colonnes);
  auto haut=[&](float y){return int16_t(-1-int(petitF(f.reste*y*y*k.S2,32767)));};
  if(f.inc==0&&f.R2>40*40){  // large et droite : deux lignes à la fois
   for(int r=0;r<2;r++)g.q0[r]=haut(Y+.5f+2*r);
   N::lueurPaires(o,b-a,&g,profils[f.profil].fin());
  }else{
   for(int r=0;r<RANGS;r++){g.q0[r]=haut(Y+r);g.decale[r]=court(r*f.inc*S);}
   N::lueur(o,b-a,&g,profils[f.profil].fin());
  }
 }
 if(f.ajout)N::ajouter(c.p[a],RANGS*(b-a),f.couleur.c,o,16,15);else N::meler(c.p[a],RANGS*(b-a),f.couleur.c,o,16,15);
}
// Un disque ou un anneau. Le bord se lit sur le carré de la distance : à moins
// d'un demi-pixel de lui, d = R + (d² - R²) / 2R, sans racine.
VECTO_RAM void Moteur::rond(const Forme &f,const Rangee &c,Brouillon &br)const{
 const float R=f.type==ANNEAU?f.rx+f.ry*.5f:f.rx,t=f.type==ANNEAU?f.rx-f.ry*.5f:0;
 if(R<=.05f)return;
 const Ecart h(c,f.y);const float e=(R+.5f)*(R+.5f)-h.pres*h.pres;
 if(e<=0)return;
 const float demi=racine(e);
 const int a=grand(c.a,plancher(f.x-demi)>>3),b=petit(c.b,(plancher(f.x+demi)>>3)+1);
 if(a>=b)return;
 Cercle k;k.regler(f.x,f.y,R+10,1,R+10);
 Champ &g=k.g,z=k.g;  // le disque, et le trou de l'anneau : la différence des deux
 const float u=64*32768*inverse(k.S2);  // la pente d'un bord : 128 par pixel
 const bool trou=t>.25f;
 g.k=int16_t(petitF(u*inverse(grandF(R,.25f)),32767));
 if(trou)z.k=int16_t(petitF(u*inverse(t),32767));
 for(int r=0;r<RANGS;r++){
  const float dy=c.y+r+.5f-f.y;
  g.q0[r]=court((R*R-dy*dy)*k.S2);z.q0[r]=court((t*t-dy*dy)*k.S2);
 }
 auto bord=[&](int i,int j){
  if(i>=j)return;
  k.colonne(g,i);N::disque(br.o[i],j-i,&g);
  if(trou){z.d0=g.d0;N::evider(br.o[i],j-i,&z);}
  couvrir(f,f.alpha,c.p[i],RANGS*(j-i),br.o[i],7);
 };
 // Au milieu : le trou d'un anneau, ou le plein d'un disque, qui n'ont pas de bord à lire.
 const float m=trou?t-.5f:R-.5f,i2=m*m-h.loin*h.loin;
 if(m>0&&i2>64){
  const float d=racine(i2);
  const int i=grand(a,(plafond(f.x-d-.5f)+7)>>3),j=petit(b,(plancher(f.x+d-.5f)+1)>>3);
  if(i<j){bord(a,i);if(!trou)emplir(f,c.p[i],RANGS*(j-i));bord(j,b);return;}
 }
 bord(a,b);
}
// Un trait à bouts ronds : la réunion de ses segments (le plus couvert gagne),
// peinte d'un coup, pour qu'un trait transparent reste uni à ses coudes.
VECTO_RAM void Moteur::traits(const Forme &f,const Rangee &c,Brouillon &br)const{
 const float demi=f.rx*.5f,H=grandF(demi,.5f)+.5f,ke=ech*(1/16.f),kx=ox-C*ech,ky=oy-C*ech;
 // Jusqu'où un point de l'axe compte dans la rangée ; les mêmes dans l'unité des points.
 const float Y=c.y+.5f,haut=Y-H,bas=Y+RANGS-1+H,ik=inverse(ke);
 const int haut16=plancher((haut-ky)*ik),bas16=plafond((bas-ky)*ik);
 memset(br.touche,0,COLONNES);
 noyaux::Segment &g=br.segment;g.H=court(H*1024);
 int mn=COLONNES,mx=0;
 const int n=grand(1,f.n-1),t=c.y>>2;
 for(int j=0;j<n;j+=8){
  if(f.paquet>=0){const uint8_t *q=paquets[f.paquet+(j>>3)];if(t<q[0]||t>q[1])continue;}
  for(int i=j;i<petit(n,j+8);i++){
   const int16_t *p=f.points+2*i,*s=f.n>1?p+2:p;
   if(grand(p[1],s[1])<haut16||petit(p[1],s[1])>bas16)continue;
   const float cx=p[0]*ke+kx,cy=p[1]*ke+ky,dx=(s[0]-p[0])*ke,dy=(s[1]-p[1])*ke,l2=dx*dx+dy*dy;
   float ux=1,uy=0,L=0;
   if(l2>1e-6f){const float k=inverseRacine(l2);ux=dx*k;uy=dy*k;L=l2*k;}
   // Les colonnes qu'il touche : celles du morceau d'axe qui compte, et pas plus loin que H de la droite.
   float x0=petitF(cx,cx+dx)-H,x1=grandF(cx,cx+dx)+H;
   if(fabsf(uy)>.02f){
    const float iu=inverse(uy),k=ux*iu,w=H*fabsf(iu);
    const float xa=cx+(haut-cy)*k,xb=cx+(bas-cy)*k,xh=cx+(Y-cy)*k,xz=xh+(RANGS-1)*k;
    x0=grandF(x0,grandF(petitF(xa,xb)-H,petitF(xh,xz)-w));x1=petitF(x1,petitF(grandF(xa,xb)+H,grandF(xh,xz)+w));
    if(x0>=x1)continue;
   }
   const int a=grand(c.a,plancher(x0)>>3),b=petit(c.b,(plancher(x1)>>3)+1);
   if(a>=b)continue;
   toucher(br,a,b);mn=petit(mn,a);mx=grand(mx,b);
   // La distance à la droite et l'avance le long du segment, au premier pixel de la
   // colonne où il commence ; de là aux autres, en pas entiers.
   const int U=arrondi(ux*1024),V=arrondi(uy*1024),o=plancher(cx)>>3,ligne=(V+4)>>3;
   const float X=8*o+.5f-cx,D=Y-cy;
   g.tx=int16_t(V);g.tl=int16_t(-U);g.tc=int16_t(8*V+3*U);
   g.ux=int16_t(U);g.ul=int16_t(ligne);g.uc=int16_t(U-3*ligne);g.demi=court(L*64);
   g.t0=borner(arrondi((X*uy-D*ux)*1024)+(a-o)*8*V);
   g.u0=borner(arrondi((X*ux+D*uy-L*.5f)*128)+(a-o)*U);
   N::segment(br.o[a],b-a,&g);
  }
 }
 const int alpha=demi<.5f?int(f.alpha*f.rx+.5f):f.alpha;  // plus fin qu'un pixel, il garde sa largeur et pâlit
 if(alpha)for(int a=mn;a<mx;a++)if(br.touche[a]){
  int b=a+1;
  while(b<mx&&br.touche[b])++b;
  couvrir(f,alpha,c.p[a],RANGS*(b-a),br.o[a],10);
  a=b;
 }
}
// Un polygone quelconque. Chaque arête dépose, dans la ligne qu'elle traverse, la
// surface exacte qu'elle couvre (4096 par pixel) ; la somme courante donne la part de
// chaque pixel. Entre deux arêtes elle ne change pas : ces colonnes se remplissent d'un coup.
VECTO_RAM void Moteur::polygone(const Forme &f,const Rangee &c,Brouillon &br)const{
 const float ke=ech*(1/16.f),kx=ox-C*ech,ky=oy-C*ech,Y0=c.y,Y1=Y0+RANGS,ik=inverse(ke);
 const int haut16=plancher((Y0-ky)*ik),bas16=plafond((Y1-ky)*ik);
 memset(br.touche,0,COLONNES);
 int mn=COLONNES,mx=0;
 const int n=f.n,t=c.y>>2;
 for(int j=0;j<n;j+=8){
  if(f.paquet>=0){const uint8_t *q=paquets[f.paquet+(j>>3)];if(t<q[0]||t>q[1])continue;}
  for(int i=j;i<petit(n,j+8);i++){
   const int16_t *p=f.points+2*(i?i-1:n-1),*s=f.points+2*i;
   if(p[1]==s[1]||grand(p[1],s[1])<=haut16||petit(p[1],s[1])>=bas16)continue;
   float sens=4096;
   if(p[1]>s[1]){const int16_t *z=p;p=s;s=z;sens=-4096;}
   const float xa=p[0]*ke+kx,ya=p[1]*ke+ky,yz=s[1]*ke+ky,k=(s[0]-p[0])*ke*inverse(yz-ya),yb=petitF(yz,Y1);
   float x=xa,y=ya;  // le haut du morceau, toujours d'après le sommet de l'arête
   if(y<Y0){x=xa+(Y0-ya)*k;y=Y0;}
   for(int r=int(y)-c.y;y<yb;r++){
    const float bas=petitF(float(c.y+r+1),yb),xz=xa+(bas-ya)*k;
    deposer(br,r,mn,mx,petitF(grandF(x,0),W),petitF(grandF(xz,0),W),(bas-y)*sens);
    x=xz;y=bas;
   }
  }
 }
 if(mn>=mx)return;
 const bool uni=f.type==POLY,voilee=f.type==DEGRADE&&f.rampe==rampes+REFLET;
 Champ axe;int debut=0,colonne=0;
 if(f.type==DEGRADE){  // le rang dans la rampe, affine en x et y, et négatif comme le veut le noyau
  const float x0=f.axe[0]*ke+kx,y0=f.axe[1]*ke+ky,x1=f.axe[2]*ke+kx-x0,y1=f.axe[3]*ke+ky-y0,k=-64*inverse(grandF(x1*x1+y1*y1,1e-3f));
  const float gx=x1*k,gy=y1*k,g0=-(x0*gx+y0*gy);
  float m=64;  // le plus loin que va l'axe dans la boîte, à une colonne et une rangée près
  for(int i=0;i<4;i++)m=grandF(m,fabsf((i&1?f.d+8:f.g-8)*gx+(i&2?f.b+4:f.h-4)*gy+g0));
  const float S=32700*inverse(m);const int ligne=arrondi(gy*S);
  colonne=arrondi(8*gx*S);debut=arrondi((.5f*gx+(c.y+.5f)*gy+g0)*S);
  axe.q0[0]=int16_t(ligne);axe.pas=int16_t(colonne-3*ligne);axe.k=int16_t(petitF(m*(32768/32700.f),32767));axe.fin=-64;
  for(int i=0;i<8;i++)axe.rampe[i]=int16_t(arrondi(i*gx*S));
 }else if(!uni){axe=cercleFond.g;axe.q0[0]=cercleFond.carre(c.y+RANGS/2);}
 // Les couleurs d'un polygone qui n'est pas uni, et un mélange selon br.o.
 auto source=[&](Pave *p,int a,int n){
  if(f.type==DEGRADE){axe.d0=place(debut,a,colonne);N::lineaire(p,n,&axe,f.rampe->finRv(),f.rampe->finB());}
  else{cercleFond.colonne(axe,a);N::aplats(p,n,&axe,fond.finRv(),fond.finB());}
 };
 auto melanger=[&](int a,int b){
  if(!uni)for(;a<b;a+=MORCEAU){
   const int n=petit(MORCEAU,b-a);
   source(br.src[0],a,n);
   if(voilee){  // transparent par endroits
    Pave *t=reinterpret_cast<Pave*>(br.v);
    N::lineaire(t,n,&axe,voile.finRv(),voile.finB());N::produit(br.o[a],RANGS*n,t->c[0],sizeof(Pave),15);
   }
   N::melerSource(c.p[a],RANGS*n,br.src[0],br.o[a],16,15);
  }
  else if(f.ajout)N::ajouter(c.p[a],RANGS*(b-a),f.couleur.c,br.o[a],16,15);
  else N::meler(c.p[a],RANGS*(b-a),f.couleur.c,br.o[a],16,15);
 };
 int somme[RANGS]={0,0,0,0};
 for(int k=mn;k<mx;){
  const bool bord=br.touche[k];int z=k+1;
  while(z<mx&&bool(br.touche[z])==bord)++z;
  const int a=grand(k,c.a),b=petit(z,c.b);
  if(bord){  // des colonnes traversées : la part de chaque pixel
   for(int r=0;r<RANGS;r++){
    int s=somme[r];
    for(int q=k;q<z;q++){int16_t *o=br.o[q]+8*r;for(int i=0;i<8;i++){s+=o[i];o[i]=int16_t(petit((s<0?-s:s)*f.alpha>>5,32767));}}
    somme[r]=s;
   }
   if(a<b)melanger(a,b);
  }else if(a<b){  // entre deux arêtes : une part par ligne
   int moins=32767,plus=0;int16_t q[RANGS];
   for(int r=0;r<RANGS;r++){const int v=somme[r]<0?-somme[r]:somme[r];moins=petit(moins,v);plus=grand(plus,v);q[r]=int16_t(petit(v*f.alpha>>5,32767));}
   if(moins>=4080&&uni)emplir(f,c.p[a],RANGS*(b-a));
   else if(moins>=4080&&f.alpha==256&&!voilee)source(c.p[a],a,b-a);
   else if(plus>16){N::unies(br.o[a],b-a,q);melanger(a,b);}
  }
  k=z;
 }
}
// Un éclat : sa traînée, puis son corps (le format et le lissage du banc 03).
VECTO_RAM void Moteur::eclat(const compo::Cible &c,int i,int r0,int r1)const{
 using compo::Sommet;
 const uint32_t xy=lire32(eclats+8*i),f=lire32(eclats+8*i+4);
 auto taille=[this](uint32_t v){return int(v)*echEclats>>14;};
 const int x=taille((xy&4095)*2)+oxEclats,y=taille(((xy>>12)&4095)*2)+oyEclats;
 int a=f&255;
 const int h=taille((((f>>8)&255)*8+1)/3),r=taille((((f>>24)&63)*8+1)/3);
 int co=sinus[(a+64)&255],si=sinus[a];
 const int ton=(xy>>24)&15,k=((xy>>28)*32+7)/15;
 int w=(r*10)>>4;
 const Sommet trainee[3]={{x-((co*w-si*r)>>8),y-((si*w+co*r)>>8)},{x+((co*w+si*r)>>8),y+((si*w-co*r)>>8)},
                          {x-((si*h)>>8),y+((co*h)>>8)}};
 compo::polygoneMode<true>(c,disque,r0,r1,trainee,3,teintes[ton<8?0:ton],(k*14+16)>>5);
 a=(f>>16)&255;co=sinus[(a+64)&255];si=sinus[a];
 w=(r*(15+int(f>>30)*16)+32)>>6;
 auto point=[&](int u,int v){return Sommet{x+((co*w*u-si*r*v+8192)>>14),y+((si*w*u+co*r*v+8192)>>14)};};
 const Sommet corps[4]={point(-58,-45),point(56,-93),point(34,37),point(-14,82)};
 if(ton<8)compo::polygoneMode<true>(c,disque,r0,r1,corps,4,teintes[ton],k);
 else compo::polygoneMode<false>(c,disque,r0,r1,corps,4,teintes[ton],k);
}
}
