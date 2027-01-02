#pragma once
// Les animations faites dans le client (onglet Eye studio). Celle qu'il vient d'envoyer par
// l'USB est à l'essai, en PSRAM, sous le numéro ESSAI ; celles que l'œil garde sont dans sa
// flash (reserve.h), sous un numéro de 1 à MAX_PERSO, où elles remplacent ce qu'il y avait.
//
// La console, et ce qu'elle répond :
//   atelier                     ATELIER LISTE <combien> <octets libres> <octets en tout>, puis
//                               ATELIER <numéro> <images> <octets> <nom> pour chacune, ATELIER FIN
//   atelier recevoir <octets>   ATELIER PRET ; puis le fichier (perso.h), par blocs de 2 Ko, deux
//                               au plus en route, chacun rendu par un « + » ; ATELIER OK <images> <nom>
//   atelier direct <octets>     de même, sans fondu : pour voir ses réglages pendant qu'on les fait
//   atelier garder <numéro>     ATELIER GARDEE <numéro> <octets libres>
//   atelier effacer <numéro>    ATELIER EFFACEE <numéro> <octets libres>
// et toujours ATELIER NON <raison> si cela ne va pas.
#include <stddef.h>
#include "config.h"
#include "format.h"
namespace atelier {
void ouvrir();                            // au démarrage
const vecto::Perso *trouver(int numero);  // celle qui porte ce numéro, ou nullptr
int suivante(int numero);                 // le premier numéro gardé après celui-là, ou 0
void lister();
void attendre(size_t taille,bool direct); // atelier recevoir, atelier direct
bool enReception();                       // tout ce qui arrive est pour recevoir()
bool recevoir();                          // vrai : l'animation à l'essai vient de changer
bool enDirect();                          // elle est venue par atelier direct
void garder(int numero);
bool effacer(int numero);
}
