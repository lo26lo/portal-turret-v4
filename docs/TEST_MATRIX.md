# Matrice des essais hors ligne

**Révision testée `0ab3603` · 13 décembre 2026 · Linux x86-64 · Python 3.12.14 · Qt hors écran**

[Notes et méthode](QUALITY_REVIEW.md) · [Défauts](BUG_TRACKER.md) · [Priorités](ROADMAP.md) · [Mesures détaillées au format JSON](mesures/pc-0ab3603.json)

## Résultats

| Contrôle | Résultat local | Ce qui a réellement été testé |
|---|---|---|
| Python | **63 tests réussis**, 41 existants et 22 nouveaux | Données fictives, erreurs d’E/S, JSON et CSV, confidentialité, rotation du journal, fermeture différée d’un fil Qt, import et export simulés |
| Qt | Réussi | Saisie confidentielle, captures PNG, champs texte, graphiques, filtres français et anglais, annulation, thème sur palettes simulées, Ctrl+F et Tab à 100 et 200 % |
| Vérifications complémentaires du cloud, révision précédente | 7 tests Unity et 3 contrôles Qt/CLI réussis | JSON et audio C++ isolés, rendu de deux vues Qt et export CLI sur réponse simulée. Sélection locale par le script du cloud, distincte du workflow du dépôt |
| `check_files.cpp` | Réussi pour les 55 MP3 | Masquage et stockage simulé, premier en-tête audio après ID3. Aucune écoute ou validation intégrale des flux |
| Ruff et mypy | Réussite des contrôles ciblés ci-dessous | L’analyse complète de `app.py` signale encore trois noms ambigus `E741`. Le typage strict concerne deux modules et la complexité quatre. |
| Linux et Windows sur GitHub Actions | Travaux PC réussis sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49125793796/job/151117130822) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49125793796/job/151117130550) | Travail `offline` du [workflow](../.github/workflows/firmware.yml). Windows exécute les contrôles Python. Le contrôle C++ indépendant est réservé à Linux. |
| Application complète, exécutable Windows, matériel, port série et firmware complet | **Non évalués** | Ces essais sont hors du bilan. |

Dépendances observées localement – PySide6 Essentials 6.12.1, pyqtgraph 0.14.0, pyserial 3.5, coverage 7.13.1, Ruff 0.14.10 et mypy 1.19.1. Les versions des bibliothèques graphiques restent des minima dans les dépendances du client.

Le [premier essai Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49121756214/job/151104445669) a échoué avec `WinError 32` sur le temporaire d’une capture annulée. Après correction, le même test vérifie aussi que le fichier est fermé et que le répertoire ne conserve aucun temporaire. Les deux travaux PC de [`20a9d54`](https://github.com/lo26lo/portal-turret-v4/actions/runs/49121898666) puis de [`0ab3603`](https://github.com/lo26lo/portal-turret-v4/actions/runs/49125793796) ont passé les tests, le seuil de couverture, Ruff et mypy. Le travail séparé [`build`](https://github.com/lo26lo/portal-turret-v4/actions/runs/49125793796/job/151117130826) a échoué sur les deux révisions. L’exécution globale est donc en échec. Les notes portent uniquement sur les fonctions effectivement vérifiées.

Les quatre contrôles PC ont aussi été répétés dans une extraction propre de `0ab3603` sous Linux. La suite de 63 tests, le seuil de couverture, les analyses statiques et le parcours clavier à 200 % ont réussi.

## Couverture Python

Coverage.py combine les instructions et les branches. Les pourcentages sont arrondis. Le périmètre complet comprend `tools/turret.py` et `tools/turret_app`. Il exclut le simulateur, les tests et le C++.

| Périmètre | Couverture | Interprétation |
|---|---:|---|
| Client PC entier | **39 %** | 2 630 instructions, 708 branches. Aucun seuil global bloquant. |
| `app.py` | 15 % | Les tests utilisent des vues et des fenêtres minimales. |
| `client.py` | 27 % | Réponses fictives. |
| `turret.py` | 56 % | Une partie de la CLI, lecture et sauvegarde. |
| `worker.py` | 61 % | Erreurs et fichiers sur objets simulés. |
| `widgets.py` | 94 % | Composants Qt isolés. |
| `theme.py` | 100 % | Deux palettes simulées. |
| `log_tab.py` et `file_dialogs.py` | 100 % chacun | Panneau et dialogues de fichiers testés hors écran avec sélection de chemins simulée. |
| `reports.py` et `recording.py` | 100 % chacun | Opérations locales sur données de test. |
| `__main__.py` | 0 % | Lancement complet exclu. |
| Journal, dialogues de fichiers, rapports et CSV | **100 %** | 393 instructions et 92 branches. Seuil CI de 98 % pour ces quatre fichiers. |

Le seuil de 98 % sert à détecter les régressions sur le sous-ensemble déjà bien testé. Les notes tiennent également compte des tests de panne, des plateformes et des limites documentées.

## Reproduction

Depuis `Turret_firmware/` dans un environnement Python 3.12 dédié, exécuter ces commandes. Les tests Qt choisissent automatiquement le mode hors écran. Sous Windows, le workflow définit aussi `PYTHONUTF8=1`.

```sh
python -m pip install -r tools/tests/requirements-dev.txt
python -m coverage run --branch --source=tools.turret_app,tools.turret -m unittest discover -s tools/tests -v
python -m coverage report --skip-empty
python -m coverage report --include="*/recording.py,*/reports.py,*/log_tab.py,*/file_dialogs.py" --fail-under=98
python -m ruff check --ignore E741 tools/turret_app/app.py
python -m ruff check --exclude app.py tools/turret.py tools/turret_app tools/tests
python -m ruff check --select C901 tools/turret_app/reports.py tools/turret_app/recording.py tools/turret_app/log_tab.py tools/turret_app/file_dialogs.py
python -m mypy --strict tools/turret_app/reports.py tools/turret_app/recording.py
python -m tools.tests.bench_log
python -m tools.tests.bench_csv
```

Sous Linux, le contrôle de fichiers indépendant du matériel utilise un compilateur C++17.

```sh
g++ -std=c++17 -Wall -Wextra -Werror -Isrc tools/tests/check_files.cpp -o /tmp/check-files
/tmp/check-files data/*/*.mp3
```

## Fichiers et interface sur les deux plateformes

| Cas | Preuve observable | Test de référence |
|---|---|---|
| Remplacement d’un JSON ouvert | Sous Windows le lecteur bloque le remplacement, la destination reste identique puis l’écriture réussit après fermeture. Sous Linux le lecteur conserve les anciens octets et le nom désigne la nouvelle copie. | `test_external_reader_during_json_replacement` |
| Limite de sauvegarde | 1 Mio avec caractères accentués est accepté. Un octet supplémentaire et une erreur de synchronisation disque laissent la copie d’origine intacte. | `test_backup_size_utf8_boundary_and_failed_sync` |
| Aperçu déjà ouvert par un processus enfant | Le lecteur garde accès aux octets. Sous Windows, le fichier reste présent jusqu’à la libération du verrou et au second nettoyage explicite du test. | `test_preview_file_open_in_another_process` |
| Coupure en cours de ligne | Toutes les coupures intermédiaires d’une ligne avec accents et champ multiligne conservent la ligne complète précédente octet par octet. | `test_torn_last_record_including_incomplete_utf8` |
| Conflit de noms | Si une autre écriture crée la destination entre la sélection et la publication, la récupération échoue sans remplacer son contenu. | `test_failed_publication_and_race_never_overwrite` |
| Navigation | Le raccourci de recherche sélectionne le texte. Tab quitte la vue de lecture. La sélection de l’anglais conserve la recherche. Deux échelles sont testées en CI. | `test_keyboard_navigation_and_language` |

Les tests [de stockage](../Turret_firmware/tools/tests/test_storage.py) et [de dialogues](../Turret_firmware/tools/tests/test_dialogs.py) créent des répertoires temporaires spécifiques à chaque essai. Les sélecteurs du système sont simulés. Les E/S, les processus enfants et les composants Qt utilisent les bibliothèques réelles.

Le bilan a aussi été vérifié localement avec trois journaux de contrôle des 12 et 13 décembre, de 38, 125 et 140 lignes. Pour chaque fichier, les trois compteurs entiers totalisent le nombre de lignes. Les seules autres données du JSON sont les libellés fixes et la version. Ces journaux de réussite ne couvrent pas tous les niveaux. Les cas d’erreur et d’avertissement utilisent en complément des exemples synthétiques.

## Temps d’affichage du journal

Le [banc du journal](../Turret_firmware/tools/tests/bench_log.py) compare 200 ajouts de 50 lignes par méthode, à 860 × 360 pixels. Sur `0ab3603`, la médiane des trois temps médians est de 9,69 ms par lot avec réaffichage complet et de 1,33 ms avec ajout direct. Chaque essai termine avec les 4 096 lignes les plus récentes. L’ajout direct concerne la vue sans filtre.

## Lecture CSV avant et après

Le [banc CSV](../Turret_firmware/tools/tests/bench_csv.py) a été exécuté sur les deux lecteurs dans le même environnement Linux. Il répète la même ligne numérique valide avec des fins de ligne LF. Le temps correspond à la médiane de cinq lectures du fichier déjà créé. Un sixième passage avec `tracemalloc` mesure le pic des allocations Python. La présentation graphique et les allocations natives de Qt sont exclues.

| Lignes | Taille en octets | Temps avant `aa470b9` | Temps après `0ab3603` | Pic avant | Pic après |
|---:|---:|---:|---:|---:|---:|
| 1 000 | 19 065 | 2,5 ms | 1,7 ms | 0,56 Mio | 0,21 Mio |
| 10 000 | 190 065 | 29,0 ms | 17,0 ms | 5,30 Mio | 0,94 Mio |
| 100 000 | 1 900 065 | 332,1 ms | 164,3 ms | 52,67 Mio | 7,17 Mio |

Le pic baisse de **86,4 %** à 100 000 lignes. Le seuil de régression choisi est de 12 Mio sur ce cas. L’ancien lecteur échouait à ce contrôle. L’essai exige aussi le bon nombre de lignes, la précision du dernier horodatage et les valeurs de début et de fin. Le temps varie avec la machine et ne bloque pas l’intégration. La mémoire augmente encore avec la longueur du fichier.

### Contrôle avec une courbe affichée sous Linux

Pour mesurer le coût du rendu, un autre essai lance un processus Python neuf avec Qt hors écran pour chaque relevé. Il affiche une courbe `TimeSeries` de 860 × 360 pixels, lit 100 000 lignes, prépare une série de valeurs fictives, traite les événements Qt puis vérifie la capture et la présence de 100 000 points. Pour la ligne d’indice `i` de 0 à 99 999, l’horodatage vaut `i` et la valeur affichée vaut `32 + i % 9`. Seul le module de lecture change entre les deux séries.

Les mesures ci-dessous donnent le maximum de mémoire résidente du processus depuis son lancement, relevé avec `resource.getrusage` et exprimé en Mio. Chaque colonne indique la médiane de trois essais. Elle inclut Python, Qt et les bibliothèques chargées.

| Lecteur | Courbe vide | Après lecture | Après affichage | Lecture et rendu |
|---|---:|---:|---:|---:|
| `aa470b9` | 102,3 Mio | 162,8 Mio | 201,3 Mio | 1,837 s |
| `0ab3603` | 102,2 Mio | 109,3 Mio | 153,5 Mio | 1,619 s |

Avec une courbe, le pic médian du processus baisse de **47,8 Mio**, soit **23,7 %**. Le résultat concerne une vue isolée. Les allocations intermédiaires nécessaires aux courbes et le coût des autres fenêtres restent à examiner. Le chiffre de 86,4 % concerne exclusivement le lecteur mesuré plus haut.

## Arrêt brutal et récupération

Un processus enfant a ouvert une session `CsvRecording` vers une destination existante, puis a quitté avec `os._exit(23)` après **13 lignes**, sans fermeture normale. L’ancienne copie reste identique. La récupération volontaire crée un CSV complet de 13 lignes, identique au `.part`, et préserve les deux fichiers d’origine. Le choix de 13 lignes permet de détecter un retour à l’ancien vidage du tampon par tranches de dix.

Les essais valident une interruption du processus, hors coupure électrique et panne du support. La [procédure de récupération](client-pc.md) précise les contraintes du système de fichiers et le traitement des lignes incomplètes.
