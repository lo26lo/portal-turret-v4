#pragma once
// Ce que partagent le moteur (vecto.h) et l'écran (ecran.cpp).
#include <stdint.h>
#include "rendu.h"
#define OEIL_DEV inline __attribute__((always_inline))
namespace regard {
constexpr int W=oeil::W,rayon=213;  // le disque qui bouge
OEIL_DEV int petit(int a,int b){return a<b?a:b;}
OEIL_DEV int grand(int a,int b){return a>b?a:b;}
// Ce que montre une bande de l'écran, pour ne renvoyer que ce qui change
// (rafraichirDisque, ecran.cpp) : une empreinte, la même voulant dire les mêmes
// pixels (0 : inconnue), et les colonnes [g, d) où il y a autre chose que les
// volets nus et le cadre. Ceux-là ne bougent pas tant que `decor` est le même :
// la place de leur lumière, qui tourne avec eux.
struct Vue {uint32_t marque=0;int g=0,d=W;uint32_t decor=0;};
}
