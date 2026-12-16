---
id: overview
title: Lighting a frame
description: Choose a model and compare reflections against a path-traced image.
section: Manual
order: 0
revision: 1
---

## Which model fits the scene? {#choose}

CyNDL takes the first visible surface of each pixel and estimates how light reaches it. The renderer supplies visibility. During training it also supplies lighting samples. Once frozen, the model can shade new frames without requesting more training paths.

- For a first integration, [train the classic model on the CPU](doc:quickstart#example).
- For a static level with varying sun and lamps, [bake a conditioned model](doc:weights#bake).
- For glass, [split reflection and transmission from diffuse lighting](doc:quality#profiles).
- For a moving camera, [use a diffuse guide and reconstruction](doc:guided#inputs).

## Look at the reflected sphere {#compare}

Move the divider across the tall metallic panel. Compare its reflection of the glass sphere and the bright patch near the floor. The two-network result estimates the broad colour changes but loses some detail inside the reflection. The reference uses 512 samples per pixel and OIDN. These two 512 × 512 images show the same RayXel Showcase view.

```image
{"id":"showcase","src":"assets/images/showcase.png","compare":"assets/images/reference.png","alt":"RayXel Showcase with two CyNDL networks and a path-traced reference","controls":"minimal","labels":["CyNDL","Ref. 512 + OIDN"]}
```
