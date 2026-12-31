#pragma once
#include "rendu.h"
namespace oeil {
// Un seul instantané supplémentaire en PSRAM. "cadre" reste toujours
// l'image propre du moteur actif, y compris si le JPEG est réutilisé.
struct Raccord {
 static constexpr int VIDE=-99,ETEINT=-2,SUIVI=-4;
 static constexpr unsigned DUREE_MS=220;
 uint16_t *depart=nullptr;
 int scene=VIDE;
 unsigned poids=32;
 uint32_t debut=0;
 bool enCours()const{return poids<32;}
 uint16_t pixel(unsigned i,uint16_t destination)const{
  return poids==32?destination:interp(depart[i],destination,poids);
 }
 void avancer(int k,uint32_t t,const uint16_t *cadre){
  if(k!=scene){
   if(scene==VIDE||k==ETEINT){poids=32;}
   else{
    // Si une commande arrive pendant un fondu, reprendre l'image réellement
    // transmise à l'écran, et non le début ou la fin théorique du fondu.
    if(enCours()){
     for(unsigned j=0;j<W*W;j++)depart[j]=pixel(j,cadre[j]);
    }else memcpy(depart,cadre,octets);
    debut=t;poids=0;
   }
   scene=k;
  }
  if(enCours()){
   const uint32_t age=t-debut;
   if(age>=DUREE_MS)poids=32;
   else{
    const float u=age/float(DUREE_MS);
    poids=unsigned(32*u*u*(3-2*u)+.5f);
   }
  }
 }
};
}
