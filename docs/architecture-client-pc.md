# Architecture du client PC · journal et formulaires locaux

**Révision `2815f1b` du 13 décembre 2026** · [Journal de revue](JOURNAL_REVUE_LOGICIELLE.md) · [Essais](TEST_MATRIX.md) · [Notes](QUALITY_REVIEW.md)

Le journal peut traiter du texte sans Qt. Le panneau et les champs de formulaire peuvent aussi être créés dans une application Qt minimale, sans fenêtre principale, sans graphique et sans connexion. Les essais utilisent des données fictives.

## Où modifier le code

| Responsabilité | Module | Contrat vérifié |
|---|---|---|
| Masquage, niveaux, recherche et rétention | [`reports.py`](../Turret_firmware/tools/turret_app/reports.py) | `LogBuffer` conserve au plus 4 096 paires de niveau et de texte masqué. `append` renvoie les nouvelles lignes d’affichage. La recherche ne retrouve pas la valeur d’un motif masqué. |
| Affichage Qt du journal | [`log_tab.py`](../Turret_firmware/tools/turret_app/log_tab.py) | `LogPanel.replace` reçoit du texte via un signal Qt. La vue sans filtre ajoute les lignes directement. Avec un filtre, les lignes sorties du tampon disparaissent aussi de la sélection. |
| Sélection des fichiers et messages | [`file_dialogs.py`](../Turret_firmware/tools/turret_app/file_dialogs.py) | Les dialogues du journal renvoient un message localisé ou `None` après annulation. Le panneau garde alors le message précédent. Les fonctions JSON de la CLI sont chargées à la demande dans les dialogues. |
| Présentation d’un champ | [`form_fields.py`](../Turret_firmware/tools/turret_app/form_fields.py) | `create_form_field` renvoie le composant et une fonction lisant le texte courant. Un champ déclaré privé est vide, masqué et dépourvu de valeur par défaut dans la légende. |
| Assemblage | [`app.py`](../Turret_firmware/tools/turret_app/app.py) | `MainWindow` crée le panneau avant les dialogues qui utilisent sa langue. La classification des champs privés reste chez l’appelant. Le composant ne reçoit aucune référence à la fenêtre. |

## Pourquoi figer le bilan au clic

Le sélecteur de fichiers peut laisser Qt traiter d’autres événements. Si les compteurs sont calculés à la sortie du dialogue, ils peuvent déjà correspondre à un autre journal.

1. Au clic sur **Exporter le bilan anonyme…**, `summary` produit les octets du JSON à partir de toutes les entrées retenues, indépendamment du filtre.
2. `save_report_dialog` reçoit ces octets. La vue continue d’accepter des mises à jour.
3. Après validation du nom, le dialogue écrit le document initial. Une annulation laisse le dossier intact.

Le [test de régression](../Turret_firmware/tools/tests/test_dialogs.py) remplace deux entrées par un avertissement pendant le dialogue. L’écran montre la nouvelle entrée. Le fichier contient les compteurs des deux premières. Le masquage de texte reste limité à des motifs connus. Le document exporté exclut tout texte libre.

## Vérifier les dépendances

Depuis `Turret_firmware/`, avec les [dépendances de test](../Turret_firmware/tools/tests/requirements-dev.txt) installées, exécuter la sélection suivante.

```sh
python -m unittest tools.tests.test_local_architecture tools.tests.test_dialogs.DialogTests.test_report_describes_log_at_click_even_if_dialog_processes_a_refresh -v
```

Les [tests d’architecture](../Turret_firmware/tools/tests/test_local_architecture.py) lancent deux interpréteurs neufs pour éviter que les imports d’un test précédent faussent le résultat. Le premier vérifie le modèle avec `python -I -S`, sans paquets tiers. Le second charge la vue et un champ avec `python -I` et vérifie les modules effectivement chargés. Ces contrôles portent sur les parcours exercés. L’accès aux fonctions JSON de `turret.py` a lieu lors d’une opération sur fichier.

## Fermeture d’une vue isolée

Un essai complémentaire hors écran sous Linux a répété 50 fois la création d’une fenêtre minimale, l’annulation des trois dialogues et la fermeture. Les 50 fenêtres, 50 panneaux et 50 tampons suivis par références faibles ont tous été libérés après traitement des suppressions différées. Ce contrôle ponctuel porte sur les objets Python. La mesure de la mémoire du processus est décrite plus bas.

<details>
<summary>Rejouer les 50 cycles depuis Turret_firmware/ sous Linux</summary>

```sh
QT_QPA_PLATFORM=offscreen python - <<'PYTHON'
import gc
import weakref
from unittest.mock import patch
from PySide6.QtCore import QCoreApplication, QEvent
from PySide6.QtWidgets import QApplication, QFileDialog, QMainWindow
from tools.turret_app.log_tab import LogPanel

qt = QApplication([])

def cycle():
    window = QMainWindow()
    panel = LogPanel()
    window.setCentralWidget(panel)
    panel.replace("Info")
    with (
        patch.object(QFileDialog, "getSaveFileName", return_value=("", "")),
        patch.object(QFileDialog, "getOpenFileName", return_value=("", "")),
    ):
        initial = panel.result.text()
        panel.export.click()
        panel.compare.click()
        panel.recover.click()
        assert panel.result.text() == initial
    window.close()
    window.deleteLater()
    return weakref.ref(window), weakref.ref(panel), weakref.ref(panel.entries)

refs = []
for _ in range(50):
    refs.extend(cycle())
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    qt.processEvents()
gc.collect()
assert len(refs) == 150 and all(ref() is None for ref in refs)
PYTHON
```

</details>

### Contrôle prolongé du bouton Actualiser

La libération des objets suivis ne suffit pas à prouver que toute la mémoire est restituée. Dans un essai distinct, `tracemalloc` a attribué des allocations persistantes à la connexion du bouton. Le code de `2815f1b` relie directement les deux signaux Qt. Le test `test_refresh_fires_once_and_panel_is_released_with_its_window` vérifie une notification par clic et la libération des objets sur cinq fenêtres successives.

| Révision | Allocations Python nettes à la ligne 132 de `log_tab.py` | Variation médiane de mémoire résidente du processus |
|---|---|---:|
| `92dfcc8` | Non mesuré | +572 Kio |
| `6a43ee6` | 509, 523 et 529 | +376 Kio |
| `2815f1b` | 0, 0 et 0 | +304 Kio |

Pour chaque colonne, trois processus Linux neufs par version exécutent 11 lots de 50 cycles. Le cycle est identique à celui ci-dessus, avec des références faibles sur la fenêtre et le panneau seulement. L’essai compare les relevés après 50 et 550 cycles. Le premier lot sert de préchauffage. Les fenêtres et panneaux suivis ont tous été libérés. Aucun widget Qt ne reste recensé après chaque lot.

- Pour les allocations Python, démarrer `tracemalloc` avant la boucle, puis comparer les deux instantanés par ligne avec `compare_to` et additionner les différences de nombre de blocs pour la ligne 132 de [`log_tab.py`](../Turret_firmware/tools/turret_app/log_tab.py#L132).
- Pour la mémoire de l’ensemble du processus, relever `VmRSS` dans `/proc/self/status` après chaque lot, dans des processus distincts sans `tracemalloc`. Les [mesures brutes](mesures/pc-2815f1b.json) incluent chaque relevé.

Le gain observé à cette ligne concerne les blocs Python. La hausse résiduelle de la mémoire du processus reste à surveiller. Ces mesures ne permettent pas à elles seules de conclure à une fuite générale ou à son absence.

## Ce qui reste couplé

`MainWindow` conserve 68 méthodes. L’assemblage complet et la durée de vie des composants à la fermeture restent peu couverts. La prochaine vérification utile serait de répéter l’essai sur Windows avec des dialogues natifs et de suivre la mémoire du processus au fil des cycles. Les résultats actuels figurent dans la [matrice](TEST_MATRIX.md).
