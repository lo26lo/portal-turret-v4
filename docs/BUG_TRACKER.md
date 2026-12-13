# Suivi des défauts logiciels

**13 décembre 2026 · Client PC · Base `b9e5d39` · Corrections `eae3842`, `20a9d54` et `0ab3603`**

[Journal des revues](JOURNAL_REVUE_LOGICIELLE.md) · [Notes](QUALITY_REVIEW.md) · [Essais](TEST_MATRIX.md) · [Suites proposées](ROADMAP.md)

## Seconde passe · `0ab3603`

La [suite de stockage](../Turret_firmware/tools/tests/test_storage.py) et les [tests de dialogues](../Turret_firmware/tools/tests/test_dialogs.py) passent sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49125793796/job/151117130822) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49125793796/job/151117130550).

| ID | État | Reproduction et dernier résultat |
|---|---|---|
| P19 | Corrigé | Une dernière colonne de texte absente passait la validation des nombres. `test_full_validation_including_last_column` reproduit le défaut puis vérifie le rejet à la bonne ligne. |
| R02 | Clos pour la lecture | `test_compact_reader_keeps_all_rows_and_precision` vérifie 100 000 lignes sous 12 Mio. Le pic local passe de 52,67 à 7,17 Mio. La validation complète précède l’affichage. |
| R03 | Clos pour l’arrêt du processus | `test_real_interruption_and_recovery` récupère 13 lignes vers un nouveau nom. Des essais séparés vérifient les coupures de caractères UTF-8, les champs multilignes, les conflits de noms et les erreurs disque. |
| R01 | Remplacement vérifié | L’ancienne copie est vérifiée octet par octet avec un fichier ouvert. Le risque résiduel concerne le nettoyage d’un aperçu sous Windows. |
| R04 | Tests étendus | Le bilan garde son schéma fermé. Les formats sensibles de huit exemples supplémentaires sont masqués à l’écran. Un journal brut reste confidentiel. |
| R05 | Dialogues isolés | Les sélecteurs de fichiers sont séparés de la fenêtre. Les tests couvrent la réussite, l’annulation, les droits, la publication et la navigation au clavier. |

## Défauts reproduits et corrigés lors de la première passe

Les tests cités se trouvent dans [test_local_files.py](../Turret_firmware/tools/tests/test_local_files.py). Chaque défaut a été reproduit avant sa correction. Les tests ont ensuite réussi sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49121898666/job/151104866475) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49121898666/job/151104866635). Tous utilisent des données fictives.

| ID | Impact | Reproduction et ancien résultat | Résultat attendu désormais vérifié | Test |
|---|---|---|---|---|
| P09 | Confidentialité | Fournir une ancienne clé `webpassword` en minuscules sans marqueur de confidentialité. Sa valeur figurait dans la copie. | La copie conserve uniquement les clés publiques. | `test_confidential_keys_ignore_case` |
| P10 | Intégrité | Lire `{"Name":1,"Name":2}`. La dernière valeur gagnait silencieusement. | Le lecteur refuse les doublons, y compris après suppression des espaces externes et comparaison sans casse. | `test_duplicate_keys_rejected` |
| P11 | Perte de données | Choisir un fichier existant et simuler une réponse vide, texte ou binaire. La copie devenait vide. | Le contenu initial reste inchangé. Une lecture ultérieure sans destination n’écrit rien. | `test_empty_download_preserves_existing_file` et `test_failed_download_no_stale_destination` |
| P12 | Diagnostic erroné | Simuler un échec de l’encodeur PNG. L’application annonçait une réussite. | Le fichier précédent reste lisible et le succès dépend de l’encodage et du remplacement. | `test_failed_screenshot_has_no_success_message` et `test_png_round_trip` |
| P13 | Confidentialité | Construire un champ de mot de passe historique sans attribut `secret`. Qt affichait un champ normal. | Le champ de mot de passe est vide et masqué. Sa légende omet la valeur par défaut. Les champs publics conservent leur valeur. | `test_legacy_and_flagged_passwords_stay_out_of_widgets` et `test_public_fields_keep_their_values` |
| P18 | Fichier temporaire verrouillé | Sur Windows, après un échec d’encodage PNG, la suppression du temporaire échouait avec `WinError 32` si la référence Qt restait vivante. Sous Linux, `isOpen()` est resté vrai dans la même situation. | L’annulation est finalisée immédiatement. Le test vérifie le descripteur fermé, le dossier sans temporaire et la destination inchangée. | `test_failed_screenshot_has_no_success_message` renforcé dans `20a9d54` |

## Protections de la première passe

| ID | Situation | Contrôle sous Linux |
|---|---|---|
| P14 | Session CSV vide, panne d’écriture, renommage refusé | Le fichier précédent est inchangé. Aucun temporaire restant dans les essais de panne gérée. |
| P15 | Diagnostic avec une adresse, un courriel, un jeton et un filtre actif | Le document exporté contient exclusivement la version et les trois totaux attendus. |
| P16 | Le journal reçoit 10 000 lignes ou une actualisation de plus de 4 096 lignes | Les entrées récentes sont conservées. Une correspondance sortie du tampon disparaît aussi de la vue filtrée. |
| P17 | Deux aperçus MP3 de même nom | Les noms locaux sont distincts, avec une extension fixe. Le nettoyage est vérifié sans lecteur externe. |

## Limites et risques ouverts

Les points ci-dessous restent ouverts après la seconde passe. Les résultats des essais antérieurs sont conservés dans [la première version du suivi](https://github.com/lo26lo/portal-turret-v4/blob/aa470b9/docs/BUG_TRACKER.md).

| ID | État et conséquence | Critère de clôture |
|---|---|---|
| P07 | Limite déjà documentée. Deux lectures successives identiques sont ambiguës quand un journal tourne. | Distinguer une répétition réelle d’une seconde lecture des mêmes lignes dans un essai sur journal synthétique. |
| R01 | Sous Windows, la fermeture du client pendant la lecture d’un aperçu peut laisser un fichier temporaire. | Vérifier un nettoyage différé après fermeture du lecteur externe. Le second nettoyage du test est explicite. |
| R04 | Le masquage de l’affichage dépend de motifs connus. | Tester les nouveaux formats de journal et un corpus de sauvegardes utilisateur anonymisées. Continuer à exclure le texte libre des bilans. |
| R05 | La fenêtre possède encore 70 méthodes et trois avertissements Ruff `E741` persistent. | Tester d’autres dialogues indépendants dans de petites fenêtres et suivre la dette de style séparément. |
| R06 | Le pic médian du processus avec une courbe de 100 000 points est passé de 201,3 à 153,5 Mio. | Comparer le coût de plusieurs courbes de données synthétiques et les copies lors du rendu. |
| R07 | La récupération sans écrasement nécessite un volume compatible avec les liens physiques. | Vérifier d’autres systèmes de fichiers avant d’élargir la compatibilité annoncée. |

Pour chaque nouvelle clôture, indiquer la date, la révision, le système, le scénario et le résultat obtenu. Garder la ligne de départ dans l’historique.
