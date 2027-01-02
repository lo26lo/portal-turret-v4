#pragma once
// L'œil sur PC : le moteur de la carte, avec les mêmes tampons que dans ecran.cpp, et l'anneau.
// En plein écran, ou à la taille et à la place que donne la commande cadre (ecran.cpp).
#include "../OeilTourelle/src/pose.h"
#include "../OeilTourelle/src/anneau.h"
#include <algorithm>
#include <memory>
#include <vector>
using Image=std::vector<uint16_t>;
constexpr int COTE=466,ECLATS=vecto::ECLATS_MAX,PLACES=3*ECLATS;  // comme ecran.cpp
struct Oeil {
 Image anneau=Image(COTE*COTE);
 std::unique_ptr<vecto::Moteur> moteur{new vecto::Moteur};
 std::unique_ptr<vecto::Brouillon[]> brouillons{new vecto::Brouillon[2]};
 std::vector<uint16_t> liste=std::vector<uint16_t>(PLACES);
 std::unique_ptr<uint8_t[][2]> etendue{new uint8_t[ECLATS][2]};
 static constexpr auto SEUL=[](auto &&f,auto &&g){f();g();};
 // La banque que node outil/vecto.cjs <dossier> écrit, pour les clips ; rien pour le reste.
 explicit Oeil(const uint8_t *banque=nullptr){
  static const uint32_t vide[2*vecto::CLIPS+2]={};
  moteur->init(vecto::Banque{banque?banque:reinterpret_cast<const uint8_t*>(vide)},brouillons.get(),liste.data(),PLACES,etendue.get(),ECLATS);
  cadrer(1,0,0);
 }
 void cadrer(float taille,float x,float y){moteur->cadrer(taille,233+x,233+y);vecto::anneau(anneau.data(),taille,233+x,233+y);}
 void suivi(const regard::Pose &p){vecto::poserSuivi(moteur->pose,p);moteur->preparer(SEUL);}
 void anneauLed(const Trame &t){vecto::poserAnneau(moteur->pose,t);moteur->preparer(SEUL);}
 void perso(const vecto::Perso &a,int k){moteur->preparer(a,k,SEUL);}
 bool scene(int id,unsigned ms){if(!vecto::poserScene(moteur->pose,id,ms))return false;moteur->preparer(SEUL);return true;}
 // L'image préparée : les lignes [y, y+n), colonnes [x0, x1), ou en entier.
 void lignes(uint16_t *d,int y,int n,int x0,int x1)const{moteur->lignes(d,anneau.data(),y,n,x0,x1);}
 void entiere(Image &i)const{i.resize(COTE*COTE);lignes(i.data(),0,COTE,0,COTE);}
};
