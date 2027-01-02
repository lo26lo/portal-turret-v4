# Client PC de la tourelle — ligne de commande et application de bureau

> Document créé le 16.11.2026, révisé le 14.12.2026. Le client en ligne de commande `turret.py` utilise la bibliothèque standard de Python. L’application `turret_app/` utilise Qt. Le [journal du projet](firmware-improvements.md) rapporte un essai Qt sur port série sur carte v0.1 le 19 novembre. Les changements du 12 au 14 décembre ont été vérifiés hors ligne dans le [journal de revue logicielle](JOURNAL_REVUE_LOGICIELLE.md).

## 1. Avant de commencer

- **Câble USB ou réseau** : l'application se connecte au choix par le **port COM** de la carte (câble USB, sans WiFi) ou par le réseau. Le champ « Turret » de la barre du haut accepte une adresse ou un port, et sa liste propose les ports COM détectés (la tourelle, VID 303A, en premier) puis `192.168.4.1` et `portal-turret.local`.
- **Réseau** : le PC doit joindre la tourelle. Soit sur son propre réseau WiFi (« Portal Turret », mot de passe `ApPassword`, défaut `stillalive`) à l'adresse `192.168.4.1`, soit sur le réseau de la maison une fois `StaSsid` réglé, à l'adresse affichée dans l'onglet État ou par le nom `portal-turret.local`.
- **Identifiants** : ceux de la page web, `WebUser` / `WebPassword` (défaut `Admin` / `1234`). Changez `WebPassword` dès que la tourelle est sur le réseau de la maison.
- **Python** : 3.10 ou plus récent. Le client en ligne de commande n'a besoin de rien d'autre. L'application a besoin de trois bibliothèques (`pyserial` pour le port COM) :

```
cd Turret_firmware
pip install -r tools/turret_app/requirements.txt      # PySide6-Essentials, pyqtgraph, pyserial
```

- **Variables d'environnement** facultatives, pour ne pas répéter les options : `TURRET_HOST`, `TURRET_USER`, `TURRET_PASSWORD`.
- **Sans carte** : lancez `python tools/mock_server.py` dans un autre terminal et utilisez `--host 127.0.0.1:8080`. Le simulateur a de fausses valeurs qui bougent, le vrai arbre de menus de l'écran, les scénarios de `data/scripts/`.

Les deux clients HTTP ajoutent l’en-tête `Origin` aux écritures. La valeur correspond à l’origine du serveur contacté. Le firmware refuse une origine différente avec le code 403.

## 2. `turret.py` — ligne de commande

```
python tools/turret.py [--host 192.168.4.1] [--user Admin] [--password 1234] <commande> [arguments]
```

| Commande | Fait |
|---|---|
| `status [champ]` | le JSON de `/api/status`, ou un seul champ : `status radar.alive`, `status stats.cycles10Min` |
| `meta` | les listes de la page (`/api/meta`) : défauts, voix, servos, catégories d'aide, textes |
| `cmd "<ligne>"` | exécute une commande console (`cmd "wings open"`, `cmd "radar sim 0 2000"`) et affiche sa réponse, lue dans le journal après 0,5 s |
| `get [Clé]` | un réglage ou tous, comme la console (`Clé = valeur`) |
| `set Clé valeur` | change un réglage (enregistré dans la tourelle, même réponse que la console) |
| `settings` | la table des réglages en JSON (clé, libellé, groupe, type, valeur, défaut, bornes, options) |
| `export fichier.json` | sauvegarde tous les réglages sauf les mots de passe |
| `import fichier.json` | renvoie les réglages d'un tel fichier (les clés inconnues sont ignorées, les mots de passe jamais envoyés) |
| `log [--follow]` | les 4 Ko de fin du journal ; avec `--follow`, affiche les nouvelles lignes chaque seconde (Ctrl-C pour sortir) |
| `screen [touche ...]` | les six lignes de l'écran de debug, après avoir envoyé les touches données : `a`, `al`, `b`, `bl`, `cw`, `ccw`, `push`, `hold` |
| `history [fichier.csv]` | l'historique des cycles de tir (affiché, ou enregistré dans le fichier) |
| `coredump [fichier.elf]` | télécharge le core dump (`coredump.elf` par défaut) |
| `crashlog` | le journal de la session précédente (après un plantage ou un redémarrage) |
| `scripts` | les scénarios présents sur la tourelle |
| `upload firmware.bin` | mise à jour du firmware par la page `/update` (la tourelle s'arrête, flashe et redémarre) |
| `reboot` | redémarrage avec la séquence d'arrêt |

Exemples utiles :

```
python tools/turret.py --host portal-turret.local export sauvegarde-$(date +%F).json
python tools/turret.py cmd "radar sim 300 2000" && python tools/turret.py log --follow
python tools/turret.py set MaxCycles10Min 5
python tools/turret.py upload .pio/build/turret2/firmware.bin
```

Codes de sortie : 0 si tout va bien ; message et code 1 si la tourelle est injoignable, si les identifiants sont faux (401) ou si une commande est inconnue.

## 3. `turret_app` — application de bureau

```
python -m tools.turret_app [--host 192.168.4.1] [--user Admin] [--password 1234]
python tools/turret_app/app.py ...                    # équivalent
python -m tools.turret_app --eye COM4                 # s'ouvre sur l'œil AMOLED, ses mesures en direct
```

Avec `--eye`, `--eye-log <fichier>` ajoute au fichier chaque ligne de la console de l'œil, et `--eye-commands <fichier>` envoie à l'œil chaque ligne qu'on ajoute au fichier (une commande de sa console), pendant que la fenêtre reste ouverte. C'est ce qui permet à un script de mesurer, de flasher ou d'essayer l'œil sans fermer le client. Les lignes qui commencent par `!` sont pour la fenêtre :

| Ligne | Effet |
|---|---|
| `!release`, `!connect` | lâche, puis reprend le port de l'œil |
| `!live 0`, `!live 1` | arrête, puis relance les mesures |
| `!show fichier`, `!direct fichier` | envoie à l'œil une animation déjà prête (`eye_frames.pack`), avec ou sans fondu |
| `!tab titre` | montre un onglet, ou une page à l'intérieur d'un onglet |
| `!click texte` | clique sur le bouton qui porte ce texte |
| `!grab image.png` | enregistre une image de la fenêtre |

La barre du haut porte l'adresse, l'utilisateur et le mot de passe (bouton **Connect** pour changer de tourelle sans relancer), puis l'état de la machine (`Idle`, `Firing`…) et les défauts actifs en rouge. La barre d'état en bas montre la dernière réponse ou erreur. L'API est interrogée chaque seconde depuis un fil d'exécution séparé : la fenêtre ne se fige jamais, même tourelle injoignable (elle affiche `offline` et réessaie).

### Choisir l’apparence

Ouvrir **Apparence** en haut à droite des onglets. Le bouton s’appelle **Appearance** si la langue de Qt est différente du français.

| Option | Effet |
|---|---|
| **Suivre le système** | Choix initial. Le client reprend le thème indiqué par le bureau. Si Qt ne le détecte pas, il utilise la luminosité de la palette de départ. |
| **Thème clair** ou **Thème sombre** | Le changement est immédiat. Il conserve la recherche, les champs saisis et le zoom des courbes. |
| **Espacement compact** | Les onglets, boutons et champs prennent moins de place. La taille des caractères reste la même. Décocher pour rétablir les marges habituelles. |

**Au clavier**, appuyer sur **Tab** jusqu’au bouton **Apparence**, puis sur **Espace**. Utiliser les flèches pour parcourir les options et **Entrée** pour valider.

Ces deux préférences restent dans le profil local du PC. Le choix de langue du journal reste indépendant de la langue du menu.

#### Aperçu des composants

Ces captures Qt proviennent d’une [fenêtre de démonstration](../Turret_firmware/tools/tests/preview_desktop.py) avec des documents fictifs. Les deux onglets de l’exemple servent à comparer les styles. La fenêtre complète du client a ses propres onglets.

![Thème clair avec quatre valeurs, deux courbes et des champs de formulaire](img/interface-claire.png)

![Mêmes composants et mêmes données en thème sombre](img/interface-sombre.png)

![Journal en thème sombre, avertissement en jaune et erreur en rose](img/journal-sombre.png)

### Onglets

| Onglet | Contenu |
|---|---|
| **Status** | boutons du **mode ami** (la tourelle salue au lieu de tirer, temps restant dans la case *Friend mode*) et alerte rouge si le mot de passe web vaut encore `1234` alors que le réseau maison est réglé ; à gauche, un dessin de la tourelle (ailes qui s'ouvrent avec l'état, œil orange au repos, rouge pulsé sur une cible ; images dans `assets/`) ; les mêmes cases que la page web (uptime, reset, PWR_FLT, mode, brownouts, eFuse, radar, IMU, Hall, ailes, ampli, WiFi, réseau maison, heure, mémoire, cycles, firmware, servos), plus la veille, le scénario en cours et l'**usure des servos** (mouvements et heures attachés par servo, en rouge au-delà de `ServoWarnHours`). Boutons de veille (radar, profonde, réveil). Carte **Home WiFi** : scan des réseaux, choix dans la liste, mot de passe, Connect (règle `StaSsid` / `StaPassword` puis `wifi join`) |
| **Fire** | le **canon à fléchettes** (canonlolo3, réglage `GunType` = darts ; un bouton le règle s'il vaut encore *barrels*), en trois colonnes. **À gauche**, la tourelle **ouverte vue de face** (rendu Fusion du modèle, ailes écartées de 3 cm, même dessin en traits que l'onglet Status ; l'aile **gauche** de la tourelle est à **droite** de l'image, c'est écrit sous chaque canon) avec ses quatre fléchettes dans la bouche de leur tube : **orange si chargée**, disque gris pointillé si le tube est vide, éclair au tir ; un clic sur un tube tire cette fléchette ; l'œil s'allume comme sur l'onglet Status. **Au milieu**, les commandes : grille **Fire** (fléchette haute, basse ou les deux × aile droite, les deux ailes ou aile gauche, disposée comme l'image : `fire top\|bottom\|both left\|right\|both` ; *Fire all* demande confirmation), case *force* (tir aile fermée, canon sur l'établi), compte (chargées / tirées en tout, ailes) ; **Reload** (toutes, aile droite, aile gauche) après avoir armé les fléchettes à la main ; ailes (ouvrir, fermer), `power full`, retour à Idle. **À droite**, le **radar** : vue de dessus cadrée sur la zone de détection (`DetectMaxMm`, `DetectAngle`), cibles et visée, la cible la plus proche (distance, angle), une cible simulée à 1,5 m et son arrêt. Pas de capteur de présence : le firmware compte les fléchettes (NVS), une fléchette tirée est vide jusqu'au Reload |
| **Mood** | l'**humeur** de la tourelle ([guide](humeur-tourelle.md)). À gauche, l'**œil** tel que la tourelle l'affiche : les 8 LEDs de l'anneau et celle du centre, chacune à son niveau (pupille qui erre, suit la cible, cligne), placées selon `EyeTopLed` / `EyeReverse`, avec le numéro de chaque LED ; un bandeau propose `LedEffect` = 3 si l'anneau n'est pas en œil-pupille. Au milieu, le **caractère** (Off, Normal, Grumpy, Curious, Sleepy, Diva, Nervous, enregistré dès le choix), les mouvements permis, le nombre de gestes par heure, l'angle de tête, *Reset the gauges* ; les **quatre jauges** (énergie, agacement, curiosité, confiance), le geste en cours et les gestes de l'heure. À droite, un bouton par **geste** (`gesture <nom>`, infobulle en anglais), `power full`, retour à Idle ; le cadre **Eye ring** : le **style** d'œil (enregistré dès le choix), allumer une LED seule (`eye led <n>`), faire regarder à gauche, en haut, au centre, en bas, à droite (`eye look`), *Free* (`eye off`), un curseur de **paupière** (`eye lid`, au relâchement), et le montage de l'anneau (LED du haut, LED du centre en %, sens, inversion du suivi). Un **clic sur l'œil virtuel** fait regarder la tourelle à cet endroit pendant 20 s ; l'œil est dessiné dans les vraies couleurs de chaque LED (`eyeRgb` du statut). L'onglet Fire dessine aussi la pupille sur l'œil de la vue de face |
| **Graphs** | (en plus de ce qui suit) **horloge de présence** : cycles par heure de la journée depuis l'historique (bouton *Refresh presence*) ; **enregistreur** : *Record session…* écrit le statut à 1 Hz dans un CSV (état, Hall, mémoire, cibles, trames/s, IMU, PWR_FLT, défauts, positions des cibles), *Replay a recording…* l'affiche dans les courbes (le direct reprend au bout d'une minute) ; puis : |
| **Graphs (suite)** | **vue radar de dessus** : la tourelle à l'origine, l'arc et les deux rayons de la zone de détection (`DetectMaxMm`, `DetectAngle`, lus dans les réglages), les cibles en direct (disque rouge dans la zone, cercle gris dehors) et la direction de visée en pointillé quand `AimZ` est actif ; courbes des deux dernières minutes : valeurs Hall gauche / droite, gravité IMU x / y / z, mémoire libre, nombre de cibles et trames radar par seconde |
| **Settings** | en haut, les **profils** de la tourelle (charger, supprimer, enregistrer les réglages actuels sous un nom) ; puis la table des réglages, un cadre par groupe, le bon contrôle selon le type (liste déroulante pour un choix, case pour un booléen, compteur borné pour un entier, champ texte, champ masqué « unchanged » pour un mot de passe), la clé, le défaut, les bornes et « applied at the next boot » sous chaque champ ; **Save** n'envoie que ce qui a changé ; **Defaults for …** remet le groupe à zéro après confirmation |
| **Calibration** | Hall : valeurs en direct, captures ouvert / fermé par aile, **Compute and save thresholds** (25 % / 75 % entre les deux), et la calibration **automatique** par aile (`cal hall auto`) ; IMU : axe dominant, debout, capture, désactivation du contrôle ; trims des ailes : deux curseurs (la tourelle fait tourner l'aile 2 s au relâchement), **Save trims** ; visée : `aim` et `aim test` |
| **Tests** | l'**éditeur de scénarios** (choisir un scénario, *Edit* le charge dans l'éditeur, *Save to the turret* l'enregistre sous un nom, *Delete* le supprime) ; mécanique (ailes, canons, servos, un servo au choix avec angle ou µs, démo, resume, `power full` / `limited`), audio (tonalité, tir, muet, gains, voix), LEDs (couleurs, arc-en-ciel, normal), **simulation radar** (x, y, Simulate, Stop, octets bruts, rapport), **scénarios** (liste, Run, Stop), divers (scan I²C, IMU, Hall, entrées, auto-test rapide / complet / rapport) et une ligne de commande avec l'aide par catégorie |
| **Voices** | les répliques vocales stockées sur la tourelle, un dossier par situation : arbre des fichiers avec leur taille, **Listen** (le MP3 est téléchargé et ouvert dans le lecteur du PC), **Delete**, **Upload MP3 into…** (choix du dossier puis du fichier), espace libre de LittleFS ; `voice rescan` pour que le firmware recompte les fichiers |
| **OLED** (remplace *Screen* depuis le 29.12.2026) | trois colonnes. **Ce que montre l'écran** : les six lignes de l'écran de debug comme sur l'OLED (titre et ligne sélectionnée inversés, version texte des dessins), rafraîchies chaque seconde, l'état (OLED branché ou non, menu ou mode normal, en veille), les touches (tourner, appui, appui long, A, A long, B, B long) et *Save screenshot (PNG)…*. **Réglages de l'écran**, tous ceux du groupe *Display*, enregistrés aussitôt : langue, contrôleur (`OledType`, appliqué au redémarrage, bouton pour redémarrer), contraste (au relâcher du curseur), extinction (`OledSleepS`), rotation de 180°, animation des ailes, logo Aperture, page Humeur (`OledMood` : jamais, toujours, en alternance). **Page Humeur** : la page telle que l'OLED la dessine, en 128 × 64 pixels agrandis (caractère, visage selon l'humeur, quatre jauges, geste en cours), d'après l'objet `mood` du statut ; boutons *Show it on the OLED* et *In turn with the logo*. Fonctionne sans OLED (écran virtuel du firmware). Dessous, cadre **AMOLED eye** (l'écran rond qui peut remplacer l'anneau) : *Eye firmware .bin…* puis *Flash the eye* sur le port COM de l'œil (esptool, barre de progression ; image complète en 0x0 ou application seule en 0x10000, lu dans le fichier ; refus si c'est le port de la tourelle ; confirmation qui rappelle de débrancher J14 ; pour une image complète, la case *Keep its settings and its animations*, cochée, garde les réglages de l'œil et les animations qu'on y a mises) ; **Size and rotation…** règle la taille et la place de l'image dans le trou où l'écran est monté, et son sens (0, 90, 180 ou 270°), en direct sur l'œil, qui s'en souvient ([guide](oeil-atelier.md#ajuster-limage-au-trou)). **Warning:** *turn the mount rather than the picture. At 0°, the picture stands upright with the USB socket at the bottom. At 90° and 270°, fast blinks and busy animations can show a small step on moving edges. At 0° and 180°, they almost never do* ; sa console (entrée radar, miroir, état, test de vitesse `banc`, état du son et volume pour l'œil 1.6, commande libre), gardée ouverte par *Connect* sans redémarrer l'œil, et rendue le temps d'un flash ; *Live stats* : `etat` demandé toutes les 1 à 30 s (2 par défaut) et lu en cases (images par seconde, temps par image, images par relecture de la dalle et coutures, mémoire, mode, cible), la courbe des images par seconde, et les résultats des bancs dans leur propre cadre ; case `EyeLink` de la tourelle. L'onglet défile si la fenêtre est petite |
| **Eye studio** (depuis le 02.01.2027) | créer des animations pour l'œil AMOLED, ou transformer les siennes ([guide](oeil-atelier.md)). À gauche, les 37 clips et les 15 scènes de l'œil, et les animations enregistrées sur le PC. Au milieu, l'œil tel qu'il sera affiché, que l'on règle à la souris, et la ligne du temps. À droite, les **poses** (regard, paupières, pupille, couleurs), les **autocollants** (dix-huit dessins, textes, images PNG, JPG, GIF, SVG), et les **changements** d'ensemble (vitesse, sens, miroir, teintes). Dessous, l'œil branché : *Show on the eye*, *Live* (il suit ce que l'on change), *Keep on the eye* (il la garde sans le PC) et la liste de ce qu'il garde |
| **Log** | Journal en français ou anglais, actualisation manuelle ou automatique, recherche, filtre par niveau, effacement de la vue, bilan anonyme, comparaison de sauvegardes et récupération d’une session CSV interrompue. |
| **Maintenance** | envoi d'un `firmware.bin` (choix du fichier, confirmation), **téléchargement depuis GitHub désactivé** en attendant des versions signées et vérifiables, **historique des cycles** (affichage, enregistrement en CSV, résumé console), **journal des défauts** (chaque défaut apparu avec l'heure), rapport de plantage (journal précédent, téléchargement et effacement du core dump), système (reboot, remise à zéro des réglages, **export** et **import** des réglages en JSON) |

Toute action dangereuse (auto-test complet, veille profonde, mise à jour, reboot, remise à zéro, effacement du core dump, défauts d'un groupe) demande confirmation.

### Ce que l'application ne fait pas

- Elle ne modifie pas la tourelle d'elle-même : chaque bouton est une commande console ou une route de l'API, les mêmes que la page web, avec les mêmes garde-fous côté firmware (mode test, un servo à la fois, refus en défaut).
- Elle n'a pas de mode hors ligne : sans tourelle (ni simulateur), les cases restent à « – ».
- Les positions des cibles viennent de `radar.list` dans `/api/status` (ajouté le 16.11.2026) : un firmware plus ancien montre la zone sans cibles.

### Connexion par le port COM

```
python -m tools.turret_app --host COM3        # ou choisir COM3 dans la liste du champ « Turret », puis Connect
```

- Le firmware (depuis le 19.11.2026) répond sur sa console USB à `api get <id> <route>` (le corps de la route web : statut, méta, réglages, écran, scénarios, profils, voix, journal, historique, défauts, scan WiFi) et à `api cmd <id> <commande>` (une commande console et sa réponse). Chaque réponse est une trame `\x1e@API <id> <statut> <longueur>` suivie du corps, écrite d'un bloc : les lignes du journal ne la coupent jamais, et tout ce qui n'est pas une trame est le **journal en direct**, affiché dans l'onglet Log.
- Pas d'identifiants : le câble suffit (comme pour la console).
- Ce qui ne passe pas par le port COM, faute de route binaire sur la console : envoi d'un firmware, envoi et écoute d'un MP3, envoi et suppression d'un scénario, téléchargement du core dump. L'application l'indique dans la barre d'état ; utiliser le WiFi pour ces actions (ou `pio run -t upload` pour le firmware).
- Une commande fait au plus 126 caractères (tampon de la console).
- Le port est réservé tant que l'application est ouverte : fermer le moniteur série de PlatformIO avant, et l'application avant de flasher.

## 4. Exécutable sans Python

`tools/turret_app/turret_app.spec` est une recette PyInstaller : `pip install pyinstaller -r tools/turret_app/requirements.txt`, puis `pyinstaller tools/turret_app/turret_app.spec` depuis `Turret_firmware/` donne `dist/TurretApp/TurretApp.exe` (dossier à copier tel quel, images comprises). Le workflow `release.yml` fait la même chose sous Windows à chaque tag `v*` et attache `TurretApp-windows.zip` à la release GitHub, à côté des binaires du firmware.

## 5. Mise au point et tests

Depuis `Turret_firmware/`, lancer `python -m unittest discover -s tools/tests -v` pour tester les fichiers, les journaux, les erreurs et la fermeture de Qt avec des données fictives.

### Consulter et partager un bilan

Dans **Log**, choisir **Français** ou **English** pour ce panneau et les dialogues locaux d’import, d’export, de capture et de récupération. **Ctrl+F** place le curseur dans la recherche et sélectionne le texte existant. **Tab** permet de parcourir les commandes. Le compteur indique le nombre de lignes visibles sur le nombre retenu. La vue conserve au plus 4 096 lignes. Les avertissements et erreurs visibles changent de couleur selon le thème. La couleur ne modifie ni le texte copié ni le bilan. Le classement repose sur des mots-clés et peut se tromper. **Effacer la vue** vide le panneau local. L’actualisation peut le remplir à nouveau.

![Panneau du journal avec sept lignes fictives et les actions en français](img/journal-pc-fr.png)

Quand la fenêtre est étroite ou la police agrandie, les commandes se répartissent sur plusieurs lignes. Le résultat de l’opération reste sous les boutons.

![Journal en français sur 760 pixels de large avec une police de 24 pixels et le bouton de récupération sur une seconde ligne](img/journal-pc-etroit.png)

Le texte d’origine du journal reste inchangé. Dans cet exemple, le filtre anglais **Errors** et la recherche **csv** conservent une seule des sept lignes.

![Même journal filtré avec les commandes en anglais et un résultat sur sept](img/journal-pc-en.png)

Le journal ouvre un seul sélecteur de fichiers à la fois. **Échap** annule la sélection. Fermer la fenêtre annule aussi l’opération en cours. Une simple réduction de la fenêtre conserve la sélection. Avec deux fichiers à choisir, le second dialogue s’ouvre après validation du premier. L’annulation à chaque étape conserve le message précédent.

**Exporter le bilan anonyme…** crée un fichier JSON local. Il contient la version du format et le nombre de lignes par niveau au moment du clic, tous filtres confondus. Une actualisation pendant le choix du fichier ne change plus le bilan en cours. Aucun message, chemin, nom de clé ou contenu de sauvegarde n’est inclus. Le masquage de certains messages dans l’interface reste partiel. Conserver les journaux bruts et les captures d’écran dans un espace privé.

**Comparer deux sauvegardes…** ouvre successivement une ancienne copie puis une plus récente. Le panneau indique combien de clés ont été ajoutées, supprimées ou modifiées. Les fichiers restent intacts. Un changement de type compte comme une modification.

### Récupérer une session CSV interrompue

1. Dans **Log**, choisir **Récupérer un CSV…** ou **Recover CSV…**.
2. Ouvrir le fichier `session-*.part` resté dans le dossier de l’enregistrement. Les anciens fichiers `.part` sont également acceptés.
3. Choisir un **nouveau nom** pour la copie CSV. Le fichier source reste intact. Si la destination existe déjà, le client demande de choisir un autre nom.
4. Vérifier le nombre de lignes récupérées. Si la dernière ligne est coupée, le message le précise. Les lignes complètes conservent leurs octets d’origine, y compris les accents et les champs sur plusieurs lignes.

La récupération requiert au moins une ligne de données complète. Une ligne terminée invalide bloque la création de la copie. La fin d’une ligne enregistrée est identifiée par un saut de ligne. Une dernière ligne sans ce marqueur est considérée comme incomplète.

Choisir un dossier local accessible en écriture. Le client crée la copie sans remplacer un fichier existant, même si un autre programme vient de le créer. Si le volume refuse les liens physiques, le client tente un renommage sans écrasement sous Windows et Linux. Si le système ne le permet pas, choisir un autre dossier. Conserver le `.part` jusqu’à vérification de la copie.

### Confidentialité des aperçus audio locaux

Les copies d’aperçu ont des noms uniques dans le sous-dossier `portal-turret-previews` du cache utilisateur. Le client tente de les supprimer en fin de session. Si un lecteur externe bloque la suppression, le client marque le fichier et réessaie au prochain démarrage ou au prochain aperçu. Fermer le lecteur pour libérer le fichier.

Un arrêt forcé ou une erreur d’écriture du marqueur `.pending` peut laisser une copie dans le cache. Le nettoyage automatique ignore les aperçus sans marqueur des sessions précédentes et les fichiers dont les métadonnées ont changé.

### Sauvegardes et diagnostic

- Avant l’export, le client relit les réglages. La copie précédente est remplacée uniquement après écriture complète du fichier temporaire. Qt propose un nom horodaté pour chaque copie. La conservation des différentes versions reste manuelle.
- Une sauvegarde contient un objet JSON plat et non vide de 1 Mio maximum. Les valeurs admises sont des chaînes, des entiers et des booléens. Les doublons de clés, y compris des variantes de casse, sont refusés. Après validation du format, l’import ignore les champs inconnus ou confidentiels.
- L’enregistrement CSV utilise un fichier temporaire `.part` dans le dossier choisi. Le client transmet chaque ligne au système dès son écriture. Une coupure électrique peut toujours faire perdre les dernières données. L’arrêt normal remplace la destination si la session contient des lignes. Une session vide ou un échec de remplacement préserve l’ancienne copie. Un arrêt forcé du processus peut laisser un fichier temporaire.
- Qt distingue les valeurs confirmées par relecture des valeurs encore incertaines. Les mots de passe ne sont jamais confirmés par relecture. Une valeur lue en mémoire ne garantit pas sa persistance au redémarrage.
- La relecture CSV valide toutes les colonnes numériques nécessaires avant de modifier les graphiques. La fenêtre temporelle du direct est rétablie au retour des mesures.
- Les voix MP3 acceptées ont une fréquence de 11 025, 22 050 ou 44 100 Hz. Le contrôle porte sur le premier en-tête audio après les métadonnées ID3.
- Les nouvelles versions masquent les valeurs dans les échos de réglage. Les anciens journaux peuvent contenir des mots de passe. Vérifier leur contenu avant partage.
- Au changement de fenêtre du journal, la CLI recherche les lignes communes et signale une perte de continuité si elle n’en trouve aucune. Deux fenêtres strictement identiques restent impossibles à distinguer sans numérotation côté serveur.

La [matrice des essais](TEST_MATRIX.md) indique les versions testées, les commandes et les limites des résultats.

### Autres essais

- `python -m tools.turret_app --host 127.0.0.1:8080 --smoke` ouvre la fenêtre, attend un statut, passe sur chaque onglet et quitte avec le code 0 (1 si aucun statut n'est arrivé). C'est le test utilisé le 16.11.2026, hors écran (`QT_QPA_PLATFORM=offscreen`), contre le simulateur.
- `turret_app/app.py` assemble la fenêtre. Les [responsabilités des composants locaux](architecture-client-pc.md) sont séparées entre les vues Qt, les dialogues et le traitement des données. La CLI `turret.py` reste autonome. Les dialogues JSON réutilisent son lecteur et son écriture de fichiers.
- Sous Windows, `turret.py` force la sortie en UTF-8 (textes français de l'écran).

## 6. Pièges connus

- `portal-turret.local` demande que le PC résolve mDNS (Windows 10+ et macOS le font ; sous Linux, Avahi). Sinon, l'adresse IP affichée dans l'onglet État ou sur la page WiFi de l'OLED.
- Un `POST` fait avec un autre outil (`curl` sans `Origin`) passe ; avec un `Origin` différent de l'adresse de la tourelle il est refusé (403).
- Les réponses des commandes sont lues dans le journal 0,5 s après l'envoi : une commande longue (auto-test, calibration automatique) poursuit ses messages dans l'onglet Log.
- Le simulateur refuse `demo`, `wings` et `guns` tant que `power full` n'a pas été donné, comme la tourelle en mode debug.
