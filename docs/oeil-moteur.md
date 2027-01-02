# Œil AMOLED : le moteur de rendu

> Écrit le 01.01.2027, complété le 02.01.2027 (taille et sens de l'image, animations du client), branche `claude/oeil-moteur-film`. Tout est mesuré sur la carte : Waveshare ESP32-S3-Touch-AMOLED-1.32, écran 466 × 466, bus à 40 MHz.

L'évolution des images par seconde et tous les choix, avec leur raison : [oeil-statistiques.html](oeil-statistiques.html), une page à ouvrir dans un navigateur.

## En bref

Un seul moteur dessine **tout** ce que montre l'œil, en direct et en pleine définition : les clips 01 à 37, les scènes 40 à 54, le suivi du regard et les couleurs de l'anneau de LED. Plus aucune photo ni vidéo dans le firmware. Il dessine aussi les animations faites dans le client, et à la taille du trou où l'écran est monté.

| | Avant (01.01.2027 au matin) | Maintenant (02.01.2027) |
|---|---|---|
| Clips 03 à 37 | 1 397 JPEG de 192 × 192, agrandis 2,25 fois ; 9 à 23 images/s | dessinés en 466 × 466, **56,9 images/s en moyenne**, 49 pour le plus lent |
| Scènes 40 à 54 | images du regard décalées ; 49 à 59 images/s | **59 images/s**, toutes |
| Suivi | images du regard décalées ; 59 images/s | 59 images/s, iris et volets recalculés à chaque image |
| Tour du disque | escalier d'un pixel | bord lissé |
| Application en flash | 8,27 Mo | **5,67 Mo**, et 2,2 Mo réservés aux animations du client |
| Mémoire interne libre | 43 Ko | 58 Ko |

La dalle relit sa mémoire 59 fois par seconde : au-delà, rien ne se verrait.

## Ce que contient une image

Une image, c'est une **base** que le moteur sait dessiner (le fond, l'iris à 30 fentes, la lentille, les deux volets), décrite par 74 à 250 octets, et une **liste de formes** posées dessus en quatre couches : après l'iris, après la lentille, après les volets, après les éclats. Les formes : lueur, disque, anneau, trait, polygone, polygone en dégradé, fond. Les éclats des clips 03 et 13 (jusqu'à 1 550 à la fois) ont leur propre format, 8 octets chacun.

Elle vient de l'un de ces trois endroits :

- **la banque** (`vecto_banque.h`, 4,8 Mo), pour les clips : 5 982 images, 60 par seconde de clip, notées d'avance par `outil/vecto.cjs` ;
- **un fichier du client** (`perso.h`), pour les animations de l'[atelier](oeil-atelier.md) : des images écrites comme celles de la banque ;
- **une pose** (`pose.h`), pour le reste : quelques réglages (regard, humeur, ouverture, scène à tel instant, couleurs des LED), dont la carte tire la même description au moment de dessiner.

### Changer une animation

- **Un clip** : modifier son programme de dessin dans `Sources/vectoriel.js`, puis `node outil/vecto.cjs` (Node.js seul, rien à installer) et recompiler. L'outil exécute ce programme 60 fois par seconde de clip avec une plume qui note au lieu de peindre, et réécrit la banque et le catalogue (`catalogue.h`, noms et durées).
- **Une scène** : modifier ses gestes dans `Sources/jeu.js`, puis `node Sources/partition.cjs`, qui réécrit `partitionJeu.h` (17 réglages, 60 fois par seconde).

Une image coûte un demi-kilo-octet en général, 5 Ko au plus, 13 Ko au plus fort des éclats. Il reste 350 Ko dans la partition de l'application : pour ajouter une animation, l'[atelier du client](oeil-atelier.md) est plus simple, et elle a sa propre partition.

## Le dessin

`vecto.h` décide où chaque couche commence et s'arrête ; tout ce qui se fait au pixel est dans des **noyaux** de quelques instructions.

- **Par rangées de quatre lignes**, une couche après l'autre, avec 15 bits par canal. Le RGB565 de la dalle n'apparaît qu'à la fin, avec une trame ordonnée 4 × 4 posée une seule fois : pas de bandes dans les dégradés.
- **Les noyaux existent deux fois** : en C++ ordinaire dans `noyaux.h`, qui fait foi et sert sur PC, et en instructions vectorielles de l'ESP32-S3 dans `noyaux.S`, huit pixels à la fois. La commande `noyaux` (variante de mesure) les compare sur la carte, au bit près.
- **Le code et les tampons sont en mémoire interne** (IRAM : 22 Ko de dessin). Depuis la flash, ils ne tiennent pas dans les 16 Ko de cache d'instructions, que les deux cœurs se partagent.
- **Deux cœurs**, chacun sa moitié de bande, sans état commun.
- **Un pixel ne dépend jamais de la fenêtre où il est dessiné.** L'écran n'est redessiné que par morceaux : si un pixel changeait selon le morceau demandé, il laisserait des traces. C'est la règle à ne pas casser, et ce que `tests/vecto.cpp` vérifie d'abord.

## La taille et la place de l'image

L'écran est un peu plus grand que le trou où il est monté. `Moteur::cadrer(échelle, x, y)` donne au moteur une taille et un centre ; tout en découle au moment de dessiner, formes, dégradés, éclats et bague. Ce n'est pas une image que l'on rétrécit : elle reste aussi nette.

- Le disque qui bouge reste toujours sur l'écran : à 93,5 %, l'image peut aller de 13 pixels de chaque côté ; à 100 %, elle ne bouge pas.
- À 100 %, au milieu, chaque pixel est le même qu'avant ce réglage (5 171 images comparées).
- Pendant le réglage, `anneau.h` dessine une ligne verte sur le bord de l'image, pour le voir s'approcher de celui du trou. La commande `cadre` retient le réglage trois secondes après le dernier changement.

## Les animations du client

Le [client](oeil-atelier.md) dessine ses animations avec les formes du moteur et envoie un fichier, que l'œil joue tel quel. Trois fichiers du firmware s'en occupent :

- `atelier.cpp` : l'échange par l'USB, par blocs de 2 Ko que l'œil rend un à un, 120 à 300 Ko/s. Celle qu'on vient d'envoyer est à l'essai, en PSRAM.
- `perso.h` : le format, et sa vérification. Le moteur suit sans rien contrôler les longueurs écrites dans une image : **tout le fichier est donc vérifié une fois, avant qu'il en reçoive une seule**.
- `reserve.h` : celles que l'œil garde, dans leur partition de 2,2 Mo. Pas de table à tenir à jour : chaque fichier commence au début d'un secteur, ses quatre premiers octets s'écrivent en dernier, et celui qu'il remplace ne s'efface qu'après. Une coupure de courant n'abîme que ce qui s'écrivait.

Un numéro gardé passe avant celui du firmware, partout où un numéro se donne.

## L'écran

`ecran.cpp` n'envoie que ce qui change, en deux temps :

1. `Moteur::vue()` dit, bande par bande, entre quelles colonnes il peut y avoir du nouveau. Une bande inchangée n'est même pas dessinée.
2. Une fois dessinée, la bande est serrée sur les colonnes de huit pixels dont l'**empreinte** a changé (`vecto::expedier`).

Chaque bande part juste derrière la relecture de la dalle (broche TE) : jamais le haut d'une image et le bas d'une autre. D'une animation à l'autre, un fondu de 220 ms part de la dernière image montrée.

### Tourner l'image

C'est un réglage de l'écran, pas du moteur. Son registre `36h` dit dans quel sens il range les pixels qu'il reçoit : tourner l'image, c'est changer cette valeur et l'endroit où commence l'image dans sa mémoire (`sens.h`). Commande `tourner 0`, `90`, `180` ou `270` ; l'œil la retient. Les fichiers du moteur n'ont pas changé d'un octet.

> [!WARNING]
> Turn the mount rather than the picture. At 0°, the picture stands upright with the USB socket at the bottom. At 90° and 270°, fast blinks and busy animations can show a small step on moving edges. At 0° and 180°, they almost never do.

Sur la tourelle, l'image reste donc à 0° : c'est le support qui a été redessiné, la prise USB en bas (décision du 02.01.2027).

Ce registre ne change pas une chose : la dalle se relit toujours ligne par ligne, dans le même sens du verre. Quand l'image tourne, cette relecture la parcourt donc autrement, et c'est l'envoi qui s'y adapte :

| Sens | La relecture parcourt l'image | L'envoi |
|---|---|---|
| 0° | de bas en haut | les bandes de bas en haut, derrière elle |
| 180° | de haut en bas | les bandes de haut en bas |
| 90° et 270° | d'un côté à l'autre | en deux moitiés, gauche et droite, chacune dès qu'elle a été relue |

À 90° et 270°, une image où tout le disque change, comme au milieu d'un clignement, n'a pas le temps de partir en deux moitiés : l'envoyer prend 16,7 ms, et la dalle repasse toutes les 16,95. Elle part d'un seul tenant, sans attendre. Une petite marche peut alors se voir sur un bord qui bouge, le temps d'une relecture. À 0° et 180°, la même image a près de deux relectures pour partir, et rien ne se voit.

Une image réduite s'envoie plus vite, et cela arrive moins. Sur les 13 clips les plus chargés, à 90° :

| Taille de l'image | Images qui n'ont pas pu rester derrière la relecture | Images/s |
|---|---|---|
| 100 % | 94 % | 54,5 |
| 95 % | 77 % | 57,3 |
| 90 % | 44 % | 58,0 |

Couper l'image en trois bandes ou plus n'aide pas. Chaque morceau coûte 80 µs d'adresses : à trois bandes, tout le disque demande 19 ms, plus qu'une relecture, et la simulation tombe à une image sur deux.

## Mesures

Images par seconde comptées par l'œil (`etat`). Suivi, clips et scènes : firmware normal du 02.01.2027, 3 s par animation. Le reste : relevés du 01 et du 02.01.2027, 2 s par animation.

| Animation | Images/s |
|---|---|
| Suivi en mouvement | 59,0 |
| Scènes 40 à 54 | 59,0 à 60,4 |
| Clips 01, 02, 04 à 08, 10 à 12, 14 à 19, 23 à 25, 27, 34, 35 | 57 à 60 |
| Clips 21, 22, 26, 28 à 32, 36, 37 | 55 à 57 |
| Clips 09, 13 | 53 à 54 |
| Clip 33 (Déclic) | 51,4 |
| Clip 20 (Vortex, 160 formes par image) | 50,3 |
| Clip 03 (Éclats, jusqu'à 1 554 formes) | 49,1 |
| Pendant un fondu (220 ms) | environ 30 |
| Animations du client (celles essayées) | 46 à 63 |
| À 93,5 % : clips 03, 13, 20, 33 | 52,9 ; 53,9 ; 55,5 ; 54,7 |
| À 93,5 % : scènes 45 et 54, suivi | 59,1 ; 59,1 ; 59,4 |
| Suivi, pendant que la taille change | 45,8 |

### Selon le sens de l'image

Relevé du 02.01.2027 avec la variante de mesure, 2 s par animation. Le firmware normal donne les mêmes chiffres aux quatre sens, sur les animations essayées.

| | 0° | 90° |
|---|---|---|
| Suivi | 59,3 | 59,0 |
| Scènes 40 à 54 | 59,1 | 59,0 |
| Clips 01 à 37 | 56,7 (le plus lent : 45,6) | 56,0 (le plus lent : 50,0) |
| Images qui n'ont pas pu rester derrière la relecture : suivi | aucune | aucune |
| … scènes | 2 sur 2 149 | 63 sur 2 166, pendant les clignements |
| … clips | 46 sur 4 939 | 2 892 sur 4 873 |

À 90°, il s'agit des images où tout le disque change : 03, 06, 09, 15 à 17, 19, 20, 22, 26, 30 à 32 presque en entier, 11, 13, 21, 24, 28, 29, 33, 34, 36 et 37 plus d'une fois sur deux, les autres de temps en temps, comme au passage de la paupière (01, 02, 12 et 35 jamais, ou presque). 180° se comporte comme 0°, et 270° comme 90°.

L'image la plus lourde (clip 03 à 967 ms, 1 551 éclats) demande 38,6 ms sur deux cœurs, préparation comprise : environ 25 images/s à cet instant. Le prototype « compositeur » la dessinait en 30,7 ms, mais ne savait dessiner qu'elle.

Fidélité au dessin d'origine : les 15 scènes sont à 47,9 dB en moyenne (41,7 pour la pire) du rendu de Chrome ; au-delà de 40, l'écart ne se voit pas. Les clips sont entre 32 et 35 dB de leurs films de référence, des JPEG, ce qui plafonne le chiffre.

## Vérifier

**Sur PC**, `bash tests/test.sh` (g++ et Node.js, une minute, sous Linux ou dans Git Bash). `tests/vecto.cpp` prend toutes les animations, le suivi, des poses au hasard, des tailles au hasard et le passage d'un mode à l'autre, et contrôle :

- que n'importe quelle fenêtre donne les mêmes pixels que l'image entière (52 224 fenêtres) ;
- qu'un écran mis à jour comme le fait `ecran.cpp` montre toujours l'image juste (17 721 images) ;
- que de petits changements d'un bloc de pixels changent toujours son empreinte (3 millions d'essais) ;
- que 3 200 fichiers d'animation abîmés au hasard sont refusés, ou dessinés sans lire ni écrire à côté (vérifié aussi sur 38 400 avec AddressSanitizer).

`tests/sens.cpp` range l'image dans un écran imité, avec les limites mesurées sur le vrai : dans les quatre sens, chaque pixel arrive à sa place, et rien d'autre n'est touché.

`tests/reserve.cpp` garde, remplace et efface 11 410 animations sur une flash imitée, avec 2 363 coupures de courant au pire moment : rien de perdu, sauf 238 animations en cours de déplacement, quand la place manquait.

**Sur l'œil**, avec la variante de mesure, `--build-property compiler.cpp.extra_flags=-DVECTO_PROFIL` en plus de la ligne de compilation de `TECHNIQUE.txt` :

| Commande | Ce qu'elle fait |
|---|---|
| `noyaux` | compare chaque noyau vectoriel à sa définition, et donne son coût en cycles |
| `temoin 1` … `temoin 0` | tient en PSRAM une copie de ce que reçoit l'écran, la compare à chaque image à l'image entière, puis donne le bilan |
| `profil N ms` | le temps de chaque étape pour une image d'un clip ou d'une scène |
| `image N ms`, `brut N ms` | une image telle que l'œil la dessine : empreinte de chaque ligne, ou pixels |
| `photo` | ce que l'écran a reçu, pixel par pixel (avec `temoin 1`) |

**À lancer dans cet ordre** après avoir touché aux noyaux : `noyaux` d'abord. Une erreur dans l'empreinte ou l'envoi laisse des traces à l'écran que rien d'autre ne signale.

Derniers résultats (02.01.2027) : 0 écart sur les 28 noyaux ; 4 722 images vérifiées par l'œil, à quatre tailles et pendant qu'on se servait de l'atelier, 0 pixel faux ; 52 images comparées au PC, 9 lignes sur 24 232 diffèrent d'un pixel, de deux niveaux au plus (les arrondis des nombres à virgule).

Pour la rotation, la mémoire de l'écran a été relue après une image entière : celle qu'il a tournée lui-même est identique, ligne par ligne, à une image tournée d'avance par le calcul, à 90°, 180° et 270°. L'œil a aussi vérifié 1 039 images à ces trois angles pendant que les animations défilaient : 0 pixel faux.

## Pièges rencontrés

- **Une marche sur la paupière à 90°** (signalée par l'utilisateur). J'avais calculé que la relecture ne couperait que 4 % de l'image, tout au bord ; mesuré, c'était 15 %, et jusque sur la paupière. D'où l'envoi en deux moitiés.
- **L'écran n'atteint pas ses dernières lignes quand l'image est tournée d'un quart.** L'adresse `2Bh` s'arrête à 465, alors que l'image va jusqu'à 471 ou 473. Au-delà, il revient au début de la fenêtre et écrase le bord d'en face. Ces 6 ou 8 lignes partent donc par l'autre bout, en sens inverse (`sens::revers`).
- **La fiche du CO5300 (V0.01) ne dit pas qu'il sait échanger lignes et colonnes** : le bit 5 de `36h` y manque, mais il marche. J'en avais conclu à tort que l'écran ne savait faire que le demi-tour.
- **Traces sur le tour du disque** (signalées par l'utilisateur). Une instruction oubliée dans le noyau de l'empreinte : une colonne sur deux passait pour inchangée. D'où la commande `temoin` et l'ordre ci-dessus.
- **Une empreinte trop faible.** Elle traitait chaque colonne de pixels à part, sur 16 bits : deux pixels l'un sous l'autre pouvaient changer sans qu'elle change (12 fois sur 36,7 millions de blocs modifiés). L'œil l'a vu lui-même, une image sur 923. L'état tourne maintenant d'un octet à chaque ligne, ce qui mêle les colonnes voisines, pour le même coût. Le test d'alors ne l'aurait pas trouvé : l'épreuve directe a été ajoutée, et vérifiée avec l'ancienne empreinte.
- **Des pixels qui dépendaient de la fenêtre.** Deux choix faits d'après le milieu ou les bouts du morceau demandé (quel volet éclairer, où commence une ombre cachée). Ils se font maintenant colonne par colonne.
- **`ee.ldxq` lit ses places en nombres signés**, ce que le manuel ne dit pas : les tables sont données par leur fin et lues à l'envers.
- **Les scènes à un pixel près** : leurs gestes étaient notés 30 fois par seconde et un arrondi oubliait le dernier. Notés 60 fois, ils suivent le dessin d'origine.

## Histoire

1. [Le film](oeil-moteur-film.md) (31.12.2026) : images dessinées d'avance et décodées en pleine définition, 20 à 34 images/s. Resté une variante d'essai.
2. [Le compositeur](oeil-compositeur.md) (01.01.2027) : formes rangées par tranches, deux cœurs. Ses éclats sont dans le moteur actuel.
3. Ce moteur (01.01.2027), d'abord pour les clips, 9 à 25 images/s en C++ ordinaire ; les noyaux vectoriels et la mémoire interne l'ont amené à 57. Il a ensuite remplacé le rendu du suivi et des scènes.

## Suite possible

- **Alléger les textes et les images qui bougent** : leurs contours sont écrits à chaque image. Les écrire une fois, puis seulement leur place, les rendrait bien plus légers.
- Accélérer les clips 03, 20, 33 et 13, et les fondus (encore calculés pixel par pixel).
