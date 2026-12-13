# Feuille de route du client PC

**13 décembre 2026 · Proposition fondée sur les [résultats locaux](TEST_MATRIX.md)**

## Livré dans `eae3842`

- Les copies JSON sont datées par défaut dans Qt. L’export protège les secrets connus et refuse les doublons de clés. La comparaison de deux copies affiche uniquement trois compteurs.
- Les opérations sur fichiers utilisent un temporaire. Les captures PNG vérifient le résultat et une session CSV vide préserve le fichier existant.
- Le panneau du journal propose le français et l’anglais, une recherche, des filtres par niveau et un bilan JSON sans texte libre.
- Les modules des fichiers CSV, des bilans, du journal, des vues, du thème et du traitement en arrière-plan sont séparés.
- La matrice de tests Linux et Windows, la couverture, l’analyse de style, le typage ciblé et un banc de mesure du journal font partie du dépôt.

## Ordre recommandé

| Priorité | Travail proposé | Preuve pour décider que c’est terminé |
|---|---|---|
| 1 · Confiance dans les fichiers | Valider Windows sur la même révision que Linux. Essayer un dossier avec accents, un fichier verrouillé, une annulation et un aperçu ouvert dans un lecteur externe. | Résultats des deux systèmes conservés. Après un échec, comparer les octets d’origine et vérifier le message affiché. [R01](BUG_TRACKER.md) |
| 2 · CSV de longue durée | Générer des fichiers de 1 000, 10 000 et 100 000 lignes. Mesurer la mémoire maximale et le temps de lecture. Choisir un traitement par blocs ou une limite documentée à partir des observations. | Mesures avant et après. Une erreur à la dernière ligne laisse les graphiques précédents intacts. [R02](BUG_TRACKER.md) |
| 3 · Reprise après interruption | Simuler l’arrêt brutal d’une écriture dans un répertoire temporaire isolé. Décrire le traitement d’un fichier `.part` orphelin. | Copie originale intacte. Récupération volontaire vers un nouveau nom, sans suppression automatique des fichiers inconnus. [R03](BUG_TRACKER.md) |
| 4 · Interface et confidentialité | Poursuivre la traduction des dialogues de fichiers. Tester le clavier, les facteurs d’échelle et les thèmes clair et sombre. Étendre le corpus des messages confidentiels fictifs. | Aucun texte libre dans les bilans. Captures comparables dans les deux langues et preuve d’un parcours entièrement au clavier. [R04](BUG_TRACKER.md) |
| 5 · Maintenance | Sortir les dialogues de sauvegarde et de capture de `MainWindow`. Donner à chaque dialogue trois essais distincts, réussite, annulation et panne disque. | Responsabilités et nombre de méthodes de la fenêtre en baisse. Les tests garantissent que les anciennes copies restent lisibles. [R05](BUG_TRACKER.md) |

## Règle de réévaluation proposée

À chaque livraison, inscrire la révision, la plateforme et les cas d’échec vérifiés dans le [journal](JOURNAL_REVUE_LOGICIELLE.md). Reprendre uniquement les lignes de la [grille qualité](QUALITY_REVIEW.md) concernées. Un passage de 3 à 4 doit pouvoir citer le test qui rend la note défendable. Un passage à 5 exige aussi les preuves sur les plateformes annoncées.
