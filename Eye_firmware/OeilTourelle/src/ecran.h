#pragma once
#include "bus.h"
void ecranInit(unsigned horloge=40);  // QSPI en MHz : 40, ou 80 (essai, commande horloge)
void infoEcran();  // horloge et mode d'envoi, pour etat
// La place de l'image, anneau compris, dans le trou où l'écran est monté, plus petit que lui :
// sa taille (1 : tout l'écran) et son centre (en pixels, depuis celui de l'écran).
struct Cadre {float taille=1,x=0,y=0;};
// Dès la prochaine image ; rend ce qui en est possible. `repere` : une ligne claire sur son bord, pendant qu'on la règle.
Cadre cadrer(Cadre c,bool repere);
// L'image tournée par l'écran lui-même, de 0 à 3 quarts de tour dans le sens des aiguilles d'une
// montre (sens.h). Dès la prochaine image, ou avant ecranInit.
void tourner(int quarts);
bool fonduEnCours();
bool preparerImage(int cle,uint32_t t);  // avant chaque image ; faux : rien à dessiner cette fois
void luminosite(uint8_t valeur);
void publier(int id,uint32_t age,const Trame &f,bool noir,bool force);
// Avant de changer cette mémoire, où une animation reçue est écrite (atelier.h) : si l'écran en
// montre une image, il n'y revient plus.
void lacher(const void *debut,size_t taille);
// Temps moyens (µs) par image depuis le dernier appel : dessin, envoi, images.
void tempsRendu(uint32_t &dessin,uint32_t &envoi,uint32_t &images);
void banc();  // chaque étape du rendu chronométrée seule (commande banc)
void essaiNoyaux();  // les noyaux vectoriels face à leur définition (commande noyaux)
void envoiContinu(bool oui);  // commande continu 0|1 : écriture continue (défaut) ou par bandes
void envoiSynchro(bool oui);  // commande synchro 0|1 : chaque bande derrière le balayage de la dalle (défaut) ou aussitôt
#ifdef VECTO_PROFIL
void profil(int id,int ms);
void image(int id,int ms,bool brut);
void temoinEcran(bool oui);
void photo();
#endif
// Lecteur de film (essai) : film charge <octets> reçoit un film OFLM par l'USB
// en PSRAM ; film joue|libre <s> le joue à sa cadence ou au plus vite.
bool filmRecevoir(size_t taille);
void filmJouer(uint32_t ms,bool libre);
