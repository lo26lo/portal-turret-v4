#pragma once
// Les animations faites dans le client (onglet Eye studio), reçues par l'USB ou gardées dans la
// flash : des images comme celles de la banque (docs/oeil-moteur.md), dans un fichier à part.
//
//   0  "OEIL"            16  images, à 60 par seconde (u16)   24  nom (UTF-8, fini par un zéro)
//   4  version 1 (u16)   18  60 (u16)                         48  ses rampes, 512 octets chacune
//   6  numéro (u8)       20  rampes, huit au plus (u16)           la place de chaque image (u32)
//   7  rang (u8)         22  0 (u16)                              les images, alignées sur 4 octets
//   8  taille (u32)
//  12  CRC-32 de la suite, à partir de 16
//
// Le numéro et le rang changent quand l'œil la garde (reserve.h) : ils sont hors du CRC.
//
// Le moteur suit sans rien contrôler les longueurs et les numéros écrits dans une image. On
// vérifie donc tout le fichier, une fois, avant de lui en donner une seule.
#include <string.h>
#include "format.h"
#ifdef ESP_PLATFORM
#include "esp_rom_crc.h"
#endif
namespace vecto {
constexpr int IMAGES_MAX=3600;  // une minute
inline uint32_t crc32(const uint8_t *p,uint32_t n){
#ifdef ESP_PLATFORM
 return esp_rom_crc32_le(0,p,n);
#else
 uint32_t c=~0u;
 while(n--){c^=*p++;for(int i=0;i<8;i++)c=c&1?c>>1^0xEDB88320u:c>>1;}
 return ~c;
#endif
}
// Une image, de b à la fin du fichier : ce qui ne va pas, ou nullptr.
inline const char *verifierImage(const uint8_t *b,const uint8_t *fin,int rampes){
 const uint8_t *debut=b;
 auto reste=[&](uint32_t n){return uint32_t(fin-b)>=n;};
 if(!reste(2))return "image coupee";
 const unsigned d=lireU16(b);b+=2;
 if(d&~255u||(d&32&&!(d&2)))return "image d'un autre genre";
 const uint32_t n=(d&1?16+(d&4?180:6):0)+18+(d&2?d&32?40:24:0)+8;
 if(!reste(n))return "image coupee";
 b+=n-8;
 if(!(d&64)){const int r=lireU16(b-(d&2?d&32?40:24:0)-18+6);if(r<32||r>200*32)return "lentille";}
 int formes=0;
 for(int i=0;i<4;i++)formes+=lireU16(b+2*i);
 b+=8;
 if(formes>NB_FORMES)return "trop de formes";
 while(formes--){
  if(!reste(4))return "forme coupee";
  const int type=b[0]&15,rampe=lireU16(b+2);
  if(b[0]&~63||type<LUEUR||type>FOND)return "forme inconnue";
  static constexpr uint8_t tetes[]={0,14,10,12,8,6,14,6};  // jusqu'au nombre de points compris
  if(!reste(tetes[type]))return "forme coupee";
  if(type==DEGRADE&&rampe>=rampes&&rampe!=0xFFFF)return "degrade inconnu";
  b+=tetes[type];
  if(type<TRAIT)continue;
  const int points=lireU16(b-2);
  if(points<(type==TRAIT?1:3)||points>NB_POINTS)return "nombre de points";
  if(!reste(4*points))return "forme coupee";
  b+=4*points;
 }
 if(!(d&8))return nullptr;
 b=debut+((b-debut+3)&~3);
 if(b>fin||!reste(4))return "eclats coupes";
 const uint32_t eclats=lire32(b);b+=4;
 return eclats>ECLATS_MAX?"trop d'eclats":reste(8*eclats)?nullptr:"eclats coupes";
}
// Un fichier de n octets, aligné sur 4 : ce qui ne va pas, ou nullptr.
inline const char *verifier(const uint8_t *o,uint32_t n){
 if(n<Perso::ENTETE+4||n&3||memcmp(o,"OEIL",4))return "pas une animation";
 if(lireU16(o+4)!=1)return "version inconnue";
 if(lire32(o+8)!=n)return "taille fausse";
 if(lire32(o+12)!=crc32(o+16,n-16))return "octets abimes";
 const Perso a{o};
 const uint32_t images=a.images(),debut=Perso::ENTETE+512*a.rampes()+4*images;
 if(!images||images>IMAGES_MAX||lireU16(o+18)!=60||a.rampes()>=NB_RAMPES||lireU16(o+22)||o[Perso::ENTETE-1]||debut>=n)return "en-tete";
 for(const char *c=a.nom();*c;c++)if(uint8_t(*c)<32||*c==127)return "nom";  // il ira sur la console
 for(int i=0;i<256*a.rampes();i++)if(a.rampe(0)[i]&0x8000)return "degrade";
 for(uint32_t k=0,vue=0;k<images;k++){
  const uint32_t place=a.place(k);
  if(place==vue)continue;  // la même que la précédente
  vue=place;
  if(place&3||place<debut||place>=n)return "place d'une image";
  if(const char *faute=verifierImage(o+place,o+n,a.rampes()))return faute;
 }
 return nullptr;
}
}
