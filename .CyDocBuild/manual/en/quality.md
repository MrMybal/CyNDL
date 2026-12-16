---
id: quality
title: Glass and reflections
description: Choose one or two networks and preserve transmitted light.
section: Manual
parent: overview
order: 4
revision: 1
---

## Choose the output layout {#profiles}

The classic model predicts diffuse and specular lighting. For a third RGB component, transmission, include `<cyndl/quality.hpp>` and use `QualityModel` with `Mode::OnlineLive`.

| QualityConfig | Outputs | Snapshot |
| --- | --- | --- |
| Default | One network with nine channels | v3 |
| `separate = true` | Three diffuse channels and six for reflection and transmission | v3 |
| Also `guided = true` | Six direct/indirect diffuse channels and six for reflection and transmission | v4 |
| Also `stableDiffuse = true` | The diffuse network omits view direction | v5 |

Load with `QualityModel::load(path, expected)`. Preserve the seed, split, transform and directional settings of the trained model.

## Match rays and surfaces {#targets}

Provide `QualitySurface` values with diffuse coefficient `kd`, normal-incidence reflectance `f0`, transmission tint `kt` and material properties. Each `QualitySample::pixel` refers to the same frame and surface. The light field contains shaded diffuse, specular and transmitted radiance without primary emission. Pass it to `train`. Use `infer` followed by `composite` to add emission once.

## Check local details {#evaluate}

Freeze the weights and move the camera around a glass object. Examine the object and its reflection separately. A smaller error inside the reflection may coincide with a larger error on the metal panel. Compare at the same path count and exposure.
