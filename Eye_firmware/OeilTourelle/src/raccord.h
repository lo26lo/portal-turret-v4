#pragma once
#include <string.h>
#include "rendu.h"
namespace oeil {
// Le fondu d'un dessin au suivant. Une seule image entière, en PSRAM : celle d'où il part.
struct Raccord {
 static constexpr int VIDE=-99,ETEINT=-2,BANDE=32;
 static constexpr unsigned DUREE_MS=220;
 uint16_t *depart=nullptr;
 int scene=VIDE;
 unsigned poids=32;
 uint32_t debut=0;
 bool enCours()const{return poids<32;}
 uint16_t pixel(unsigned i,uint16_t destination)const{
  return poids==32?destination:interp(depart[i],destination,poids);
 }
 // Au temps t, l'écran montre la scène k. Si c'en est une autre, un fondu part de la dernière
 // image, que bande(y, n) redessine : ses lignes [y, y+n). Vrai s'il part à cet appel.
 template<class Bande> bool avancer(int k,uint32_t t,Bande &&bande){
  const bool part=k!=scene&&scene!=VIDE&&k!=ETEINT;
  if(part){
   for(int y=0;y<W;y+=BANDE){
    const int n=W-y<BANDE?W-y:BANDE;
    const uint16_t *l=bande(y,n);uint16_t *d=depart+y*W;
    // Si une commande arrive pendant un fondu, reprendre l'image réellement
    // transmise à l'écran, et non le début ou la fin théorique du fondu.
    if(enCours())for(int j=0;j<n*W;j++)d[j]=pixel(y*W+j,l[j]);
    else memcpy(d,l,n*W*2);
   }
   debut=t;poids=0;
  }else if(k!=scene)poids=32;
  scene=k;
  if(part||!enCours())return part;
  const uint32_t age=t-debut;
  const float u=age/float(DUREE_MS);
  poids=age>=DUREE_MS?32:unsigned(32*u*u*(3-2*u)+.5f);
  return false;
 }
};
}
