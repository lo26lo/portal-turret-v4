# Matrice des essais hors ligne

**Révision testée `e5b4586` · 14 décembre 2026 · Linux x86-64 · Python 3.12.14 · Qt 6.12.1**

[Notes et méthode](QUALITY_REVIEW.md) · [Défauts](BUG_TRACKER.md) · [Priorités](ROADMAP.md) · [Mesures actuelles](mesures/pc-e5b4586.json) · [Mesures de `2815f1b`](mesures/pc-2815f1b.json) · [Mesures de `e5cc3c6`](mesures/pc-e5cc3c6.json) · [Mesures de `0ab3603`](mesures/pc-0ab3603.json)

## Résultats

| Contrôle | Résultat local | Ce qui a réellement été testé |
|---|---|---|
| Python | **98 tests réussis sous Linux**, dont six nouveaux | Les essais du 13 décembre sont complétés par six scénarios de composition et de fermeture. Les tests du journal utilisent de vrais sélecteurs Qt. |
| Qt | 17 tests répétés à 100 et 200 % | Navigation, affichage, formulaires, signaux et dialogues hors écran. Sur X11 virtuel à 200 %, 31 tests de ces modules ont également réussi. |
| Vérifications complémentaires du cloud, révision antérieure | 7 tests Unity et 3 contrôles Qt/CLI réussis | JSON et audio C++ isolés, rendu de deux vues Qt et export CLI sur réponse simulée. Sélection locale par le script du cloud, distincte du workflow du dépôt |
| `check_files.cpp` | Réussi pour les 55 MP3 | Masquage et stockage simulé, premier en-tête audio après ID3. Aucune écoute ou validation intégrale des flux |
| Ruff et mypy | Réussite des contrôles ciblés ci-dessous | L’analyse complète de `app.py` signale encore trois noms ambigus `E741`. Le typage strict concerne six modules et la complexité huit. |
| Linux et Windows sur GitHub Actions | Travaux PC réussis sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49232891043/job/151460775178) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49232891043/job/151460774910) | Le travail `offline` du [workflow](../.github/workflows/firmware.yml) exécute deux essais de 50 cycles par système en complément des tests unitaires. |
| Application complète, exécutable Windows, matériel, port série et firmware complet | **Non évalués** | Ces essais sont hors du bilan. |

Dépendances observées localement – PySide6 Essentials 6.12.1, pyqtgraph 0.14.0, NumPy 2.5.5, pyserial 3.5, psutil 7.2.2 pour les mesures, coverage 7.13.1, Ruff 0.14.10 et mypy 1.19.1. Les versions des bibliothèques graphiques restent des minima dans les dépendances du client.

### Échecs suivis sur Windows

| Révision | Observation | Dernière vérification |
|---|---|---|
| [Premier essai](https://github.com/lo26lo/portal-turret-v4/actions/runs/49121756214/job/151104445669) | `WinError 32` sur le temporaire d’une capture annulée | Depuis `20a9d54`, le test vérifie la fermeture immédiate et l’absence du temporaire. |
| [`5625d38`](https://github.com/lo26lo/portal-turret-v4/actions/runs/49127509071/job/151122641523) | Le panneau du journal impose 904 pixels au lieu de 760. | Le changement de disposition des actions du bas dans `bbf5c1b` débloque cet essai. |
| [`bbf5c1b`](https://github.com/lo26lo/portal-turret-v4/actions/runs/49127742401/job/151123377913) | Les commandes du haut imposent encore 1 322 pixels avec une police de 24 pixels. | Les deux rangées s’adaptent à 760 pixels sur `e5cc3c6`. L’essai vérifie aussi la place du texte de résultat. |
| [`13c882d`](https://github.com/lo26lo/portal-turret-v4/actions/runs/49232676477/job/151460074316) | Le chemin temporaire Windows emploie un nom court, Qt affiche le nom complet. Les tests les traitaient comme deux dossiers. | Sur `e5b4586`, les tests vérifient l’identité du dossier avec `samefile` et le nom exact du fichier. |

Les contrôles PC ont réussi sur `e5b4586`. Le [travail de construction](https://github.com/lo26lo/portal-turret-v4/actions/runs/49232891043/job/151460774431) distinct a échoué. Le statut global du workflow est donc en échec. Sur la [révision du 13 décembre](https://github.com/lo26lo/portal-turret-v4/actions/runs/49157650040), les deux travaux PC ont réussi et la construction générale a échoué. Sous Linux, une extraction propre de `e5b4586` a passé les 98 tests, les deux seuils de couverture, les analyses ciblées et les 17 contrôles à 200 %. Conserver l’arborescence complète de `Turret_firmware/` pour reproduire ces contrôles. Les deux tests exclus sous Windows sont `test_public_cache_is_rejected` et `test_old_libc_fails_closed`.

## Couverture Python

Coverage.py combine les instructions et les branches. Les pourcentages sont arrondis. Le périmètre complet comprend `tools/turret.py` et `tools/turret_app`. Il exclut le simulateur, les tests et le C++.

| Périmètre | Couverture | Interprétation |
|---|---:|---|
| Client PC entier | **44 %** | 2 875 instructions et 760 branches. La couverture passe de 43,08 à 43,80 % avant arrondi. Aucun seuil global bloquant. |
| `app.py` | 13 % | 225 instructions ou branches couvertes sur 1 764 après l’extraction des champs Qt. |
| `app.py` et `form_fields.py` | 15,58 % | 284 sur 1 823 contre 278 sur 1 822 pour `app.py` avant l’extraction. |
| `client.py` | 27 % | Réponses fictives. |
| `turret.py` | 56 % | Une partie de la CLI, lecture et sauvegarde. |
| `worker.py` | 61 % | Erreurs et fichiers sur objets simulés. |
| `widgets.py` | 96 % | Composants Qt isolés. |
| `theme.py` | 100 % | Deux palettes simulées. |
| `log_tab.py`, `file_dialogs.py` et `file_picker.py` | 100 % chacun | Sélection Qt, annulation, vérification du chemin et écriture réelle pour le journal. Les sélecteurs d’autres fonctions restent simulés. |
| `reports.py` et `recording.py` | 100 % chacun | Opérations locales sur données de test. |
| `__main__.py` | 0 % | Lancement complet exclu. |
| Journal, formulaires, dialogues de fichiers, rapports et CSV | **100 %** | 553 instructions et 120 branches. Seuil CI de 98 % pour ces six fichiers. |
| `previews.py` et `publish.py` | **97 % ensemble** | 115 instructions et 32 branches, seuil CI de 80 %. Le cache atteint 100 % et la publication 88 % sous Linux. Une partie du renommage est propre à Windows. |

Les deux seuils portent sur des groupes de fichiers distincts. Les notes tiennent également compte des tests de panne, des plateformes et des limites documentées.

## Reproduction

Depuis `Turret_firmware/` dans un environnement Python 3.12 dédié, exécuter ces commandes. Les tests Qt choisissent automatiquement le mode hors écran. Sous Windows, le workflow définit aussi `PYTHONUTF8=1`.

```sh
python -m pip install -r tools/tests/requirements-dev.txt
python -m coverage run --branch --source=tools.turret_app,tools.turret -m unittest discover -s tools/tests -v
python -m coverage report --skip-empty
python -m coverage report --include="*/recording.py,*/reports.py,*/log_tab.py,*/file_dialogs.py,*/form_fields.py,*/file_picker.py" --fail-under=98
python -m coverage report --include="*/publish.py,*/previews.py" --fail-under=80
python -m ruff check --ignore E741 tools/turret_app/app.py
python -m ruff check --exclude app.py tools/turret.py tools/turret_app tools/tests
python -m ruff check --select C901 tools/turret_app/reports.py tools/turret_app/recording.py tools/turret_app/log_tab.py tools/turret_app/file_dialogs.py tools/turret_app/previews.py tools/turret_app/publish.py tools/turret_app/form_fields.py tools/turret_app/file_picker.py
python -m mypy --strict tools/turret_app/reports.py tools/turret_app/recording.py tools/turret_app/previews.py tools/turret_app/publish.py tools/turret_app/form_fields.py tools/turret_app/file_picker.py
```

Sous Linux, pour répéter les 17 essais à 200 % et les mesures facultatives dans un terminal, utiliser les commandes suivantes. Sous Windows, le travail PC définit `QT_SCALE_FACTOR` à `2` pour la même commande `unittest`.

```sh
QT_SCALE_FACTOR=2 python -m unittest tools.tests.test_dialogs.DialogTests.test_keyboard_navigation_and_language tools.tests.test_desktop_views tools.tests.test_local_architecture.LocalViewTests tools.tests.test_dialog_lifecycle
python -m tools.tests.bench_log
python -m tools.tests.bench_csv
python -m tools.tests.bench_charts
```

Sous Linux, le contrôle de fichiers indépendant du matériel utilise un compilateur C++17.

```sh
g++ -std=c++17 -Wall -Wextra -Werror -Isrc tools/tests/check_files.cpp -o /tmp/check-files
/tmp/check-files data/*/*.mp3
```

## Architecture des composants locaux · `e5b4586`

Les [tests de séparation](../Turret_firmware/tools/tests/test_local_architecture.py) complètent les [dialogues](../Turret_firmware/tools/tests/test_dialogs.py). La [fiche d’architecture](architecture-client-pc.md) détaille la reproduction.

| Cas | Critère vérifié | Portée |
|---|---|---|
| Imports | Le modèle fonctionne sans paquets tiers. Les vues s’ouvrent sans charger la fenêtre principale, le module CLI, les graphiques ou le client de communication. | Deux interpréteurs neufs, avant toute opération JSON. |
| Rétention et filtres | L’ajout en bloc et ligne à ligne donne le même historique. Le filtre ne retrouve pas le texte d’un secret masqué. | Modèle seul, 4 136 lignes fictives. |
| Bilan au clic | Avant correction, un avertissement arrivé pendant le dialogue remplaçait les compteurs attendus. Le test exige maintenant une information et une erreur dans le document initial. | Actualisation simulée pendant le choix du chemin et écriture réelle du fichier. |
| Formulaire et signal Qt | La valeur lue reflète l’édition locale et le champ privé reste initialement vide. Un signal mis en file arrive directement dans la vue. | Composants isolés, aux deux échelles. |
| Fermeture | La fermeture de la fenêtre parente annule le sélecteur. La réduction conserve le nom édité. Une réponse tardive ne remplace pas la sélection suivante. | [Six cas d’intégration](../Turret_firmware/tools/tests/test_dialog_lifecycle.py) complètent les essais d’objets isolés. |

La comparaison de `app.py` seul entre les deux premières versions de l’architecture est sensible au déplacement de code déjà testé vers `form_fields.py`. La couverture de `app.py` seul baisse de 15,26 à 12,76 %. Une fois les champs réintégrés dans la mesure, le taux atteint 15,58 %. Il reste 1 539 instructions ou branches non exercées dans ce groupe contre 1 544 auparavant.

## Dialogue réel et fermeture · `e5b4586`

Le [banc](../Turret_firmware/tools/tests/bench_dialogs.py) suit une fenêtre, un panneau, un tampon, un champ privé et un sélecteur par cycle. Les essais alternent fermeture de la fenêtre et annulation du dialogue. La vérification des références faibles a réussi à chaque cycle. Les colonnes mémoire indiquent la mémoire résidente du processus, mesurée avec `psutil`. Les valeurs de différentes machines ne sont pas directement comparables.

| Plateforme GitHub | Cycles | Objets libérés | Éditeur Qt détecté | RSS au cycle 10 | RSS au cycle 50 |
|---|---:|---:|---:|---:|---:|
| Ubuntu hors écran | 50 | 250 / 250 | 50 | 82 256 Kio | 83 032 Kio |
| Ubuntu sous X11 virtuel | 50 | 250 / 250 | 50 | 83 016 Kio | 84 036 Kio |
| Windows hors écran | 50 | 250 / 250 | 50 | 55 960 Kio | 57 268 Kio |
| Windows avec le module `windows` | 50 | 250 / 250 | 0 | 102 936 Kio | 112 980 Kio |

La détection cherche le champ `fileNameEdit` de Qt. Son absence avec le module Windows est cohérente avec l’emploi du sélecteur système. Sur X11, Qt a fourni son propre éditeur. Ces essais automatisent l’annulation et la fermeture. La validation de fichiers par saisie du nom se fait avec l’éditeur Qt. Il n’y a pas eu d’essai manuel sur écran physique.

Sous Linux, depuis `Turret_firmware/`, avec Xvfb et les bibliothèques X11 du workflow disponibles, exécuter les deux commandes suivantes.

```sh
QT_QPA_PLATFORM=offscreen python -m tools.tests.bench_dialogs --qt-dialogs
QT_QPA_PLATFORM=xcb xvfb-run -a -s "-screen 0 1920x1200x24 -nolisten tcp" python -m tools.tests.bench_dialogs
```

Sur Windows, dans PowerShell, exécuter ces deux variantes dans une session dédiée.

```powershell
$env:QT_QPA_PLATFORM = "offscreen"
python -m tools.tests.bench_dialogs --qt-dialogs
$env:QT_QPA_PLATFORM = "windows"
python -m tools.tests.bench_dialogs
```

### Essais locaux prolongés

Avec `--cycles 550` sur `13c882d`, les 2 750 objets suivis ont été libérés dans chacun des deux processus. Du cycle 50 au cycle 550, la mémoire résidente augmente de 9 148 Kio hors écran et de 11 936 Kio sous X11. La révision `e5b4586` modifie seulement les comparaisons de chemins des tests Windows. Le banc et le code du journal sont identiques.

Un contrôle complémentaire hors écran conserve la fenêtre pendant 550 ouvertures. Un processus utilise un simple `QWidget` et un `QFileDialog`, l’autre le journal. Les deux alternent les mêmes filtres, ferment le dialogue après 6 ms et traitent les suppressions différées. Du cycle 50 au cycle 550, la hausse est de 9 912 Kio avec le widget témoin et de 10 944 Kio avec le journal. Le nombre de widgets Qt recensés reste stable dans chaque processus. Ce relevé unique par cas ne permet pas d’attribuer la différence à un composant. [Mesures détaillées](mesures/pc-e5b4586.json) · [Risque R08](BUG_TRACKER.md)

## Fichiers et interface sur les deux plateformes

| Cas | Preuve observable | Test de référence |
|---|---|---|
| Remplacement d’un JSON ouvert | Sous Windows le lecteur bloque le remplacement, la destination reste identique puis l’écriture réussit après fermeture. Sous Linux le lecteur conserve les anciens octets et le nom désigne la nouvelle copie. | `test_external_reader_during_json_replacement` |
| Limite de sauvegarde | 1 Mio avec caractères accentués est accepté. Un octet supplémentaire et une erreur de synchronisation disque laissent la copie d’origine intacte. | `test_backup_size_utf8_boundary_and_failed_sync` |
| Aperçu déjà ouvert par un processus enfant | Le lecteur garde accès aux octets. Sous Windows, le fichier reste présent jusqu’à la libération du verrou. La nouvelle instance termine le nettoyage et conserve le témoin. | `test_preview_file_open_in_another_process` |
| Deux sessions ou copie remplacée | Les copies d’une session active et les fichiers modifiés ou remplacés entre deux tentatives restent intacts. | `test_session_isolation_and_retry` et `test_modified_and_replaced_previews_are_not_deleted` |
| Refus du lien physique | Le test simule le refus de `os.link`. Le système exécute le renommage exclusif via `os.rename` sur Windows ou `renameat2` sous Linux. Une création concurrente est conservée. Les volumes FAT et exFAT restent à vérifier. | `test_system_rename_without_hard_links` et `test_concurrent_creation_does_not_get_overwritten` |
| Contraste de la sélection | Sur le fond `#e07a10`, le texte `#141414` donne 6,11 pour 1 au lieu de 3,02 pour le blanc. Le seuil est 4,5 sur deux palettes, dans les groupes actif et inactif. | `test_selection_contrast_on_both_palettes` |
| Coupure en cours de ligne | Toutes les coupures intermédiaires d’une ligne avec accents et champ multiligne conservent la ligne complète précédente octet par octet. | `test_torn_last_record_including_incomplete_utf8` |
| Conflit de noms | Si une autre écriture crée la destination entre la sélection et la publication, la récupération échoue sans remplacer son contenu. | `test_failed_publication_and_race_never_overwrite` |
| Navigation | Le raccourci de recherche sélectionne le texte. Tab quitte la vue de lecture. La sélection de l’anglais conserve la recherche. Deux échelles sont testées en CI. | `test_keyboard_navigation_and_language` |

Les tests [de stockage](../Turret_firmware/tools/tests/test_storage.py), [de cache et de publication](../Turret_firmware/tools/tests/test_cache_publication.py) et [de dialogues](../Turret_firmware/tools/tests/test_dialogs.py) créent des répertoires temporaires spécifiques à chaque essai. Le journal utilise l’éditeur de fichiers Qt dans les tests unitaires. Les sélecteurs pour les captures et les réglages sont simulés. Les E/S, les processus enfants et les composants Qt utilisent les bibliothèques réelles.

Le bilan a aussi été vérifié localement avec trois journaux de contrôle des 12 et 13 décembre, de 38, 125 et 140 lignes. Pour chaque fichier, les trois compteurs entiers totalisent le nombre de lignes. Les seules autres données du JSON sont les libellés fixes et la version. Ces journaux de réussite ne couvrent pas tous les niveaux. Les cas d’erreur et d’avertissement utilisent en complément des exemples synthétiques.

## Journal sur 100 000 lignes · `e5cc3c6` et `2815f1b`

Sur `2815f1b`, la répétition hors écran a confirmé le compteur final de 4 096 lignes. Sur `e5cc3c6`, le même essai local a réussi sous Linux hors écran puis sur un serveur X11 virtuel avec le module Qt `xcb`. À 200 %, avec une police de 24 pixels, le panneau reçoit 1 000 lots de 100 lignes fictives. Tous les 25 lots, le scénario alterne les langues et fait varier le filtre et la largeur. Après chaque lot, il compare toutes les lignes visibles au résultat attendu, contrôle le compteur et vérifie la position des commandes. À la fin de chaque exécution, les lignes 95 904 à 99 999 sont présentes, soit **4 096 lignes**. La [capture du panneau étroit](img/journal-pc-etroit.png) utilise un exemple de sept lignes à taille normale de l’écran et une police de 24 pixels.

Il s’agit d’un essai de volume sur un panneau isolé. La lisibilité sur écran physique, les lecteurs d’écran et les sessions interactives prolongées restent à évaluer. Le mode hors écran de Qt émet l’avertissement `propagateSizeHints`. Les mêmes vérifications de géométrie réussissent sous X11 virtuel sans cet avertissement.

<details>
<summary>Reproduire l’essai du journal sous Linux depuis Turret_firmware/</summary>

```sh
QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=2 python - <<'PYTHON'
from PySide6.QtWidgets import QApplication
from tools.turret_app.log_tab import LogPanel
from tools.turret_app.theme import apply_theme

qt = QApplication([])
apply_theme(qt)
panel = LogPanel()
font = panel.font()
font.setPixelSize(24)
panel.setFont(font)
panel.resize(760, 435)
panel.show()


def row(i):
    return ("Erreur CSV " if i % 17 == 0 else "Fichier ") + str(i)


for batch in range(1000):
    if batch % 25 == 0:
        panel.language.setCurrentIndex(batch // 25 % 2)
        panel.search.setText("csv" if batch // 25 % 3 else "")
        panel.resize(760 if batch // 25 % 4 < 2 else 1100, 435)
    end = (batch + 1) * 100
    panel.append("\n".join(map(row, range(end - 100, end))))
    qt.processEvents()
    expected = [
        row(i)
        for i in range(max(0, end - 4096), end)
        if not panel.search.text() or i % 17 == 0
    ]
    assert panel.view.toPlainText().splitlines() == expected, batch
    assert panel.count.text() == f"{len(expected)} / {min(end, 4096)}", (
        batch,
        panel.count.text(),
    )
    for a in (panel.auto, panel.language, panel.refresh, panel.clear):
        assert a.geometry().bottom() < panel.view.y(), batch
    for a in (panel.export, panel.compare, panel.recover):
        assert (
            panel.view.geometry().bottom() < a.y()
            and a.geometry().bottom() < panel.result.y()
        ), batch
print(
    batch + 1,
    end,
    panel.count.text(),
    panel.view.toPlainText().splitlines()[0],
    panel.view.toPlainText().splitlines()[-1],
)
panel.close()
PYTHON
```

Avec Xvfb installé, remplacer la première ligne par `QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=2 xvfb-run -a -s "-screen 0 2560x1600x24 -nolisten tcp" python - <<'PYTHON'`.

</details>

## Trois courbes de 100 000 points · `e5cc3c6`

Le [banc de courbes](../Turret_firmware/tools/tests/bench_charts.py) utilise trois séries fictives dans une seule vue de 860 × 360 pixels. Chaque essai crée un processus Linux neuf, prépare les données en mémoire puis mesure le temps jusqu’à la capture Qt. Il vérifie ensuite les trois séries, horodatage par horodatage et valeur par valeur. Le pic de mémoire résidente du processus depuis son lancement provient de `resource.getrusage`. Il inclut les bibliothèques et les données déjà chargées.

Les cinq paires alternent le code de `0015bc5` puis celui de `e5cc3c6` sur la même machine. Pour la première version, le fichier `bench_charts.py` de `e5cc3c6` a été copié dans le dossier de tests d’une extraction temporaire. Les chiffres ci-dessous sont les médianes, sauf la dernière colonne. Le [relevé brut](mesures/pc-e5cc3c6.json) conserve chaque mesure.

| Version | Pic après préparation | Pic après rendu | Durée médiane | Durées extrêmes |
|---|---:|---:|---:|---:|
| `0015bc5` | 139,38 Mio | 163,11 Mio | 344,2 ms | 338,0 à 413,8 ms |
| `e5cc3c6` | 139,20 Mio | 152,73 Mio | 307,4 ms | 298,5 à 510,9 ms |

Le pic après rendu baisse dans les cinq paires, avec un écart de **10,38 Mio** entre les médianes, soit **6,4 %**. Deux des cinq rendus prennent davantage de temps avec la nouvelle version. La mesure exclut la lecture CSV. Elle est indépendante des résultats antérieurs avec une courbe et ne s’additionne pas à ces gains.

## Temps d’affichage du journal

Le [banc du journal](../Turret_firmware/tools/tests/bench_log.py) compare 200 ajouts de 50 lignes par méthode, à 860 × 360 pixels. Sur `0ab3603`, la médiane des trois temps médians est de 9,69 ms par lot avec réaffichage complet et de 1,33 ms avec ajout direct. Chaque essai termine avec les 4 096 lignes les plus récentes. L’ajout direct concerne la vue sans filtre.

Sur la même machine, les trois médianes de l’ajout direct sont de 1,47, 1,40 et 1,43 ms pour `92dfcc8`, puis 1,36, 1,29 et 1,33 ms pour `2815f1b`. Les deux versions gardent 4 096 lignes, jusqu’à la dernière ligne attendue. Le réaffichage complet du banc utilise désormais la méthode du tampon pour ajouter les lignes. Les temps restent indicatifs.

## Lecture CSV et courbe unique · mesures antérieures de `0ab3603`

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

Avec une courbe, le pic médian du processus baisse de **47,8 Mio**, soit **23,7 %**. Le résultat concerne une vue isolée. Le coût des autres fenêtres reste à examiner. Le chiffre de 86,4 % concerne exclusivement le lecteur mesuré plus haut.

## Arrêt brutal et récupération

Un processus enfant a ouvert une session `CsvRecording` vers une destination existante, puis a quitté avec `os._exit(23)` après **13 lignes**, sans fermeture normale. L’ancienne copie reste identique. La récupération volontaire crée un CSV complet de 13 lignes, identique au `.part`, et préserve les deux fichiers d’origine. Le choix de 13 lignes permet de détecter un retour à l’ancien vidage du tampon par tranches de dix.

Les essais valident une interruption du processus, hors coupure électrique et panne du support. La [procédure de récupération](client-pc.md) précise les contraintes du système de fichiers et le traitement des lignes incomplètes.
