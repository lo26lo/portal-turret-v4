# Matrice des essais hors ligne

**Révision testée `20a9d54` · 13 décembre 2026 · Linux x86-64 · Python 3.12.14 · Qt hors écran**

[Notes et méthode](QUALITY_REVIEW.md) · [Défauts](BUG_TRACKER.md) · [Priorités](ROADMAP.md)

## Résultats

| Contrôle | Résultat local | Ce qui a réellement été testé |
|---|---|---|
| Python | **41 tests réussis**, 15 existants et 26 nouveaux | Données fictives, erreurs d’E/S, JSON et CSV, confidentialité, rotation du journal, fermeture différée d’un fil Qt, import et export simulés |
| Qt | Réussi | Saisie confidentielle, captures PNG, champs texte, graphiques, filtres français et anglais, annulation, thème sur palettes simulées |
| Vérifications complémentaires du cloud | 7 tests Unity et 3 contrôles Qt/CLI réussis | JSON et audio C++ isolés, rendu de deux vues Qt et export CLI sur réponse simulée. Sélection locale par le script du cloud, distincte du workflow du dépôt |
| `check_files.cpp` | Réussi pour les 55 MP3 | Masquage et stockage simulé, premier en-tête audio après ID3. Aucune écoute ou validation intégrale des flux |
| Ruff et mypy | Réussite des contrôles ciblés ci-dessous | L’analyse complète de `app.py` signale encore trois noms ambigus `E741`. Le typage strict et la complexité concernent deux modules uniquement. |
| Linux et Windows sur GitHub Actions | Travaux PC réussis sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49121898666/job/151104866475) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49121898666/job/151104866635) | Travail `offline` du [workflow](../.github/workflows/firmware.yml). Windows exécute les contrôles Python. Le contrôle C++ indépendant est réservé à Linux. |
| Application complète, exécutable Windows, matériel, port série et firmware complet | **Non évalués** | Ces essais sont hors du bilan. |

Dépendances observées localement – PySide6 Essentials 6.12.1, pyqtgraph 0.14.0, pyserial 3.5, coverage 7.13.1, Ruff 0.14.10 et mypy 1.19.1. Les versions des bibliothèques graphiques restent des minima dans les dépendances du client.

Le [premier essai Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49121756214/job/151104445669) a échoué avec `WinError 32` sur le temporaire d’une capture annulée. Après correction, le même test vérifie aussi que le fichier est fermé et que le répertoire ne conserve aucun temporaire. Les deux travaux PC de `20a9d54` passent les tests, le seuil de couverture, Ruff et mypy. Ces résultats ne préjugent pas du travail séparé `build`.

## Couverture Python

Coverage.py combine les instructions et les branches. Les pourcentages sont arrondis. Le périmètre complet comprend `tools/turret.py` et `tools/turret_app`. Il exclut le simulateur, les tests et le C++.

| Périmètre | Couverture | Interprétation |
|---|---:|---|
| Client PC entier | **35 %** | 2 490 instructions, 674 branches. Aucun seuil global bloquant. |
| `app.py` | 16 % | Les tests utilisent des vues et des fenêtres minimales. |
| `client.py` | 27 % | Réponses fictives. |
| `turret.py` | 56 % | Une partie de la CLI, lecture et sauvegarde. |
| `worker.py` | 61 % | Erreurs et fichiers sur objets simulés. |
| `widgets.py` | 94 % | Composants Qt isolés. |
| `theme.py` | 100 % | Deux palettes simulées. |
| `log_tab.py` | 97 % | Panneau du journal en français et anglais. |
| `reports.py` et `recording.py` | 100 % chacun | Opérations locales sur données de test. |
| `__main__.py` | 0 % | Lancement complet exclu. |
| `log_tab.py` + `reports.py` + `recording.py` | **98 %** | Seuil CI de 90 % sur cet ensemble uniquement. |

Le seuil de 90 % sert à détecter les régressions sur le sous-ensemble déjà bien testé. Les notes tiennent également compte des tests de panne, des plateformes et des limites documentées.

## Reproduction

Depuis `Turret_firmware/` dans un environnement Python 3.12 dédié, exécuter ces commandes. Les tests Qt choisissent automatiquement le mode hors écran. Sous Windows, le workflow définit aussi `PYTHONUTF8=1`.

```sh
python -m pip install -r tools/tests/requirements-dev.txt
python -m coverage run --branch --source=tools.turret_app,tools.turret -m unittest discover -s tools/tests -v
python -m coverage report --skip-empty
python -m coverage report --include="*/recording.py,*/reports.py,*/log_tab.py" --fail-under=90
python -m ruff check --ignore E741 tools/turret_app/app.py
python -m ruff check --exclude app.py tools/turret.py tools/turret_app tools/tests
python -m ruff check --select C901 tools/turret_app/reports.py tools/turret_app/recording.py
python -m mypy --strict tools/turret_app/reports.py tools/turret_app/recording.py
python -m tools.tests.bench_log
```

Sous Linux, le contrôle de fichiers indépendant du matériel utilise un compilateur C++17.

```sh
g++ -std=c++17 -Wall -Wextra -Werror -Isrc tools/tests/check_files.cpp -o /tmp/check-files
/tmp/check-files data/*/*.mp3
```

## Temps d’affichage du journal

Mesure réalisée sur `eae3842`. Le code du journal et le banc de mesure sont inchangés dans `20a9d54`.

Le [banc de mesure](../Turret_firmware/tools/tests/bench_log.py) compare deux façons de présenter **les mêmes 200 lots de 50 lignes** dans le panneau Qt de 860 × 360 pixels. Le chronométrage inclut le traitement des événements Qt. Les deux méthodes gardent les 4 096 dernières lignes et terminent sur le document 9 999.

| Essai | Réaffichage complet, médiane | Ajout direct, médiane | Réaffichage complet, 95ᵉ centile | Ajout direct, 95ᵉ centile |
|---|---:|---:|---:|---:|
| 1 | 9,41 ms | 1,24 ms | 13,12 ms | 1,84 ms |
| 2 | 9,12 ms | 1,20 ms | 15,53 ms | 2,28 ms |
| 3 | 8,94 ms | 1,25 ms | 11,82 ms | 3,71 ms |

Sur ces trois essais, la médiane des médianes passe de **9,12 à 1,24 ms par lot**. Le gain concerne l’ajout à une vue sans filtre. La recherche, le changement de filtre et l’actualisation complète restent distincts. Cette mesure ponctuelle varie avec la charge de la machine. Elle ne prouve aucune durée d’endurance.

## Lecture CSV et interruption du processus

**Linux, révision `20a9d54`.** Le test utilise l’en-tête et la ligne numérique valide de `test_csv_validated_before_plotting` dans `test_offline.py`. La ligne est répétée à l’identique avec des fins de ligne LF. La durée indiquée est la médiane de cinq appels de `read_recording`, fichier déjà créé. Le pic provient d’un sixième passage avec `tracemalloc`. Le tableau exclut les graphiques et la mémoire native de Qt.

| Lignes de données | Taille en octets | Lecture médiane | Pic des allocations Python |
|---:|---:|---:|---:|
| 1 000 | 19 065 | 2,3 ms | 0,56 Mio |
| 10 000 | 190 065 | 27,6 ms | 5,30 Mio |
| 100 000 | 1 900 065 | 329,5 ms | 52,67 Mio |

Sur cet échantillon, la mémoire augmente à peu près proportionnellement au nombre de lignes. Un fichier de 1,9 Mo occupe environ 53 Mio avant son affichage. Les résultats dépendent des colonnes, de la machine et de sa charge.

**Arrêt brutal simulé.** Un processus enfant a ouvert une session `CsvRecording` vers un fichier existant dans un répertoire temporaire. Après dix lignes de texte fictif, `os._exit(23)` a interrompu le processus avant la fermeture normale. Le fichier initial est resté identique octet par octet. Un seul fichier `.part` a subsisté, avec l’en-tête et les dix lignes. L’essai ne reproduit ni une coupure électrique ni une panne de disque. Une récupération volontaire reste à concevoir.
