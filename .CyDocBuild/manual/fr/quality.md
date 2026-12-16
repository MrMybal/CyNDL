---
id: quality
title: Verre et reflets
description: Choisir un ou deux réseaux et préserver la lumière transmise.
section: Manuel
parent: overview
order: 4
sourceRevision: 1
---

## Choisir les sorties {#profiles}

Le modèle classique estime le diffus et le spéculaire. Pour ajouter une troisième composante RVB, la transmission, incluez `<cyndl/quality.hpp>` et utilisez `QualityModel` avec `Mode::OnlineLive`.

| QualityConfig | Sorties | Fichier |
| --- | --- | --- |
| Par défaut | Un réseau à neuf canaux | v3 |
| `separate = true` | Trois canaux diffus et six pour les reflets et la transmission | v3 |
| Ajouter `guided = true` | Six canaux de diffus direct et indirect et six pour les reflets et la transmission | v4 |
| Ajouter `stableDiffuse = true` | Le réseau diffus ignore la direction de vue | v5 |

Chargez avec `QualityModel::load(path, expected)`. Conservez la graine, la séparation, la transformation et les paramètres de direction du modèle entraîné.

## Associer les rayons aux surfaces {#targets}

Fournissez les `QualitySurface` avec coefficient diffus `kd`, réflectance à incidence normale `f0`, teinte transmise `kt` et propriétés du matériau. Chaque `QualitySample::pixel` désigne la surface de la même image. La lumière fournie à `train` contient les radiances diffuse, spéculaire et transmise après application du matériau, sans émission primaire. Appelez `infer` puis `composite` pour ajouter l’émission une fois.

## Examiner les détails {#evaluate}

Figez les poids et déplacez la caméra autour d’un objet en verre. Examinez séparément l’objet et son reflet. Une erreur plus faible dans le reflet peut s’accompagner d’une erreur plus élevée sur le panneau métallique. Comparez à nombre de chemins et exposition identiques.
