# Suivi des défauts logiciels

**14 décembre 2026 · Client PC · Base `b9e5d39` · Corrections de `eae3842` à `498dce6`**

[Journal des revues](JOURNAL_REVUE_LOGICIELLE.md) · [Notes](QUALITY_REVIEW.md) · [Essais](TEST_MATRIX.md) · [Suites proposées](ROADMAP.md)

## Affichage du client PC · `4e8c30f` et `498dce6`

Les [tests d’apparence](../Turret_firmware/tools/tests/test_appearance.py) passent sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49241472055/job/151488790548) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49241472055/job/151488790129). Le [guide](client-pc.md#choisir-lapparence) montre les composants locaux.

| ID | État | Reproduction et dernier résultat |
|---|---|---|
| P28 | Corrigé pendant la refonte | Après passage en sombre, le journal et la légende gardaient des couleurs du thème clair. Les tests lisent les couleurs des sélections visibles et du texte de légende après bascule. |
| P29 | Corrigé sur les vues locales | À 24 pixels, le corps du journal restait à la taille initiale. `test_large_application_font_wraps_controls_and_preserves_log_size` vérifie le journal et les commandes. |
| P30 | Corrigé dans `498dce6` | Après un [échec du test du menu sous Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49241169396/job/151487790007), un débordement d’un pixel a été reproduit sous Linux. `test_small_font_keeps_the_corner_icon_inside_the_tab_strip` vérifie la hauteur disponible avec une police de 9 pixels. |

## Cinquième passe · `13c882d` et `e5b4586`

Les [six tests de composition et de fermeture](../Turret_firmware/tools/tests/test_dialog_lifecycle.py) passent sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49232891043/job/151460775178) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49232891043/job/151460774910).

| ID | État | Reproduction et dernier résultat |
|---|---|---|
| P26 | Corrigé pendant la refactorisation | Avec le nouveau sélecteur non bloquant, fermer la fenêtre parente laissait le dialogue visible. `test_parent_close_cancels_unfinished_export` échouait avant la correction. Il vérifie une seule annulation et un dossier vide. `test_minimizing_and_restoring_preserves_the_selection` vérifie que la réduction conserve le choix. |
| P27 | Corrigé dans les tests | Sur [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49232676477/job/151460074316), le nom court du dossier temporaire et le chemin développé par Qt pouvaient désigner le même dossier. Les tests comparent son identité et le nom exact du fichier avant de valider la sélection. |
| R05 | Vérifié pour les composants locaux | Une fenêtre minimale réunit le journal et un champ privé. Un clic répété et le signal tardif du premier sélecteur ne remplacent pas le second choix. Quatre séries de 50 cycles ont libéré les 1 000 objets suivis. Les tests d’isolation de la passe précédente sont conservés. |

## Quatrième passe · `6a43ee6` et `2815f1b`

Les [tests d’architecture](../Turret_firmware/tools/tests/test_local_architecture.py) et le [test d’export](../Turret_firmware/tools/tests/test_dialogs.py) passent sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49157650040/job/151218826291) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49157650040/job/151218826094).

| ID | État | Reproduction et dernier résultat |
|---|---|---|
| P24 | Corrigé | Avec une information et une erreur au clic, une actualisation pendant le dialogue remplaçait les deux compteurs par un avertissement. `test_report_describes_log_at_click_even_if_dialog_processes_a_refresh` échouait avant la correction. Le fichier décrit désormais les deux lignes initiales et la vue montre la mise à jour. |
| R05 | Séparation vérifiée pour le journal et les champs | `test_log_model_works_with_only_the_standard_library` exerce le modèle sans Qt. `test_local_views_load_without_window_cli_or_transport` vérifie les imports des vues dans un processus neuf. Le test de fermeture vérifie cinq clics dans cinq fenêtres successives. |
| P25 | Corrigé pour la connexion Qt | Le relais du signal par `.emit` laissait entre 509 et 529 allocations Python nettes attribuées à cette ligne sur 500 cycles mesurés. La connexion directe dans `2815f1b` ramène ce résultat à zéro dans les trois essais. [Limites de la mesure](architecture-client-pc.md) |

## Troisième passe · `e5cc3c6`

Les [tests sur fichiers](../Turret_firmware/tools/tests/test_cache_publication.py) et les [tests des vues Qt](../Turret_firmware/tools/tests/test_desktop_views.py) complètent les essais précédents sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49128069969/job/151124425363) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49128069969/job/151124425305).

| ID | État | Reproduction et dernier résultat |
|---|---|---|
| P20 | Corrigé | Avec l’ancien nettoyage du dossier d’aperçus, un fichier témoin disparaissait aussi. `test_preview_file_open_in_another_process` vérifie que le témoin reste seul, intact, après la reprise du nettoyage. |
| R01 | Clos pour la fermeture normale | Un processus enfant garde l’aperçu ouvert. Après libération du verrou Windows, la nouvelle instance supprime le fichier signalé et son marqueur. `test_retry_before_next_playback` vérifie l’autre occasion de réessayer. |
| P21 | Corrigé | Sur l’accent orange, le blanc ne donnait qu’un contraste de 3,02 pour 1. `test_selection_contrast_on_both_palettes` vérifie un minimum de 4,5. Le nouveau résultat est de 6,11. |
| P22 | Corrigé | Sous Windows, la rangée inférieure imposait 904 pixels pour une largeur demandée de 760. `test_log_buttons_at_two_widths_and_in_both_languages` vérifie le retour à la ligne sans chevauchement. |
| P23 | Corrigé | Avec une police de 24 pixels, la rangée supérieure imposait encore 1 322 pixels sous Windows. `test_log_actions_wrap_with_large_fonts` et `test_top_and_bottom_actions_share_a_narrow_panel` vérifient le panneau à 760 pixels. |
| R06 | Mesuré | Sur cinq paires d’essais Linux, trois courbes de 100 000 points passent de 163,11 à 152,73 Mio de pic médian. Les coordonnées de tous les points sont vérifiées. Le gain de temps varie. |
| R07 | Vérifié par simulation du refus de lien | `test_system_rename_without_hard_links` vérifie le renommage système. `test_concurrent_creation_does_not_get_overwritten` protège une création concurrente. `test_both_methods_unavailable` vérifie que seul le fichier source subsiste en cas de double échec. |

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

Les points ci-dessous restent ouverts après les essais d’apparence. Les résultats des essais antérieurs sont conservés dans [la première version du suivi](https://github.com/lo26lo/portal-turret-v4/blob/aa470b9/docs/BUG_TRACKER.md).

| ID | État et conséquence | Critère de clôture |
|---|---|---|
| P07 | Limite déjà documentée. Deux lectures successives identiques sont ambiguës quand un journal tourne. | Distinguer une répétition réelle d’une seconde lecture des mêmes lignes dans un essai sur journal synthétique. |
| R01b | Un arrêt forcé avant la création du marqueur ou un cache non inscriptible peut laisser un aperçu. | Vérifier la gestion de ces fichiers sans confondre une session active et une session arrêtée. Les copies sans marqueur sont actuellement conservées. |
| R04 | Le masquage de l’affichage dépend de motifs connus. | Tester les nouveaux formats de journal et un corpus de sauvegardes utilisateur anonymisées. Continuer à exclure le texte libre des bilans. |
| R05 | La fenêtre conserve 68 méthodes. La couverture de `app.py` seul atteint 12,75 %. Trois avertissements Ruff `E741` persistent. | Continuer à isoler les responsabilités locales et vérifier leur assemblage. Mesurer la couverture à périmètre comparable lors des extractions. |
| R09 | Lisibilité en conditions réelles et accessibilité à confirmer. | Vérifier le menu avec le clavier et la synthèse vocale sous Linux et Windows. Changer le thème du bureau en cours de session et relever la résolution et l’échelle. |
| R08 | La mémoire résidente augmente après des sélections répétées. Un essai témoin avec Qt seul observe également une hausse. | Comparer les distributions sur plusieurs processus et versions de Qt. Contrôler l’effet du repos, des caches et du nombre de dialogues, sans déduire la mémoire native des seules références Python. [Mesures](TEST_MATRIX.md) |
| F02 | Réduit le 14 décembre. La mise à jour depuis GitHub est conservée. Le certificat TLS est vérifié avec les 113 racines Mozilla intégrées au firmware. Seule une version plus récente est proposée, et le binaire ne vient que de la release du dépôt pour cette version. Reste ouvert : les binaires ne sont pas signés, donc quiconque peut publier une release du dépôt peut installer un firmware. Une racine inconnue d’un ancien firmware bloque la vérification sans rien installer. | Signer les binaires publiés et vérifier la signature sur la tourelle avant l’écriture. Les tests natifs `test_release_order` et Python `test_cert_bundle` couvrent déjà l’ordre des versions et le paquet de certificats. Un essai sur carte doit encore confirmer la vérification TLS réelle. |
| R07 | Les essais simulent l’absence de liens physiques. La compatibilité FAT et exFAT reste à établir. | Répéter la récupération, la création concurrente et le refus d’écriture sur de vrais volumes. |

Pour chaque nouvelle clôture, indiquer la date, la révision, le système, le scénario et le résultat obtenu. Garder la ligne de départ dans l’historique.
