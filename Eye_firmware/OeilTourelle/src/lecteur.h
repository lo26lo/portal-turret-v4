#pragma once
// Lecteur microSD câblé sur le connecteur J1 (voir DEMARRER.txt, partie 06).
namespace lecteur {
bool brancher();              // monte la carte, faux si elle ne répond pas
void debrancher();
extern const char *const RACINE;
}
