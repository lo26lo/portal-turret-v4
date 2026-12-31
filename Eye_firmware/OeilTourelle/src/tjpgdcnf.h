/*----------------------------------------------*/
/* TJpgDec System Configurations R0.03          */
/*----------------------------------------------*/
// Réglages de l'œil, au lieu du sdkconfig d'ESP-IDF. tjpgd.c et tjpgd.h sont
// ceux du composant espressif/esp_jpeg 1.3.1, sans modification. Le paquet
// Arduino utilise la version en ROM de l'ESP32-S3 (CONFIG_JD_USE_ROM) : plus
// ancienne, sans décodage rapide, et sortant du RGB888 converti ensuite.

// Le décodage des clips est sur le chemin de chaque image : optimisé pour la vitesse.
#pragma GCC optimize("O2")

// La ROM contient aussi jd_prepare et jd_decomp (ancienne version, autre
// structure JDEC) : ceux-ci portent un autre nom.
#define jd_prepare oeil_jd_prepare
#define jd_decomp  oeil_jd_decomp

#define JD_SZBUF           512  // tampon de lecture du flux
#define JD_FORMAT          1    // sortie RGB565, comme l'attend le rendu
#define JD_USE_SCALE       0    // pas de réduction à la volée
#define JD_TBLCLIP         1    // saturation par table (un peu plus rapide, 1 Ko)
#define JD_FASTDECODE      2    // Huffman par table : le plus rapide (6 Ko de plus)
#define JD_DEFAULT_HUFFMAN 0    // les images ont leurs tables
