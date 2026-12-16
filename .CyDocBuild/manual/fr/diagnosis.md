---
id: diagnosis
title: Diagnostiquer une image
description: Isoler les problèmes de modèle, de matériaux, de stabilité et de coût.
section: Manuel
parent: overview
order: 7
sourceRevision: 1
---

## Commencer avec une caméra fixe {#image}

| Symptôme | Premier contrôle |
| --- | --- |
| Surfaces diffuses très sombres | Vérifiez le signe de la profondeur et une éventuelle double application de l’albédo. |
| Luminosité excessive près des lampes | Retirez l’émission primaire des cibles et la lumière directe du guide. |
| Traînées après une coupe | Réinitialisez l’historique et vérifiez le signe du mouvement. |
| Scintillement seulement pendant l’apprentissage | Figez les poids et comparez des poses identiques avant de modifier le filtrage temporel. |
| Poids incorrects ou transfert refusé | Vérifiez préréglage, bornes, mode, direction et profil de qualité. |
| SPIR-V manquant | Sans intégration des shaders au binaire, distribuez le répertoire correspondant et renseignez `VkOptions::shaderDirectory`. |

## Comparer à périmètre égal {#time}

Mesurez séparément visibilité primaire, rayons d’apprentissage, mises à jour et inférence. Dans `docs/comparaison-pt.csv`, `pt16_ms` couvre le path tracing de toute l’image à 16 échantillons par pixel. `online_total_ms` inclut les cibles et les mises à jour. `baked_ms` utilise des poids figés. Dans `docs/benchmarks.csv`, le champ historique `trace_ms` couvre uniquement les chemins d’apprentissage épars. Comparez à la fois l’erreur d’image et le temps.
