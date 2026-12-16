---
id: vulkan
title: Intégrer Vulkan
description: Compiler les shaders et enregistrer les passes dans les commandes de l’hôte.
section: Manuel
parent: overview
order: 6
sourceRevision: 1
---

## Compiler la cible facultative {#build}

Utilisez [la même organisation des dépôts](doc:quickstart#build), Vulkan 1.3 ou ultérieur et le compilateur Slang. Placez `slangc` dans le PATH ou indiquez son exécutable avec `CYNNL_SLANGC_PATH`. L’intégration utilise Slang 2026.23.1. Liez `cyndl::vk`.

```sh
cmake -S . -B build/vk -G Ninja -DCMAKE_BUILD_TYPE=Release -DCYNDL_ENABLE_VULKAN=ON -DCYNNL_DIR=../CyNNL
cmake --build build/vk --target cyndl_vk --parallel 2
```

## Enregistrer les passes classiques {#record}

1. Incluez `<cyndl/vk.hpp>`. Alignez `VkOptions::config` sur le modèle. Dimensionnez séparément les lots d’inférence et d’apprentissage. Désactivez l’apprentissage pour une session exclusivement figée.
2. Conservez `VkNdlSession` entre les images. Appelez `beginFrame(slot)` une fois la clôture du slot signalée par l’hôte.
3. Pour le premier transfert, fournissez une source mappée d’au moins `network().uploadStagingBytes()` octets. Enregistrez `recordUpload`, videz les caches des plages non cohérentes et gardez la mémoire jusqu’à la fin des commandes.
4. Pour l’apprentissage en direct, enregistrez `recordTrain` avant `recordRenderLighting`. Liez des tampons de stockage contigus en disposition scalaire. Un GBuffer occupe 72 octets, un Sample 128, une paire Lobes 24 et un Pixel 16.
5. Le moteur soumet les commandes. Synchronisez les consommateurs externes, les transitions et la destruction. Réutilisez les tampons communs de la session dans l’ordre de la file.

## Enregistrer les passes de qualité {#quality}

Utilisez `<cyndl/quality_vk.hpp>` et `VkQualitySession`. Attendez la fin de la soumission précédente avant `beginFrame()`. Sélectionnez les points par `recordSelect`, tracez les surfaces correspondantes dans le moteur puis appelez `recordLighting` pour la même image. Avec `points = 0`, l’apprentissage est figé. Pour un modèle guidé, [raccordez les guides facultatifs](doc:guided#inputs).
