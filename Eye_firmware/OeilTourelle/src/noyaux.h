#pragma once
// Les noyaux du moteur vectoriel (vecto.h) : tout ce qui se fait au pixel, huit
// pixels à la fois, par les instructions vectorielles de l'ESP32-S3 (PIE).
//
// L'image en cours de dessin est une rangée de quatre lignes, faite de colonnes de
// huit pixels de large ; une colonne, ce sont quatre pavés à la suite, un par ligne.
// Une forme n'est donc préparée qu'une fois pour quatre lignes, et un mélange sur
// plusieurs colonnes n'est qu'une longue suite de pavés.
//
// Un pavé : huit pixels, les trois canaux séparés (rouge, bleu, vert), en fractions
// de niveau RGB565 : 1024 par niveau de rouge et de bleu, 512 par niveau de vert, soit
// 15 bits par canal. Les couches s'y mélangent sans perte ; la trame n'intervient
// qu'une fois, quand le pavé devient RGB565.
//
// Chaque noyau existe deux fois : ici en C++ ordinaire, qui le définit et sert aux
// essais sur PC, et dans noyaux.S pour la carte. La commande `noyaux` vérifie sur
// la carte que les deux donnent les mêmes nombres.
//
// Une opacité o au 1/2^sar mélange : v + ((s - v) * o >> sar). `saut` est le pas,
// en octets, d'un vecteur d'opacités au suivant : 16, ou 0 pour garder le même.
//
// Les noyaux lisent un pavé de trop, sans s'en servir ; ils n'écrivent jamais au-delà.
#include <stdint.h>

namespace noyaux {
constexpr int RANGS=4;                       // lignes d'une rangée
struct alignas(16) Pave {int16_t c[3][8];};  // rouge, bleu, vert
// Une table lue selon la distance à un centre, sur une rangée. d0 : l'écart au centre
// du premier pixel, à une échelle où son carré tient sur 15 bits (d² >> 15) ; rampe :
// l'écart des huit pixels d'un pavé au premier ; pas : d'une colonne à la suivante ;
// q0 : pour chaque ligne, -1 moins le carré de l'écart en hauteur. L'entrée est
// (q0 - d²) * k >> 15, de -1 au centre à `fin` au bord.
//
// Les tables sont donc rangées à l'envers, et on en donne la fin : l'instruction qui
// y lit ne multiplie que des nombres négatifs (ee.vrelu), sans occuper de registre.
struct alignas(16) Champ {
 int16_t rampe[8];
 int16_t q0[4]={-1,-1,-1,-1};
 int16_t decale[4]={0,0,0,0};  // une lueur inclinée : ce que chaque ligne ajoute à l'écart
 int16_t d0=0,pas=0,fin=-1,k=0;
 int16_t alpha=0;              // une lueur : son opacité changée de signe (-32768 : 1)
};
#define NOYAU_HUIT(v) {v,v,v,v,v,v,v,v}
#define NOYAU_RANG {0,1,2,3,4,5,6,7}
// La place de travail d'une fente ou d'un segment : ce que lit la boucle, dans l'ordre
// où elle le lit, pour passer à la ligne suivante puis (moitié du bas) à la colonne
// suivante. Le noyau y écrit les pas ; les constantes n'y changent jamais.
struct alignas(16) Losange {
 struct {int16_t pas[5][8],moins64[8]=NOYAU_HUIT(-64),c192[8]=NOYAU_HUIT(192),c128[8]=NOYAU_HUIT(128);} suite[2];
 int16_t rang[8]=NOYAU_RANG;
};
// Un segment à bouts ronds, de 30 pixels de large au plus : t la distance à sa droite
// (1/1024 de pixel), u l'avance le long du segment depuis son milieu (1/128) ; demi, sa
// demi-longueur ; H, sa demi-largeur plus un demi-pixel (1/1024).
struct alignas(16) Segment {
 struct {int16_t pas[2][8],demi[8],zero[8]=NOYAU_HUIT(0),c224[8]=NOYAU_HUIT(224),c128[8]=NOYAU_HUIT(128),H[8],c1024[8]=NOYAU_HUIT(1024);} suite[2];
 int16_t rang[8]=NOYAU_RANG;
 // t au premier pixel, son pas par pixel, par ligne, et de la quatrième ligne au haut de
 // la colonne suivante ; u de même (son pas par pixel au 1/1024, comme celui de t).
 int16_t t0,tx,tl,tc,u0,ux,ul,uc,demi,H;
};

#define NOYAU inline __attribute__((always_inline))
NOYAU int moindre(int a,int b){return a<b?a:b;}
NOYAU int plusGrand(int a,int b){return a>b?a:b;}
NOYAU int sat(int v){return moindre(plusGrand(v,-32768),32767);}
NOYAU int plus(int a,int b){return sat(a+b);}
NOYAU int moins(int a,int b){return sat(a-b);}
NOYAU int fois(int a,int b,int sar){return int16_t((a*b)>>sar);}

namespace ordinaire {
// ---------------------------------------------------------------- mélanges, n pavés à la suite
// Une couleur unie c.
inline void remplir(Pave *p,int n,const int16_t *c){
 for(;n-->0;p++)for(int k=0;k<3;k++)for(int i=0;i<8;i++)p->c[k][i]=c[k];
}
inline void meler(Pave *p,int n,const int16_t *c,const int16_t *o,int saut,int sar){
 for(;n-->0;p++,o+=saut/2)for(int k=0;k<3;k++)for(int i=0;i<8;i++){int16_t &v=p->c[k][i];v=int16_t(plus(v,fois(moins(c[k],v),o[i],sar)));}
}
inline void ajouter(Pave *p,int n,const int16_t *c,const int16_t *o,int saut,int sar){
 for(;n-->0;p++,o+=saut/2)for(int k=0;k<3;k++)for(int i=0;i<8;i++){int16_t &v=p->c[k][i];v=int16_t(plus(v,fois(c[k],o[i],sar)));}
}
// Les mêmes avec une couleur par pixel.
inline void melerSource(Pave *p,int n,const Pave *s,const int16_t *o,int saut,int sar){
 for(;n-->0;p++,s++,o+=saut/2)for(int k=0;k<3;k++)for(int i=0;i<8;i++){int16_t &v=p->c[k][i];v=int16_t(plus(v,fois(moins(s->c[k][i],v),o[i],sar)));}
}
inline void ajouterSource(Pave *p,int n,const Pave *s,const int16_t *o,int saut,int sar){
 for(;n-->0;p++,s++,o+=saut/2)for(int k=0;k<3;k++)for(int i=0;i<8;i++){int16_t &v=p->c[k][i];v=int16_t(plus(v,fois(s->c[k][i],o[i],sar)));}
}
// Une couche prémultipliée s, qui laisse la part o (sur 32768) de ce qu'elle couvre.
inline void poser(Pave *p,int n,const Pave *s,const int16_t *o){
 for(;n-->0;p++,s++,o+=8)for(int k=0;k<3;k++)for(int i=0;i<8;i++){int16_t &v=p->c[k][i];v=int16_t(plus(fois(v,o[i],15),s->c[k][i]));}
}
// Chaque opacité multipliée par a (saut 16 : une par pixel ; 0 : toujours le même vecteur).
inline void produit(int16_t *o,int n,const int16_t *a,int saut,int sar){
 for(;n-->0;o+=8,a+=saut/2)for(int i=0;i<8;i++)o[i]=int16_t(fois(o[i],a[i],sar));
}
// ---------------------------------------------------------------- champs, n colonnes
NOYAU void ecrire(Pave &p,int i,uint32_t rv,uint32_t b){p.c[0][i]=int16_t(rv);p.c[1][i]=int16_t(b);p.c[2][i]=int16_t(rv>>16);}
// Les écarts des huit pixels d'une colonne, et leur avance à la suivante.
struct Ecarts {
 int d[8];
 explicit Ecarts(const Champ &g){for(int i=0;i<8;i++)d[i]=plus(g.rampe[i],g.d0);}
 void avancer(const Champ &g){for(int &x:d)x=plus(x,g.pas);}
};
NOYAU int entree(int q0,int d,const Champ &g){return plusGrand(fois(moins(q0,fois(d,d,15)),g.k,15),g.fin);}
// Une couleur selon la distance à un centre ; rv : rouge, et vert en haut ; b : bleu.
inline void radial(Pave *p,int n,const Champ *g,const uint32_t *rv,const uint32_t *b){
 for(Ecarts e(*g);n-->0;p+=4,e.avancer(*g))for(int r=0;r<4;r++)for(int i=0;i<8;i++){const int j=entree(g->q0[r],e.d[i],*g);ecrire(p[r],i,rv[j],b[j]);}
}
// La même, et dans o la moitié haute de b.
inline void radialReste(Pave *p,int n,const Champ *g,const uint32_t *rv,const uint32_t *b,int16_t *o){
 for(Ecarts e(*g);n-->0;p+=4,o+=32,e.avancer(*g))for(int r=0;r<4;r++)for(int i=0;i<8;i++){
  const int j=entree(g->q0[r],e.d[i],*g);ecrire(p[r],i,rv[j],b[j]);o[8*r+i]=int16_t(b[j]>>16);
 }
}
// La même, deux lignes à la fois (q0[0] et q0[1]) : pour ce qui change doucement.
inline void radialPaires(Pave *p,int n,const Champ *g,const uint32_t *rv,const uint32_t *b){
 for(Ecarts e(*g);n-->0;p+=4,e.avancer(*g))for(int r=0;r<4;r++)for(int i=0;i<8;i++){const int j=entree(g->q0[r>>1],e.d[i],*g);ecrire(p[r],i,rv[j],b[j]);}
}
// Une couleur par colonne, pour ce qui ne change presque pas : rampe et pas comptent ici
// en colonnes et par huit colonnes, et q0[0] sert aux quatre lignes.
inline void aplats(Pave *p,int n,const Champ *g,const uint32_t *rv,const uint32_t *b){
 for(Ecarts e(*g);n>0;n-=8,e.avancer(*g))for(int k=0;k<8&&k<n;k++,p+=4){
  const int j=entree(g->q0[0],e.d[k],*g);
  for(int r=0;r<4;r++)for(int i=0;i<8;i++)ecrire(p[r],i,rv[j],b[j]);
 }
}
// Une couleur selon la place le long d'un axe (négative, comme les entrées) : q0[0], son
// pas d'une ligne à la suivante ; pas, de la quatrième au haut de la colonne suivante.
inline void lineaire(Pave *p,int n,const Champ *g,const uint32_t *rv,const uint32_t *b){
 for(Ecarts e(*g);n-->0;)for(int r=0;r<4;r++,p++)for(int i=0;i<8;i++){
  const int j=plusGrand(fois(moindre(e.d[i],-1),g->k,15),g->fin);
  ecrire(*p,i,rv[j],b[j]);e.d[i]=plus(e.d[i],r<3?g->q0[0]:g->pas);
 }
}
// Une opacité selon la distance (en bas de chaque entrée).
inline void opacites(int16_t *o,int n,const Champ *g,const uint32_t *t){
 for(Ecarts e(*g);n-->0;e.avancer(*g))for(int r=0;r<4;r++,o+=8)for(int i=0;i<8;i++)o[i]=int16_t(t[entree(g->q0[r],e.d[i],*g)]);
}
// Une lueur : la table a 256 entrées près du centre, où elle monte en pointe
// (1/4096 du carré du rayon), puis 240 seize fois plus larges, puis 0 dehors. Les
// opacités y sont négatives, comme alpha.
NOYAU int16_t lueurEn(int q0,int d,const Champ &g,const uint32_t *t){
 const int x=fois(moins(q0,fois(d,d,15)),g.k,15);
 return int16_t(fois(int16_t(t[plusGrand(plusGrand(x,-497),plus(fois(x,2048,15),-240))]),g.alpha,15));
}
inline void lueur(int16_t *o,int n,const Champ *g,const uint32_t *t){
 for(Ecarts e(*g);n-->0;e.avancer(*g))for(int r=0;r<4;r++,o+=8)for(int i=0;i<8;i++)o[i]=lueurEn(g->q0[r],plus(e.d[i],g->decale[r]),*g,t);
}
// La même, deux lignes à la fois (q0 et decale, [0] et [1]).
inline void lueurPaires(int16_t *o,int n,const Champ *g,const uint32_t *t){
 for(Ecarts e(*g);n-->0;e.avancer(*g))for(int r=0;r<4;r++,o+=8)for(int i=0;i<8;i++)o[i]=lueurEn(g->q0[r>>1],plus(e.d[i],g->decale[r>>1]),*g,t);
}
// La part couverte par un disque, de 0 à 128 ; q0 : le carré de son rayon moins celui
// de l'écart en hauteur ; k : la pente de son bord.
NOYAU int couvert(int q0,int d,const Champ &g){return plusGrand(moindre(plus(fois(moins(q0,fois(d,d,15)),g.k,15),64),128),0);}
inline void disque(int16_t *o,int n,const Champ *g){
 for(Ecarts e(*g);n-->0;e.avancer(*g))for(int r=0;r<4;r++,o+=8)for(int i=0;i<8;i++)o[i]=int16_t(couvert(g->q0[r],e.d[i],*g));
}
// La même, retranchée de ce qui est déjà dans o : le trou d'un anneau.
inline void evider(int16_t *o,int n,const Champ *g){
 for(Ecarts e(*g);n-->0;e.avancer(*g))for(int r=0;r<4;r++,o+=8)for(int i=0;i<8;i++)o[i]=int16_t(plusGrand(moins(o[i],couvert(g->q0[r],e.d[i],*g)),0));
}
// ---------------------------------------------------------------- droites, n colonnes
// Une fente, losange allongé. e0 : la distance (positive dedans, au 1/128 de pixel, plus
// 64) de son premier pixel à chacun de ses cinq bords, les deux courts, la
// perpendiculaire à sa pointe, qui arrête là son contour, et les deux longs ; pas : pour
// chacun son pas par colonne, par ligne, et de la quatrième ligne au haut de la colonne
// suivante. Rend la part du contour (à un pixel et demi du bord) et celle de la fente,
// sur 128. Vers sa pointe elle est plus étroite qu'un pixel : ses deux longs bords s'y
// retranchent, au lieu que le plus proche l'emporte.
inline void losange(int16_t *c,int16_t *p,int n,const int16_t *e0,const int16_t (*pas)[3],Losange*){
 int e[5][8];for(int j=0;j<5;j++)for(int i=0;i<8;i++)e[j][i]=plus(e0[j],fois(pas[j][0],i,3));
 for(;n-->0;)for(int r=0;r<4;r++,c+=8,p+=8)for(int i=0;i<8;i++){
  const int l=moindre(e[0][i],e[1][i]),m=moindre(moindre(moindre(l,e[2][i]),e[3][i]),e[4][i]);
  p[i]=int16_t(plusGrand(moindre(moins(plus(moindre(e[3][i],128),moindre(e[4][i],128)),128),l),0));
  c[i]=int16_t(plusGrand(plus(moindre(m,-64),192),0));
  for(int j=0;j<5;j++)e[j][i]=plus(e[j][i],pas[j][r<3?1:2]);
 }
}
// La part couverte par un segment à bouts ronds, de 0 à 1024, gardée si elle dépasse
// ce qui est déjà là. La distance au bout est approchée : max(M, 7/8 M + 1/2 m), à
// 3 % près. À n'appeler que près du segment (moins de 32 pixels en travers et au bout).
inline void segment(int16_t *o,int n,Segment *g){
 int t[8],u[8];
 for(int i=0;i<8;i++){t[i]=plus(g->t0,fois(g->tx,i,0));u[i]=plus(g->u0,fois(g->ux,i,3));}
 for(;n-->0;)for(int r=0;r<4;r++,o+=8)for(int i=0;i<8;i++){
  const int a=t[i]<=0?fois(t[i],-1,0):t[i],b=u[i]<=0?fois(u[i],-1,0):u[i];
  const int w=fois(moindre(moins(g->demi,b),0),-8,0);
  const int M=plusGrand(a,w),m=moindre(a,w),D=plusGrand(M,plus(fois(M,224,8),fois(m,128,8)));
  o[i]=int16_t(plusGrand(o[i],moindre(moins(g->H,D),1024)));
  t[i]=plus(t[i],r<3?g->tl:g->tc);u[i]=plus(u[i],r<3?g->ul:g->uc);
 }
}
// ---------------------------------------------------------------- volets
// La distance au bord d'un volet (1/32 de pixel), d'après son ordonnée par colonne de
// pixels ; y32 : la première ligne.
inline void distance(int16_t *v,int n,const int16_t *bord,const int16_t *cosinus,int y32){
 for(;n-->0;bord+=8,cosinus+=8)for(int r=0;r<4;r++,v+=8)for(int i=0;i<8;i++)v[i]=int16_t(fois(moins(y32+32*r,bord[i]),cosinus[i],8));
}
// Une bande de part et d'autre d'un bord (n pavés) : pleine à moins de base - 32, nulle au-delà de base.
inline void seuil(int16_t *o,int n,const int16_t *v,int base,int force){
 for(n*=8;n-->0;v++,o++)*o=int16_t(fois(plusGrand(moindre(moins(base,*v<=0?fois(*v,-1,0):*v),32),0),force,0));
}
// Ce que cachent les volets (n pavés) : là où l'une des deux distances est négative.
inline void masque(int16_t *o,int n,const int16_t *a,const int16_t *b){
 for(n*=8;n-->0;a++,b++,o++)*o=int16_t(fois(plusGrand(moindre(moins(16,moindre(*a,*b)),32),0),1023,0));
}
// Des opacités (n colonnes) multipliées par un nombre par colonne de pixels.
inline void produitColonnes(int16_t *o,int n,const int16_t *a,int sar){
 for(;n-->0;a+=8)for(int r=0;r<4;r++,o+=8)for(int i=0;i<8;i++)o[i]=int16_t(fois(o[i],a[i],sar));
}
// Une opacité par ligne (n colonnes).
inline void unies(int16_t *o,int n,const int16_t *v){
 for(;n-->0;)for(int r=0;r<4;r++,o+=8)for(int i=0;i<8;i++)o[i]=v[r];
}
// ---------------------------------------------------------------- RGB565, une ligne de n colonnes
// t : -1 moins la trame de la ligne, pour le rouge et le bleu puis pour le vert. La
// différence est le complément de la somme, toujours négatif (ee.vrelu encore) et borné
// comme elle.
inline void emballer(uint16_t *d,const Pave *p,int n,const int16_t *t){
 for(;n-->0;p+=4,d+=8)for(int i=0;i<8;i++)
  d[i]=uint16_t(((~moins(t[i],p->c[0][i])&0x7c00)<<1)|((~moins(t[8+i],p->c[2][i])&0x7e00)>>4)|(~moins(t[i],p->c[1][i])>>10));
}
inline void deballer(Pave *p,const uint16_t *s,int n){
 for(;n-->0;p+=4,s+=8)for(int i=0;i<8;i++){p->c[0][i]=int16_t((s[i]>>1)&0x7c00);p->c[1][i]=int16_t((s[i]&31)<<10);p->c[2][i]=int16_t((s[i]&0x7e0)<<4);}
}
// ---------------------------------------------------------------- l'envoi à l'écran (ecran.cpp), une ligne de n colonnes
// Les deux octets de chaque pixel échangés, comme les veut l'écran ; et dans e, de ligne en
// ligne, une empreinte de chaque colonne : la même tant que rien n'y change. Un produit ne
// mêle que vers le haut, et chaque voie pour elle : les seize octets tournent ensuite d'un
// cran, ce qui ramène le haut en bas et passe le bas à la voie d'à côté. Sans cela, deux
// pixels l'un sous l'autre s'annulaient quelquefois (12 fois sur 37 millions de changements).
inline uint16_t croiser(int v){return uint16_t((uint16_t(v)>>8)|(v<<8));}
inline void expedier(uint16_t *p,int n,int16_t *e){
 for(;n-->0;p+=8,e+=8){
  uint16_t q[8];for(int i=0;i<8;i++)q[i]=uint16_t(fois(e[i],27963,0));
  for(int i=0;i<8;i++){e[i]=int16_t(((q[i]>>8)|(q[(i+1)&7]<<8))^p[i]);p[i]=croiser(p[i]);}
 }
}
// Une recopie vers le début du même tampon.
inline void reculer(uint16_t *d,const uint16_t *s,int n){for(n*=8;n-->0;)*d++=*s++;}
}

#if defined(ESP_PLATFORM)
extern "C" {
void noyau_remplir(Pave*,int,const int16_t*);
void noyau_meler(Pave*,int,const int16_t*,const int16_t*,int,int);
void noyau_ajouter(Pave*,int,const int16_t*,const int16_t*,int,int);
void noyau_meler_source(Pave*,int,const Pave*,const int16_t*,int,int);
void noyau_ajouter_source(Pave*,int,const Pave*,const int16_t*,int,int);
void noyau_poser(Pave*,int,const Pave*,const int16_t*);
void noyau_produit(int16_t*,int,const int16_t*,int,int);
void noyau_radial(Pave*,int,const Champ*,const uint32_t*,const uint32_t*);
void noyau_radial_reste(Pave*,int,const Champ*,const uint32_t*,const uint32_t*,int16_t*);
void noyau_radial_paires(Pave*,int,const Champ*,const uint32_t*,const uint32_t*);
void noyau_aplats(Pave*,int,const Champ*,const uint32_t*,const uint32_t*);
void noyau_lineaire(Pave*,int,const Champ*,const uint32_t*,const uint32_t*);
void noyau_opacites(int16_t*,int,const Champ*,const uint32_t*);
void noyau_lueur(int16_t*,int,const Champ*,const uint32_t*);
void noyau_lueur_paires(int16_t*,int,const Champ*,const uint32_t*);
void noyau_disque(int16_t*,int,const Champ*);
void noyau_evider(int16_t*,int,const Champ*);
void noyau_losange(int16_t*,int16_t*,int,const int16_t*,const int16_t (*)[3],Losange*);
void noyau_segment(int16_t*,int,Segment*);
void noyau_distance(int16_t*,int,const int16_t*,const int16_t*,int);
void noyau_seuil(int16_t*,int,const int16_t*,int,int);
void noyau_masque(int16_t*,int,const int16_t*,const int16_t*);
void noyau_produit_colonnes(int16_t*,int,const int16_t*,int);
void noyau_unies(int16_t*,int,const int16_t*);
void noyau_emballer(uint16_t*,const Pave*,int,const int16_t*);
void noyau_deballer(Pave*,const uint16_t*,int);
void noyau_expedier(uint16_t*,int,int16_t*);
void noyau_reculer(uint16_t*,const uint16_t*,int);
}
namespace carte {
constexpr auto remplir=noyau_remplir;constexpr auto meler=noyau_meler;constexpr auto ajouter=noyau_ajouter;
constexpr auto melerSource=noyau_meler_source;constexpr auto ajouterSource=noyau_ajouter_source;
constexpr auto poser=noyau_poser;constexpr auto produit=noyau_produit;
constexpr auto radial=noyau_radial;constexpr auto radialReste=noyau_radial_reste;constexpr auto radialPaires=noyau_radial_paires;
constexpr auto aplats=noyau_aplats;constexpr auto lineaire=noyau_lineaire;constexpr auto opacites=noyau_opacites;
constexpr auto lueur=noyau_lueur;constexpr auto lueurPaires=noyau_lueur_paires;
constexpr auto disque=noyau_disque;constexpr auto evider=noyau_evider;
constexpr auto losange=noyau_losange;constexpr auto segment=noyau_segment;
constexpr auto distance=noyau_distance;constexpr auto seuil=noyau_seuil;constexpr auto masque=noyau_masque;
constexpr auto produitColonnes=noyau_produit_colonnes;constexpr auto unies=noyau_unies;
constexpr auto emballer=noyau_emballer;constexpr auto deballer=noyau_deballer;
constexpr auto expedier=noyau_expedier;constexpr auto reculer=noyau_reculer;
}
#endif
}
