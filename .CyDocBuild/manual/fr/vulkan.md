---
id: vulkan
title: Intégrer Vulkan
description: Compiler les shaders et enregistrer les passes dans les commandes de l’hôte.
section: Manuel
parent: overview
order: 6
sourceRevision: 3
---

## Compiler la cible facultative {#build}

Utilisez [la même organisation des dépôts](doc:quickstart#build), Vulkan 1.3 ou ultérieur et le compilateur Slang. Placez `slangc` dans le PATH ou indiquez son exécutable avec `CYNNL_SLANGC_PATH`. L’intégration utilise Slang 2026.23.1. Liez `cyndl::vk`. Créez le périphérique avec la fonctionnalité `scalarBlockLayout`, dont dépendent les shaders.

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

Utilisez `<cyndl/quality_vk.hpp>` et `VkQualitySession`. Une fois par image, attendez la fin de la soumission précédente puis appelez `beginFrame()`. Sélectionnez les points par `recordSelect`, tracez les surfaces correspondantes dans le moteur puis appelez `recordLighting` pour la même image. Avec `points = 0`, l’apprentissage est figé. Pour un modèle guidé, [raccordez les guides facultatifs](doc:guided#inputs).

Pour garder plusieurs images en vol, indiquez leur nombre dans `frameSlots`, dernier argument du constructeur. Appelez ensuite `beginFrame(slot)` une fois signalée la clôture de la dernière image qui a utilisé ce slot. Soumettez les images à une seule file, dans l’ordre d’enregistrement. Les tampons que le moteur écrit pour une image, comme `samples`, demandent une copie par slot.

Pour mesurer le coût de chaque étape, appelez `setProfiling(true)` : `recordLighting` entoure alors ses passes d’horodatages GPU, et `timings()` donne en millisecondes ceux de la dernière image qui a utilisé le slot, lus par `beginFrame()`. Les étapes sont `prepare`, `train`, `pack`, `infer`, `resolve`, `gather`, `filter`, `correct` et `residual`.

Pour corriger l’image là où le modèle n’a pas encore appris, donnez à `QualityFrame::correction` le nombre d’échantillons tracés à utiliser, pris au début de `samples`. Ce sont en général les points d’apprentissage de l’image. `recordLighting` les compare à la prédiction et ajoute l’écart à `hdr`, `reconstructed` et `screenOutput` quand il dépasse le bruit. `radiance` et l’apprentissage ne changent pas. Avec `points = 0`, la correction fonctionne aussi sur des poids figés. Les reflets et la réfraction restent tels que prédits sur les surfaces lisses, sous une rugosité de 0,1, et sont entièrement corrigés à partir de 0,3. `correction` peut dépasser `points` : `recordSelect` accepte jusqu’à un point par pixel, l’apprentissage prend alors ses points parmi tous ces échantillons, un sur `correction / points`, et `directDiffuse` contient une entrée par échantillon.

## Signaler un changement de lumière {#lighting-change}

La session apprend sur d’anciens exemples et moyenne d’anciens échantillons. Quand l’éclairage change, ils décrivent une lumière disparue. Renseignez `QualityFrame::lightingChange` pour cette image :

- `1` quand une lampe s’allume ou s’éteint, qu’un objet lumineux apparaît ou que le soleil saute.
- `.25` à chaque image d’un changement progressif, comme une lampe mobile ou l’heure du jour.
- `0`, la valeur par défaut, quand l’éclairage ne change pas.

Les poids sont conservés et continuent d’apprendre. Utilisez ce signal avec `correction` : l’image corrigée suit les échantillons dès la première image, alors que la prédiction seule demande des dizaines d’images. Après une coupe, appelez plutôt `resetHistory()`.
