#pragma once
// Ce que le moteur (vecto.h) lit, tel que c'est écrit : la banque des clips 01 à 37 (écrite par
// outil/vecto.cjs) et les animations faites dans le client (par eye_frames.py, dans turret_app).
// Une image commence par seize bits : 1 un iris, 2 des volets, 4 trente fentes différentes au
// lieu d'une, 8 des éclats, 16 des fentes sans bout crème, et dans une animation reçue seulement
// 32 des volets de scène (une courbe libre), 64 pas de lentille, 128 un iris aplati de côté.
// Puis tout cela dans cet ordre, et les formes de quatre couches : Moteur::lire.
#include <stdint.h>
namespace vecto {
constexpr int NB_FORMES=224;   // au plus par image (les éclats à part)
constexpr int NB_POINTS=184;   // au plus par forme
constexpr int ECLATS_MAX=1600; // au plus par image
constexpr int NB_RAMPES=9,REFLET=NB_RAMPES-1;  // celles de la banque ou d'une animation reçue, puis l'éclat transparent des scènes
enum Type {LUEUR=1,DISQUE,ANNEAU,TRAIT,POLY,DEGRADE,FOND};

inline int16_t lire16(const uint8_t *p){return *reinterpret_cast<const int16_t*>(p);}  // tout est à une adresse paire
inline uint16_t lireU16(const uint8_t *p){return *reinterpret_cast<const uint16_t*>(p);}
inline uint32_t lire32(const uint8_t *p){return lireU16(p)|(uint32_t(lireU16(p+2))<<16);}

// La banque : pour chaque clip 1 à 37, le nombre d'images et la table de leurs
// débuts, à 60 images par seconde ; puis les rampes des dégradés (64 couleurs).
constexpr int CLIPS=37;
struct Banque {
 const uint8_t *o=nullptr;
 int images(int clip)const{return int(lire32(o+8*(clip-1)));}
 uint32_t place(int clip,int k)const{return lire32(o+lire32(o+8*(clip-1)+4)+4*k);}
 int rampes()const{return int(lire32(o+CLIPS*8+4));}
 const uint16_t *rampe(int i)const{return reinterpret_cast<const uint16_t*>(o+lire32(o+CLIPS*8)+512*i);}
};
// Une animation faite dans le client (onglet Eye studio) : un fichier, avec ses propres rampes.
// Vérifié une fois pour toutes (perso.h) avant d'être dessiné : Moteur::lire le croit sur parole.
struct Perso {
 static constexpr uint32_t ENTETE=48;
 const uint8_t *o=nullptr;
 uint16_t tour=0;              // jamais le même pour deux contenus : ses images en tirent leur empreinte
 explicit operator bool()const{return o;}
 int numero()const{return o[6];}
 uint32_t taille()const{return lire32(o+8);}
 int images()const{return lireU16(o+16);}  // à 60 par seconde
 uint32_t duree()const{return uint32_t(images())*1000/60;}
 const char *nom()const{return reinterpret_cast<const char*>(o+24);}
 int rampes()const{return lireU16(o+20);}
 const uint16_t *rampe(int i)const{return reinterpret_cast<const uint16_t*>(o+ENTETE+512*i);}
 uint32_t place(int k)const{return lire32(o+ENTETE+512*rampes()+4*k);}
};
}
