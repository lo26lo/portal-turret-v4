# Humeur de la tourelle — œil-pupille, caractère et gestes

> Créé le 22.12.2026. La tourelle a un caractère : un œil qui regarde vraiment (pupille sur l'anneau de LEDs), une humeur qui évolue, et des gestes faits avec les vraies ailes, la tête, l'œil et la voix. **Rien n'a encore tourné sur une carte avec moteurs** : compilé pour les deux cartes, logique testée en natif (CI), client et simulateur essayés.

## 1. Ce qu'on voit

- **L'œil** (`LedEffect` = 3, le défaut) : derrière le diffuseur, un seul point qui bouge se lit mal ; ce qui se voit, ce sont les zones sombres qui bougent et les couleurs. Par défaut (`EyeStyle` 1), le cercle est un **iris** dans la couleur de l'humeur (rouge au repos, rouge vif qui pulse en colère, ambre curieuse, violet endormie, orange nerveuse, vert en mode ami, blanc-bleu en recherche, clignotant pendant le tir) et la **pupille** une LED plus claire d'une autre teinte (orange clair sur le rouge). Une **paupière** balaie de haut en bas pour cligner (parfois deux fois de suite) et reste à mi-course quand l'œil est endormi ou méfiant ; plissé de colère, seule la rangée du milieu reste. La pupille se pose 2 à 5 s, se déplace surtout vers une LED voisine, rarement d'un bout à l'autre ; elle **suit la cible la plus proche**, fait le tour de l'anneau en recherche, s'affole quand on soulève la tourelle. La LED du centre est éteinte (`EyeCentre` = 0) : juste derrière le diffuseur, elle gâchait l'œil.
- **Styles** (`EyeStyle`, `eye style 0..5`, ou la liste *Style* de l'onglet Mood) : **5, le défaut depuis le 23.12.2026 au soir** (la pupille qui bouge ne marchait pas sur la vraie tourelle ; demande de l'utilisateur : garder seulement le clignement) : **pas de pupille**. La LED du **centre est rouge** (`EyeCentre`, 40 %), l'**anneau** dans la couleur de l'humeur : blanc chaud au calme, orange qui pulse en colère (le rouge est réservé aux cibles), ambre curieuse, jaune nerveuse, violet endormie, vert en mode ami, bleu en recherche. La paupière cligne de haut en bas (parfois deux fois). **Une cible détectée** : tout l'œil passe au **rouge** aussitôt (au quart de la luminosité), puis de plus en plus fort tant qu'elle reste (jusqu'à 77 % en 4 s) et à mesure qu'elle approche (plein rouge à l'entrée de la zone ; rien à deux fois `DetectMaxMm`) ; rouge plein pendant l'activation, et il scintille avec les tirs ; fondu de 0,25 s à l'arrivée et au départ de la cible. Fonctions pures `EyeAlert` et `RenderEyeRgb` (style `Blink`), testées en natif. Style 4 (avant) : la pupille est la **LED du centre** ; elle glisse en fondu (0,2 s) vers la LED de gauche ou de droite de l'anneau et revient ; regardant de côté, le centre est **éteint** (dès 60 % du chemin, et les regards de côté vont jusqu'au bout) ; droit devant la moitié du temps ; regarder en bas baisse la paupière ; en recherche elle balaie de gauche à droite ; sa luminosité au centre est `EyeCentre` (40 % par défaut, échelle perçue : à peu près l'iris ; la LED du centre est juste derrière le diffuseur et paraissait bien plus forte que le reste). Les autres : 0 une pupille claire sur un cercle noir (le premier œil), 1 iris + pupille claire qui se promène sur l'anneau, 2 iris allumé + pupille sombre (un trou dans l'anneau), 3 iris seul : seules la paupière et les couleurs parlent.
- **L'écran OLED** (29.12.2026, onglet **OLED** du client) : une **page Humeur** (`OledMood` : jamais, toujours, ou en alternance avec le logo, le défaut : 6 s sur 16 quand la tourelle attend) : le caractère en titre, un œil dessiné dont l'expression suit l'humeur (calme : rond ; fâchée : paupière en biais ; endormie : mi-clos avec un « z » ; curieuse : grande pupille et sourcil levé ; nerveuse : pupille minuscule et goutte de sueur ; mode ami : arc souriant), qui cligne avec l'anneau et regarde où il regarde, les quatre jauges en barres et le geste en cours. Même page dans le menu de debug, *Informations > Humeur*. L'expression vient de `logic::FaceOf`, la même fonction qui choisit la couleur de l'anneau.
- **L'humeur** : quatre jauges de 0 à 100 — énergie, agacement, curiosité, confiance. Elles reviennent doucement vers les niveaux du caractère (toutes les 5 s) et bougent avec ce qui arrive :

| Événement | Effet |
|---|---|
| nouvelle cible sur le radar | curiosité +8, énergie +2 |
| cible qui traîne près de la zone sans y entrer | agacement (selon le caractère), toutes les 4 s |
| cycle de tir | énergie − (8 à 14), agacement −20, curiosité −5 |
| hésitation sans tir | agacement +10 + tempérament, confiance −3 |
| geste avec mouvement | énergie −2 |
| soulevée ou penchée (IMU) | confiance −30, agacement +15, énergie +10 |
| salut en mode ami | confiance +12, agacement −10 |
| repos (Idle, rien en vue) | l'énergie remonte, l'ennui rend curieux |

## 2. Les caractères (`MoodProfile`)

| Profil | En bref |
|---|---|
| Off | le cycle habituel, aucun geste (l'œil-pupille reste) |
| Normal | hésite de temps en temps, jette un coup d'œil aux passants |
| Grumpy | s'agace vite, boude, tire sans état d'âme une fois en colère |
| Curious | regarde tout, entrouvre une aile, hésite pour comprendre |
| Sleepy | fatiguée, somnole, hésite par paresse |
| Diva | théâtrale, fière après un cycle |
| Nervous | fausses alertes, peu de confiance, sursaute |

## 3. Face à une cible dans la zone

L'humeur choisit (`logic::ReactToTarget`) :

- **tirer tout de suite** : toujours pour une cible rapide (`FastCms`) ou une tourelle très agacée (≥ 75) ;
- **hésiter** (*hesitate*) : ouvre pour tirer, vise, referme ; rouvre à moitié, regarde en bas, à gauche, à droite… « No hard feelings », referme. Elle reconsidère 4 à 10 s plus tard, plus agacée, donc tire plus volontiers ;
- **hésiter puis tirer** (*hesitate-fire*) : le même doute quand elle est déjà agacée, puis le cycle part ;
- **méfiance** (*suspicious*) : ailes entrouvertes, œil plissé, tête vers la cible, puis referme ;
- **bouderie** (*sulk*) : tête et regard détournés, « I don't hate you » — profils au tempérament fort, sans confiance ou près de la limite de cycles.

## 4. En attendant

| Geste | Quand |
|---|---|
| *glance* : la tête tourne vers une cible hors zone | curiosité |
| *peek* : une aile entrouverte | très curieuse |
| *impatience* : les ailes tapotent | cible qui traîne au bord, agacée |
| *fake-alarm* : ouvre d'un coup, regarde partout, « Hello? » | une cible apparue et disparue en moins de 1,5 s, peu de confiance |
| *pride* : à moitié ouverte, regard circulaire, « Target lost » | après un cycle, Diva |
| *stretch* : ailes à moitié, lentement | après 10 min sans geste |
| *nap* : l'œil somnole (rien ne bouge) | énergie basse, calme |
| *bow* : révérence | mode ami |
| *panic* : l'œil s'affole (rien ne bouge) | soulevée |

Au plus un geste toutes les 60 s / agitation du caractère (Normal : 20 s).

## 5. Sécurité

- Gestes avec mouvement **seulement** tourelle debout, éveillée, et au plus `MoodMaxHour` par heure (8 par défaut). Jamais quand elle est soulevée : l'œil seulement.
- `MoodMoves` = false : l'œil et la voix seulement.
- L'humeur **ne tire jamais d'elle-même** : elle retarde, hésite ou boude avant le cycle habituel. Un geste lancé depuis la console ne démarre jamais de cycle.
- Ouvertures partielles : par le capteur Hall, entre les seuils calibrés. Sans calibration, les gestes font des mouvements complets (le journal le signale).
- Tête : au plus `MoodHeadDeg` (15°).

## 6. Première mise en route sur la carte

1. **Anneau** : `eye led 0` allume la LED 0 seule (en blanc) pendant 20 s. Notez où elle est ; mettez dans `EyeTopLed` le numéro de celle qui est en haut (`eye led 1`, `eye led 2`… pour la trouver). Repère simple : le clignement doit descendre **de haut en bas** ; s'il va de gauche à droite, l'anneau est tourné d'un quart de tour (+2 ou −2 sur `EyeTopLed`). `eye look 100 0` doit éclairer le côté **droit vu de face** ; sinon `EyeReverse` = true. Le client PC fait la même chose (onglet **Mood**, cadre *Eye ring*). Sur la v0.1 (COM3), `EyeTopLed` = 2 depuis le 23.12.2026 (le clignement allait de gauche à droite avec 0), sens à confirmer.
2. **Suivi** : se placer d'un côté de la tourelle (ou `radar sim 1000 1500`, une cible décalée sur l'axe x du radar, et regarder de quel côté la tête vise avec `aim`) : la pupille doit aller du côté de la cible. Sinon `EyeFlipX` = true.
3. **Hall** : calibrer les capteurs (`cal hall auto left`, `cal hall auto right`) avant les ouvertures partielles.
4. **Gestes un par un** : `power full` si le bloc d'alimentation le permet, puis `gesture hesitate`, `gesture glance`… (onglet Mood du client : un bouton par geste). `resume` pour revenir en Idle.
5. **En vrai** : mettre la tourelle en mode normal, choisir un caractère, passer devant.

## 7. Commandes et réglages

| Commande | Effet |
|---|---|
| `mood` | caractère, jauges, geste en cours, gestes de l'heure |
| `mood reset` / `mood grumpy` | jauges remises aux niveaux du caractère / change de caractère (enregistré) |
| `gesture` / `gesture <nom>` | liste (`*` = bouge) / joue un geste (mode test, puis Manual) |
| `eye` / `eye look <x> <y>` / `eye lid <0..100>` / `eye led <n>` / `eye style <0..3>` / `eye off` | état de l'œil / regarder (−100..100, vu de face) / baisser la paupière (%, 20 s) / une LED seule / le style / rendre l'œil à sa vie |

Réglages, groupe **Mood** : `MoodProfile`, `MoodMoves`, `MoodMaxHour`, `MoodHeadDeg`, `EyeTopLed`, `EyeReverse`, `EyeFlipX`, `EyeCentre` (0 = éteinte), `EyeStyle` ; et `LedEffect` = 3. Statut : objet `mood` de `/api/status` (caractère, jauges, geste, regard, les 9 niveaux de l'œil, montage de l'anneau).

## 8. Pour ajouter un geste

Un geste est une liste d'étapes dans `Turret_firmware/src/logic/GestureLogic.h` : `Wings` (gauche %, droite %), `Head` (Z en % de `MoodHeadDeg`, X en degrés), `HeadTarget` / `HeadAway`, `Gaze` (x, y en %, pupille), `GazeTarget` / `GazeAway`, `Squint`, `Blink`, `Wander`, `Voice`, `Wait`, `End` (0 = retour au repos, 1 = cycle de tir). Chaque étape tient `ms` ; une étape d'ailes attend d'abord que les ailes s'arrêtent (3 s au plus). Le test natif `test_gesture_catalogue` vérifie qu'un geste finit ailes fermées et tête au centre. Ajouter son nom dans `logic::GESTURES`, et dans `mood_tab.py` / `mock_server.py` pour le client et le simulateur.

## 9. Code

| Fichier | Rôle |
|---|---|
| `src/logic/EyeLogic.h` | rendu de la pupille sur 8 + 1 LEDs, regard qui erre, clignements (pur, testé) |
| `src/logic/MoodLogic.h` | caractères, jauges, réaction à une cible, gestes d'attente (pur, testé) |
| `src/logic/GestureLogic.h` | catalogue des gestes et lecteur (pur, testé) |
| `src/control/Character.*` | relie l'humeur au radar, à l'IMU, aux états et aux statistiques ; dessine l'œil |
| `src/states/GestureState.*` | joue un geste sur les ailes, la tête, l'œil et la voix |
| `src/motion/Wing.*` | `MoveTo(percent)` : ouverture partielle par le capteur Hall |
| `src/control/ActionsMood.cpp` | commandes `mood`, `gesture`, `eye` |
| `tools/turret_app/mood_tab.py` | onglet Mood du client PC |
