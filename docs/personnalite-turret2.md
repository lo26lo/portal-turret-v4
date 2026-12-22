# Personnalité sur Turret2

Le mode donne un caractère à la Turret2 avec l’œil lumineux, les deux éclairages latéraux, un visage sur l’OLED et des sons facultatifs. **Les ailes sont dessinées à l’écran. Le mode ne déplace aucune pièce mécanique.** Il est désactivé au démarrage et ne modifie aucun réglage enregistré.

L’intégration est au stade de la vérification hors ligne. La capture provient d’une simulation du moteur d’expressions. La compilation pour la carte et l’essai sur une Turret2 physique restent à valider.

![Onglet Personnalité. Pixel lève une aile illustrée et réfléchit. Les cinq jauges indiquent son état.](img/personnalite-turret2.png)

## Premier essai avec un firmware compatible

1. Ouvrir **Personnalité** à droite de **Maintenance** dans le client PC. Le mode est proposé quand la carte annonce la version 1 de cette fonction. Une déconnexion désactive les commandes.
2. Choisir **Pixel** puis **Activer**. La première scène spontanée arrive après environ 3,5 secondes. Les sons sont coupés par défaut.
3. Sélectionner **03 · La grande réflexion** et cliquer sur **Jouer la scène**. Le regard se décale, un côté s’illumine, puis l’expression passe de la surprise à la tristesse. La pensée du personnage s’affiche sur le PC.
4. Pour changer de caractère, sélectionner un autre profil puis **Appliquer**. Changer de profil remet ses jauges à leur niveau de départ. Modifier uniquement les options conserve les jauges.
5. **Arrêter** rend la main aux effets lumineux et à l’affichage habituels. La carte reste en état `Manual` jusqu’à une reprise explicite. Le mode ne se réactive pas au redémarrage.

Le moteur fonctionne sur la carte. Fermer le client ne met pas fin à une animation en cours. Les mises à jour du PC donnent un aperçu de la dernière expression reçue. Une étape très brève peut passer entre deux actualisations.

### Sur l’écran de la carte

En mode diagnostic, ouvrir **Personnalité → Activer Pixel**. Le visage apparaît après deux secondes sans navigation dans la liste. Une première touche permet de retrouver le menu sans exécuter l’entrée masquée. Les choix **Réfléchir**, **Bouder** et **Éternuer** lancent une scène. Les sept profils du menu appliquent le préréglage silencieux. Pour quitter, choisir **Personnalité → Arrêter**.

Les alertes, le réglage du volume, les confirmations et le délai d’extinction de l’OLED restent prioritaires. La sieste du personnage et la veille de la carte sont indépendantes.

## Les sept caractères

| Profil | Comportement favorisé |
|---|---|
| Luna | Rêveuse, timide et parfois mélancolique |
| Pixel | Curieuse, joyeuse et malicieuse |
| Grumpy | Boude facilement et s’impatiente vite |
| Diva | Fière et enthousiaste |
| Sleepy | S’assoupit facilement et aime le calme |
| Chaos | Se surprend, s’inquiète et enchaîne les facéties |
| Zen | Prend de longues pauses et aime réfléchir |

Les cinq jauges évoluent avec le temps et les scènes. L’énergie basse favorise le repos. La curiosité et l’ennui encouragent les découvertes. L’humeur et la patience influencent les réactions. Les valeurs restent entre 0 et 100.

Les **40 scènes** utilisent **15 expressions**. Le choix spontané évite les cinq dernières scènes. Quand les secrets sont activés, une scène secrète a une chance sur 32 d’être choisie si les conditions le permettent. Après un secret, huit scènes ordinaires doivent passer avant un nouveau tirage secret. Le choix manuel permet de revoir une scène immédiatement.

## Options et console

Le profil initial est Pixel. Les options se combinent en additionnant leurs valeurs. Le préréglage 13 active les scènes spontanées, les siestes et les secrets. Avec 15, les sons sont aussi autorisés, dans le respect du volume et du mode muet existants.

| Valeur | Option | Effet |
|---|---|---|
| 1 | Scènes spontanées | Enchaîne des scènes espacées de pauses |
| 2 | Sons courts | Autorise les notes si la sortie audio est disponible |
| 4 | Siestes | Autorise la récupération par une sieste et les scènes de sommeil spontanées |
| 8 | Scènes secrètes | Rend disponibles les scènes 31 à 40 |

| Commande | Effet |
|---|---|
| `personality` | Lit l’état du mode |
| `personality on` | Active Pixel avec les options 13 |
| `personality on Luna 0` | Active Luna sans scène automatique, son, sieste ni secret |
| `personality set Grumpy 13` | Change le profil et les options pendant le mode |
| `personality play 4` | Lance « La bouderie » |
| `personality off` | Arrête les expressions |

L’entrée nécessite un état `Idle` ou `Manual`, les éclairages disponibles et aucune activité incompatible. Le mode refuse le démarrage en cas de défaut, de veille, de test, de scénario actif ou de redémarrage. Il ne met aucun circuit sous tension. Pendant les expressions, les autres essais et les commandes qui changent de mode sont temporairement indisponibles. Arrêter Personnalité pour les retrouver. Une alerte d’alimentation, un changement d’état ou un redémarrage interrompt le mode.

## Repères pour la maintenance

- Le [catalogue](../Turret_firmware/tools/turret_app/assets/personality.json) contient les profils, les pensées, les sons et les étapes. Le [générateur](../Turret_firmware/scripts/personality_data.py) vérifie les données et produit la partition C++ en lecture seule.
- Le [moteur](../Turret_firmware/src/logic/Personality.h) avance selon le temps écoulé. Il ne dépend d’aucun périphérique.
- Le [protocole](../Turret_firmware/src/logic/PersonalityProtocol.h) expose un objet `personality` dans `/api/status`. Les clients reconnaissent la version et l’état actif. Le masque de lumière latérale indique le côté gauche avec 1, le droit avec 2, les deux avec 3.
- Les [tests du moteur et du dessin](../Turret_firmware/tools/tests/check_personality.cpp) couvrent les scènes, les limites du dessin et le débordement de l’horloge. Les [tests Qt](../Turret_firmware/tools/tests/test_personality.py) couvrent les anciens firmwares, les déconnexions, les changements de profil et la conservation des onglets existants.
