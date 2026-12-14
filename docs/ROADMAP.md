# Feuille de route du client PC

**14 décembre 2026 · Proposition fondée sur les [résultats d’essai](TEST_MATRIX.md)**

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

## Livré de `5625d38` à `e5cc3c6`

- Les aperçus locaux sont supprimés individuellement. Après libération d’un verrou, le prochain démarrage ou aperçu reprend le nettoyage des fichiers signalés. Un fichier témoin et les copies d’une autre session sont conservés.
- La récupération CSV peut aboutir sans lien physique grâce au renommage exclusif. L’essai provoque le refus du lien puis utilise le vrai renommage de chaque système.
- Deux défauts de largeur observés sous Windows sont corrigés. Les actions du journal tiennent sur plusieurs lignes et le contraste du texte sélectionné atteint 6,11 pour 1. L’affichage Qt passe à 4/5.
- Pour trois courbes de 100 000 points, le pic médian du processus baisse de 10,38 Mio. Les [mesures](mesures/pc-e5cc3c6.json) conservent les dix essais et la couverture de 43 % du client PC.

## Livré de `6a43ee6` à `2815f1b`

- Le [modèle de journal](architecture-client-pc.md) fonctionne sans Qt. Les formulaires et le panneau se créent sans la fenêtre principale. Les tests vérifient ces dépendances dans des interpréteurs neufs.
- Le bilan correspond aux lignes présentes au clic, même si l’utilisateur prend le temps de choisir un fichier et que la vue change entre-temps.
- Les 92 essais Linux comprennent 11 nouveaux cas. Les cinq modules locaux soumis au seuil de 98 % atteignent ensemble 100 %. La couverture de `app.py` et des champs extraits passe de 15,26 à 15,58 %.

## Livré de `13c882d` à `e5b4586`

- Les trois actions sur fichiers du journal utilisent un [sélecteur non bloquant](architecture-client-pc.md). La fermeture de la fenêtre annule une sélection, sa réduction la conserve.
- Les tests du journal et du champ privé fonctionnent ensemble dans une fenêtre minimale. La [grille qualité](QUALITY_REVIEW.md) attribue 5/5 à leur architecture locale. L’architecture du client entier reste à 3/5.
- Les [mesures](mesures/pc-e5b4586.json) incluent quatre essais de 50 cycles sous Windows et Ubuntu et deux essais Linux de 550 cycles. Aucun objet suivi ne subsiste après chaque cycle. La mémoire résidente continue d’augmenter.

## Apparence du client PC · `498dce6`

- Le [guide illustré](client-pc.md#choisir-lapparence) explique les modes système, clair, sombre et l’option compacte. Le choix est conservé dans le profil local.
- Les [dix tests d’apparence](../Turret_firmware/tools/tests/test_appearance.py) vérifient la géométrie, les couleurs, la saisie, le journal et les graphiques de démonstration. Ils sont inclus dans les 27 essais à 200 %.
- La [grille](QUALITY_REVIEW.md) conserve 4/5 pour l’affichage et pour l’interface du journal.

## Ordre recommandé

| Priorité | Travail proposé | Preuve pour décider que c’est terminé |
|---|---|---|
| 1 · Confidentialité | Étudier les aperçus locaux après arrêt forcé ou échec de création du marqueur. | Exécuter deux sessions indépendantes, en interrompre une et vérifier la conservation des fichiers de la session active et des fichiers étrangers. [R01b](BUG_TRACKER.md) |
| 2 · Sauvegardes et journaux | Compléter les essais de comparaison par un corpus utilisateur anonymisé. | Les totaux correspondent à des résultats déterminés à l’avance. Le bilan exporté omet les noms de clés et les messages. [R04](BUG_TRACKER.md) |
| 3 · Interface | Vérifier la lisibilité et les parcours au clavier sur des écrans physiques Windows et Linux. | Consigner la résolution, le facteur d’échelle, les parcours en français et en anglais et les éventuels libellés tronqués. Vérifier la lecture des noms accessibles, le changement du thème du système en cours de session et le retour au mode standard. [R09](BUG_TRACKER.md) |
| 4 · Compatibilité | Répéter les scénarios de récupération sur FAT et exFAT. | Comparer les octets des copies récupérées. En cas d’échec ou de création concurrente, conserver la source et tout fichier préexistant. [R07](BUG_TRACKER.md) |
| 5 · Architecture | Étudier la mémoire des sélecteurs et étendre les essais de composition locale. | Comparer plusieurs versions de Qt dans des processus neufs, avec une fenêtre conservée puis recréée, et contrôler les compteurs après une période de repos. Suivre séparément les objets et la mémoire résidente. [R05 et R08](BUG_TRACKER.md) |

## Règle de réévaluation proposée

À chaque livraison, inscrire la révision, la plateforme et les cas d’échec vérifiés dans le [journal](JOURNAL_REVUE_LOGICIELLE.md). Reprendre uniquement les lignes de la [grille qualité](QUALITY_REVIEW.md) concernées. Un passage de 3 à 4 doit pouvoir citer le test qui rend la note défendable. Un passage à 5 exige aussi les preuves sur les plateformes annoncées.
