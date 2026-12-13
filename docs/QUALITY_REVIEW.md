# Revue qualité du 13 décembre 2026

**Verdict · Les fichiers locaux sont le point le plus solide. La fenêtre principale reste difficile à vérifier.** Sur la révision `20a9d54`, les tests couvrent 98 % des instructions et branches des trois modules du journal et des CSV, 16 % de `app.py` et 35 % du client PC dans son ensemble. Un changement de fenêtre ou d’état reste donc plus difficile à évaluer qu’une sauvegarde.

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

| Périmètre précis | Note | Ce qui justifie la note | Ce qui manque pour progresser |
|---|---|---|---|
| Sauvegarde JSON et filtrage des clés connues | **4/5** | Refus des doublons, fichier vide, type incorrect et dépassement de 1 Mio. Ancienne copie conservée en cas d’échec du remplacement. | Vérifier les chemins et fichiers verrouillés sous Windows. |
| Écriture et lecture CSV locales | **4/5** | Fermeture normale ou vide, erreur d’écriture et de renommage, ligne incomplète, nombres non finis et temps décroissant. | Réduire la mémoire sur gros fichiers et vérifier la reprise après interruption forcée. |
| Bilan JSON et comparaison locale | **4/5** | Le bilan ne contient que des compteurs et sa version. La comparaison distingue un entier d’un booléen et garde les valeurs privées. | Compléter les essais synthétiques avec un corpus de fichiers réels anonymisés. |
| Interface du journal | **3/5** | Recherche avec accents, filtres, changement de langue et 10 000 lignes simulées. | Vérifier la lisibilité native, le clavier et les longues sessions. La classification par mots-clés reste approximative. |
| Affichage Qt et thème | **3/5** | Courbes et capture PNG réelles hors écran. Deux palettes simulées. | Contrôler le contraste, le redimensionnement et les écrans haute densité. |
| Architecture du client | **3/5** | Les E/S locales, les vues et le traitement des journaux ont des modules dédiés. | Réduire les responsabilités de la fenêtre et tester ses échanges avec les dialogues. |
| Fonctions C++ isolées de JSON et d’audio | **4/5** | Sept tests natifs sélectionnés passent. Les premiers en-têtes des 55 MP3 sont acceptés. | Les essais sur ordinateur ne prouvent ni le décodage complet ni le comportement sur une autre plateforme. |
| Client complet, paquet Windows, port série, firmware complet et matériel | **NÉ** | Essais absents ou hors périmètre. | Aucun résultat global à déduire de cette revue. |

Le **5/5 reste sans attribution**. Par exemple, une couverture locale de 100 % sur `recording.py` ne simule ni une coupure du système ni toutes les particularités des systèmes de fichiers.

## Lecture du code du client

Chemins relatifs à [Turret_firmware/tools](../Turret_firmware/tools/). La revue se limite au logiciel indépendant du tir et du ciblage. Les données utilisées sont fictives.

| Fichier et classes | Avis et décision |
|---|---|
| `turret.py` · `Turret` et fonctions de fichiers | Conserver la CLI autonome. Qt et la CLI utilisent le même contrôle de taille, de type, de clés et de confidentialité. Le format JSON plat reste lisible. Un fichier ancien avec clé en double est désormais refusé. |
| `turret_app/client.py` · `ApiError`, `TurretApi`, `SerialTurretApi` | L’erreur JSON simulée est suivie d’une lecture valide. Cette preuve couvre la gestion d’erreur de lecture. La liaison série reste hors essai. |
| `turret_app/app.py` · `MainWindow`, `HostField` | Le fichier passe de **2 054 à 1 812 lignes** depuis `b9e5d39`. Le nombre de méthodes propres de `MainWindow` passe toutefois de **71 à 72**. La séparation aide à tester les modules. La coordination des dialogues reste à simplifier. Le sélecteur d’hôte n’a pas été testé en situation. |
| `turret_app/worker.py` · `Poller` | Le chemin de destination accompagne chaque demande de fichier. Le test enchaîne échec, lecture sans destination puis nouvelle sauvegarde. Le nettoyage des aperçus reste tributaire du lecteur externe. |
| `turret_app/recording.py` · `CsvRecording`, `read_recording` | Une session vide ne remplace rien. Le fichier temporaire est voisin de la destination. Le lecteur valide toutes les lignes avant affichage et garde tout en mémoire. Sur 100 000 lignes synthétiques, les allocations Python culminent à 52,67 Mio. |
| `turret_app/reports.py` | Les compteurs du bilan utilisent une liste fixe de niveaux. Une adresse ou une ligne libre ne peut pas être ajoutée au document par le texte du journal. Le masquage à l’écran ne reconnaît que certains motifs. |
| `turret_app/log_tab.py` · `LogPanel` | La vue locale retient 4 096 lignes au maximum. L’ajout sans filtre utilise Qt directement. Avec filtre, il faut recalculer les correspondances quand les anciennes lignes disparaissent. Le sélecteur français/anglais concerne ce panneau. |
| `turret_app/widgets.py` · `KeyValueGrid`, `TimeSeries`, `ScreenView` | Les valeurs sont du texte brut, les graphiques gardent un historique borné et les caractères spéciaux sont échappés sur la vue d’écran. Ces classes fonctionnent séparément de la fenêtre principale. |
| `turret_app/theme.py` · `apply_theme` | La palette système détermine les couleurs des courbes. Deux palettes artificielles prouvent le choix des couleurs. Leur confort visuel reste à vérifier. |
| `turret_app/__init__.py`, `__main__.py`, `turret_app.spec` | L’import en paquet et l’import direct du script fonctionnent sous Linux. Le lancement complet et le paquet PyInstaller ne sont pas validés. |
| `tests/test_offline.py`, `test_local_files.py`, `bench_log.py` | 15 tests existants et 26 nouveaux. Le banc de mesure du journal reste séparé pour éviter de transformer la vitesse d’une machine partagée en condition de réussite. |

**Mon avis.** Le cas Windows a justifié la seconde plateforme dès le premier essai. Je commencerais maintenant par réduire la mémoire utilisée lors de la lecture des grands CSV et protéger la récupération des sessions interrompues. Pour relever une note, je demanderais la révision, la plateforme, un cas d’échec et le résultat constaté.
