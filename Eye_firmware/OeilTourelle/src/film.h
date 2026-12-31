#pragma once
#include <stdint.h>
#include <string.h>
// Animation de la carte SD, fichier « nom.oeil » produit par
// Convertisseur.html. Nombres en petit-boutiste.
//   0   entête de 24 octets
//   24  une ligne de 12 octets par image
//   ... images JPEG 192 x 192, chacune au début d'un secteur de 512 octets
// Calcul pur, sans matériel : essayé sur ordinateur par tests/carte.cpp.
namespace film {
constexpr unsigned SECTEUR=512,COTE=192,IMAGES_MAX=2000,TAILLE_MAX=16384;
constexpr uint32_t DUREE_MAX=600000;
struct Entete{char marque[8];uint32_t images,duree,cote,reserve;};
struct Image{uint32_t debut,taille,instant;};
static_assert(sizeof(Entete)==24&&sizeof(Image)==12,"format du fichier .oeil");
inline bool enteteOk(const Entete &e){
 return !memcmp(e.marque,"OEILSD1",8)&&e.images>0&&e.images<=IMAGES_MAX&&e.duree>=100&&e.duree<=DUREE_MAX&&e.cote==COTE;
}
// Un fichier abîmé est refusé en entier, avant de lire la moindre image.
inline bool tableOk(const Entete &e,const Image *t,uint32_t fichier){
 const uint32_t premier=sizeof(Entete)+e.images*sizeof(Image);
 for(uint32_t i=0;i<e.images;i++){
  const Image &x=t[i];
  if(x.debut%SECTEUR||x.debut<premier||x.debut>=fichier)return false;
  if(x.taille<100||x.taille>TAILLE_MAX||x.taille>fichier-x.debut)return false;
  if(i?x.instant<=t[i-1].instant||x.instant>=e.duree:x.instant!=0)return false;
 }
 return true;
}
// Dernière image commencée à cet âge.
inline int indice(const Image *t,int n,uint32_t age){
 int a=0,b=n-1;
 while(a<b){const int m=(a+b+1)/2;if(t[m].instant<=age)a=m;else b=m-1;}
 return a;
}
}
