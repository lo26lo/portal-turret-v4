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
void envoiSynchro(bool oui);  // commande synchro 0|1 : chaque bande derrière le balayage de la dalle (défaut) ou aussitôt
// Lecteur de film (essai) : film charge <octets> reçoit un film OFLM par l'USB
// en PSRAM ; film joue|libre <s> le joue à sa cadence ou au plus vite.
bool filmRecevoir(size_t taille);
void filmJouer(uint32_t ms,bool libre);
// Compositeur (essai) : compo banc chronomètre le compositeur et le banc
// vectoriel 03 sur la pose « pic » des éclats ; compo voir|vecto <s> la montre.
void compoBanc();
void compoVoir(uint32_t ms,bool vectoriel);
void compoEssai();  // compo essai : le partage du travail entre les deux cœurs
