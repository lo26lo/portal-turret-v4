# Œil AMOLED : moteur « film »

> Branche `claude/oeil-moteur-film`, ouverte le 31.12.2026 pour imaginer un autre moteur de rendu que le dessin vectoriel à l'exécution. Prototype mesuré sur la carte (Waveshare ESP32-S3-Touch-AMOLED-1.32, bus de l'écran à 40 MHz).

## L'idée

Les animations non interactives (clips 01 à 37, scènes 38 à 54) ne dépendent que du temps : leurs images peuvent être **dessinées d'avance, sur ordinateur, à la qualité maximale** (tracés vectoriels de `Sources/`, lissage, dégradés, éclats, halos), puis jouées comme un film. L'œil ne fait plus que décoder, et **le coût ne dépend plus de ce que montre l'image** : 1 551 éclats coûtent autant qu'une pupille immobile. Seul le **suivi**, interactif, reste dessiné en direct par le moteur actuel.

Ce qui existait déjà : Espressif publie **esp_new_jpeg**, un décodeur JPEG qui utilise les instructions SIMD de l'ESP32-S3 (chiffres d'Espressif, sortie RGB565, qualité 60 : 66 images/s en 320 × 240, 36 en 480 × 320, environ 0,18 µs par pixel, contre 0,62 µs pour TJpgDec dans l'œil). Il décode **par blocs de 8 ou 16 lignes**, ce qui permet d'écrire directement dans les tampons DMA de l'écran. Autres pistes regardées : JPEGDEC (bitbank2, SIMD, plus lent par pixel d'après ses mesures publiées), LVGL avec ThorVG pour Lottie (dessin vectoriel à l'exécution, plafonne autour de 25 images/s sur des contenus simples selon Espressif) : écartées pour les scènes lourdes.

## Le prototype

- `libraries/esp_new_jpeg` : le composant espressif/esp_new_jpeg 1.0.2 (en-têtes et bibliothèque ESP32-S3, licence Espressif MIT), bibliothèque Arduino précompilée. Compiler avec `--libraries Eye_firmware/libraries`.
- `ecran.cpp`, lecteur de film : chaque image est un JPEG de 432 × 432 posé sur [17, 449) en x et en y, décodé bloc par bloc dans les tampons DMA (RGB565 dans l'ordre de l'écran), envoyé en écriture continue pendant le décodage de la bande suivante. Ni image entière, ni PSRAM, sauf le film compressé.
- `outil/film.py` : une vidéo (ou des images) → film `OFLM` (en-tête, table des débuts, JPEG ligne de base) ; `outil/envoi_film.py` : envoi par l'USB dans la PSRAM de l'œil (blocs de 4 Ko acquittés), puis lecture.
- Variante d'essai : `-DFILM_ESSAI` (`--build-property compiler.S.extra_flags=-DFILM_ESSAI --build-property compiler.cpp.extra_flags=-DFILM_ESSAI`) retire la banque JPEG des clips actuels (`banque_images.h`, 7,2 Mo d'assembleur, désormais incluse par un petit `images.S`) pour faire de la place au décodeur (73 Ko) : les clips 03 à 37 y sont absents (rouge). Le firmware normal ne change pas : sans `FILM_ESSAI`, il garde la banque et n'inclut pas le décodeur (même taille que sur `main`).
- Commandes : `film charge <octets>`, `film joue <s>` (l'image qui correspond au temps écoulé, au plus vite), `film libre <s>` (toutes les images, au plus vite).

## Mesures (clip 03, 30 images/s, source : la vidéo 466 × 466 de référence)

| Film 432 × 432 | Taille par image | Décodage par image | Cadence |
|---|---|---|---|
| qualité 90, couleurs 4:2:0 | 42 Ko | 31 ms | **29,3 images/s** |
| qualité 80, couleurs 4:2:0 | 29 Ko | 26 ms | **33,9 images/s** |
| qualité 90, couleurs 4:4:4 | 57 Ko | 47 ms | 20,2 images/s |

À comparer, sur la même scène : le banc vectoriel (session web, v2) donne 14,7 images/s au pic (1 551 éclats), 20,8 en pose moyenne (580), 19,2 allégé (800) ; les clips actuels contiennent 14,7 images/s en moyenne (9 à 23 selon le clip), en 192 × 192 agrandi 2,25 fois. Le **compositeur** de la même branche ([oeil-compositeur.md](oeil-compositeur.md)) dessine ce pic en direct à 28,6 images/s, au pixel près comme le banc vectoriel ; le film qualité 85 y fait 22,7 images/s.

Envoi par l'USB : environ 210 Ko/s (essai seulement ; la vraie source sera la microSD).

## Ce qu'il reste à faire

1. **Images de référence** : rendre les 54 animations à partir des tracés (la session web sait les produire en 932 × 932), réduire à 466 avec lissage et tramage fixe pour le RGB565, puis `outil/film.py`. Les vidéos H.264 utilisées ici sont déjà un peu adoucies.
2. **Lecture depuis la microSD** : environ 1,3 Mo/s à 30 images/s en qualité 90 (0,9 en qualité 80), lu par blocs dans un tampon tournant ; à mesurer sur le lecteur SPI de l'œil.
3. **Deux cœurs** : couper chaque image en deux JPEG (haut, bas) décodés en parallèle, chaque bande placée par sa propre fenêtre sous verrou du bus. Visé : 40 à 45 images/s, limité par l'envoi (19 ms pour 432 × 432 à 40 MHz). Dans la variante film, les deux images des clips actuels (148 Ko de mémoire interne) sont inutiles, ce qui fait la place des tampons.
4. **Cadence exacte** (attendre l'heure de chaque image), **fondus** entre film et suivi, **synchro du son** (piste de la même animation).
5. Si le décodage limite encore : qualité 80 ou 85, tables de Huffman optimisées (déjà), sous-échantillonnage 4:2:0 (déjà).
