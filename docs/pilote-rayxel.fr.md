# CyNDL Game Balanced sur Sponza et Jungle Ruins

Le 19 décembre 2026, deux modèles distincts ont été entraînés sur la NVIDIA L4 du notebook **CyMotion**. Le pilote local RayXel sur RTX 3090 a chargé et rendu les deux fichiers Quality v5 en modes figé et Hybrid. Pour ces deux éclairages fixes, je recommande le modèle figé. Il conserve le gain dès la première image et évite les mises à jour en ligne. L’intégration permanente relève de l’[agent RayXel](rayxel-game.fr.md). Son dépôt est resté en lecture seule.

| Scène | Poids v5 | Checkpoint de reprise | Comparateur autonome |
|---|---|---|---|
| Sponza Colorful Curtains | [Étape 4 000](../results/game/sponza/selected-v1/model.cyndl) | [Étape 4 000](../results/game/sponza/step4000/resume.pt) | [Sponza](../results/game/sponza/Sponza.html) |
| Jungle Ruins, pyramide | [Étape 3 700](../results/game/jungle/selected-v1/model.cyndl) | [Étape 4 000](../results/game/jungle/step4000/resume.pt) | [Jungle](../results/game/jungle/Jungle.html) |

Ce tableau et les sections plus bas décrivent la première livraison, conservée dans `selected-v1`. Les dossiers `selected` contiennent désormais les poids de la révision ci-dessous.

## Révision : changements de vue, mélange global et bornes de zone

Mesures du pilote sur RTX 3090, 640 × 640, profil Jeu, PSNR d’affichage face à une référence de 256 chemins par pixel. Un changement de vue reste 120 images sur une vue, se déplace en 30 images puis reste 120 images sur la suivante.

**Hybrid.** Le MLP est partagé par toutes les positions. Son apprentissage en ligne sur une vue décalait la luminosité de la suivante. `loadHybrid` le fige et les grilles apprennent à 0,004 au lieu de 0,008. Le tableau utilise les poids de la première livraison.

| Arrivée sur la nouvelle vue, 1re image | Figé | Hybrid avant | Hybrid après |
|---|---:|---:|---:|
| Sponza, sombre vers claire | 30,46 | 22,85 | 30,48 |
| Sponza, claire vers sombre | 30,78 | 28,86 | 30,58 |
| Sponza, deux vues de validation | 31,32 | 29,66 | 31,40 |
| Jungle, sombre vers claire | 22,69 | 21,96 | 22,52 |
| Jungle, claire vers sombre | 27,56 | 27,22 | 27,42 |

Avec ces éclairages fixes, Hybrid reste au niveau du figé, à ±0,3 dB selon la vue. Son intérêt est un éclairage qui s’écarte du préentraînement, ce que ces deux scènes ne mesurent pas.

**Mode en ligne sans poids préentraînés.** Sur une vue sombre la sortie restait noire : la Softplus de sortie saturait après un dépassement d’Adam et ne recevait plus de gradient. `QualityConfig::rawGradient` divise le gradient par la pente de la Softplus. Sur Sponza, la vue sombre passe de 17,72 à 30,17 dB après 120 images et l’arrivée sur la vue claire de 5,64 à 13,65 dB. Avec `emaDecay` à 0,95 au lieu de 0,985 dans le moteur, cette arrivée monte à 17,07 dB pour 12 à 35 % de scintillement en plus, stabilisation active.

**Poids.** `game.py --shuffle` tire chaque lot dans toutes les vues d’apprentissage. Pour Jungle, `--bounds` remplace les bornes de la scène, 8 005 × 167 × 3 048 m, par celles de la zone parcourue, 121 × 18 × 93 m : les cellules les plus fines passent de 26 m à 0,4 m de large. Entraînement local CPU FP32, 4 000 étapes, meilleur palier sur la validation.

| Scène | Entraînement | MSE validation | Parcours de test, figé | Quatre ou deux vues de référence, figé |
|---|---|---:|---:|---:|
| Sponza | Première livraison | 0,007078 | 27,07 | 29,28 |
| Sponza | Mélange global | 0,006173 | 27,39 | 29,54 |
| Jungle | Première livraison | 0,010067 | 25,54 | 25,05 |
| Jungle | Mélange global, bornes de zone | 0,006059 | 26,63 | 26,41 |

Le moteur doit créer la configuration avec les bornes du fichier, lues par `QualityModel::snapshotBounds`. Avec les bornes de la scène, `load` refuse le fichier de Jungle. Hors de la zone, les positions sont ramenées à son bord. En mode en ligne aussi, passer les bornes de la zone jouée plutôt que celles de la scène donne sur Jungle 27,29 dB au lieu de 25,94 à la dernière image du parcours.

## Tester Hybrid dans RayXel Sandbox

Double-cliquer sur [Tester-Hybrid.cmd](../Tester-Hybrid.cmd) pour ouvrir Sponza dans le Sandbox interactif à 1280 × 720. La touche **Page bas** passe de Sponza à Jungle. **Page haut** revient à Sponza. Le menu Scènes permet aussi de les sélectionner. La commande `Tester-Hybrid.cmd jungle` démarre directement sur la pyramide.

La barre de titre affiche **Hybrid** et le compteur de mises à jour. Utiliser les flèches pour se déplacer, le clic gauche maintenu pour tourner autour de la cible et la molette pour zoomer. **Début** rétablit le cadrage. **F** suspend ou reprend l’apprentissage. **X** recharge les poids initiaux de la scène et relance l’apprentissage. Les mises à jour restent en mémoire. Les autres scènes et les profils incompatibles utilisent l’initialisation habituelle de RayXel.

Le [script de construction](../tools/build_rayxel_hybrid.py) compile les sources du Sandbox et de NeuralHub dans `build/rayxel-hybrid` avec la bibliothèque locale CyNDL. Le dépôt RayXel et son exécutable habituel restent inchangés. Pour reconstruire cette variante après la compilation des bibliothèques décrite plus bas, lancer `python -B tools/build_rayxel_hybrid.py ../../Rayxel` dans le terminal développeur Visual Studio x64. Les commandes `Tester-Hybrid.cmd sponza --present-test` et `Tester-Hybrid.cmd sponza --scene-test` vérifient la présentation et les changements de scène dans une fenêtre masquée.

## Entraînement réel

Par scène, 64 vues d’apprentissage et 8 vues de validation de 96 × 96 pixels donnent 589 824 points d’apprentissage et 73 728 de validation, fond compris. Les cibles HDR proviennent du path tracing local de RayXel, 6 rebonds et 128 chemins par pixel. Les huit trajectoires d’apprentissage, les deux de validation et le parcours de test sont distincts. Les 120 poses du test diffèrent toutes des 72 poses d’entraînement et de validation. Ces vues partagent la géométrie de chaque scène. Le ciel de Jungle est explicitement noir pour garder uniquement le soleil du fichier RXS.

Les temps L4 cumulent les étapes de calcul, lectures de blocs comprises, hors validation, préparation, transferts et sauvegardes. PyTorch 2.14.1+cu130, calcul mixte FP16 et FP32, 4 096 points par étape, 16 384 000 tirages avec remise par scène, pic alloué de 108 Mio par processus. La métrique est la [MSE logarithmique masquée des sorties EMA](pretraining.fr.md#résultats-sur-données-synthétiques). Les valeurs des deux scènes ne sont pas directement comparables, notamment à cause du fond.

| Scène | Initiale | 1 000 | 2 000 | 3 000 | 4 000 | Meilleure | Temps | Points/s |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Sponza | 0,656663 | 0,014587 | 0,009024 | 0,007544 | 0,007078 | 0,007078 | 54,73 s | 299 334 |
| Jungle | 0,115819 | 0,012132 | 0,011121 | 0,010572 | 0,010079 | 0,010067 | 56,28 s | 291 140 |

Les checkpoints locaux de chaque palier, dont l’arrêt à 500, ont été relus et leurs historiques vérifiés. Les deux reprises finales partent de 3 000. Sur Sponza, le dernier intervalle de 100 étapes améliore le score de 0,08 %. Sur Jungle, aucun des trois derniers intervalles ne bat 3 700. J’ai arrêté chaque pilote à 4 000 et sélectionné le meilleur palier sur les seules vues de validation. Le contrôle local CPU FP32 de Jungle a obtenu 0,010251 à 3 800. Les fichiers livrés proviennent de la L4. Aucune mesure T4.

Les blocs train et validation compressés représentent 53,6 Mo pour Sponza et 40,2 Mo pour Jungle. Les fichiers de scènes, les textures, le dépôt et les références de test restent locaux. Le serveur colabconnect a servi pour tous les accès au notebook. La vérification finale porte sur les identifiants, types et sources des 65 cellules existantes. La cellule de bilan est `1fcf6e81046e`. La session n’a pas été redémarrée.

## Rendu sur un parcours indépendant

Profil Jeu 3, Balanced, échelle 2, affichage 640 × 640, grille GI, 4 096 points, 1 spp et 2 pas par image pour les modes en ligne et Hybrid. Captures de référence à 256 spp pour les images 1, 29, 30, 119 et 120. Les trois modes sont relancés avec et sans stabilisation. La transformation fixe vaut √(x/(1+x)) pour x positif. La MAE HDR utilise le signal linéaire. Les tableaux suivants utilisent la stabilisation active.

| Scène | Mode | PSNR 1 / 30 / 120 en dB | SSIM 1 / 30 / 120 | MAE HDR 1 / 30 / 120 |
|---|---|---|---|---|
| Sponza | En ligne | 11,06 / 20,60 / 26,19 | 0,242 / 0,463 / 0,655 | 0,34540 / 0,06030 / 0,02238 |
| Sponza | Figé | 24,88 / 26,37 / 28,93 | 0,715 / 0,720 / 0,715 | 0,04547 / 0,03770 / 0,01817 |
| Sponza | Hybrid | 24,87 / 26,33 / 28,57 | 0,715 / 0,718 / 0,709 | 0,04522 / 0,03580 / 0,01862 |
| Jungle | En ligne | 14,43 / 23,48 / 25,88 | 0,416 / 0,740 / 0,843 | 0,11350 / 0,02446 / 0,01466 |
| Jungle | Figé | 24,17 / 24,94 / 26,87 | 0,761 / 0,796 / 0,869 | 0,02065 / 0,01865 / 0,01264 |
| Jungle | Hybrid | 24,18 / 24,89 / 26,83 | 0,761 / 0,795 / 0,868 | 0,02066 / 0,01872 / 0,01275 |

La reprojection compare la variation du résidu face au path tracing après rejet des désocclusions. Une erreur plus faible indique un meilleur accord temporel. La couverture est la fraction de l’image conservée. L’image 1 n’a pas de prédécesseur.

| Scène et paire | En ligne | Figé | Hybrid | Couverture | Baisse en figé |
|---|---:|---:|---:|---:|---:|
| Sponza 29 → 30 | 0,02263 | 0,02110 | 0,02108 | 61,7 % | 6,8 % |
| Sponza 119 → 120 | 0,01749 | 0,01735 | 0,01733 | 76,3 % | 0,8 % |
| Jungle 29 → 30 | 0,01803 | 0,01748 | 0,01751 | 23,0 % | 3,1 % |
| Jungle 119 → 120 | 0,01963 | 0,01942 | 0,01935 | 14,9 % | 1,1 % |

**Limites.** La réduction du scintillement est modeste sur les pixels retenus. Le fond noir et les feuillages de Jungle réduisent fortement la couverture. Les marches de la pyramide présentent encore des ombres trop claires. Les références PT restent bruitées. Sur trois contrôles indépendants à 256 spp en 96 × 96, la MAE HDR entre deux graines varie de 0,00612 à 0,00649 sur Sponza et de 0,00104 à 0,00154 sur Jungle. Ces contrôles ne donnent pas un seuil de significativité à 640 × 640. Les variations de soleil et le transfert entre scènes restent à étudier.

Sans stabilisation, le figé conserve à l’image 120 un PSNR de 28,81 dB contre 26,30 en ligne pour Sponza et de 26,76 contre 25,89 pour Jungle. Les détails avec et sans stabilisation figurent dans [les mesures Sponza](../results/game/sponza/hd/comparison.json) et [les mesures Jungle](../results/game/jungle/hd/comparison.json).

## Coût du rendu

Médianes de trois moyennes calculées sur les images 6 à 120, sans lecture des images et avec stabilisation. Les FPS GPU correspondent à 1 000 divisé par la durée GPU. Les FPS du pas de rendu incluent la soumission CPU, hors présentation et chargement. Ces mesures concernent le pilote sans fenêtre sur la même RTX 3090. La durée CyNDL comprend les mises à jour lorsqu’elles sont actives.

| Scène | Mode | CyNDL en ms | Image GPU en ms | FPS GPU | FPS du pas |
|---|---|---:|---:|---:|---:|
| Sponza | En ligne | 3,195 | 5,160 | 193,8 | 184,5 |
| Sponza | Figé | 2,018 | 3,077 | 325,0 | 308,9 |
| Sponza | Hybrid | 3,194 | 5,141 | 194,5 | 185,8 |
| Jungle | En ligne | 2,847 | 5,019 | 199,3 | 189,7 |
| Jungle | Figé | 1,594 | 2,703 | 370,0 | 355,0 |
| Jungle | Hybrid | 2,852 | 5,029 | 198,8 | 188,5 |

Un second essai isole l’inférence. Le témoin apprend en ligne pendant 120 images, puis rejoue le parcours avec ses poids verrouillés. Sur Sponza, sa passe CyNDL coûte 1,996 ms contre 1,926 ms avec les poids L4 figés. Sur Jungle, elle coûte 1,649 ms contre 1,594 ms. Les plages des répétitions se recouvrent. Aucune hausse mesurée de la médiane face à ce témoin, sans garantie sur d’autres scènes. Des poids aléatoires verrouillés dès le départ donnent 1,762 ms et 1,428 ms dans la première série. Ils ne produisent pas un éclairage appris. Voir [les séries Sponza](../results/game/sponza/hd/timings.json) et [Jungle](../results/game/jungle/hd/timings.json).

## Contrôles de conversion

Le test de parité porte sur les 9 216 points de la première vue d’apprentissage de chaque scène. Les deux fichiers v5 pèsent chacun 1 043 228 octets. Les empreintes de `best.bin` et de `resume.pt` ont été comparées à celles calculées dans CyMotion. Les erreurs ci-dessous sont absolues et indiquent le maximum puis la moyenne.

| Scène | FP32 → v5, HDR | C++ rechargé / PyTorch CPU, lobes HDR | C++ / Vulkan, HDR composé |
|---|---|---|---|
| Sponza | 0,003878 / 0,00002174 | 2,38 × 10⁻⁶ / 1,67 × 10⁻⁸ | 0,009200 / 0,0001717 |
| Jungle | 0,000405 / 0,00000487 | 2,83 × 10⁻⁷ / 5,74 × 10⁻⁹ | 0,0007155 / 0,00002942 |

Les deux réseaux chargés en Hybrid évoluent dès la première mise à jour. Le chargement figé garde les mêmes prédictions. Le test Vulkan utilise `recordUpload` pour chaque tête. Les cinq tests CTest et le test Python de reprise, du format et des métriques passent.

## Reproduire les deux pilotes

Suivre d’abord la [compilation locale](pretraining.fr.md#reproduction-locale) et produire le dossier `fixture`. Le pilote est propre à la version RayXel présente ici. Il réutilise ses en-têtes, bibliothèques, shaders, `compile_commands.json` et `build.ninja` sous `build/win64-clang-release`. [build_rayxel_pilot.py](../tools/build_rayxel_pilot.py) crée des copies instrumentées de RenderSession et NeuralHub sous `build/pilot` dans CyNDL. Elles ajoutent les lectures GPU, les tuiles de référence, un décalage d’indice des chemins PT et le choix des poids. Le script s’arrête si les points de modification du moteur ont changé. Aucun fichier moteur n’est édité.

Dans le même terminal développeur PowerShell, exécuter une fois par scène dans une sortie neuve.

```powershell
$rx = '../../Rayxel'
$env:PATH = "$rx/build/win64-clang-release;$env:PATH"
$env:RAYXEL_VULKAN_DEVICE_NAME = 'NVIDIA GeForce RTX 3090'
python -B tools/build_rayxel_pilot.py $rx
$scene = 'sponza' # ou 'jungle'
$extra = @()
if ($scene -eq 'jungle') { $extra = @('--jungle') }
$p = "build/repro-game/$scene"
$exe = 'build/pilot/pilot.exe'
python -B tools/sponza_pilot.py plan $p @extra
& $exe $rx "$p/capture.txt" $p capture @extra
python -B tools/sponza_pilot.py prepare $p
& $exe $rx "$p/hd/capture.txt" "$p/hd" capture @extra
```

Le manifeste décrit les 72 vues autorisées pour l’apprentissage et la validation. Le parcours de test est défini dans `hd/movie.txt`. Les fichiers de contrôle dans `hd` sont des suites de 25 blocs de 16 384 lignes contiguës, réservées à l’évaluation locale. Les références et les rendus utilisent la même caméra primaire. Le modèle reçoit le diffus direct aligné par échantillon. Le contrôle `prepare` compare les bornes, la direction vers la caméra, les identifiants de pixels et les doublons PT. Le lecteur valide le format, la finitude, les intensités et le découpage. Les poses de test n’entrent jamais dans le choix du checkpoint.

**Reprise sur la L4.** Utiliser exclusivement colabconnect sur `http://127.0.0.1:8420/mcp`, notebook et identifiant `CyMotion`. Vérifier le rattachement et l’état du noyau à chaque connexion, puis suivre les [étapes synthétiques](pretraining.fr.md#reproduction-dans-cymotion) pour initialiser le script et la fixture. Dans la section de la scène, exécuter la cellule 1. Avec `files.upload_file`, déposer sous `/content/cyndl_game_v5_01a28bf8/$scene/` le manifeste original, `transfer.json` et `points0.z` à `points8.z`. Exécuter la cellule 2 pour vérifier les empreintes et reconstituer les blocs. Les cellules 3 à 7 correspondent aux paliers 500, 1 000, 2 000, 3 000 et 4 000. Poursuivre au-delà de 1 000 si la validation progresse. Les lots contiennent 4 096 points. Le score est recalculé toutes les 100 étapes. La cellule 8 vérifie les empreintes du checkpoint et du meilleur export.

Conserver localement `best.bin`, `resume.pt` et `report.json` du dossier distant `sun` pour Sponza ou `pyramid` pour Jungle via `files.download_file`. Après perte de VM, restaurer les mêmes données et remettre `resume.pt` et `best.bin` dans le dossier du calcul. Utiliser uniquement le palier suivant avec `--resume`. Pour poursuivre au-delà de 4 000, augmenter le total recherché. Le score minimal peut précéder le dernier checkpoint. Les fichiers de points et les checkpoints utilisés ici restent disponibles localement dans `results/game/<scène>`.

Pour une reproduction locale sur CPU, la commande équivalente est `python -B tools/game.py --fixture build/repro-game/fixture --data $p --out "$p/cpu" --steps 500 --interval 100`. Ajouter `--resume` au palier suivant et ajuster le nombre total d’étapes. Les calculs CPU utilisent FP32 et produisent des poids différents.

**Conversion et comparaison.** Placer les trois fichiers L4 dans `$p/step4000`, puis exécuter les commandes suivantes. Le dernier argument du test Vulkan est le fichier de bornes de la scène, lu indépendamment du modèle.

```powershell
New-Item -ItemType Directory -Force "$p/selected" | Out-Null
Copy-Item -LiteralPath "$p/step4000/best.bin" -Destination "$p/selected/ema.bin"
& build/pretrain/cyndl-game.exe convert "$p/selected/ema.bin" "$p/selected/model.cyndl" "$p/train0_0.bin"
python -B tools/game.py --fixture build/repro-game/fixture --data $p --out "$p/selected" --verify "$p/selected/model.cyndl"
& build/pretrain/cyndl-tests-quality-vk.exe 3090 "$p/selected/model.cyndl" "$p/train0_0.bin" "$p/bounds.txt"
python -B tools/rayxel_benchmark.py $p --rayxel $rx
python -B tools/sponza_pilot.py evaluate "$p/hd"
python -B tools/sponza_report.py $p 4000
```

`hd/comparison.json` contient les mesures des six parcours avec sorties de contrôle. `hd/timings.json` isole les répétitions sans lecture d’image, avec les mesures GPU et les durées des pas de rendu. La page HTML est autonome et affiche le même calcul de couleur que les métriques. Les valeurs sont calculées sur les tampons flottants avant quantification des PNG. La documentation du [format v5 et du mode Hybrid](pretraining.fr.md#modèle-poids-et-intégration) détaille les contraintes de chargement.
