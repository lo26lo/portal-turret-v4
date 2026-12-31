#pragma once
#include <stddef.h>
#include <stdint.h>
// Animations supplémentaires sur carte microSD (facultative).
namespace carte {
constexpr int PREMIER=100;    // numéro interne de la première animation
constexpr int MAXIMUM=200;    // fichiers pris en compte
// Cherche la carte et relit la liste. Faux si aucune carte n'est lisible.
bool chercher();
int nombre();
const char *nom(int i);
uint32_t duree(int i);
int trouver(const char *nom); // rang, -1 si absente
bool ouvrir(int i);           // prépare l'animation i
bool ouverte();               // faux dès qu'une lecture a échoué
void fermer();
int indice(uint32_t age);     // image à montrer à cet âge
const uint8_t *lire(int image,size_t &taille); // JPEG entier, nul si échec
}
