# Œil AMOLED : compositeur 2.5D

> Branche `claude/oeil-moteur-film`, 01.01.2027. Prototype mesuré sur la carte (Waveshare ESP32-S3-Touch-AMOLED-1.32, bus de l'écran à 40 MHz), sur la pose la plus lourde de l'œil : le pic des éclats (clip 03 à 967 ms, 1 551 éclats).

> **Depuis le soir du 01.01.2027**, ce prototype est absorbé par le moteur actuel, qui dessine tout ce que montre l'œil : [oeil-moteur.md](oeil-moteur.md). Il en reste le rangement par tranches et les polygones des éclats (`compositeur.h`, appelé par `vecto.h`). Le banc, ses commandes `compo`, `scene_eclats.h`, `epreuve.h`, `poseBanc.h` et `tests/compositeur.cpp` sont retirés ; leur dernière version est au commit `9a7c3ea`. La suite de cette page décrit le prototype tel qu'il était.

## L'idée

Une image est une **pile de couches** composée bande par bande dans la mémoire interne, sans jamais d'image entière :

- le **fond** : l'anneau fixe (jamais redessiné hors du disque), le halo (dégradé radial lu dans une table), le verre (mis en cache, il ne bouge pas pendant la pose) ;
- les **formes** : des polygones convexes lissés, chacun avec une couleur, une opacité, et un mode (ajouté ou posé dessus).

Une fois par image, le compositeur **range les formes par tranche de 16 lignes** (un tri par comptage qui garde l'ordre de superposition, 0,7 ms pour 1 551 éclats). Les tranches tombent sur les demi-bandes du disque (20, 36, 52…) : chaque cœur compose la sienne avec ses seules formes, sans rien partager, et une forme n'est mise en place deux fois que si elle est à cheval sur deux tranches.

C'est la façon de faire des moteurs regardés (voir [oeil-moteur-film.md](oeil-moteur-film.md)) : Slint et LVGL dessinent aussi par bandes dans de petits tampons, Arm-2D compose des couches dans un tampon partiel. Ici, tout est taillé pour l'œil : disque de 426 px, deux cœurs, écran QSPI.

## Le banc : même pose, même image que le banc vectoriel

La pose et ses données viennent telles quelles du banc vectoriel 03 v2 (`epreuve.h`, `poseBanc.h`, `outil/pose-banc.cjs`). Chaque éclat est une traînée (triangle ajouté) et un corps (quadrilatère, ajouté ou posé dessus) : 3 102 polygones.

Le compositeur lisse exactement comme le banc vectoriel : deux sous-lignes par ligne, couverture au seizième de pixel, mêmes arrondis. **Les deux moteurs donnent la même image au pixel près** :
- sur la carte, l'empreinte du disque entier est identique (`identique=oui`) ;
- sur le PC, `tests/compositeur.cpp` compare chaque pixel sur l'image entière, le disque en demi-bandes, les bandes plein écran et 1 500 fenêtres au hasard, avec et sans le cache du verre.

Seule la vitesse les sépare.

## Mesures sur la carte (`compo banc`, `compo voir`)

| Pose « pic », 1 551 éclats | Banc vectoriel v2 | Compositeur |
|---|---|---|
| Dessin du disque, un cœur | 82,1 ms | **59,1 ms** |
| Dessin du disque, deux cœurs | 61,7 ms | **32,3 ms** |
| Fond seul, un cœur | 21,0 ms | 15,2 ms |
| Image à l'écran (dessin et envoi) | 65,0 ms, 15,2 images/s | **37,0 ms, 27,0 images/s** |

Sur la même pose, le film JPEG qualité 85 décode en 40,5 ms (22,7 images/s). Le compositeur va plus vite, avec l'image vectorielle exacte, sans artefact JPEG ni stockage. Les 27 images/s sont confirmées à l'écran (`compo voir 6`).

Plus tard le même jour, deux corrections du firmware normal lui ont aussi profité (réveil immédiat après chaque envoi, inversion des octets en vectoriel, voir `Eye_firmware/TECHNIQUE.txt`, CADENCE) : 55,9 ms sur un cœur, 30,7 ms sur deux, **35,0 ms par image, 28,6 images/s**, même empreinte.

## Ce qui a compté

1. **La boucle des pixels en registres.** Le pixel partiellement couvert était d'abord une fonction lambda, sans doute non développée (inlinée), qui relisait ses variables en mémoire. Écrite en boucle simple, le dessin sur un cœur passe de 77,5 à 61,2 ms. Ensuite, une table de 33 niveaux atténués par teinte remplace le calcul de l'atténuation.
2. **Deux cœurs sans travail en double.** Le banc vectoriel fait dessiner aux deux cœurs les lignes paires et impaires de chaque bande, et chacun refait la mise en place de chaque éclat. Avec les tranches, chaque forme n'est mise en place qu'une fois.
3. **Une copie du rendu en IRAM pour le cœur 0.** Les deux cœurs dessinant ensemble, chacun allait **un quart moins vite** : ils se disputent le cache d'instructions de la flash (16 Ko, partagé).
   - Avec une longue boucle de calcul pur sur le cœur 0, le cœur 1 ralentit de 16 % si la boucle tourne depuis la flash, et de 0 % depuis l'IRAM.
   - Avec le même code de polygones sur les deux cœurs, le ralentissement était de 25 %, et il était le même pour le moteur vectoriel.
   - Désormais le cœur 0 exécute sa copie en IRAM (`PolyIram`, 8 Ko) et le cœur 1 la sienne en flash (`compo::Direct`). Deux cœurs : de 39,0 à 32,3 ms, soit ×1,83 au lieu de ×1,49.
4. Le verre en cache (−2,7 ms sur un cœur), le halo lu dans sa table sans branchement, les tables recopiées en mémoire interne.

## Ce qui n'a pas marché

- **Tout le rendu en IRAM, pour les deux cœurs** : aucun gain (ils se disputent alors l'IRAM). Seule la copie séparée par cœur paie.
- **Tout développer dans une seule fonction** (une seule copie par cœur) : faute de registres, chaque cœur va 11 % moins vite. D'où le fond et les polygones gardés en fonctions séparées, en deux exemplaires.
- **Fenêtres serrées** (chaque bande n'envoie que la corde du disque : 16 % de pixels en moins) : +1 ms par image au premier essai. Je l'avais attribué aux commandes de fenêtre ; la vraie cause, trouvée ensuite, était le réveil tardif de la boucle après chaque envoi (0,5 ms par bande). Une fois corrigé, c'est devenu l'envoi normal, et la commande `serre` a disparu.
- Copier les éclats en mémoire interne : gain négligeable.

## Utiliser

- Variante d'essai, comme le lecteur de film : `-DFILM_ESSAI` (voir [oeil-moteur-film.md](oeil-moteur-film.md)). Le firmware normal n'inclut ni le compositeur ni le banc vectoriel.
- Commandes (115200 bauds) :
  - `compo banc` : empreintes des deux moteurs, puis dessin sur un et deux cœurs, fond seul et image à l'écran, pour chacun ;
  - `compo voir <s>` / `compo vecto <s>` : la pose à l'écran par le compositeur ou par le banc vectoriel, avec la cadence ;
  - `compo essai` : le partage entre les deux cœurs (cœur 1 seul, avec le cœur 0, attente, boucle flash contre IRAM).
- Sur le PC : `g++ -std=c++17 -O2 tests/compositeur.cpp OeilTourelle/src/masque.S -o compositeur && ./compositeur` (ou MSVC, `masque.S` converti en C).
- Fichiers : `compositeur.h` (le moteur : rangement, polygones, mélanges), `scene_eclats.h` (la scène d'essai : fond, éclats), `ecran.cpp` (copie IRAM, bancs).

## Suite

1. **Le rendu actuel : fait**, mais autrement que prévu. La copie en IRAM a d'abord donné au suivi 32,1 → 26,3 ms par image et à la scène 45 42,4 → 33,6 ms (36 et 28 images/s comptées par l'œil ; les « 38 » et « 30 » du commit 432730e oubliaient la préparation et la boucle). Elle a été retirée le même jour : une fois le suivi et les scènes dessinés par pavés, presque tout est copie de mémoire, et elle n'apportait plus que 4 à 7 %, pour 9 Ko.
2. **Une vraie animation** : calculer les éclats à chaque image sur l'œil (le nuage de `pose-banc.cjs`, 1 650 particules, peu de calcul) au lieu d'une pose figée ; la couche des paupières pour la pose moyenne.
3. **Plus beau que le banc vectoriel**, avec le temps gagné : quatre sous-lignes, traînées en dégradé, halos en sprites.
4. **Régions modifiées** : fait pour tout (`vue`, `rafraichirDisque`, empreintes), 59 images/s en suivi.
5. Compositeur et film ne s'excluent pas. Le compositeur convient aux couches interactives et paramétrées, le film aux scènes très chargées rendues d'avance. Un film peut devenir une couche du compositeur.
