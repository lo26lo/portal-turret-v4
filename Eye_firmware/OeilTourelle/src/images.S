// La banque JPEG des clips 03 à 37 : banque_images.h (7,2 Mo d'assembleur,
// nommé .h pour qu'Arduino le recopie dans le dossier de compilation). La
// variante d'essai du lecteur de film (-DFILM_ESSAI, branche
// claude/oeil-moteur-film) s'en passe pour faire de la place au décodeur
// esp_new_jpeg : les clips y sont absents.
#ifndef FILM_ESSAI
#include "banque_images.h"
#else
.section .rodata.images,"a",@progbits
.balign 4
.global images
images:
.byte 0
#endif
