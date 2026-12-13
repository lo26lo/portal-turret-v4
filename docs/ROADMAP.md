# Feuille de route du client PC

**13 décembre 2026 · Proposition fondée sur les [résultats d’essai](TEST_MATRIX.md)**

## Livré de `eae3842` à `20a9d54`

- Les copies JSON sont datées par défaut dans Qt. L’export protège les secrets connus et refuse les doublons de clés. La comparaison de deux copies affiche uniquement trois compteurs.
- Les opérations sur fichiers utilisent un temporaire. Les captures PNG vérifient le résultat et une session CSV vide préserve le fichier existant.
- Le panneau du journal propose le français et l’anglais, une recherche, des filtres par niveau et un bilan JSON sans texte libre.
- Les modules des fichiers CSV, des bilans, du journal, des vues, du thème et du traitement en arrière-plan sont séparés.
- Les tests PC, le seuil de couverture et les analyses ciblées passent sur Ubuntu et Windows. La première exécution Windows a permis de corriger un fichier PNG temporaire verrouillé.

## Livré dans `0ab3603`

- Le lecteur de 100 000 lignes passe de 52,67 à 7,17 Mio d’allocations Python. Avec une courbe affichée, le pic total du processus passe de 201,3 à 153,5 Mio.
- La [récupération d’une session](client-pc.md) conserve la source, écrit sous un nouveau nom et signale une dernière ligne interrompue.
- Les dialogues de fichiers sont isolés et associés au choix de langue du panneau **Log**. Les tests vérifient les annulations, les erreurs, les conflits de noms et la navigation au clavier à 100 et 200 %.
- Les [63 tests](TEST_MATRIX.md) passent sur Ubuntu et Windows. La [grille de notation](QUALITY_REVIEW.md) attribue 5/5 aux fichiers JSON et CSV locaux.

## Ordre recommandé

| Priorité | Travail proposé | Preuve pour décider que c’est terminé |
|---|---|---|
| 1 · Confidentialité | Traiter les aperçus audio encore verrouillés à la fermeture sous Windows. | Le nettoyage après libération concerne seulement les fichiers créés par le client. Vérifier la conservation d’un fichier témoin sans rapport. [R01](BUG_TRACKER.md) |
| 2 · Sauvegardes et journaux | Compléter les essais de comparaison par un corpus utilisateur anonymisé. | Le résultat attendu est déterminé à l’avance. Le bilan exporté ne contient ni noms de clés ni texte du journal. [R04](BUG_TRACKER.md) |
| 3 · Interface | Examiner les contrastes et le redimensionnement en environnement graphique natif sur les deux systèmes. | Parcours complet au clavier et captures vérifiées sur écrans de densités différentes, dans les deux langues. |
| 4 · Affichage de grands fichiers | Étendre l’essai de mémoire à plusieurs courbes de documents fictifs. | Temps de rendu, pic total et nombre de points vérifiés avant et après sur la même machine. [R06](BUG_TRACKER.md) |
| 5 · Compatibilité | Étudier la récupération sur volumes sans liens physiques. | Aucun écrasement lors d’une création concurrente, aucun fichier incomplet publié même après échec du stockage. [R07](BUG_TRACKER.md) |

## Règle de réévaluation proposée

À chaque livraison, inscrire la révision, la plateforme et les cas d’échec vérifiés dans le [journal](JOURNAL_REVUE_LOGICIELLE.md). Reprendre uniquement les lignes de la [grille qualité](QUALITY_REVIEW.md) concernées. Un passage de 3 à 4 doit pouvoir citer le test qui rend la note défendable. Un passage à 5 exige aussi les preuves sur les plateformes annoncées.
