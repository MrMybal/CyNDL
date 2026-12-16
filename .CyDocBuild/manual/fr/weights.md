---
id: weights
title: Préparer et charger les poids
description: Choisir un apprentissage en direct ou un modèle conditionné et respecter sa configuration.
section: Manuel
parent: overview
order: 3
sourceRevision: 1
---

## Modifier la lumière après apprentissage {#bake}

`Mode::OnlineLive` apprend sur les échantillons fournis pendant le rendu. `Mode::BakedConditioned` reçoit en plus la direction du soleil, l’heure et quatre intensités de lampe. L’outil `cyndl-bake` entraîne la scène fournie. Cette commande CPU courte vérifie la création du fichier. Augmentez la couverture et le nombre de pas avant de juger la qualité.

```sh
./build/cpu/cyndl-bake --backend cpu --preset lite --steps 2 --batch 64 --spp 1 --output build/cpu/example.cyndl
```

## Préparer votre propre scène {#custom}

Liez `cyndl::bake` et définissez `BakeOptions::sampler` dans `<cyndl/bake.hpp>`. Remplissez le lot demandé avec surfaces, conditions lumineuses et deux cibles. Couvrez les vues, les positions du soleil et les combinaisons de lampes utilisées par l’application. Réservez des trajectoires inédites pour vérifier la généralisation.

## Restaurer un modèle d’inférence {#restore}

Utilisez `CpuNdlSession::load(path, expectedConfig)` pour rejeter les configurations incompatibles. Sinon, lisez la configuration sur le modèle chargé. Le fichier classique conserve les poids FP16 et un CRC32. Le chargement fige les poids. L’état d’Adam est absent. Le format v1 utilise la direction de vue. Le format v2 peut encoder la direction réfléchie. Fournissez toujours la direction de vue d’origine dans le G-buffer. Seule l’entrée du réseau change.
