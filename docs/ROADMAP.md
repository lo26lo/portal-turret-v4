# Feuille de route du client PC

**13 décembre 2026 · Proposition fondée sur les [résultats d’essai](TEST_MATRIX.md)**

## Livré de `eae3842` à `20a9d54`

- Les copies JSON sont datées par défaut dans Qt. L’export protège les secrets connus et refuse les doublons de clés. La comparaison de deux copies affiche uniquement trois compteurs.
- Les opérations sur fichiers utilisent un temporaire. Les captures PNG vérifient le résultat et une session CSV vide préserve le fichier existant.
- Le panneau du journal propose le français et l’anglais, une recherche, des filtres par niveau et un bilan JSON sans texte libre.
- Les modules des fichiers CSV, des bilans, du journal, des vues, du thème et du traitement en arrière-plan sont séparés.
- Les tests PC, le seuil de couverture et les analyses ciblées passent sur Ubuntu et Windows. La première exécution Windows a permis de corriger un fichier PNG temporaire verrouillé.

## Ordre recommandé

| Priorité | Travail proposé | Preuve pour décider que c’est terminé |
|---|---|---|
| 1 · CSV de longue durée | Comparer un lecteur par blocs ou une représentation compacte aux [mesures de référence](TEST_MATRIX.md). Le pic actuel atteint 52,67 Mio pour 100 000 lignes. | Mesures avant et après. Une erreur à la dernière ligne laisse les graphiques précédents intacts. [R02](BUG_TRACKER.md) |
| 2 · Reprise après interruption | Partir du cas reproduit sous Linux et proposer une récupération explicite du fichier `.part` orphelin. | Copie originale intacte. Récupération volontaire vers un nouveau nom, sans suppression automatique des fichiers inconnus. [R03](BUG_TRACKER.md) |
| 3 · Confiance dans les fichiers | Compléter les tests Windows hors écran par un fichier verrouillé et un aperçu ouvert dans un lecteur externe. | Résultats des deux systèmes conservés. Après un échec, comparer les octets d’origine et vérifier le message affiché. [R01](BUG_TRACKER.md) |
| 4 · Interface et confidentialité | Poursuivre la traduction des dialogues de fichiers. Tester le clavier, les facteurs d’échelle et les thèmes clair et sombre. Étendre le corpus des messages confidentiels fictifs. | Aucun texte libre dans les bilans. Captures comparables dans les deux langues et preuve d’un parcours entièrement au clavier. [R04](BUG_TRACKER.md) |
| 5 · Maintenance | Sortir les dialogues de sauvegarde et de capture de `MainWindow`. Donner à chaque dialogue trois essais distincts, réussite, annulation et panne disque. | Responsabilités et nombre de méthodes de la fenêtre en baisse. Les tests garantissent que les anciennes copies restent lisibles. [R05](BUG_TRACKER.md) |

## Règle de réévaluation proposée

À chaque livraison, inscrire la révision, la plateforme et les cas d’échec vérifiés dans le [journal](JOURNAL_REVUE_LOGICIELLE.md). Reprendre uniquement les lignes de la [grille qualité](QUALITY_REVIEW.md) concernées. Un passage de 3 à 4 doit pouvoir citer le test qui rend la note défendable. Un passage à 5 exige aussi les preuves sur les plateformes annoncées.
