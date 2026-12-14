# Revue qualité du 14 décembre 2026

**L’affichage Qt et l’interface du journal restent à 4/5.** Le [menu Apparence](client-pc.md#choisir-lapparence) permet de suivre le bureau ou de choisir un thème et un espacement. Sur `498dce6`, les travaux PC passent sur [Ubuntu](https://github.com/lo26lo/portal-turret-v4/actions/runs/49241472055/job/151488790548) et [Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/49241472055/job/151488790129). Les 108 tests locaux atteignent 47,10 % de couverture du client sous Linux. Les vues isolées sont vérifiées jusqu’à 200 %. Il manque des essais de lecture sur écran physique et avec un lecteur d’écran.

La [fiche d’architecture](architecture-client-pc.md) délimite le 5/5 du journal et des champs locaux. Les opérations JSON et CSV locales conservent leur 5/5. L’architecture du client entier reste à **3/5**.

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

La colonne « Avant » reprend la [grille du 13 décembre](https://github.com/lo26lo/portal-turret-v4/blob/ce9e7e9/docs/QUALITY_REVIEW.md). Les critères restent identiques.

| Périmètre | Avant | Maintenant | Ce qui a changé et limite de la note |
|---|---:|---:|---|
| Sauvegarde JSON et filtrage des clés connues | 5/5 | **5/5** | Un verrou Windows réel préserve les octets de la destination. Sous Linux, l’ancien lecteur conserve sa vue pendant le remplacement. Les tests couvrent aussi les chemins accentués, la limite exacte de 1 Mio, les doublons et une erreur de synchronisation disque. |
| Écriture et lecture CSV locales | 5/5 | **5/5** | Un processus interrompu laisse 13 lignes récupérables. Les tests vérifient le nombre de lignes et la précision du dernier horodatage sur 100 000 lignes, les coupures au milieu d’un caractère ou d’un champ multiligne et la création concurrente de la destination. Une récupération sans lien physique utilise un renommage qui refuse tout fichier existant. Les tests simulent le refus du lien et exécutent le renommage système. |
| Bilan JSON et comparaison locale | 4/5 | **4/5** | Le bilan ne conserve que la version et trois compteurs. Trois journaux locaux réels ont été vérifiés. Il manque un corpus de sauvegardes utilisateur anonymisées pour compléter les entrées générées. |
| Interface du journal | 4/5 | **4/5** | Les lignes visibles suivent la palette. Une police de 24 pixels agrandit aussi le texte du journal. Le filtre et le masquage sont conservés. Une longue utilisation interactive et la lecture sur écran physique restent à vérifier. |
| Affichage Qt et thème | 4/5 | **4/5** | Le menu conserve le thème et la densité. Les tests vérifient le contraste de huit couples de couleurs par palette, la sélection, la navigation et le zoom des courbes. Les captures utilisent des données fictives. La lecture par synthèse vocale et le passage réel d’un thème système à l’autre restent à vérifier. |
| Gestion des aperçus locaux | 4/5 | **4/5** | Après libération du verrou, la prochaine ouverture du client reprend le nettoyage des aperçus signalés. Un fichier témoin et les fichiers modifiés sont conservés dans les essais. Un arrêt forcé peut laisser un aperçu sans marqueur. |
| Architecture du journal et des champs Qt | 4/5 | **5/5** | Les tests d’isolation de `2815f1b` passent toujours. Une fenêtre minimale réunit journal et champ privé. Six tests supplémentaires vérifient les sélections, les annulations et la fermeture. Les quatre essais de 50 cycles sur GitHub ont libéré les 250 objets suivis dans chaque essai. |
| Architecture du client | 3/5 | **3/5** | `MainWindow` conserve 68 méthodes. `app.py` est couvert à 12,75 % et le groupe avec `form_fields.py` à 15,66 %. L’assemblage complet reste peu vérifié. |
| Fonctions C++ isolées de JSON et d’audio | 4/5 | **4/5** | Résultat antérieur inchangé. Sept essais natifs sélectionnés et vérification des en-têtes de 55 MP3. |
| Client complet, exécutable Windows, port série, firmware complet et matériel | NÉ | **NÉ** | Les travaux PC de GitHub Actions n’évaluent pas ces éléments. |

**Limite de la note d’architecture locale.** Elle porte sur la séparation des responsabilités, les dépendances et la durée de vie des objets suivis. Les [mesures de mémoire](TEST_MATRIX.md) montrent une hausse de la mémoire résidente, y compris dans un essai avec un sélecteur Qt seul. Le point [R08](BUG_TRACKER.md) reste ouvert. La lisibilité sur écran physique et les sélecteurs spécifiques à chaque bureau Linux restent à vérifier.

**Limites des notes JSON et CSV.** Le périmètre concerne les fichiers locaux sous Windows et Linux, au format documenté dans le [guide du client](client-pc.md). Une coupure électrique, une corruption du support ou un partage réseau ne sont pas simulés. La mémoire du lecteur reste proportionnelle au nombre de lignes. Les volumes physiques FAT et exFAT restent à vérifier. Les essais sur les courbes sont séparés de ceux du lecteur CSV.

## Lecture du code du client

Chemins relatifs à [Turret_firmware/tools](../Turret_firmware/tools/). La revue se limite au logiciel indépendant du tir et du ciblage. Les fichiers d’essai utilisent des valeurs fictives. Les trois journaux de contrôle locaux ont servi à vérifier la structure du bilan.

| Fichier et classes | Avis et décision |
|---|---|
| `turret.py` · `Turret` et fonctions de fichiers | Conserver la CLI autonome. Qt et la CLI utilisent le même contrôle de taille, de type, de clés et de confidentialité. Le format JSON plat reste lisible. Un fichier ancien avec clé en double est désormais refusé. |
| `turret_app/client.py` · `ApiError`, `TurretApi`, `SerialTurretApi` | L’erreur JSON simulée est suivie d’une lecture valide. Cette preuve couvre la gestion d’erreur de lecture. La liaison série reste hors essai. |
| `turret_app/app.py` · `MainWindow`, `HostField` | Le fichier passe de 1 787 à 1 734 lignes. Le panneau reçoit directement le texte par son slot Qt et le formulaire délègue la création des champs. Le sélecteur d’hôte reste hors essai. |
| `turret_app/form_fields.py` · `create_form_field` | Le composant renvoie le widget et une fonction de lecture de la saisie courante. Il ne dépend pas de la fenêtre. Un champ privé est vérifié sans fournir de valeur initiale. |
| `turret_app/worker.py` · `Poller` | Le chemin de destination accompagne chaque demande de fichier. Le test enchaîne échec, lecture sans destination puis nouvelle sauvegarde. Au démarrage, le client relance le nettoyage des aperçus signalés. |
| `turret_app/previews.py` · `PreviewFiles` | Les noms sont uniques et les suppressions individuelles. Une empreinte de métadonnées évite de supprimer une copie remplacée entre la fermeture et la tentative suivante. Le dossier entier n’est plus supprimé. |
| `turret_app/publish.py` · `publish_new` | Le fichier complet est publié avec un lien physique ou un renommage exclusif. Si ces deux moyens manquent, la récupération s’arrête et la source reste disponible. |
| `turret_app/recording.py` · `CsvRecording`, `read_recording` | Une session vide ne remplace rien. Le fichier temporaire est voisin de la destination. Le lecteur stocke les valeurs en double précision et construit les dictionnaires à la demande. Pour 100 000 lignes, le pic des allocations passe de 52,67 à 7,17 Mio. |
| `turret_app/file_dialogs.py` · `LogDialogs` | Coordonne les opérations du journal et leurs messages. Le bilan est calculé avant de demander un chemin. Les autres sélecteurs de la classe `FileDialogs` conservent leur comportement. |
| `turret_app/file_picker.py` · `FilePicker` | Gère une seule sélection active. Le traitement associé est détaché avant la suite d’une demande en deux étapes. Une réponse tardive ne remplace pas la sélection suivante. |
| `turret_app/reports.py` · `LogBuffer` | La rétention, le masquage, les filtres et le bilan sont testés avec la seule bibliothèque standard. Seuls le numéro de format et les compteurs sortent dans le bilan. Le masquage à l’écran reste partiel. |
| `turret_app/log_tab.py` · `LogPanel` | L’affichage Qt suit la sélection et la langue. Les lignes nouvelles sont ajoutées directement en l’absence de filtre. La vue ne lit plus les fichiers JSON elle-même. |
| `turret_app/widgets.py` · `KeyValueGrid`, `TimeSeries`, `ScreenView` | Les valeurs sont du texte brut, les graphiques gardent un historique borné et les caractères spéciaux sont échappés sur la vue d’écran. Les séries complètes partagent le même axe de temps. Les séries incomplètes conservent leurs propres dates. |
| `turret_app/theme.py` · `Appearance` | Le menu enregistre le mode et l’espacement. Lors d’un changement, le client actualise les axes, le titre et les légendes des graphiques ouverts sans remplacer les données. |
| `turret_app/desktop_style.py` · `Colors`, `stylesheet` | Les deux palettes et les espacements sont réunis dans un fichier sans import de Qt. Le journal peut y lire ses couleurs sans importer pyqtgraph. |
| `turret_app/__init__.py`, `__main__.py`, `turret_app.spec` | L’import en paquet et l’import direct du script fonctionnent sous Linux. Le lancement complet et le paquet PyInstaller ne sont pas validés. |
| `tests/test_local_architecture.py`, `test_dialogs.py` et `test_dialog_lifecycle.py` | Les tests du journal manipulent les sélecteurs de Qt et des fichiers temporaires. Le banc `bench_dialogs.py` mesure les cycles de fermeture séparément. |

**Mon avis.** Le cas qui justifie le mieux la progression est la fermeture pendant une sélection. Un test a reproduit un dialogue encore ouvert après la disparition de sa fenêtre parente. Deux autres scénarios vérifient que réduire la fenêtre conserve le nom saisi et que le résultat d’un ancien dialogue reste sans effet. Ces garanties se vérifient sans charger le reste du client.
