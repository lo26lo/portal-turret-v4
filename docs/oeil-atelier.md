# Eye studio : créer et transformer les animations de l'œil

> Onglet **Eye studio** du [client PC](client-pc.md), ajouté le 02.01.2027. L'œil doit avoir le firmware de la même date ou plus récent (`Eye_firmware/Flash/Oeil-S3-132.bin`). L'interface est en anglais : ses mots sont en gras dans ce guide.

![L'atelier : les animations à gauche, l'œil et sa ligne du temps au milieu, les réglages et l'œil branché à droite](img/oeil-atelier.png)

## Une première animation

1. **Choisir un départ**, à gauche : un clic sur une animation de l'œil, ou **New** pour un œil neuf.
2. **Poser quelque chose**, à droite, page **Stickers** : un cœur, une étoile, une mouche… **Text** pose un texte, **Picture…** une image.
3. **Le placer à la souris**, au milieu : glisser pour le déplacer, tourner la molette pour sa taille.
4. **Show on the eye** : l'œil la joue, sans rien enregistrer.
5. **Keep on the eye** : l'œil la garde, même débranché, même sans le PC.

On peut tout essayer : **Undo** (Ctrl+Z) revient en arrière, et l'animation en cours est retrouvée à la prochaine ouverture du client.

## De quoi partir

| À gauche | Ce que c'est |
|---|---|
| **Clips** | les 37 animations courtes de l'œil |
| **Scenes** | ses 15 scènes |
| **Mine** | celles enregistrées sur ce PC avec **Save** (Ctrl+S) |
| **New** | un œil neuf, qui bouge un peu et cligne |
| **Open…** | un fichier rangé ailleurs |

La liste en haut de la page **Eye** change ce qu'il y a derrière les autocollants : des poses à soi, une animation de l'œil, ou rien (textes et images seuls, sur fond sombre).

## Faire bouger l'œil : la page Eye

Une animation faite de **poses** passe de l'une à l'autre ; l'atelier calcule le mouvement entre deux.

- **Ajouter une pose** : se placer à un instant sur la ligne du temps, puis **Add a pose here**. Chaque pose y a son losange, que l'on glisse.
- **La régler** : treize visages tout prêts (neutre, surpris, en colère, amoureux, endormi…), puis un curseur pour chaque détail : regard, paupières, pupille, lumière, couleurs. Un double-clic sur le nom d'un curseur le remet à sa valeur d'origine.
- **À la souris** : glisser sur l'œil déplace le regard, la molette change la pupille.
- **Façon d'y arriver** : **Smooth** (en douceur), **Steady** (régulier), **Spring** (avec rebond), **Jump** (d'un coup).

Pour toute l'animation : sa durée (**Length**), un clignement toutes les n secondes (**Blinks every**, 0 pour aucun), les petits mouvements qui font vivre l'œil (**Small moves**), et le retour à la première pose à la fin, pour une boucle sans saut.

## Poser des dessins, des textes, des images : la page Stickers

Chaque autocollant a sa couleur, sa taille, son angle, sa transparence et sa place. La barre à son nom, sous l'œil, dit de quand à quand il se montre : on en glisse les bouts.

- **Movement** : douze mouvements (battement, flottement, rotation, ressort, montée, chute, défilement, clignotement…) et leur vitesse. **How many** en met plusieurs, en couronne ou les uns derrière les autres.
- **Devant ou derrière** : sur tout, sur les paupières, ou avec le regard et derrière les paupières.
- **Un texte** prend n'importe quelle police du PC. **Around the eye** l'écrit en cercle, à cette distance du centre.
- **Une image** (PNG, JPG, GIF, même animé, SVG, BMP, WebP, ICO) est redessinée en contours, avec 16 couleurs au plus : elle reste nette à toutes les tailles. Les logos, les dessins et les emojis rendent bien ; une photo devient une affiche. **Without its background** enlève le fond.

## Transformer une animation : la page Change

Ces réglages changent ce qu'il y a derrière les autocollants, d'un bloc. **As it was** les annule tous.

| Groupe | Réglages |
|---|---|
| **Time** | vitesse, début et fin gardés, nombre de fois, à l'envers, aller-retour |
| **Direction** | incliner jusqu'à 45°, échanger gauche et droite, mettre à l'envers |
| **Colours and pupil** | teinte, saturation, lumière, taille de la pupille |

## Sur l'œil

Brancher l'USB de l'œil, choisir son port dans l'onglet **OLED**, puis **Connect**. Débrancher J14 (le 5 V de la tourelle) avant.

- **Show on the eye** l'envoie et la joue. **Back to normal** rend l'œil à son travail.
- **Live** : l'œil suit ce que l'on change, en direct.
- **Keep on the eye** la garde sous le numéro choisi à côté. Le client propose un **nouveau numéro** (60 et la suite), ou celui qu'elle a déjà sur l'œil. On peut aussi la mettre **à la place** d'une animation d'origine, de 1 à 54 ; la supprimer fait revenir l'originale.
- Dessous, la liste de ce que l'œil garde, avec la place libre, **Play** et **Delete**.

Une animation gardée se lance comme les autres : `boucle 60` dans la console de l'œil, une couleur apprise, le fil DATA, la microSD. Les détails sont dans `Eye_firmware/TECHNIQUE.txt`.

## Ajuster l'image au trou

**Size and rotation…**, dans l'atelier et dans l'onglet OLED, règle **toute l'image**, bague comprise : sa taille et sa place, car l'écran est un peu plus grand que le trou. Rien n'est coupé.

![La fenêtre de réglage : taille, gauche-droite, haut-bas, rotation et son avertissement](img/oeil-trou.png)

1. Regarder l'œil, et toucher à la taille : une ligne verte suit le bord de l'image.
2. Réduire jusqu'à voir toute la ligne, puis la mettre au milieu.
3. Agrandir jusqu'à ce qu'elle touche le bord du trou. Dans le support de la tourelle (trou de 32,5 mm pour un écran de 33,5 mm), ce devrait être vers 97 %.

Les **flèches** du clavier déplacent l'image, **+** et **−** changent sa taille : on peut garder les yeux sur l'œil. Trois secondes après le dernier changement, la ligne disparaît et l'œil retient le réglage. **Whole screen** revient à l'image entière.

### Tourner l'image

> [!WARNING]
> Turn the mount rather than the picture. At 0°, the picture stands upright with the USB socket at the bottom. At 90° and 270°, fast blinks and busy animations can show a small step on moving edges. At 0° and 180°, they almost never do. The panel always refreshes in the same direction, so a picture turned sideways is written across it.

**Rotation**, dans la même fenêtre, ne sert que si le support de l'écran ne peut pas changer : 0, 90, 180 ou 270°. L'image tourne aussitôt, et l'œil le retient. C'est l'écran qui la tourne : elle reste aussi nette. Plus elle est réduite, plus la marche est rare.

## Les fichiers

**Save** écrit l'animation dans `Documents/Portal eye`, en `.eye.json`, sans jamais écraser une autre. Le fichier contient tout, y compris les contours des textes et des images : il s'ouvre sur un autre PC. **Delete**, dans **Mine**, l'envoie à la corbeille.

Une animation gardée par l'œil ne se relit pas dans l'atelier : enregistrer aussi sur le PC celles que l'on voudra reprendre.

## Limites

| | |
|---|---|
| Durée | 60 s |
| Place sur l'œil | 2,2 Mo pour toutes ; 3 Mo au plus pour une animation seulement montrée |
| Poids, pour 4 s | 40 Ko pour un œil neuf, 170 Ko avec un cœur qui bat, jusqu'à 1 Mo avec des textes et des dessins nombreux ou qui bougent |
| GIF animé | 150 images |
| Cadence sur l'œil | 46 à 63 images/s sur celles essayées |

Le poids s'affiche à côté de la barre d'envoi. Pour l'alléger : raccourcir, choisir **Simple** comme détail de l'image ou moins de couleurs, laisser le texte immobile.

## En cas de problème

| Message | Que faire |
|---|---|
| *The eye is not connected* | brancher l'USB de l'œil, choisir son port dans l'onglet OLED, puis **Connect** |
| *This eye does not know the studio yet* | flasher le firmware actuel depuis l'onglet OLED (image complète) |
| *not enough room left on the eye* | supprimer une animation de l'œil, ou alléger celle-ci |
| *Too much for the eye* | plus de 3 Mo : raccourcir, ou simplifier les images |
| *it was damaged on its way* | recommencer ; si cela revient, changer de câble USB |

Pour qui modifie le code : le [moteur de rendu](oeil-moteur.md), et les en-têtes de `atelier.h`, `perso.h` et `reserve.h` dans `Eye_firmware/OeilTourelle/src`.
