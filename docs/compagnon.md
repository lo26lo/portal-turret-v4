# Compagnon · L’atelier des expressions

Pixel a deux ailes et une conviction, celle de pouvoir décoller un jour. Pour la voir essayer, ouvre **Personnalité**, choisis **Le papillon** et clique sur **Jouer**. Puis essaie **La grande réflexion** ou **La colère miniature**.

[Voir quatre scènes en vidéo, avec le son](img/compagnon.mp4) · [Code de l’atelier](../Compagnon/) · [Journal de revue](JOURNAL_REVUE_LOGICIELLE.md)

![Le papillon, avec Pixel, les deux ailes déployées et l’œil couleur miel](img/compagnon.png)

L’atelier fonctionne sur le PC, sans connexion ni carte. Le personnage est dessiné dans sa propre fenêtre Qt. Un second programme facultatif présente ses expressions sur la matrice de LED d’une **micro:bit V2 indépendante**. Aucun de ces deux programmes ne pilote la tourelle. Les ailes et l’œil sont des dessins. Le firmware et le client de commande existants restent inchangés.

## Démarrer sur PC

### Sous Windows

Télécharger [Compagnon-Windows](https://github.com/lo26lo/portal-turret-v4/actions/runs/50810908009/artifacts/17442101627) depuis [GitHub Actions](https://github.com/lo26lo/portal-turret-v4/actions/runs/50810908009). Extraire tout le dossier et lancer **Compagnon.exe** en laissant le dossier `_internal` à côté. Le compte GitHub doit avoir accès au dépôt et les artefacts ont une durée de conservation limitée. L’application est construite par le projet sans signature Windows.

### Depuis VS Code

Ouvrir le dossier racine du dépôt. Python 3.12 est la version testée. Dans le terminal de l’environnement Python choisi, exécuter les deux commandes suivantes.

```sh
python -m pip install -r Compagnon/requirements.txt
python -m Compagnon
```

Les préférences de l’atelier sont séparées de celles du client existant. Au premier lancement, le son est coupé. Cocher **Effets sonores** et lancer **La mélomane** pour écouter les notes de synthèse. Si la sortie audio est indisponible, l’atelier affiche un message et continue en silence.

## Explorer les scènes

**Répertoire** propose 30 scènes classiques et 10 secrètes. Filtrer par type ou chercher quelques mots dans un titre ou une pensée. Un double-clic ou la touche **Entrée** lance la sélection. **Pause** fige l’animation et coupe le son. Le temps s’arrête aussi en parcourant le répertoire.

| Option | Comportement |
|---|---|
| Expressions spontanées | Le compagnon choisit ses scènes. **Surprends-moi** fait immédiatement un tirage, même si l’option est désactivée. |
| Effets sonores | Les séquences utilisent de brèves notes originales, sans fichier de voix. |
| Sieste automatique | À 10 points d’énergie ou moins, le personnage se repose entre deux scènes. À 78 points il se réveille. Lancer une scène le réveille aussi. Désactiver l’option écarte les scènes de sommeil du tirage automatique. |
| Scènes secrètes | Une chance sur 32 par tirage admissible. Après une surprise, huit scènes ordinaires doivent passer avant un autre tirage secret. On peut aussi les choisir directement dans le répertoire. |

Le tirage exclut les cinq dernières scènes. Le choix manuel permet de revoir un numéro immédiatement. L’énergie, l’humeur, la curiosité, la patience et l’ennui évoluent au fil du temps et des spectacles. Les profils influencent ces valeurs, la durée des pauses et les expressions favorites. Les compteurs repartent de leur niveau initial au changement de profil.

| Profil | Tempérament | Scène à essayer |
|---|---|---|
| Luna | Douce et rêveuse | La luciole |
| Pixel | Curieuse et maladroite | Le papillon |
| Grumpy | Râleuse | La bouderie |
| Diva | Théâtrale | La révérence |
| Sleepy | Somnolente | La lutte contre le sommeil |
| Chaos | Imprévisible | Le hoquet |
| Zen | Contemplative | La respiration |

## Affichage facultatif sur micro:bit V2

Le même [moteur](../Compagnon/director.py) et le même [catalogue](../Compagnon/personality.json) sont utilisés sur les deux plateformes. La micro:bit V2 représente les ailes par les colonnes latérales et l’œil par les LED centrales. Elle reproduit une version simplifiée des sons sur son haut-parleur. Ses 25 LED monochromes montrent la posture et l’intensité. Les couleurs, les pensées et les jauges détaillées sont réservées à l’écran du PC.

- **A** lance une scène.
- **B** passe au profil suivant et affiche brièvement son numéro de 1 à 7, dans l’ordre du tableau.
- **A + B** met en pause ou reprend la scène.
- Le **logo tactile** active ou coupe les sons.

Le programme démarre avec Pixel et le son coupé. Les boutons sont pris en compte au relâchement. Le profil et le son sont conservés pour la session sur la carte.

L’artefact [Compagnon-MicroPython](https://github.com/lo26lo/portal-turret-v4/actions/runs/50810908009/artifacts/17442540420) contient `main.py`. Le générateur peut également produire ce fichier et une image HEX dans un nouveau dossier. Ces commandes écrivent des fichiers locaux. Elles ne programment aucun matériel.

```sh
python -m pip install uflash==2.0.0
python -m Compagnon.build_microbit sortie-compagnon --hex
```

L’option `--hex` utilise le runtime fourni par uflash 2.0.0. Sans cette option, le générateur fonctionne avec la bibliothèque standard de Python. Cette cible est réservée à la micro:bit V2. La compilation et les entrées simulées ont été vérifiées. L’autonomie, la lisibilité et le son sur une carte physique restent à évaluer.

## Vérifications et création de scènes

Les [tests](../Compagnon/tests/) couvrent les 40 scènes et les 15 émotions. Ils simulent deux heures par profil, les boutons, les LED, le son, les changements de profil et la fermeture de la fenêtre. La commande `--check` utilise une sortie sonore virtuelle.

```sh
python -m unittest discover -s Compagnon/tests -v
python -m Compagnon --check
```

Dans `personality.json`, chaque étape d’une scène indique une émotion, une posture des ailes, une durée en millisecondes et un effet sonore. Les postures graphiques sont `0` au repos, `1` à gauche, `2` à droite et `3` des deux côtés. Terminer chaque scène par une posture de repos.

Pour recréer le film de démonstration avec FFmpeg disponible dans le terminal, utiliser `python -m Compagnon.export_demo rendu-compagnon` à une échelle de 100 %. Choisir un dossier de sortie inexistant. L’export utilise des images calculées par Qt et la synthèse sonore de l’atelier.
