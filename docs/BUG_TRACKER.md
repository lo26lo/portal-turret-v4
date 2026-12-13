# Suivi des défauts logiciels

**13 décembre 2026 · Client PC · Base `b9e5d39` · Corrections `eae3842` et `20a9d54`**

[Journal des revues](JOURNAL_REVUE_LOGICIELLE.md) · [Notes](QUALITY_REVIEW.md) · [Essais](TEST_MATRIX.md) · [Suites proposées](ROADMAP.md)

## Défauts reproduits et corrigés

Les tests cités se trouvent dans [test_local_files.py](../Turret_firmware/tools/tests/test_local_files.py). Chaque défaut a été reproduit avant sa correction. Les tests ont ensuite réussi sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49121898666/job/151104866475) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49121898666/job/151104866635). Tous utilisent des données fictives.

| ID | Impact | Reproduction et ancien résultat | Résultat attendu désormais vérifié | Test |
|---|---|---|---|---|
| P09 | Confidentialité | Fournir une ancienne clé `webpassword` en minuscules sans marqueur de confidentialité. Sa valeur figurait dans la copie. | La copie conserve uniquement les clés publiques. | `test_confidential_keys_ignore_case` |
| P10 | Intégrité | Lire `{"Name":1,"Name":2}`. La dernière valeur gagnait silencieusement. | Le lecteur refuse les doublons, y compris après suppression des espaces externes et comparaison sans casse. | `test_duplicate_keys_rejected` |
| P11 | Perte de données | Choisir un fichier existant et simuler une réponse vide, texte ou binaire. La copie devenait vide. | Le contenu initial reste inchangé. Une lecture ultérieure sans destination n’écrit rien. | `test_empty_download_preserves_existing_file` et `test_failed_download_no_stale_destination` |
| P12 | Diagnostic erroné | Simuler un échec de l’encodeur PNG. L’application annonçait une réussite. | Le fichier précédent reste lisible et le succès dépend de l’encodage et du remplacement. | `test_failed_screenshot_has_no_success_message` et `test_png_round_trip` |
| P13 | Confidentialité | Construire un champ de mot de passe historique sans attribut `secret`. Qt affichait un champ normal. | Le champ de mot de passe est vide et masqué. Sa légende omet la valeur par défaut. Les champs publics conservent leur valeur. | `test_legacy_and_flagged_passwords_stay_out_of_widgets` et `test_public_fields_keep_their_values` |
| P18 | Fichier temporaire verrouillé | Sur Windows, après un échec d’encodage PNG, la suppression du temporaire échouait avec `WinError 32` si la référence Qt restait vivante. Sous Linux, `isOpen()` est resté vrai dans la même situation. | L’annulation est finalisée immédiatement. Le test vérifie le descripteur fermé, le dossier sans temporaire et la destination inchangée. | `test_failed_screenshot_has_no_success_message` renforcé dans `20a9d54` |

## Protections vérifiées en plus

| ID | Situation | Contrôle sous Linux |
|---|---|---|
| P14 | Session CSV vide, panne d’écriture, renommage refusé | Le fichier précédent est inchangé. Aucun temporaire restant dans les essais de panne gérée. |
| P15 | Diagnostic avec une adresse, un courriel, un jeton et un filtre actif | Le document exporté contient exclusivement la version et les trois totaux attendus. |
| P16 | Le journal reçoit 10 000 lignes ou une actualisation de plus de 4 096 lignes | Les entrées récentes sont conservées. Une correspondance sortie du tampon disparaît aussi de la vue filtrée. |
| P17 | Deux aperçus MP3 de même nom | Les noms locaux sont distincts, avec une extension fixe. Le nettoyage est vérifié sans lecteur externe. |

## Limites et risques ouverts

Ces points décrivent des limites observées en lecture ou des essais manquants. Aucun incident réel de perte de données n’est affirmé.

| ID | État et conséquence | Critère de clôture |
|---|---|---|
| P07 | Limite déjà documentée. Deux lectures successives identiques sont ambiguës quand un journal tourne. | Distinguer une répétition réelle d’une seconde lecture des mêmes lignes dans un essai sur journal synthétique. |
| R01 | Verrou externe à confirmer. Un fichier verrouillé ou un lecteur externe peuvent empêcher un remplacement ou le nettoyage d’un aperçu sous Windows. | Tester les fichiers verrouillés, les noms accentués et la fermeture. Vérifier l’ancienne copie octet par octet. |
| R02 | Taille du CSV. Le lecteur charge toutes les lignes avant de les afficher. Pic mesuré de 52,67 Mio pour 100 000 lignes avant affichage. | Comparer un lecteur à mémoire réduite aux mesures de référence. Préserver l’affichage antérieur en cas de refus. |
| R03 | Interruption forcée. Un fichier `.part` est resté après l’arrêt brutal d’un processus de test sous Linux. Une fermeture normale le finalise ou le supprime. | Offrir une récupération explicite vers un nouveau nom et vérifier le contenu avant et après récupération. |
| R04 | Confidentialité. Le masquage par mots-clés peut manquer un format inhabituel ou masquer une ligne anodine. | Conserver le schéma fermé du bilan, élargir le corpus de tests et réexaminer les nouveaux formats de messages. Traiter les journaux bruts comme privés. |
| R05 | Maintenance. La fenêtre coordonne encore de nombreux dialogues. Trois alertes Ruff `E741` restent dans `app.py`. | Isoler les dialogues de fichiers et tester une annulation, une erreur et une réussite pour chacun. Suivre séparément la dette de style. |

Pour chaque nouvelle clôture, indiquer la date, la révision, le système, le scénario et le résultat obtenu. Garder la ligne de départ dans l’historique.
