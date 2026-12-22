# Journal de revue du firmware et du client PC

**12 décembre 2026 · Première revue · `main` à `cb4970e44b36629ad83c15d209489b829cc0ff23`**

## 22 décembre 2026 · Mode Personnalité sur Turret2

**Avis.** La première proposition visait la mauvaise carte. Cette branche repart de `dd436d0` et ajoute le [mode Personnalité](personnalite-turret2.md) au code de la Turret2 et au client Qt. Le mode reste désactivé au démarrage. L’œil, les éclairages latéraux, l’OLED et les sons portent les expressions. Les ailes sont illustrées à l’écran. Le mode ne commande aucun mouvement.

| Point observé | Correction ou contrôle |
|---|---|
| Une scène lancée après une longue pause pouvait perdre sa première étape. | Réinitialisation du chronomètre à chaque lancement manuel et vérification de la durée de chaque étape. |
| Le titre de certaines expressions dépassait les 21 caractères de l’OLED. | Séparateur raccourci et contrôle des titres et coordonnées pour les sept profils, dans les deux langues. |
| Les actualisations périodiques pouvaient écraser le profil en cours de sélection. | Synchronisation des choix uniquement quand la carte signale un changement. Test avec plusieurs actualisations avant validation. |
| Un test d’apparence laissait le thème actif pour les suivants à 200 %. | Restauration de la palette, de la feuille de style et des paramètres graphiques après le test. |

**Compatibilité vérifiée dans les sources.** Les 55 commandes existantes et leurs fonctions associées gardent leur ordre, ainsi que les dix onglets du client. Les 118 entrées de menu précédentes sont présentes. Les 74 réglages sont inchangés. Pendant Personnalité, les actions incompatibles sont temporairement refusées. L’arrêt laisse la carte en état manuel.

**Vérifications hors ligne.** Les 116 tests Python de l’environnement virtuel et les six tests de certificats avec le Python système passent. Parmi eux, 23 tests Qt ont été rejoués à 200 %. Les contrôles web, les correspondances des commandes et réglages, Ruff et le formatage C++ passent. Le moteur de présentation isolé a joué les 40 scènes et simulé deux heures par profil sous les détecteurs d’erreurs mémoire et de comportements indéfinis. L’onglet Qt a lu 280 états produits par le moteur, soit un par couple profil et scène.

**À valider.** La compilation complète et l’essai sur carte n’ont pas été réalisés. Il reste à confirmer le rendu des LED, la lisibilité sur le petit écran, le son et la restitution des effets habituels à la sortie. Ces contrôles hors ligne ne suffisent pas pour déclarer l’ensemble du firmware exempt de régression.

## 14 décembre 2026 · Mise à jour depuis GitHub renforcée

**Changements.** Trois des quatre points de F02 sont traités sans retirer la fonction.

| Point | Correction | Preuve |
|---|---|---|
| TLS | `setInsecure()` est supprimé. Les connexions au manifeste et au binaire vérifient la chaîne de GitHub avec un paquet de 113 racines Mozilla (`certs/cacert.pem`, certifi 2026.11.20). Le paquet est généré au build par `scripts/embed_certs.py` et occupe 51,6 Ko de flash. | `test_cert_bundle` compare chaque sujet et chaque clé à la bibliothèque `cryptography`, comme le générateur d’ESP-IDF. Il vérifie aussi le tri et la présence des racines de github.com (USERTrust ECC) et des fichiers de release (ISRG Root X1). |
| Ordre des versions | `logic::CompareRelease` distingue une version plus récente, identique, plus ancienne, non comparable (firmware sans tag) et un manifeste invalide. Une version plus ancienne n’est jamais proposée. | `test_release_order` couvre 29 cas, dont `v1.9` < `v1.10` et `v1.2-3-g…` postérieur à `v1.2`. |
| Adresse du binaire | La tourelle construit elle-même `<dépôt>/releases/download/<version>/<carte>.bin` et refuse un manifeste qui pointe ailleurs. | Revue de code. Pas d’essai sur carte. |
| Signature | Non traitée : les binaires ne sont pas signés. | Reste ouvert dans le [suivi](BUG_TRACKER.md). |

**Limites.** La vérification TLS n’a pas encore été essayée sur une carte : aucune release n’est publiée à ce jour. Le premier tag `v*` servira d’essai réel.

## 14 décembre 2026 · Mise à jour depuis GitHub conservée, tests natifs réparés

**Décision du propriétaire.** La mise à jour depuis GitHub (`update check`, `update now`, page web, client PC) est **conservée**. Le code de `Updater.cpp`, les textes de la page, le simulateur et l’onglet Maintenance du client reviennent à leur état de `cb4970e`. Le risque décrit en F02 est accepté en connaissance de cause et reste suivi dans le [suivi des défauts](BUG_TRACKER.md). Les autres corrections de la branche (F01, F03 à F05) sont gardées.

**Tests natifs.** Le travail de construction échouait depuis `cb4970e`, sur `main` comme sur cette branche : `test_main.cpp` utilise `AudioLoop`, dont le fichier `.cpp` n’est pas compilé par l’environnement `native`. Le test l’inclut désormais directement. Les étapes suivantes du travail, qui ne s’exécutaient plus, ont été rejouées sous Windows : 60 tests natifs, page web, commandes et réglages du README, clang-format, compilation des deux cartes, cppcheck sans défaut haut ni moyen, et 108 tests PC.

## 14 décembre 2026 · Apparence du client PC

**Avis.** Le [guide illustré](client-pc.md#choisir-lapparence) présente les vues locales en clair et en sombre. Le menu commun conserve le choix du thème et de l’espacement. Je garde **4/5** pour l’affichage et le journal. Les essais avec des données fictives couvrent les changements d’apparence et la mise en page. La lecture sur écran physique et la navigation avec un lecteur d’écran restent à évaluer.

**Résultats.** Sur `498dce6`, 108 tests passent sous Linux, dont 27 également rejoués à 200 % hors écran et sous X11 virtuel. Les travaux PC passent sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49241472055/job/151488790548) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49241472055/job/151488790129). Le [travail de construction](https://github.com/lo26lo/portal-turret-v4/actions/runs/49241472055/job/151488790708) distinct a échoué. La [matrice](TEST_MATRIX.md) distingue la couverture du client, du thème et des composants locaux.

| Point | Défaut observé | Correction ou proposition |
|---|---|---|
| P28 | Sur les premières captures du thème sombre, les avertissements du journal et les légendes restaient foncés. | Recalculer la couleur des lignes visibles quand la palette de la vue change. Redessiner les légendes existantes en gardant le zoom et les points des courbes. |
| P29 | La taille fixe de certaines aides et la police du journal limitaient l’effet du grossissement. | Les aides suivent la police du bureau. L’essai à 24 pixels vérifie aussi le corps du journal et le retour à la ligne des actions. |
| P30 | Le test du menu a échoué sur [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49241169396/job/151487790007) sur `4e8c30f`. Sous Linux, avec les polices de 9 à 11 pixels, le bouton dépassait d’un pixel en haut. | Réserver la hauteur de l’icône dans les onglets. Vérifier les deux espacements avec une police de 9 pixels. |
| R09 | Une capture hors écran ne mesure pas le confort réel de lecture. | Essayer les deux langues sur écran physique Linux et Windows, contrôler le suivi du thème système et écouter les noms des champs avec un lecteur d’écran. |

## 14 décembre 2026 · Cinquième passe sur l’architecture PC

**Avis.** L’architecture du journal et des champs Qt passe de **4 à 5/5**. Les tests d’isolation de la passe précédente tiennent toujours et vérifient maintenant les composants réunis dans une fenêtre minimale, avec de vrais sélecteurs. La [grille](QUALITY_REVIEW.md) conserve **3/5 pour l’architecture du client entier**. La fenêtre principale reste peu couverte.

**Résultats.** Sur `e5b4586`, les travaux PC passent sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49232891043/job/151460775178) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49232891043/job/151460774910). Les 98 tests Linux couvrent 43,80 % du client et 100 % des six modules locaux suivis par le seuil de 98 %. Les 17 essais graphiques sélectionnés passent à 200 %. Le [travail de construction](https://github.com/lo26lo/portal-turret-v4/actions/runs/49232891043/job/151460774431) distinct a échoué. Le statut global du workflow reste en échec.

| Point | Observation | Décision et preuve |
|---|---|---|
| R05 | La sélection de chemins bloquait la fin du traitement du clic. | `FilePicker` ouvre une sélection à la fois. `LogDialogs` enchaîne les opérations après validation. Un second clic ou le signal tardif d’un ancien sélecteur ne détourne pas le choix en cours. |
| P26 | Pendant la modification, un sélecteur restait ouvert après fermeture de la fenêtre parente. | Le test a reproduit le défaut puis a vérifié l’annulation sans écriture. Réduire puis restaurer la fenêtre conserve le nom saisi. |
| P27 | Sous Windows les tests confondaient un chemin court et le chemin complet du même dossier. | `samefile` vérifie l’identité du dossier. Le nom du fichier est toujours vérifié exactement. |
| R08 | Les 250 objets suivis ont été libérés dans chacun des quatre essais de 50 cycles. La mémoire résidente augmente néanmoins. | Le témoin Qt sans journal présente lui aussi une hausse. Les deux séries locales de 550 cycles sont consignées séparément. Garder le suivi ouvert et comparer plusieurs versions de Qt. |

[Architecture et commandes](architecture-client-pc.md) · [Matrice des essais](TEST_MATRIX.md) · [Mesures brutes](mesures/pc-e5b4586.json) · [Défauts et risques](BUG_TRACKER.md) · [Priorités](ROADMAP.md)

---

## 13 décembre 2026 · Quatrième passe sur l’architecture PC

**Avis.** Le journal et les champs locaux se testent maintenant sans lancer la fenêtre principale. Leur architecture obtient **4/5**. La [note du client pour son architecture globale](QUALITY_REVIEW.md) reste à **3/5**. `MainWindow` conserve 68 méthodes et son assemblage reste peu couvert.

**Vérifications.** La révision `2815f1b` passe les contrôles PC sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49157650040/job/151218826291) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49157650040/job/151218826094). Sous Linux, 92 tests réussissent, dont 11 nouveaux. Les cinq modules locaux suivis par le seuil de 98 % atteignent ensemble 100 %. L’ensemble du client reste à 43 % en arrondi. La [matrice des essais](TEST_MATRIX.md) rapporte séparément le statut de la construction générale.

| Point | Observation | Décision et preuve |
|---|---|---|
| P24 | Une actualisation pendant le choix du fichier modifiait les totaux du bilan demandé. | Le test d’abord en échec vérifie que l’export correspond au moment du clic pendant que la vue continue de recevoir de nouvelles lignes. |
| R05 · Journal | L’affichage Qt gérait aussi l’historique, les filtres et les fichiers. | `LogBuffer` garde les 4 096 lignes et filtre sans Qt. `LogPanel` affiche le résultat. Les dialogues traitent les chemins et les erreurs. Les tests vérifient les imports dans deux interpréteurs isolés. |
| R05 · Champs | La construction des champs dépendait de la fenêtre entière. | `form_fields.py` regroupe la présentation des champs. `app.py` passe de 1 787 à 1 733 lignes. En comptant les champs extraits, la couverture passe de 15,26 à 15,58 %. |
| P25 · Fermeture | Les objets suivis disparaissaient, mais la connexion du bouton Actualiser conservait de petites allocations Python. | Le signal Qt est désormais relié directement. Entre les cycles 50 et 550, la médiane des allocations nettes attribuées à cette ligne passe de 523 à 0 sur trois essais. La mémoire résidente du processus augmente encore de 304 Kio en médiane. |

[Architecture et reproduction](architecture-client-pc.md) · [Mesures](mesures/pc-2815f1b.json) · [Défauts](BUG_TRACKER.md) · [Feuille de route](ROADMAP.md)

---

## 13 décembre 2026 · Troisième passe sur le client PC

**Avis.** Le défaut le plus important concernait les aperçus audio. Le nettoyage du dossier pouvait effacer un fichier qui n’appartenait pas à la session. La suppression porte désormais sur chaque aperçu identifié. Le test conserve un fichier témoin. La [grille](QUALITY_REVIEW.md) maintient les deux 5/5 des opérations locales JSON et CSV et relève l’affichage Qt de 3 à **4/5**. Les contrôles automatisés ne suffisent pas à juger du confort de lecture sur écran physique.

**Résultats.** Sur `e5cc3c6`, les travaux PC réussissent sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49128069969/job/151124425363) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49128069969/job/151124425305). Les **81 tests** sous Linux incluent 18 nouveaux cas. Deux cas propres à Linux ou POSIX sont exclus sous Windows. La couverture locale du client passe de **39 à 43 %**. Le [travail de construction](https://github.com/lo26lo/portal-turret-v4/actions/runs/49128069969/job/151124425072) distinct reste en échec. Cette passe concerne uniquement les fichiers locaux et les vues isolées sur PC.

| Point | Observation | Décision et preuve |
|---|---|---|
| P20 et R01 | Le nettoyage pouvait effacer un fichier étranger ou laisser un aperçu ouvert sous Windows. | `5625d38` supprime chaque aperçu individuellement. La prochaine instance termine le nettoyage après la fermeture du lecteur. Un arrêt brutal avant marquage reste à traiter. |
| R07 | La copie d’un CSV interrompu dépendait des liens physiques. | Le renommage exclusif prend le relais si les liens sont indisponibles. Les essais forcent ce cas, vérifient le contenu et préservent une destination créée entre-temps. Les supports FAT et exFAT restent à essayer. |
| P21 | Le blanc sur la sélection orange avait un contraste de 3,02 pour 1. | Le texte foncé atteint 6,11 pour 1. Les tests imposent 4,5 sur deux palettes simulées. |
| P22 et P23 | Deux essais Windows ont montré que le panneau demandait 904 pixels puis 1 322 pixels avec une grande police, pour 760 demandés. | `bbf5c1b` puis `e5cc3c6` répartissent les commandes des deux rangées. Le journal a également conservé les 4 096 dernières lignes après 1 000 lots de 100 lignes sous Linux. |
| R06 | Pour afficher trois courbes complètes, le code créait des listes intermédiaires et recopiait les dates. | Le partage de l’axe temporel ramène le pic médian de 163,11 à 152,73 Mio. Deux essais sur cinq ont pris davantage de temps. |

**Prochaine revue.** Les priorités sont la confidentialité des aperçus après un arrêt forcé, la comparaison de sauvegardes anonymisées et l’accessibilité sur écran physique. Les [critères de clôture](ROADMAP.md) indiquent comment faire évoluer les notes.

[Guide et capture](client-pc.md) · [Essais et limites](TEST_MATRIX.md) · [Données des essais](mesures/pc-e5cc3c6.json) · [Suivi des défauts](BUG_TRACKER.md)

---

## 13 décembre 2026 · Seconde passe sur le client PC

**Deux premières notes de 5/5** pour les opérations locales de sauvegarde JSON et d’enregistrement CSV. L’interface du journal passe de 3 à 4. Le barème est inchangé. La [grille détaillée](QUALITY_REVIEW.md) précise le périmètre de chaque note.

Sur `0ab3603`, les **63 tests PC** ont réussi sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49125793796/job/151117130822) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49125793796/job/151117130550). La couverture locale atteint 39 % pour l’ensemble du client et 100 % pour les quatre fichiers du journal, des dialogues, des bilans et des CSV. Le [travail général de construction](https://github.com/lo26lo/portal-turret-v4/actions/runs/49125793796/job/151117130826) a échoué sur cette révision comme lors de la précédente. La [matrice des essais](TEST_MATRIX.md) distingue les résultats PC de ce statut global.

| Point | Observation | Décision et preuve |
|---|---|---|
| R01 | Sous Windows, un fichier ouvert peut bloquer son remplacement. | Les deux comportements de Windows et Linux sont testés sur un nom accentué. L’ancienne copie reste lisible. Un aperçu verrouillé peut subsister si son lecteur reste ouvert à la fermeture. |
| R02 | 100 000 lignes occupaient 52,67 Mio avant affichage. | Un tableau de nombres en double précision réduit le pic à 7,17 Mio. La durée médiane passe de 332,1 à 164,3 ms sur le même jeu de données. Un essai séparé avec une courbe affichée réduit le pic du processus de 201,3 à 153,5 Mio. |
| R03 | Après une interruption, le `.part` restait sans procédure de reprise. | **Log → Récupérer un CSV…** crée une copie distincte. Un processus interrompu au bout de 13 lignes donne 13 lignes récupérées. Une coupure en cours de ligne est signalée. |
| P19 | Le lecteur acceptait une ligne tronquée si la dernière colonne était textuelle. | Vérification du nombre de champs de chaque ligne, y compris les champs non numériques. Le test échouait avant la correction. |
| R04 | Les journaux bruts peuvent contenir des données privées. | Tests de masquage étendus aux jetons, cookies et adresses contenant des identifiants. Trois journaux de contrôle réels vérifiés pour le bilan sans texte libre. |
| R05 | Les dialogues de fichiers surchargeaient la fenêtre principale. | Les dialogues sont isolés dans `file_dialogs.py`. `MainWindow` passe de 72 à 70 méthodes. Le clavier est testé à deux échelles. |

[Guide de récupération](client-pc.md) · [Mesures au format JSON](mesures/pc-0ab3603.json) · [Défauts ouverts et clos](BUG_TRACKER.md) · [Prochaines priorités](ROADMAP.md)

---

## 13 décembre 2026 · Première passe sur les fichiers et l’interface du client PC

**Révision logicielle `20a9d54` à partir de `b9e5d39`.** Six défauts ont été reproduits et corrigés. Les copies JSON et les sessions CSV obtiennent **4/5** sur leurs opérations locales. L’interface du journal et l’architecture obtiennent **3/5**. La fenêtre principale conserve 72 méthodes et seulement 16 % de couverture dans son fichier. La présente revue n’attribue aucune note globale au firmware ou au client.

| Pour retrouver… | Document |
|---|---|
| L’avis par fonction et par fichier, le barème et les preuves manquantes | [Revue qualité](QUALITY_REVIEW.md) |
| Les six reproductions, les protections et les risques encore ouverts | [Suivi des défauts](BUG_TRACKER.md) |
| Les 41 tests Python, les contrôles C++ isolés, les commandes et les mesures | [Matrice des essais](TEST_MATRIX.md) |
| Les prochaines étapes et leurs critères de réussite | [Feuille de route](ROADMAP.md) |

Les tests couvrent **35 % du client PC** et **98 %** des trois modules consacrés au journal, aux bilans et aux fichiers CSV. Sur 10 000 lignes synthétiques, l’ajout direct au journal sans filtre ramène le temps médian par lot de 50 lignes de 9,12 à 1,24 ms sur trois essais. Les deux travaux PC de GitHub Actions ont réussi sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49121898666/job/151104866475) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49121898666/job/151104866635). La nouvelle série de changements concerne uniquement le logiciel PC hors ligne et les contrôles associés.

**Ce que Windows a permis de trouver.** La première exécution Windows a révélé un fichier temporaire verrouillé après échec de l’encodage PNG. Le test renforcé a reproduit le descripteur encore ouvert sous Linux. La correction finalise immédiatement l’annulation Qt. Le test vérifie le descripteur, le contenu d’origine et l’absence de temporaire.

**Priorité suivante.** Le lecteur CSV utilise 52,67 Mio de mémoire Python pour 100 000 lignes synthétiques, avant affichage. Un arrêt forcé du processus d’essai a préservé la destination et laissé un fichier `.part`. Les [mesures](TEST_MATRIX.md) précisent les conditions et les limites de ces deux expériences.

---

## Bilan après corrections du 12 décembre

Les corrections partent du commit `cb4970e`. Cette revue n’a donné lieu à aucun déploiement sur une carte. Les paragraphes de la **revue initiale** et leurs numéros de ligne décrivent le code avant correction. Le tableau ci-dessous décrit l’état de chaque point au 12 décembre.

| Point | Changement et preuve | État |
|---|---|---|
| F01 | Les échos de réglages s’arrêtent après la clé. Même règle dans le simulateur. Le test C++ vérifie la longueur du préfixe. Le test Python vérifie l’absence de valeurs acceptées et refusées dans les sorties. | Vérifié hors ligne. RAM, console et mémoire RTC réelles à confirmer |
| F02 | Le téléchargement direct depuis GitHub est désactivé. Aucun appel réseau dans `Updater.cpp`. Les interfaces signalent l’indisponibilité. L’envoi de fichier existant reste distinct et hors périmètre. | Annulé le 14 décembre à la demande du propriétaire : la mise à jour est rétablie telle quelle. Risque ouvert, voir F02 dans le suivi des défauts |
| F03 | Un fichier temporaire par requête, contrôle de longueur après fermeture et remplacement par renommage. Tests de stockage simulé et aller-retour HTTP local avec comparaison des octets, y compris après un remplacement refusé. | Vérifié sur ordinateur. Interruptions, concurrence des callbacks et remplacement sur LittleFS réel à confirmer |
| F04 | La demande d’arrêt ne peut plus être oubliée avant le premier tour. Le test Unity vérifie les cinq positions d’arrêt précoce, la fin du son et le silence. | Vérifié sur données synthétiques |
| F05 | Le premier en-tête MP3 est vérifié après ID3. Les 55 voix passent. Les fréquences non prises en charge sont rejetées. | Vérifié hors ligne. Ni décodage intégral ni essai d’écoute |
| F06 | Les flottants non finis donnent `null` et un trou dans les courbes Qt. Tests sur NaN, ±∞ et retour à une valeur numérique. | Vérifié hors ligne |
| P01, P02 | Relecture avant sauvegarde, contrôle de la session et écriture temporaire avant remplacement. Les deux clients filtrent les secrets du schéma et les clés historiques. Test de panne disque, de liste vide et de clé secrète supplémentaire. | Vérifié sur fichiers temporaires |
| P03, P04 | Les fichiers JSON et CSV sont validés avant traitement. Les réponses JSON tronquées produisent un diagnostic, puis le client récupère sur une réponse valide. | Vérifié avec données fictives |
| P05 | La fenêtre attend le signal de fin du fil et ferme le fichier de session. Essai avec un vrai fil Qt et une fenêtre minimale hors écran. | Vérifié sous Linux, Windows non testé |
| P06 | Relecture séparée du tampon du direct. La capacité de 125 points et la fenêtre de 120 secondes sont conservées. | 20 points sur 20 visibles après un fichier de deux lignes |
| P07 | Comparaison de la fin et du début des deux lectures. Une rupture est signalée en l’absence de recouvrement. | Vérifié sur rotation simple. Les séquences identiques restent ambiguës sans curseur serveur |
| P08 | Qt compare les valeurs relues et signale les champs non confirmés, notamment les secrets. La CLI indique un envoi non confirmé. | Vérifié sur réponses simulées. La relecture ne prouve pas la persistance au redémarrage |
| D01, D02, D03 | Origine HTTP testée pour les deux clients, historique daté et ajout d’un travail de tests hors ligne à la CI. | Tests locaux réussis. Workflow distant non exécuté |

### Vérifications reproductibles

Dans `Turret_firmware/`, avec les dépendances Python du client installées, les commandes suivantes n’utilisent aucun matériel.

```sh
python -m unittest discover -s tools/tests -v
g++ -std=c++17 -Wall -Wextra -Werror -Isrc tools/tests/check_files.cpp -o /tmp/check-files
/tmp/check-files data/*/*.mp3
```

**Résultats locaux** — 15 tests Python réussis, 7 tests Unity sélectionnés réussis, 3 contrôles de base Qt et CLI réussis. Le test C++ de confidentialité et stockage accepte les 55 enregistrements. Le formatage des 106 fichiers C++ contrôlés est conforme. Le JavaScript de la page source et compactée passe la vérification de syntaxe. Les 223 clés de traduction concordent.

**Limites** — Le test HTTP a utilisé le simulateur de voix sur la boucle locale. Il ne teste pas ESPAsyncWebServer ni LittleFS. Les essais ne couvrent pas la construction du firmware complet, le matériel, le client Windows emballé ou l’intégralité des suites du dépôt. Les scripts de l’archive initiale décrivent la révision d’origine. Pour évaluer les corrections, utiliser les tests ci-dessus.

---

## Revue initiale du commit `cb4970e`

### Mon avis

La meilleure décision d’architecture du firmware est d’avoir isolé des fonctions C++ sans dépendance à Arduino. On peut vérifier l’audio et le JSON en quelques secondes et reproduire une erreur sur huit échantillons. Je garderais cette organisation. Côté PC, le découpage entre le client HTTP et l’interface Qt est utile. La fenêtre principale concentre toutefois le stockage des données, les fichiers et la présentation. C’est là que plusieurs erreurs se rejoignent.

**Je commencerais par protéger les données.** Un mot de passe peut finir dans les journaux, une sauvegarde valide peut être remplacée par un objet vide et l’interface peut annoncer un succès sans avoir vérifié le résultat. La notation cinq étoiles du 16 novembre décrit une revue passée. Elle ne suffit pas pour conclure à la fiabilité de ces parcours au 12 décembre.

| Ordre | Décision proposée | Pourquoi |
|---|---|---|
| 1 | Corriger F01 et P01 avant de partager des diagnostics ou de se fier aux sauvegardes | Confidentialité et perte de données |
| 2 | Traiter F02 et F03 avant une distribution | Authenticité des mises à jour et intégrité des MP3 |
| 3 | Corriger P03 à P05 et P08 ensemble | Les erreurs de lecture et de fermeture sont mal signalées |
| 4 | Ajouter les cas limites F04 à F06, P02, P06 et P07 aux tests | Faible coût de reproduction sur PC |

**Périmètre.** Revue des fonctions logicielles indépendantes du tir et du ciblage dans `Turret_firmware/`. Les chemins ci-dessous sont relatifs à ce dossier, sauf mention contraire. Aucun appareil connecté. Pas de validation de l’application complète, du port série, du paquet Windows, de la compilation ESP32 ou du matériel. Les constatations ne constituent pas une validation de la tourelle. Cette première étape a précédé les corrections consignées en tête du journal.

**Lecture des preuves.** « Reproduit » désigne une observation locale sur le code du dépôt avec des entrées fictives. « Code » désigne un chemin vérifié en lecture. « Risque » indique que les conditions réelles ou la conséquence finale restent à confirmer. Tous les points étaient ouverts lors de cette première revue. P et F identifient les composants, pas la gravité.

## Firmware

### F01 · Prioritaire · Valeurs confidentielles dans les journaux

**Code firmware et reproduction dans le simulateur.** Le serveur construit une ligne avec le nom et la valeur du réglage. La ligne entière est copiée dans le journal avant que la réponse ne masque les champs secrets. L’écho peut ainsi rester dans le journal courant et celui de la session précédente. Dans le simulateur, un marqueur fictif affecté à un mot de passe apparaît en clair dans le journal. Aucune donnée personnelle utilisée.

**Proposition.** Ne journaliser que le nom du réglage et le résultat. Appliquer la même règle aux valeurs refusées et au simulateur. Considérer les anciens journaux comme confidentiels. Si un journal contenant un vrai mot de passe a été partagé, changer ce mot de passe.

**Critère de clôture.** Une valeur fictive unique, acceptée puis refusée, est absente des sorties de diagnostic, des journaux courant et précédent et de la console. Le test actuel vérifie seulement le masquage de la table des réglages.

Références — `src/web/TurretWebServer.cpp:232–244`, `src/control/Actions.cpp:185–189,228–234,394–397`, `src/board/Log.cpp:52–66,107–110`, `tools/mock_server.py:796–801,957–960`, `tools/check_web.py:86–88`.

### F02 · Prioritaire · Origine des mises à jour non vérifiée

**Code.** Le téléchargement du manifeste puis celui du binaire désactivent la vérification du certificat. Le manifeste publié contient une version et des liens. Je n’ai trouvé aucune vérification de signature du paquet dans ce parcours. De plus, deux versions différentes sont considérées comme une mise à jour disponible, même si la version proposée est antérieure. Ce risque de confiance est distinct du chiffrement de la connexion.

**Proposition.** Éviter les mises à jour à distance tant que l’authenticité des fichiers n’est pas établie. Valider le certificat et la signature des artefacts. Distinguer version plus récente, identique, antérieure et non comparable.

**Critère de clôture.** Sur des fichiers factices, rejeter un certificat non fiable, une signature absente ou invalide et un paquet altéré. Une version antérieure ne doit jamais être présentée comme plus récente.

Références — `src/web/Updater.cpp:55–93,116–128`, `src/web/Updater.h:10–16`, `.github/workflows/release.yml:46–61` à la racine. La limite TLS est déjà reconnue dans le README du firmware, §16.

### F03 · Élevé · Un MP3 écrit peut être annoncé en échec

**Code et bibliothèques vérifiées.** Le dernier bloc ferme le fichier. Le gestionnaire de réponse exige ensuite que ce fichier soit encore ouvert pour conclure au succès. Dans Arduino-ESP32 2.0.17, la fermeture remet le pointeur interne à zéro. Le test booléen échoue donc dans le parcours normal. Le serveur peut renvoyer 400 et omettre l’actualisation du catalogue alors que les octets ont été écrits. Le simulateur mémorise une taille et répond directement, sans reproduire cette séquence.

**Risques associés.** L’état du transfert est partagé entre requêtes et l’écriture se fait directement à destination. Une interruption pourrait laisser un fichier incomplet. Aucun transfert réel exécuté.

**Proposition.** Distinguer transfert terminé, écriture réussie et fichier ouvert. Isoler l’état de chaque envoi. Valider le fichier temporaire avant de remplacer l’ancien.

**Critère de clôture.** Un essai isolé du stockage doit couvrir un fichier envoyé en un bloc, plusieurs blocs, une interruption, un échec d’écriture et deux envois concurrents. La réponse, le catalogue et les octets conservés doivent s’accorder.

Références — `src/web/TurretWebServer.cpp:423–470`, `src/web/TurretWebServer.h:49–52`, `tools/mock_server.py:907–922`, `tools/check_web.py:217–225`. Sources externes consultées — [Arduino FS 2.0.17](https://github.com/espressif/arduino-esp32/blob/2.0.17/libraries/FS/src/FS.cpp#L142-L153) et [ESPAsyncWebServer 3.12.1](https://github.com/ESP32Async/ESPAsyncWebServer/blob/v3.12.1/src/WebRequest.cpp#L928-L938).

### F04 · Moyen · L’arrêt précoce d’une boucle audio est oublié

**Reproduit.** Sur un son synthétique de huit échantillons, un arrêt après le premier ou le troisième laisse la lecture active après 32 échantillons supplémentaires. Après le sixième, l’arrêt fonctionne. Le test existant couvre un arrêt après plusieurs répétitions. Avant la première répétition, la lecture peut réactiver la boucle.

**Proposition et validation.** Mémoriser la demande d’arrêt jusqu’à la fin du son. Vérifier l’arrêt dès le début, avant et pendant le premier tour, puis après plusieurs tours. Dans chaque cas, la fin du son doit être jouée au plus une fois, suivie de silence.

Références — `src/audio/AudioLoop.cpp:7–40`, `test/test_logic/test_main.cpp:1165–1199`.

### F05 · Moyen · La durée de certains MP3 importés change

**Calcul vérifié, aucune anomalie sur les fichiers fournis.** Les 55 voix des huit dossiers sont mono à 22 050 Hz. Leur conversion vers 44 100 Hz est exacte. Le facteur entier utilisé pour les autres fréquences donne une durée théorique de 0,726 s pour une seconde à 32 kHz et de 1,088 s à 48 kHz. Aucun essai d’écoute effectué.

**Proposition et validation.** Afficher les fréquences prises en charge et refuser clairement les autres à l’import, ou adopter un rééchantillonnage fractionnaire. Vérifier la durée d’un son étalon par fréquence.

Références — `src/audio/Audio.cpp:8,301–310`, `src/logic/AudioLogic.h:62–70`, `tools/turret_app/app.py:1370–1377`.

### F06 · Moyen · Valeurs non finies en JSON

**Reproduit sur la fonction seule.** Le sérialiseur produit `[nan,inf]`, invalide en JSON strict. Je n’ai pas établi que ces valeurs surviennent dans les données réelles.

**Proposition et validation.** Définir une représentation des valeurs absentes, par exemple `null`. Vérifier les valeurs finies, NaN et les deux infinis avec un parseur strict, puis contrôler le rendu « indisponible » côté PC.

Référence — `src/logic/Json.h:96–101`.

## Client PC

### P01 · Prioritaire · Une sauvegarde peut être écrasée par un export vide

**Reproduit.** La liste locale commence vide et le chargement dépend des onglets visités. L’export écrit immédiatement ce qui se trouve en mémoire. Avec une liste vide et une sauvegarde fictive existante, j’ai obtenu `{}` et le message « 0 settings exported ». Le changement de connexion ne vide pas explicitement cette liste. Une sauvegarde obsolète est donc aussi possible.

**Proposition.** Demander une lecture fraîche avant export, vérifier que les données correspondent à la session, écrire dans un fichier temporaire puis remplacer l’ancien uniquement en cas de succès. Bloquer l’import si le schéma est inconnu.

**Critère de clôture.** Un export avant chargement, après déconnexion ou après une erreur laisse intacte la sauvegarde précédente. Un export valide se relit et ne contient aucun secret.

Références — `tools/turret_app/app.py:724,1504–1531,1591–1609,1686–1690`. La CLI relit les réglages à l’export dans `tools/turret.py:122–128`.

### P02 · Moyen · Filtrage des secrets différent à l’import et à l’export

**Reproduit avec un nouveau champ fictif.** L’export respecte l’attribut `secret`. L’import s’appuie sur trois noms codés en dur. Dans Qt, une clé fictive déclarée secrète mais absente de cette liste arrive jusqu’à la fonction d’enregistrement. Aucun envoi effectué. Même logique dans le code CLI. Il s’agit d’un défaut d’évolution du schéma, sans preuve que les trois clés actuelles passent ce filtre.

**Proposition et validation.** Partager la règle de filtrage entre les deux clients et les deux directions. Ajouter une quatrième clé secrète fictive au test. Elle doit être exclue à l’import et à l’export.

Références — `tools/turret.py:38,122–137`, `tools/turret_app/client.py:16`, `tools/turret_app/app.py:1595–1609`.

### P03 · Élevé · Un fichier invalide laisse un affichage partiellement modifié

**Reproduit.** Un JSON contenant une liste au lieu d’un objet provoque `AttributeError`. Un CSV avec une heure valide et une valeur mémoire non numérique produit `ValueError` après modification du premier graphique. Les autres graphiques peuvent encore afficher l’ancienne session.

**Proposition et validation.** Valider la structure, les colonnes et toutes les conversions avant d’actualiser l’écran. Signaler la ligne et le champ fautifs. Un fichier vide, incomplet ou mal formé doit laisser l’affichage précédent intact et ne rien envoyer.

Références — `tools/turret_app/app.py:1091–1113,1600–1609`, `tools/turret.py:129–137`.

### P04 · Élevé · Une réponse JSON invalide échappe au traitement des erreurs

**Reproduit.** Avec un corps tronqué à `{`, l’appel direct à `Poller.tick()` laisse remonter `JSONDecodeError` et n’émet aucun signal d’erreur. Cela ne démontre pas que toute l’application s’arrête. Le problème démontré est l’absence de diagnostic normal pour l’utilisateur.

**Proposition et validation.** Valider la réponse dans la couche cliente et traduire l’échec en erreur applicative sans recopier de contenu sensible. Tester un JSON tronqué suivi d’un document correct. L’écran doit indiquer l’échec puis récupérer.

Références — `tools/turret_app/client.py:41–56`, `tools/turret_app/app.py:75–95,186–189`.

### P05 · Élevé · Fermeture acceptée avec un fil encore actif

**Reproduit avec un QThread de test.** Une tâche de 2,5 secondes suffit. Au bout de deux secondes, la fenêtre accepte la fermeture alors que le fil travaille encore. Le résultat de `wait(2000)` est ignoré. Une destruction prématurée de l’objet Qt reste un risque, sans plantage constaté dans cet essai.

**Proposition et validation.** Arrêter les nouvelles demandes, signaler la fermeture en cours, puis terminer celle-ci sur confirmation de fin du fil. Tester une tâche lente et une fermeture répétée. Vérifier aussi que le fichier d’enregistrement est fermé explicitement.

Références — `tools/turret_app/app.py:732–756,1059–1089`, `tools/turret_app/client.py:28–40`.

### P06 · Moyen · Une relecture courte réduit durablement l’historique du graphique

**Reproduit.** Après lecture de deux lignes, le tampon du graphique mémoire passe de 125 à 7 points. Après 20 nouvelles mesures, 7 restent affichées. La reprise du direct ne restaure ni la capacité d’origine ni l’échelle temporelle prévue.

**Proposition et validation.** Séparer les données du direct de la relecture. Après un fichier de deux lignes, vérifier que 20 nouvelles mesures espacées d’une seconde restent visibles et que la fenêtre de 120 secondes est restaurée.

Références — `tools/turret_app/app.py:278–318,1112–1113,1813–1823`.

### P07 · Moyen · La CLI duplique des lignes lors de la rotation du journal

**Reproduit.** Deux lectures successives `A B` puis `B C` donnent `A B B C`. Le client réimprime toute la seconde lecture dès qu’elle ne commence plus par la première. Le tampon du firmware est limité à 4 096 octets.

**Proposition et validation.** Préférer un curseur de lecture ou un numéro de séquence. En attendant, signaler explicitement les ruptures de continuité. Tester une rotation, une perte d’historique et deux messages identiques réellement émis à la suite.

Références — `tools/turret.py:141–151`, `src/board/Log.cpp:8–11,156–181`.

### P08 · Élevé · « Saved » ne confirme pas la persistance

**Code.** Le serveur répond avec le nombre de demandes mises en attente. Qt relit les valeurs après un délai fixe de 0,6 seconde puis affiche « saved » sans comparer la réponse aux modifications demandées. Une valeur refusée ou encore en attente peut être présentée comme enregistrée.

**Proposition et validation.** Distinguer « envoyé », « confirmé » et « résultat inconnu ». Pour les champs non secrets, vérifier la valeur relue. Pour les secrets, utiliser uniquement un résultat explicite sans renvoyer leur contenu. Simuler une valeur refusée et une réponse tardive. Le message de réussite doit disparaître dans ces deux cas tant que le résultat reste incertain.

Références — `src/web/TurretWebServer.cpp:232–244`, `tools/turret_app/app.py:108–113,1686–1690`.

## Documentation et organisation

- **D01 · Reproduit.** Le guide `docs/client-pc.md:20` indique que les deux clients envoient l’en-tête HTTP `Origin`. Une interception en mémoire, sans réseau, donne « absent » pour la CLI et « présent » pour Qt. Corriger la description et vérifier les deux implémentations dans un même test de contrat. Voir `tools/turret.py:46–55` et `tools/turret_app/client.py:28–39`.
- **D02 · Écart de dates.** `docs/client-pc.md:3` et `Turret_firmware/README.md:609` disent qu’il n’y a pas eu d’essai sur carte. `docs/firmware-improvements.md:1346–1359` consigne un essai sur v0.1 le 19 novembre, y compris Qt sur COM3. Cet essai historique ne valide pas tous les changements du 3 décembre. Dater les résultats par version, plateforme et mode de test.
- **D03 · Couverture.** Le workflow `.github/workflows/firmware.yml` vérifie notamment les fonctions natives et le simulateur web. Le workflow de publication crée un paquet Windows. Je n’y ai pas trouvé de contrôles des sauvegardes Qt, de la relecture CSV ou de la CLI. Ajouter ces tests hors écran en premier. Un simulateur qui renvoie directement un succès ne peut pas valider le cycle de vie d’un fichier dans le firmware.
- **Organisation proposée.** Conserver la CLI sans dépendance graphique. Extraire d’abord deux modules Python standard pour les fichiers de sauvegarde et la lecture des journaux. Dans Qt, séparer ensuite les graphiques et le cycle de vie de la fenêtre. Éviter une réécriture globale des 1 989 lignes de `app.py`.

## Trace de lecture et des vérifications

Les 14 Markdown d’origine, soit 6 432 lignes, ont été parcourus intégralement par script pour inventorier les sections, les liens et les mentions pertinentes. La lecture détaillée a porté sur les passages logiciels. Les documents matériels servent de contexte historique.

| Documents du dépôt | Rôle dans la revue |
|---|---|
| `README.md`, `Turret_firmware/README.md` | Organisation du dépôt, formats, limites connues et comportement annoncé |
| `docs/client-pc.md` | Sauvegardes, journaux, graphiques, erreurs et tests attendus |
| `docs/firmware-plan.md`, `docs/firmware-code-review.md`, `docs/firmware-improvements.md` | Conception initiale, évaluations antérieures et chronologie des essais |
| `docs/design-plan.md`, `docs/status-and-history.md`, `docs/experiments.md` | Contexte historique et distinction entre mesures proposées et réalisées |
| `docs/AMELIORATIONS_V2.md`, `docs/carte-v2-plan.md`, `docs/carte-v2-kicad.md`, `docs/carte-v2-etat.md` | Différence entre propositions, guide et état documenté de la seconde révision |
| `Turret2_portable/tools/gpio_study/README.md` | Outil de conception séparé du logiciel revu |

**Environnement Linux testé.** Python 3.12.14, PySide6 Essentials 6.12.1, pyqtgraph 0.14.0, pyserial 3.5, GCC 14.2 et Unity 2.6.1. Aucun secret nécessaire. Installation répétée sans modification des sources.

- **7 tests existants réussis, aucun échec ou test ignoré dans la sélection.** Deux tests JSON et cinq tests audio extraits sans changer leurs assertions de `test/test_logic/test_main.cpp`. Exécution native avec Unity dans un fichier temporaire. Le reste de la suite n’a pas été lancé.
- **3 contrôles complémentaires réussis.** Rendu du texte Qt, tracé d’un graphique mémoire et export CLI filtré avec données fictives. Ce sont des vérifications de composants isolés.
- **Sondes d’erreurs.** Deux exécutions ont produit les mêmes observations. Les sondes décrivent le comportement actuel. Leur code de sortie ne signifie pas que les défauts sont corrigés.

Dans l’environnement cloud préparé, depuis `/workspace/portal-turret-v4/Turret_firmware`, relancer les contrôles de base avec `sh /workspace/.review-offline/check.sh`. Les sondes et leur relevé sont livrés séparément dans le dossier `revue-2026-12-12`. Exécuter `sh verifier.sh` depuis ce dossier sur la même machine. Le brouillon cloud recrée les contrôles de base. Les sondes font partie de l’archive de revue.

## Suivi

| Date | Référence | Décision ou changement | Preuve attendue | État |
|---|---|---|---|---|
| 12/12/2026 | F01–F06, P01–P08, D01–D03 | Revue initiale et propositions | Critères décrits ci-dessus | Ouvert |
| 12/12/2026 | F01–F06, P01–P08, D01–D03 | Corrections et mesures de protection locales | Tableau de suivi en tête de document | Contrôles hors ligne terminés, limites indiquées par point |
| 13/12/2026 | P09–P13 · `eae3842` | Filtrage des clés, doublons, téléchargements vides, capture PNG, confidentialité des champs Qt | Échec initial reproduit, puis tests de régression au vert | Vérifié sous Linux |
| 13/12/2026 | P14–P17 · `eae3842` | Fichiers CSV, bilan anonyme, journal borné et aperçus locaux | Tests sur fichiers temporaires, erreurs simulées et mesure de 10 000 lignes | Vérifié sous Linux |
| 13/12/2026 | P18 · `20a9d54` | Fermeture du fichier PNG annulé | Échec Windows puis test renforcé sur les deux plateformes | Vérifié sur Ubuntu et Windows |
| 13/12/2026 | P09–P17 · `20a9d54` | Suite PC et analyses ciblées | Deux travaux GitHub Actions réussis | Vérifié hors écran sur Ubuntu et Windows |
| 13/12/2026 | R01–R05 | Verrous externes, grands CSV, reprise des fichiers partiels, confidentialité et maintenance | Critères de la feuille de route | Ouvert |
| 13/12/2026 | P19, R02 et R03 · `0ab3603` | Mémoire de lecture, contrôle des champs et récupération | Test de volume, coupures d’écriture et collision de noms | Vérifié sur Windows et Ubuntu |
| 13/12/2026 | R01, R04 et R05 · `0ab3603` | Verrouillage de fichiers, masquage et dialogues | Tests de fichiers ouverts, de contenu et de navigation | Vérifications effectuées, limites résiduelles décrites dans le suivi |
| 13/12/2026 | P20, R01 et R07 · `5625d38` | Nettoyage des aperçus et récupération sans liens physiques | Lecteur externe, fichier témoin et destination concurrente | Vérifié sous Ubuntu et Windows, limites R01b et R07 |
| 13/12/2026 | P21–P23 · `e5cc3c6` | Contraste et mise en page du journal | Deux échecs Windows suivis de deux travaux PC réussis, contrôle sous X11 virtuel | Vérifié à 100 et 200 % |
| 13/12/2026 | R06 · `e5cc3c6` | Trois courbes de 100 000 points | Cinq paires de mesures avec contrôle de chaque point | Baisse du pic mémoire confirmée sous Linux |
| 13/12/2026 | P24 · `6a43ee6` | Figer le bilan avant le choix du chemin | Échec reproduit, puis test avec filtre et actualisation | Vérifié sur Ubuntu et Windows |
| 13/12/2026 | R05 et P25 · `2815f1b` | Modèle du journal, dialogues, champs et fermeture | Deux tests d’import isolés, signaux Qt et fermeture | Cinq cycles sous Ubuntu et Windows, essais prolongés de 50 et 550 cycles sous Linux |
| 14/12/2026 | P26, P27 et R05 · `e5b4586` | Sélecteurs Qt non bloquants et fermeture | Régression sur la fermeture parente et chemins courts Windows | Vérifié dans les deux travaux PC |
| 14/12/2026 | R08 · `e5b4586` | Durée de vie des objets et mémoire | Quatre essais GitHub de 50 cycles et essais Linux prolongés | Objets libérés, hausse de mémoire à suivre |
| 14/12/2026 | P28–P30 et R09 · `498dce6` | Thèmes, contraste, taille de police et menu | Dix tests d’apparence et six captures Qt | Vérifié sur vues isolées, lecture sur écran physique à compléter |
| À compléter | Identifiant et commit | Correction retenue ou justification du report | Résultat daté et plateforme | À vérifier |

Pour clôturer un point, ajouter une ligne avec la révision corrigée et le résultat obtenu. Garder l’entrée initiale afin de conserver l’historique des décisions.
