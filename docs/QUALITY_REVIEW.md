# Revue qualité du 13 décembre 2026

**Deux fonctions obtiennent 5/5 sur la révision `e5cc3c6`.** La sauvegarde JSON et l’enregistrement CSV local conservent leur note. L’affichage Qt passe à **4/5** après deux échecs de mise en page reproduits puis corrigés sous Windows. Les contrôles PC ont réussi sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49128069969/job/151124425363) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49128069969/job/151124425305). La suite compte 81 tests sous Linux et deux cas propres à Linux ou POSIX sont exclus sous Windows. La couverture locale du client passe de 39 à 43 %. Celle de `app.py` reste à 15 %. Ces résultats ne suffisent pas à donner une note globale.

[Preuves et commandes](TEST_MATRIX.md) · [Défauts et risques](BUG_TRACKER.md) · [Priorités](ROADMAP.md) · [Historique](JOURNAL_REVUE_LOGICIELLE.md)

## Comment lire les notes

Chaque note porte sur une fonction précise et sur les essais disponibles pour la révision indiquée. Les anciennes [étoiles du 16 novembre](firmware-code-review.md) restent dans l’historique. Le périmètre et les critères ont changé. Faire la moyenne des deux revues ou attribuer une note globale au produit donnerait une précision trompeuse.

| Note | Preuve à fournir |
|---|---|
| 1/5 | L’usage principal échoue de façon reproductible ou détruit des données dans un cas courant. |
| 2/5 | Un défaut connu gêne l’usage et reste ouvert. |
| 3/5 | Le cas courant fonctionne en essai local. Des parcours importants restent peu testés ou couplés. |
| 4/5 | Le cas courant et des échecs représentatifs sont couverts par des tests de régression reproductibles. Les limites sont documentées. |
| 5/5 | Les critères de 4/5 sont remplis sur les plateformes annoncées, avec essais réalistes, historique de non-régression et documentation à jour. |
| NÉ | Preuve insuffisante ou périmètre exclu. Cette mention n’entre dans aucun calcul. |

## Notes motivées

La colonne « Avant » reprend la [grille pour `0ab3603`](https://github.com/lo26lo/portal-turret-v4/blob/0015bc5/docs/QUALITY_REVIEW.md). Les critères restent identiques.

| Périmètre | Avant | Maintenant | Ce qui a changé et limite de la note |
|---|---:|---:|---|
| Sauvegarde JSON et filtrage des clés connues | 5/5 | **5/5** | Un verrou Windows réel préserve les octets de la destination. Sous Linux, l’ancien lecteur conserve sa vue pendant le remplacement. Les tests couvrent aussi les chemins accentués, la limite exacte de 1 Mio, les doublons et une erreur de synchronisation disque. |
| Écriture et lecture CSV locales | 5/5 | **5/5** | Un processus interrompu laisse 13 lignes récupérables. Les tests vérifient le nombre de lignes et la précision du dernier horodatage sur 100 000 lignes, les coupures au milieu d’un caractère ou d’un champ multiligne et la création concurrente de la destination. Une récupération sans lien physique utilise un renommage qui refuse tout fichier existant. Les tests simulent le refus du lien et exécutent le renommage système. |
| Bilan JSON et comparaison locale | 4/5 | **4/5** | Le bilan ne conserve que la version et trois compteurs. Trois journaux locaux réels ont été vérifiés. Il manque un corpus de sauvegardes utilisateur anonymisées pour compléter les entrées générées. |
| Interface du journal | 4/5 | **4/5** | Les commandes passent à la ligne. La vue conserve les 4 096 dernières entrées sur 100 000 avec filtres et changements de langue. La lisibilité sur écran physique et les longues sessions interactives restent à confirmer. |
| Affichage Qt et thème | 3/5 | **4/5** | Le contraste de la sélection passe de 3,02 à 6,11 pour 1. Les tests vérifient le journal à deux échelles et deux largeurs, le clavier, les palettes et les coordonnées de courbes denses ou incomplètes. L’accessibilité en usage réel reste à examiner. |
| Gestion des aperçus locaux | NÉ | **4/5** | Après libération du verrou, la prochaine ouverture du client reprend le nettoyage des aperçus signalés. Un fichier témoin et les fichiers modifiés sont conservés dans les essais. Un arrêt forcé peut laisser un aperçu sans marqueur. |
| Architecture du client | 3/5 | **3/5** | Les dialogues de fichiers sont isolés. `MainWindow` conserve 70 méthodes et concentre encore de nombreuses décisions d’interface. |
| Fonctions C++ isolées de JSON et d’audio | 4/5 | **4/5** | Résultat antérieur inchangé. Sept essais natifs sélectionnés et vérification des en-têtes de 55 MP3. |
| Client complet, exécutable Windows, port série, firmware complet et matériel | NÉ | **NÉ** | Les travaux PC de GitHub Actions n’évaluent pas ces éléments. |

**Limites des deux 5/5.** Le périmètre concerne les fichiers locaux sous Windows et Linux, au format documenté dans le [guide du client](client-pc.md). Une coupure électrique, une corruption du support ou un partage réseau ne sont pas simulés. La mémoire du lecteur reste proportionnelle au nombre de lignes. Les volumes physiques FAT et exFAT restent à vérifier. Les essais sur les courbes sont séparés de ceux du lecteur CSV.

## Lecture du code du client

Chemins relatifs à [Turret_firmware/tools](../Turret_firmware/tools/). La revue se limite au logiciel indépendant du tir et du ciblage. Les fichiers d’essai utilisent des valeurs fictives. Les trois journaux de contrôle locaux ont servi à vérifier la structure du bilan.

| Fichier et classes | Avis et décision |
|---|---|
| `turret.py` · `Turret` et fonctions de fichiers | Conserver la CLI autonome. Qt et la CLI utilisent le même contrôle de taille, de type, de clés et de confidentialité. Le format JSON plat reste lisible. Un fichier ancien avec clé en double est désormais refusé. |
| `turret_app/client.py` · `ApiError`, `TurretApi`, `SerialTurretApi` | L’erreur JSON simulée est suivie d’une lecture valide. Cette preuve couvre la gestion d’erreur de lecture. La liaison série reste hors essai. |
| `turret_app/app.py` · `MainWindow`, `HostField` | Le fichier passe de **2 054 à 1 787 lignes** depuis `b9e5d39`. `MainWindow` passe de 72 à 70 méthodes depuis `aa470b9`. Le sélecteur d’hôte n’a pas été testé en situation. |
| `turret_app/worker.py` · `Poller` | Le chemin de destination accompagne chaque demande de fichier. Le test enchaîne échec, lecture sans destination puis nouvelle sauvegarde. Au démarrage, le client relance le nettoyage des aperçus signalés. |
| `turret_app/previews.py` · `PreviewFiles` | Les noms sont uniques et les suppressions individuelles. Une empreinte de métadonnées évite de supprimer une copie remplacée entre la fermeture et la tentative suivante. Le dossier entier n’est plus supprimé. |
| `turret_app/publish.py` · `publish_new` | Le fichier complet est publié avec un lien physique ou un renommage exclusif. Si ces deux moyens manquent, la récupération s’arrête et la source reste disponible. |
| `turret_app/recording.py` · `CsvRecording`, `read_recording` | Une session vide ne remplace rien. Le fichier temporaire est voisin de la destination. Le lecteur stocke les valeurs en double précision et construit les dictionnaires à la demande. Pour 100 000 lignes, le pic des allocations passe de 52,67 à 7,17 Mio. |
| `turret_app/file_dialogs.py` · `FileDialogs` et `recover_csv_dialog` | Les dialogues d’import, d’export, de capture et de récupération ont des scénarios de réussite, d’annulation et d’erreur hors écran. |
| `turret_app/reports.py` | Les compteurs du bilan utilisent une liste fixe de niveaux. Une adresse ou une ligne libre ne peut pas être ajoutée au document par le texte du journal. Le masquage à l’écran ne reconnaît que certains motifs. |
| `turret_app/log_tab.py` · `LogPanel` | La vue locale retient 4 096 lignes au maximum. L’ajout sans filtre utilise Qt directement. Avec filtre, il faut recalculer les correspondances quand les anciennes lignes disparaissent. Le sélecteur français/anglais couvre le panneau et les nouveaux dialogues de fichiers. |
| `turret_app/widgets.py` · `KeyValueGrid`, `TimeSeries`, `ScreenView` | Les valeurs sont du texte brut, les graphiques gardent un historique borné et les caractères spéciaux sont échappés sur la vue d’écran. Les séries complètes partagent le même axe de temps. Les séries incomplètes conservent leurs propres dates. |
| `turret_app/theme.py` · `apply_theme` | La palette système détermine les couleurs des courbes. Le texte sélectionné foncé sur orange dépasse le seuil de contraste de 4,5 sur deux palettes simulées. Ce test porte sur la sélection. |
| `turret_app/__init__.py`, `__main__.py`, `turret_app.spec` | L’import en paquet et l’import direct du script fonctionnent sous Linux. Le lancement complet et le paquet PyInstaller ne sont pas validés. |
| `tests/test_cache_publication.py` et `tests/test_desktop_views.py` | 13 tests de fichiers et 5 tests de vues complètent les 63 précédents. Les bancs `bench_log.py`, `bench_csv.py` et `bench_charts.py` isolent les chronométrages des tests bloquants. |

**Mon avis.** Le gain le plus utile est la préservation des fichiers étrangers dans le cache. Côté affichage, chacune des cinq mesures sur trois courbes montre une baisse de mémoire, de 10,38 Mio en médiane. Deux essais prennent davantage de temps. Je retiens le bénéfice mémoire et garde le temps de rendu comme indicateur à suivre. Les [protocoles de mesure](TEST_MATRIX.md) séparent ce résultat des gains antérieurs du lecteur CSV.
