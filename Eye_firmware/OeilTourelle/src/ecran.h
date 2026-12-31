#pragma once
#include "bus.h"
void ecranInit(unsigned horloge=40);  // QSPI en MHz : 40, ou 80 (essai, commande horloge)
void infoEcran();  // horloge et mode d'envoi, pour etat
bool fonduEnCours();
void preparerImage(int cle,uint32_t t);
void luminosite(uint8_t valeur);
void publier(int id,uint32_t age,const Trame &f,bool noir,bool force);
// Temps moyens (µs) par image depuis le dernier appel : dessin, envoi, images.
void tempsRendu(uint32_t &dessin,uint32_t &envoi,uint32_t &images);
void banc();  // chaque étape du rendu chronométrée seule (commande banc)
void envoiContinu(bool oui);  // commande continu 0|1 : écriture continue (défaut) ou par bandes
