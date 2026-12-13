# Revue qualité du 13 décembre 2026

**Deux fonctions obtiennent 5/5 sur la révision `0ab3603`.** La sauvegarde JSON et l’enregistrement CSV local ont passé les tests de panne et de non-régression sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49125793796/job/151117130822) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49125793796/job/151117130550). Les 63 tests couvrent 39 % du client PC et 100 % de quatre modules locaux. La couverture de `app.py` reste de 15 %. Aucune note globale ne serait représentative.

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

Le premier passage est conservé dans la [grille de la révision précédente](https://github.com/lo26lo/portal-turret-v4/blob/aa470b9/docs/QUALITY_REVIEW.md). Les critères ci-dessus sont restés identiques.

| Périmètre | Avant | Maintenant | Ce qui a changé et limite de la note |
|---|---:|---:|---|
| Sauvegarde JSON et filtrage des clés connues | 4/5 | **5/5** | Un verrou Windows réel préserve les octets de la destination. Sous Linux, l’ancien lecteur conserve sa vue pendant le remplacement. Les tests couvrent aussi les chemins accentués, la limite exacte de 1 Mio, les doublons et une erreur de synchronisation disque. |
| Écriture et lecture CSV locales | 4/5 | **5/5** | Un processus interrompu laisse 13 lignes récupérables. Les tests vérifient le nombre de lignes et la précision du dernier horodatage sur 100 000 lignes, les coupures au milieu d’un caractère ou d’un champ multiligne et la création concurrente de la destination. La récupération exige un système de fichiers compatible avec les liens physiques. |
| Bilan JSON et comparaison locale | 4/5 | **4/5** | Le bilan ne conserve que la version et trois compteurs. Trois journaux locaux réels ont été vérifiés. Il manque un corpus de sauvegardes utilisateur anonymisées pour compléter les entrées générées. |
| Interface du journal | 3/5 | **4/5** | Navigation clavier, recherche, changement de langue, annulations, erreurs et essais à 100 et 200 % hors écran. La lisibilité sur écran physique et les longues sessions interactives restent à confirmer. |
| Affichage Qt et thème | 3/5 | **3/5** | Les captures et les palettes simulées valident des composants séparés. Le contraste et l’accessibilité de toute l’application restent à examiner. |
| Architecture du client | 3/5 | **3/5** | Les dialogues de fichiers sont isolés. `MainWindow` conserve 70 méthodes et concentre encore de nombreuses décisions d’interface. |
| Fonctions C++ isolées de JSON et d’audio | 4/5 | **4/5** | Résultat antérieur inchangé. Sept essais natifs sélectionnés et vérification des en-têtes de 55 MP3. |
| Client complet, exécutable Windows, port série, firmware complet et matériel | NÉ | **NÉ** | Les travaux PC de GitHub Actions n’évaluent pas ces éléments. |

**Limites des deux 5/5.** Le périmètre concerne les fichiers locaux sous Windows et Linux, au format documenté dans le [guide du client](client-pc.md). Une coupure électrique, une corruption du support ou un partage réseau ne sont pas simulés. La mémoire du lecteur reste proportionnelle au nombre de lignes. Un second essai isole le coût d’une courbe affichée.

## Lecture du code du client

Chemins relatifs à [Turret_firmware/tools](../Turret_firmware/tools/). La revue se limite au logiciel indépendant du tir et du ciblage. Les fichiers d’essai utilisent des valeurs fictives. Les trois journaux de contrôle locaux ont servi à vérifier la structure du bilan.

| Fichier et classes | Avis et décision |
|---|---|
| `turret.py` · `Turret` et fonctions de fichiers | Conserver la CLI autonome. Qt et la CLI utilisent le même contrôle de taille, de type, de clés et de confidentialité. Le format JSON plat reste lisible. Un fichier ancien avec clé en double est désormais refusé. |
| `turret_app/client.py` · `ApiError`, `TurretApi`, `SerialTurretApi` | L’erreur JSON simulée est suivie d’une lecture valide. Cette preuve couvre la gestion d’erreur de lecture. La liaison série reste hors essai. |
| `turret_app/app.py` · `MainWindow`, `HostField` | Le fichier passe de **2 054 à 1 787 lignes** depuis `b9e5d39`. `MainWindow` passe de 72 à 70 méthodes depuis `aa470b9`. Le sélecteur d’hôte n’a pas été testé en situation. |
| `turret_app/worker.py` · `Poller` | Le chemin de destination accompagne chaque demande de fichier. Le test enchaîne échec, lecture sans destination puis nouvelle sauvegarde. Le nettoyage des aperçus reste tributaire du lecteur externe. |
| `turret_app/recording.py` · `CsvRecording`, `read_recording` | Une session vide ne remplace rien. Le fichier temporaire est voisin de la destination. Le lecteur stocke les valeurs en double précision et construit les dictionnaires à la demande. Pour 100 000 lignes, le pic des allocations passe de 52,67 à 7,17 Mio. |
| `turret_app/file_dialogs.py` · `FileDialogs` et `recover_csv_dialog` | Les dialogues d’import, d’export, de capture et de récupération ont des scénarios de réussite, d’annulation et d’erreur hors écran. |
| `turret_app/reports.py` | Les compteurs du bilan utilisent une liste fixe de niveaux. Une adresse ou une ligne libre ne peut pas être ajoutée au document par le texte du journal. Le masquage à l’écran ne reconnaît que certains motifs. |
| `turret_app/log_tab.py` · `LogPanel` | La vue locale retient 4 096 lignes au maximum. L’ajout sans filtre utilise Qt directement. Avec filtre, il faut recalculer les correspondances quand les anciennes lignes disparaissent. Le sélecteur français/anglais couvre le panneau et les nouveaux dialogues de fichiers. |
| `turret_app/widgets.py` · `KeyValueGrid`, `TimeSeries`, `ScreenView` | Les valeurs sont du texte brut, les graphiques gardent un historique borné et les caractères spéciaux sont échappés sur la vue d’écran. Ces classes fonctionnent séparément de la fenêtre principale. |
| `turret_app/theme.py` · `apply_theme` | La palette système détermine les couleurs des courbes. Deux palettes artificielles prouvent le choix des couleurs. Leur confort visuel reste à vérifier. |
| `turret_app/__init__.py`, `__main__.py`, `turret_app.spec` | L’import en paquet et l’import direct du script fonctionnent sous Linux. Le lancement complet et le paquet PyInstaller ne sont pas validés. |
| `tests/test_offline.py`, `test_local_files.py`, `test_storage.py` et `test_dialogs.py` | 41 tests conservés et 22 nouveaux. Les bancs de mesure `bench_log.py` et `bench_csv.py` isolent les chronométrages des tests bloquants. |

**Mon avis.** Sur le même ordinateur, le gain de mémoire est de 86,4 % pour le lecteur seul et de 23,7 % pour le processus qui affiche une courbe de 100 000 points. Je retiens le second chiffre pour estimer l’amélioration visible sur cette vue. Les [deux protocoles de mesure](TEST_MATRIX.md) expliquent cet écart.
