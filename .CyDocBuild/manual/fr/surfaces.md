---
id: surfaces
title: Surfaces et éclairage
description: Fournir le G-buffer, entraîner les lobes et composer le HDR linéaire.
section: Manuel
parent: overview
order: 2
sourceRevision: 1
---

## Préparer un GBuffer par pixel {#fields}

Incluez `<cyndl/core.hpp>`. Fournissez la position monde, une profondeur linéaire positive, une normale monde unitaire et un vecteur unitaire allant de la surface vers l’œil. Utilisez un albédo linéaire et une émission HDR. Vérifiez que chaque valeur est finie. À profondeur nulle ou négative, seule l’émission subsiste.

Définissez `Config::bounds` autour de la scène. Le réseau encode la position dans cette boîte. La contraction facultative modifie cette correspondance. Conservez les mêmes bornes et la même contraction à la réutilisation des poids.

## Éviter de multiplier deux fois par le matériau {#compose}

Chaque `Sample` classique associe une surface et des conditions lumineuses à deux cibles RVB. Le diffus incident inclut déjà 1/π. La radiance spéculaire exclut le Fresnel du premier impact. Écartez l’émission primaire des deux cibles. `compose` applique une seule fois la réponse du matériau.

```text
F0 = lerp(0.04, albedo, metallic)
F = F0 + (1 - F0) * (1 - saturate(dot(normal, view)))^5
HDR = albedo * (1 - metallic) * diffuseIncident + F * specularRadiance + emissive
```

## Choisir la résolution d’inférence {#resolution}

Commencez par `Resolution::Full`. Half et Quarter divisent chaque axe par deux ou quatre, avec arrondi supérieur. Les écarts de profondeur et de normale limitent l’interpolation. La rugosité influe aussi sur le poids spéculaire. Les pixels qu’aucun point de basse résolution ne peut éclairer, comme ceux d’un câble devant le ciel, reçoivent leur propre prédiction. En Vulkan, ils s’ajoutent à l’image réduite : laissez-leur de la place dans `VkOptions::maxInferBatchSize`, sinon ils restent noirs. Si un reflet fin disparaît, vérifiez le résultat à pleine résolution avant d’agrandir le réseau.
