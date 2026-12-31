#pragma once
// Waveshare ESP32-S3-Touch-AMOLED-1.32 (N8R8). Entrée logique 3,3 V.
constexpr int DATA_GPIO = 1;        // J1, contact 5. Alternative GPIO2, contact 6.
constexpr bool FIL_GRB = true;      // true = GRB (WS2812), false = RGB
constexpr unsigned LUMIERE_INIT = 120; // 1..255
constexpr unsigned ORIENTATION = 0xC0; // comme la démo Waveshare. 0x00 pour tourner de 180°.
constexpr int DEPART = 0;          // décalage de la couronne, de 0 à 7
constexpr bool INVERSE = false;    // inverse le sens de numérotation
constexpr bool AUTO_DEMO = true;   // au démarrage, jusqu'à la première trame valide
constexpr bool NOIR_TOTAL = true;  // les 8 LED éteintes coupent aussi la lentille
constexpr unsigned REPOS_MS = 90000; // atténuer une image figée. 0 = désactivé
// Lecteur microSD facultatif, bus SDMMC à un fil de données.
constexpr int SD_CLK = 43;         // J1, contact 11 (TXD)
constexpr int SD_CMD = 44;         // J1, contact 12 (RXD)
constexpr int SD_D0 = 2;           // J1, contact 6
constexpr unsigned MAX_ID = 39;   // 37 clips et deux enchaînements
