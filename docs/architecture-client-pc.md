# Architecture du client PC · journal et formulaires locaux

**Révision `498dce6` du 14 décembre 2026** · [Journal de revue](JOURNAL_REVUE_LOGICIELLE.md) · [Essais](TEST_MATRIX.md) · [Notes](QUALITY_REVIEW.md)

Le journal peut traiter du texte sans Qt. Le panneau et les champs de formulaire peuvent aussi être créés dans une application Qt minimale, sans fenêtre principale, sans graphique et sans connexion. Les essais utilisent des données fictives.

## Où modifier le code

| Responsabilité | Module | Contrat vérifié |
|---|---|---|
| Masquage, niveaux, recherche et rétention | [`reports.py`](../Turret_firmware/tools/turret_app/reports.py) | `LogBuffer` conserve au plus 4 096 paires de niveau et de texte masqué. `append` renvoie les nouvelles lignes d’affichage. La recherche ne retrouve pas la valeur d’un motif masqué. |
| Affichage Qt du journal | [`log_tab.py`](../Turret_firmware/tools/turret_app/log_tab.py) | `LogPanel.replace` reçoit du texte via un signal Qt. La vue sans filtre ajoute les lignes directement. Avec un filtre, les lignes sorties du tampon disparaissent aussi de la sélection. |
| Sélection du chemin | [`file_picker.py`](../Turret_firmware/tools/turret_app/file_picker.py) | `FilePicker` possède au plus une sélection active. Il associe un seul traitement au résultat accepté et ignore un résultat tardif provenant d’un dialogue précédent. |
| Opérations et messages | [`file_dialogs.py`](../Turret_firmware/tools/turret_app/file_dialogs.py) | `LogDialogs` enchaîne les sélections et transmet un message localisé à la vue. Une annulation ne lance aucune écriture. Les fonctions JSON de la CLI sont chargées à la demande. |
| Présentation d’un champ | [`form_fields.py`](../Turret_firmware/tools/turret_app/form_fields.py) | `create_form_field` renvoie le composant et une fonction lisant le texte courant. Un champ déclaré privé est vide, masqué et dépourvu de valeur par défaut dans la légende. |
| Couleurs et espacements | [`desktop_style.py`](../Turret_firmware/tools/turret_app/desktop_style.py) | Deux palettes et une feuille de style, sans bibliothèque graphique. Le journal importe les couleurs sans charger les courbes. |
| Menu Apparence | [`theme.py`](../Turret_firmware/tools/turret_app/theme.py) | `Appearance` conserve deux préférences locales et met à jour les composants Qt ainsi que les légendes existantes. |
| Assemblage | [`app.py`](../Turret_firmware/tools/turret_app/app.py) | `MainWindow` crée le panneau avant les dialogues qui utilisent sa langue. La classification des champs privés reste chez l’appelant. Le composant ne reçoit aucune référence à la fenêtre. |

## L'œil AMOLED et son atelier

Ajouté le 02.01.2027. L'atelier écrit les images dans le format que lit le [moteur de l'œil](oeil-moteur.md) : ce que montre l'aperçu et ce que joue l'œil viennent des mêmes formes. Les cinq premiers modules ne dépendent pas de Qt, sauf `eye_import.py`, qui lit les polices et les images avec lui.

| Responsabilité | Module | Contrat vérifié |
|---|---|---|
| Format des images de l'œil | [`eye_frames.py`](../Turret_firmware/tools/turret_app/eye_frames.py) | Lit et récrit à l'identique les 5 982 images des clips. `limited` ramène toute image dans les limites du moteur. |
| Dessin des poses et des autocollants | [`eye_draw.py`](../Turret_firmware/tools/turret_app/eye_draw.py) | Les poses donnent les mêmes images que les clips d'origine (690 images comparées le 01.01.2027). |
| Contours | [`eye_outline.py`](../Turret_firmware/tools/turret_app/eye_outline.py) | Trace et simplifie les contours, géométrie seule. |
| Textes et images | [`eye_import.py`](../Turret_firmware/tools/turret_app/eye_import.py) | Une image devient au plus 16 couleurs et 8 000 points. |
| Une animation | [`eye_project.py`](../Turret_firmware/tools/turret_app/eye_project.py) | Poses, changements, autocollants, fichier JSON. Un fichier abîmé donne un `ValueError`, jamais une animation fausse. |
| Aperçu | [`eye_paint.py`](../Turret_firmware/tools/turret_app/eye_paint.py), [`eye_widgets.py`](../Turret_firmware/tools/turret_app/eye_widgets.py) | 40 à 55 images/s dans la fenêtre. |
| Onglet | [`eye_studio.py`](../Turret_firmware/tools/turret_app/eye_studio.py) | `StudioPanel` tient l'animation et son historique. Les panneaux la montrent et la changent par `StudioPanel.edit`. |
| L'œil branché | [`eye_shelf.py`](../Turret_firmware/tools/turret_app/eye_shelf.py), [`eye_fit.py`](../Turret_firmware/tools/turret_app/eye_fit.py) | Montrer, suivre, garder, effacer ; le sens, la taille et la place de l'image. Une animation n'en remplace une autre qu'après une question. |
| Console et flash | [`amoled_eye.py`](../Turret_firmware/tools/turret_app/amoled_eye.py) | `EyeConsole` partage le port entre l'onglet OLED et l'atelier. `program_parts` n'écrit que le programme quand les réglages sont à garder. |

Les clips et les scènes de l'œil sont dans `assets/eye_clips.xz`, tirés des sources de son firmware par [`eye_library.py`](../Turret_firmware/tools/eye_library.py). Après un changement de ces sources, relancer `python tools/eye_library.py` ; avec `--check`, il dit si le fichier est à jour.

Les [tests](../Turret_firmware/tools/tests) `test_eye_*.py` parlent à un œil de papier (`paper_eye.py`), qui répond comme le firmware : échanges abîmés, câble débranché, ancien firmware.

## Changer de thème

`Appearance` est créé avant la fenêtre. La méthode `attach` ajoute le menu aux onglets et applique les couleurs aux courbes déjà présentes. `LogView` applique des couleurs temporaires aux lignes visibles du texte déjà masqué. Le modèle et le contenu du presse-papiers restent indépendants de la présentation.

Les [tests du thème](../Turret_firmware/tools/tests/test_appearance.py) utilisent un fichier INI temporaire et des courbes fictives. La [galerie](../Turret_firmware/tools/tests/preview_desktop.py) crée ses propres onglets sans charger la fenêtre du client.

## Pourquoi figer le bilan au clic

Le sélecteur de fichiers peut laisser Qt traiter d’autres événements. Si les compteurs sont calculés à la sortie du dialogue, ils peuvent déjà correspondre à un autre journal.

1. Au clic sur **Exporter le bilan anonyme…**, `summary` produit les octets du JSON à partir de toutes les entrées retenues, indépendamment du filtre.
2. `LogDialogs.save_report` reçoit ces octets. La vue continue d’accepter des mises à jour.
3. Après validation du nom, le dialogue écrit le document initial. Une annulation laisse le dossier intact.

Le [test de régression](../Turret_firmware/tools/tests/test_dialogs.py) remplace deux entrées par un avertissement pendant le dialogue. L’écran montre la nouvelle entrée. Le fichier contient les compteurs des deux premières. Le masquage de texte reste limité à des motifs connus. Le document exporté exclut tout texte libre.

## Gestion des sélections

Le sélecteur utilise `QFileDialog.open()`. Le clic rend la main à la boucle Qt. Le dialogue reste modal pour sa fenêtre et la vue peut recevoir de nouvelles lignes. La lecture ou l’écriture sur disque reste synchrone après validation du chemin.

- Une seconde demande pendant une sélection est ignorée. Après validation, `FilePicker` libère la sélection courante avant de lancer le traitement associé. La comparaison peut alors demander le second fichier.
- Une annulation ne transmet aucun chemin. La fermeture de la fenêtre parente masque le panneau sans lui envoyer directement l’événement de fermeture. Le panneau annule donc également la sélection quand il est masqué par l’application. Une réduction spontanée par le système conserve le choix en cours.
- Le bilan utilise la confirmation d’écrasement ordinaire. La récupération CSV impose un nom libre et refuse une création concurrente au moment de publier la copie.

Les [tests des dialogues](../Turret_firmware/tools/tests/test_dialog_lifecycle.py) vérifient notamment les résultats tardifs, la conservation du nom après réduction, la fermeture de la fenêtre parente et l’exclusion d’une saisie privée du bilan. Ils utilisent une fenêtre Qt minimale et des fichiers temporaires.

## Vérifier les dépendances

Depuis `Turret_firmware/`, avec les [dépendances de test](../Turret_firmware/tools/tests/requirements-dev.txt) installées, exécuter la sélection suivante.

```sh
python -m unittest tools.tests.test_local_architecture tools.tests.test_dialog_lifecycle tools.tests.test_dialogs.DialogTests.test_report_describes_log_at_click_even_if_dialog_processes_a_refresh -v
```

Les [tests d’architecture](../Turret_firmware/tools/tests/test_local_architecture.py) lancent deux interpréteurs neufs pour éviter que les imports d’un test précédent faussent le résultat. Le premier vérifie le modèle avec `python -I -S`, sans paquets tiers. Le second charge la vue et un champ avec `python -I` et vérifie les modules effectivement chargés. Ces contrôles portent sur les parcours exercés. L’accès aux fonctions JSON de `turret.py` a lieu lors d’une opération sur fichier.

## Vérifier la fermeture et la mémoire

Le [banc des dialogues](../Turret_firmware/tools/tests/bench_dialogs.py) alterne les actions d’export, de comparaison et de récupération, en français et en anglais. Chaque cycle crée une fenêtre avec un champ privé et le journal, ouvre un sélecteur, puis annule directement ou ferme la fenêtre. Le test vérifie la disparition des cinq objets suivis par références faibles et l’absence de fichier créé dans le répertoire de travail temporaire.

Les commandes suivantes utilisent l’éditeur Qt hors écran. La seconde prolonge le test local jusqu’à 550 cycles.

```sh
python -m tools.tests.bench_dialogs --qt-dialogs
python -m tools.tests.bench_dialogs --qt-dialogs --cycles 550
```

Le programme relève la mémoire résidente en Kio tous les dix cycles. Les sélecteurs de plateforme sont demandés en omettant `--qt-dialogs` et en choisissant le module de plateforme Qt dans l’environnement. La [matrice des essais](TEST_MATRIX.md) donne les commandes et distingue les résultats automatisés des limites d’interprétation.

## Historique et limites

La [version du 13 décembre](https://github.com/lo26lo/portal-turret-v4/blob/ce9e7e9/docs/architecture-client-pc.md) documente les mesures de la connexion du bouton Actualiser. Elle simulait l’annulation des sélecteurs. Ses chiffres de mémoire ne sont pas directement comparables au banc qui crée les dialogues.

`MainWindow` conserve 68 méthodes. La couverture de `app.py` seul est de 12,75 %. La création et la fermeture d’une fenêtre minimale ne vérifient ni l’assemblage de l’application complète ni le comportement de tous les environnements de bureau.
