#pragma once
// Waveshare ESP32-S3-Touch-AMOLED-1.32 (N8R8). Entrée logique 3,3 V.
constexpr int DATA_GPIO = 1;        // J1, contact 5. GPIO2 réservé à la microSD.
constexpr bool FIL_GRB = true;      // true = GRB (WS2812), false = RGB
constexpr unsigned LUMIERE_INIT = 120; // 1..255
constexpr int DEPART = 0;          // décalage de la couronne, de 0 à 7
constexpr bool INVERSE = false;    // inverse le sens de numérotation
constexpr bool AUTO_DEMO = true;   // au démarrage, jusqu'à la première trame valide
constexpr bool NOIR_TOTAL = true;  // les 8 LED éteintes coupent aussi la lentille
constexpr unsigned REPOS_MS = 90000; // atténuer une image figée. 0 = désactivé
constexpr unsigned MAX_ID = 54;   // 1 à 39 historiques, puis 15 scènes de jeu
constexpr unsigned MAX_PERSO = 99; // les animations du client : à la place de l'une d'elles, ou de 55 à 99
constexpr unsigned ESSAI = 100;   // celle qu'il vient d'envoyer (atelier.h)
// Intervalle minimal entre deux images (ms) : 16 = 60 images/s au plus. Le suivi,
// les scènes et les clips (60 i/s) sont calculés d'après le temps, pas l'image.
constexpr unsigned IMAGE_MS = 16;
